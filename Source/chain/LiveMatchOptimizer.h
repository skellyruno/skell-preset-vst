#pragma once
#include "LiveVocalMatch.h"
#include "../shared/intelligence/MatchStressGate.h"
#include "../shared/intelligence/MatchSeedTournament.h"
#include <memory>
#include "MatchEchoEvidence.h"
#include "MatchMotionEvidence.h"
#include "StudioNativeDSP.h"
#include "ModulationFX.h"
#include "StudioChorusDSP.h"
#include "VoxRackFX.h"
#include "ImportedVocalFX.h"
#include "AdvancedVocalDSP.h"
#include "VisualAnalysis.h"
#include "VocalEffects.h"
#include <optional>
#include "MatchPolishDSP.h"
#include "RecordingLeveler.h"

namespace skellpreset::liveMatch {
// Shared normalized control mapping: the scorer and rack writer use the
// same frequency/gain/Q, compressor and de-esser settings.
// Match keeps its 0.001 search grid, including explicit snapping on rack write.
// Imported wet controls may retain finer precision without changing this search.
inline float rackValue(float x,float lo=0.f,float hi=1.f) noexcept {
    constexpr float step=.001f;
    return std::clamp(lo+step*std::floor((x-lo)/step+.5f),lo,hi);
}
inline float modulationRackUnit(float x) noexcept {return rackValue(x);}
// Output is a symmetric dB grid. Center at zero so unity stays exact;
// JUCE's offset-origin float arithmetic can differ by a few micro-dB.
inline float rackOutputDb(float x) noexcept {
    constexpr float step=.001f;
    return std::clamp(step*std::floor(x/step+.5f),-24.f,24.f);
}
inline EffectChoice rackEffect(EffectChoice e) noexcept {
    e.wet=rackValue(e.wet);
    for(auto& p:e.p)p=rackValue(p);
    return e;
}
struct EqControls {
    std::array<float,16> p{};
    std::array<float,8> q{};
    std::array<int,8> kind{{1,3,4,0,0,0,0,0}};
    std::array<bool,8> on{{true,true,true,false,false,false,false,false}};
    explicit EqControls(const Recipe& r) noexcept {
        p.fill(.5f);q.fill(.5f);
        const auto hz=[](float f){return std::log(f/20.f)/std::log(1000.f);};
        on[0]=r.highpassHz>0.f;p[0]=hz(std::clamp(r.highpassHz,25.f,150.f));q[0]=.28f;p[2]=hz(250.f);p[3]=.5f+r.low/36.f;p[4]=hz(4500.f);p[5]=.5f+r.high/36.f;
        on[3]=r.bodyDb!=0.f;p[6]=hz(650.f);p[7]=.5f+r.bodyDb/36.f;q[3]=.35f;
        on[4]=r.presenceDb!=0.f;p[8]=hz(2600.f);p[9]=.5f+r.presenceDb/36.f;q[4]=.30f;
        constexpr std::array<float,3> centres{{120.f,1250.f,7000.f}};
        for(size_t i=0;i<centres.size();++i){const size_t k=i+5;on[k]=r.contourDb[i]!=0.f;p[2*k]=hz(centres[i]);p[2*k+1]=.5f+r.contourDb[i]/36.f;q[k]=.32f;}
    }
};
inline std::array<float,5> compControls(const Recipe& r) noexcept {
    return {(r.threshold+48.f)/42.f,(r.ratio-1.f)/11.f,(std::clamp(r.attackMs,2.f,100.f)-2.f)/98.f,(std::clamp(r.releaseMs,20.f,500.f)-20.f)/480.f,.5f+r.makeup/24.f};
}
class NativeCandidate {
public:
    NativeCandidate(double rate,const Recipe& requested,size_t startFrame=0):recipe(requested) {
        for(auto* e:{&recipe.mod,&recipe.delay,&recipe.room,&recipe.rider,&recipe.harshness,&recipe.saturation,&recipe.doubler,&recipe.width,&recipe.leveler})*e=rackEffect(*e);
        for(auto& p:recipe.deessControls)p=rackValue(p);
        // A selected Polish slot that rounds to zero must not turn into a
        // different legacy de-esser merely because of parameter snapping.
        if(requested.selectiveDeess>0.f)recipe.deess=false;
        recipe.selectiveDeess=rackValue(recipe.selectiveDeess);
        auto& gp=recipe.gatePolicy;
        gp.threshold=rackValue(gp.threshold,-80.f,-10.f);gp.depth=rackValue(gp.depth);
        gp.holdMs=rackValue(gp.holdMs,0.f,250.f);gp.releaseMs=rackValue(gp.releaseMs,20.f,1000.f);
        const auto& r=recipe;
        EqControls c(r);for(auto& v:c.p)v=rackValue(v);for(auto& v:c.q)v=rackValue(v);eq.prepare(rate);eq.set(c.p,c.q,c.kind,c.on);
        gate.prepare(rate);gate.threshold=r.gatePolicy.threshold;gate.release=r.gatePolicy.releaseMs;gate.holdMs=r.gatePolicy.holdMs;gate.attackMs=4.f;gate.hysteresisDb=3.f;
        auto cp=compControls(r);for(auto& v:cp)v=rackValue(v);comp.set(-48.f+cp[0]*42.f,1.f+cp[1]*11.f,2.f+cp[2]*98.f,20.f+cp[3]*480.f,(cp[4]-.5f)*24.f);comp.prepare(rate);
        if(r.selectiveDeess>0.f){selective.prepare(rate);selective.set({{.5f,.5f,0.f,r.selectiveDeess}});}
        deess.prepare(rate);const auto& ds=r.deessControls;deess.set(3500.f+ds[0]*8000.f,-53.f+ds[1]*39.f,2.f+ds[2]*20.f,35.f+ds[3]*245.f);
        if(recipe.mod.wet>0.f){
            const auto& p=r.mod.p;
            if(r.modulation==1){chorus.prepare(rate);chorus.set(.08f+3.9f*p[0],1.f+10.f*p[1],2.f+3.f*p[2],p[3]);chorus.advanceInitialSilence(startFrame);}
            else if(r.modulation==2){flanger.prepare(rate);flanger.set(.05f+4.95f*p[0],.3f+9.f*p[1],(p[2]*2.f-1.f)*.82f,p[3]);flanger.advanceInitialSilence(startFrame);}
        }
        if(r.delay.wet>0.f){const auto& p=r.delay.p;delay.prepare(rate);delay.configure((int)(rate*(.055+.85*p[0])),p[1]*.8f,500.f+17500.f*p[2]);delay.reset();}
        if(r.room.wet>0.f){const auto& p=r.room.p;room.prepare(rate);room.set(p[0],p[1],200.f*p[2],20.f+980.f*p[3]);room.reset();}
        if(r.rider.wet>0.f){const auto& controls=r.rider.p;rider.prepare(rate);rider.set(controls[0],-26.f+14.f*controls[1],3.f+12.f*controls[2],controls[3]);}
        if(r.harshness.wet>0.f){const auto& controls=r.harshness.p;harshness.prepare(rate);harshness.set(controls[0],controls[1],controls[2],controls[3]);}
        if(r.saturation.wet>0.f){satDrive=dsp::dbToGain(r.saturation.p[0]*24.f);satBlend=.5f+r.saturation.p[1];satDenom=std::max(.5f,satDrive*.6f);}
        if(r.doubler.wet>0.f){doubler.prepare(rate);doubler.reset();}
        if(r.width.wet>0.f){const auto& controls=r.width.p;width.prepare(rate);width.set(2.f*controls[0],60.f+340.f*controls[1],2.f*controls[2]-1.f,controls[3]);}
        if(r.leveler.wet>0.f){leveler.prepare(rate);leveler.set(r.leveler.p);}
        out=dsp::dbToGain(rackOutputDb(r.output));
    }
    std::array<float,2> processCore(float l,float r) noexcept {
        const float g=recipe.gatePolicy.enabled?1.f+recipe.gatePolicy.depth*(gate.processGain(std::max(std::abs(l),std::abs(r)))-1.f):1.f;
        auto v=eq.process(l*g,r*g);
        const float c=comp.gain(std::max(std::abs(v[0]),std::abs(v[1])));v[0]*=c;v[1]*=c;
        if(recipe.selectiveDeess>0.f)v=selective.process(v[0],v[1]);
        else if(recipe.deess)v=deess.process(v[0],v[1]);
        auto mix=[&](const std::array<float,2>& w,float wet){v[0]+=(w[0]-v[0])*wet;v[1]+=(w[1]-v[1])*wet;};
        if(recipe.rider.wet>0.f)mix(rider.process(v[0],v[1]),recipe.rider.wet);
        if(recipe.saturation.wet>0.f)mix({visual::saturatorCore(v[0],satDrive,satBlend,satDenom),visual::saturatorCore(v[1],satDrive,satBlend,satDenom)},recipe.saturation.wet);
        if(recipe.harshness.wet>0.f)mix(harshness.process(v[0],v[1]),recipe.harshness.wet);
        return v;
    }
    std::array<float,2> processTail(std::array<float,2> v) noexcept {
        auto mix=[&](const std::array<float,2>& w,float wet){v[0]+=(w[0]-v[0])*wet;v[1]+=(w[1]-v[1])*wet;};
        if(recipe.delayBeforeMod&&recipe.delay.wet>0.f)mix(delay.process(v[0],v[1]),recipe.delay.wet);
        if(recipe.mod.wet>0.f){if(recipe.modulation==1)mix(chorus.process(v[0],v[1]),recipe.mod.wet);else if(recipe.modulation==2)mix(flanger.process(v[0],v[1]),recipe.mod.wet);}
        if(recipe.doubler.wet>0.f){const auto& controls=recipe.doubler.p;mix(doubler.process(v[0],v[1],controls[0],controls[1],controls[2],controls[3]),recipe.doubler.wet);}
        if(!recipe.delayBeforeMod&&recipe.delay.wet>0.f)mix(delay.process(v[0],v[1]),recipe.delay.wet);
        if(recipe.room.wet>0.f)mix(room.process(v[0],v[1]),recipe.room.wet);
        if(recipe.width.wet>0.f)mix(width.process(v[0],v[1]),recipe.width.wet);
        if(recipe.leveler.wet>0.f)mix(leveler.process(v[0],v[1]),recipe.leveler.wet);
        return {v[0]*out,v[1]*out};
    }
    std::array<float,2> process(float l,float r) noexcept {return processTail(processCore(l,r));}
private:
    studio::Chorus chorus;dsp::VocalFlanger flanger;dsp::Delay delay;dsp::VoxRackRoom room;
    dsp::AdlibDoubler doubler;dsp::VocalWidth width;dsp::RecordingLeveler leveler;
    dsp::VocalRider rider;dsp::DynamicHarshness harshness;float satDrive=1.f,satBlend=1.f,satDenom=1.f;
    Recipe recipe;studio::ParametricEQ eq;dsp::Gate gate;dsp::Compressor comp;dsp::SplitDeEsser deess;PolishDSP selective;float out=1.f;
};
struct Segment {size_t begin=0,end=0;};
// Request-local memoization of immutable source analysis only. Candidate DSP,
// held-out vetoes and full-render peak checks are still evaluated normally.
// Never used by processBlock; bounded storage is owned by the analysis worker.
struct SourceMeasureMemo {
    struct Key {
        const Audio* audio=nullptr;const float* data=nullptr;size_t frames=0,begin=0,end=0;double rate=0;bool detailed=false;
        bool operator==(const Key& b)const noexcept{return audio==b.audio&&data==b.data&&frames==b.frames&&begin==b.begin&&end==b.end&&rate==b.rate&&detailed==b.detailed;}
    };
    struct Entry {Key key;Profile profile;};
    std::array<Entry,64> entries{};size_t count=0,next=0;unsigned hits=0;
    static Key key(const Audio& a,Segment s,bool detailed){return {&a,a.stereo.data(),a.frames(),s.begin,s.end,a.rate,detailed};}
    const Profile* find(const Key& k){for(size_t i=0;i<count;++i)if(entries[i].key==k){++hits;return &entries[i].profile;}return nullptr;}
    void save(const Key& k,const Profile& p){entries[next]={k,p};next=(next+1)%entries.size();count=std::min(count+1,entries.size());}
};
inline thread_local SourceMeasureMemo* sourceMeasureMemo=nullptr;
struct SourceMeasureScope {
    SourceMeasureMemo memo;EchoMeasureScope echo;SourceMeasureMemo* previous;
    explicit SourceMeasureScope(bool enabled=true):echo(enabled),previous(sourceMeasureMemo){sourceMeasureMemo=enabled?&memo:nullptr;}
    ~SourceMeasureScope(){sourceMeasureMemo=previous;}
};
// One bounded worker-local intermediate render, never shared across sessions.
// Include warm-up samples and exact upstream parameters, not object padding.
struct PrefixCache {
    std::array<float,39> key{};
    std::vector<std::array<float,2>> pcm;
    size_t begin=0,end=0;
    bool valid=false;
    const Audio* source=nullptr;
    double rate=0.;
    int hits=0;
    static std::array<float,39> controls(const Recipe& r) noexcept {
        std::array<float,39> k{};size_t n=0;
        for(float v:{r.low,r.high,r.threshold,r.ratio,r.makeup,float(r.deess),r.selectiveDeess,r.attackMs,r.releaseMs,r.highpassHz,r.bodyDb,r.presenceDb})k[n++]=v;
        for(float v:r.contourDb)k[n++]=v;
        for(float v:r.deessControls)k[n++]=v;
        for(float v:r.gatePolicy.key())k[n++]=v;
        for(const auto* e:{&r.rider,&r.saturation,&r.harshness}){k[n++]=e->wet;for(float v:e->p)k[n++]=v;}
        return k;
    }
};
inline Segment selectSegment(const Audio& a,size_t lo,size_t hi) noexcept {
    // Scan 20 ms RMS windows once; choose a short audible phrase first,
    // then extend it for sparse performances, never cross the split.
    const size_t window=std::max<size_t>(1,(size_t)(a.rate*.02));
    constexpr size_t maxWindows=1001;
    std::array<unsigned,maxWindows+1> prefix{};
    const size_t count=std::min(maxWindows,(hi-lo)/window);
    for(size_t i=0;i<count;++i){double energy=0.;for(size_t j=lo+i*window;j<lo+(i+1)*window;++j){const float l=a.stereo[j*2],r=a.stereo[j*2+1];energy+=.5*((double)l*l+(double)r*r);}prefix[i+1]=prefix[i]+(energy/window>=1.e-5);}
    Segment best{lo,hi};unsigned bestActive=0;
    for(size_t desired:{75u,125u}){
        const size_t n=std::min(count,desired);if(!n)continue;
        for(size_t i=0;i+n<=count;++i){const auto active=prefix[i+n]-prefix[i];if(active>bestActive){bestActive=active;best={lo+i*window,lo+(i+n)*window};}}
        if(bestActive>=38u)break;
    }
    return best;
}
inline Segment selectReferenceSegment(const Audio& a,size_t lo,size_t hi) noexcept {
    const auto phrase=selectSegment(a,lo,hi);const size_t length=std::min(hi-lo,(size_t)(a.rate*3.));
    const size_t center=phrase.begin+(phrase.end-phrase.begin)/2;const size_t begin=std::clamp(center>length/2?center-length/2:0,lo,hi-length);return {begin,begin+length};
}
inline Profile measure(const Audio& a,Segment s,const Recipe* r,const std::atomic<bool>* cancel=nullptr,bool detailed=false,std::vector<float>* rendered=nullptr,PrefixCache* prefix=nullptr) {
    if(!std::isfinite(a.rate)||a.rate<8000.||a.rate>192000.||a.stereo.size()%2||s.begin>=s.end||s.end>a.frames()){if(rendered)rendered->clear();return {};}
    if(cancel&&cancel->load(std::memory_order_relaxed))return {};
    const bool memoize=sourceMeasureMemo&&!r&&!rendered;
    const auto memoKey=SourceMeasureMemo::key(a,s,detailed);
    if(memoize)if(const auto* cached=sourceMeasureMemo->find(memoKey))return *cached;
    Analyzer analyzer;analyzer.prepare(a.rate,detailed);
    if(rendered)rendered->resize((s.end-s.begin)*2);
    // Warm up the exact native kernels before measuring the chosen phrase.
    const size_t warm=(size_t)(a.rate*(r&&(r->mod.wet>0||r->delay.wet>0||r->room.wet>0||r->rider.wet>0||r->harshness.wet>0||r->doubler.wet>0||r->width.wet>0)?1.5:.2)),start=s.begin>warm?s.begin-warm:0;
    std::optional<NativeCandidate> chain;
    if(r)chain.emplace(a.rate,*r,start);
    // A cache belongs to a single immutable training clip. Holdout never uses it.
    const auto key=r?PrefixCache::controls(*r):std::array<float,39>{};
    const bool reuse=prefix&&r&&prefix->valid&&prefix->source==&a&&prefix->rate==a.rate&&prefix->begin==start&&prefix->end==s.end&&prefix->key==key;
    if(prefix&&r){if(reuse)++prefix->hits;else{prefix->valid=false;prefix->pcm.resize(s.end-start);}}
    for(size_t i=start;i<s.end;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        float l=a.stereo[i*2],rr=a.stereo[i*2+1];
        if(!std::isfinite(l)||!std::isfinite(rr))return {};
        if(chain){
            auto v=reuse?prefix->pcm[i-start]:chain->processCore(l,rr);
            if(prefix&&!reuse)prefix->pcm[i-start]=v;
            v=chain->processTail(v);l=v[0];rr=v[1];
        }
        if(i>=s.begin){analyzer.push(&l,&rr,1);if(rendered){const auto k=(i-s.begin)*2;(*rendered)[k]=l;(*rendered)[k+1]=rr;}}
    }
    if(prefix&&r&&!reuse){prefix->key=key;prefix->source=&a;prefix->rate=a.rate;prefix->begin=start;prefix->end=s.end;prefix->valid=true;}
    const auto result=analyzer.result();if(memoize)sourceMeasureMemo->save(memoKey,result);return result;
}
// Output trim is the final linear operation in NativeCandidate. Reanalyse the
// same rendered phrase after calibration, including its activity and peak gates,
// rather than running all upstream stateful DSP twice. Worker storage is reused.
inline Profile measureScaled(const std::vector<float>& rendered,double rate,float output,const std::atomic<bool>* cancel=nullptr,bool detailed=true) noexcept {
    if(!std::isfinite(rate)||rate<8000.||rate>192000.||!std::isfinite(output)||rendered.size()%2)return {};
    Analyzer analyzer;analyzer.prepare(rate,detailed);const float gain=dsp::dbToGain(rackOutputDb(output));
    for(size_t i=0;i+1<rendered.size();i+=2){
        if((i&4095u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const float l=rendered[i]*gain,r=rendered[i+1]*gain;analyzer.push(&l,&r,1);
    }
    return analyzer.result();
}
// Reject corrupt PCM even if it is outside the selected analysis phrases.
inline bool validMatchAudio(const Audio& a,const std::atomic<bool>* cancel) noexcept {
    if(!std::isfinite(a.rate)||a.rate<8000.||a.rate>192000.||a.stereo.size()%2||a.frames()<a.rate*5.9||a.frames()>a.rate*20.+1)return false;
    for(size_t i=0;i<a.stereo.size();++i){if((i&4095u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return false;if(!std::isfinite(a.stereo[i]))return false;}
    return !(cancel&&cancel->load(std::memory_order_relaxed));
}
inline bool usableSegment(const Profile& p) noexcept {return p.finite()&&p.invalid==0.f&&p.active>=.65f&&p.rmsDb>=-50.f&&p.peak>0.f&&p.clipped<.005f;}
struct Target {float low,high,crest,level;};
inline Target targetFor(const Profile& dry,const Profile* ref) noexcept {
    return {ref?std::clamp(ref->lowDb,dry.lowDb-5.f,dry.lowDb+5.f):std::clamp(-8.f,dry.lowDb-4.f,dry.lowDb+3.f),
            ref?std::clamp(ref->highDb,dry.highDb-5.f,dry.highDb+5.f):std::clamp(-15.f,dry.highDb-3.f,dry.highDb+4.f),
            ref?std::clamp(ref->crest,dry.crest-5.f,dry.crest+2.f):std::min(dry.crest,12.f),
            std::clamp(ref?ref->rmsDb:-20.f,std::min(dry.rmsDb-5.f,-9.f),std::min(-9.f,dry.rmsDb+4.f))};
}
inline float loss(const Profile& p,const Target& t) noexcept {
    if(!usableSegment(p)||p.peak>=.999f)return 1.e6f;
    // Weighted feature deviation in dB, not a perceptual similarity percent.
    return .32f*std::abs(p.lowDb-t.low)+.32f*std::abs(p.highDb-t.high)+.20f*std::abs(p.crest-t.crest)+.16f*std::abs(p.rmsDb-t.level)+4.f*std::max(0.f,p.peak-.89f);
}
// Independent acceptance gates: a low aggregate score cannot hide wrong level,
// broad spectral balance or stereo phase/width. Mono floors avoid unstable ratios.
inline float bandError(const Profile& p,const Profile& ref) noexcept {
    if(!p.detailed||!ref.detailed)return 0.f;
    float sum=0;for(size_t i=0;i<p.bands.size();++i)sum+=std::abs(p.bands[i]-ref.bands[i]);return sum/6.f;
}
inline float temporalError(const Profile& p,const Profile& ref) noexcept {
    if(!p.detailed||!ref.detailed)return 0.f;
    float lag=0;for(size_t k=0;k<p.envelopeLag.size();++k)lag+=std::abs(p.envelopeLag[k]-ref.envelopeLag[k]);
    return .10f*std::abs(p.envelopeContrast-ref.envelopeContrast)+.06f*std::abs(p.quietDb-ref.quietDb)+.60f*lag;
}
inline float referenceLoss(const Profile& p,const Target& t,const Profile* ref) noexcept {
    const float base=loss(p,t);if(!ref||base>=1.e5f)return base;
    return base+.35f*bandError(p,*ref)+.12f*std::abs(std::max(-60.f,p.sideDb)-std::max(-60.f,ref->sideDb))+2.f*std::abs(p.correlation-ref->correlation)
        +temporalError(p,*ref);
}
inline bool referencePass(const Profile& p,const Profile& ref) noexcept {
    return usableSegment(p)&&p.peak<.999f&&usableSegment(ref)&&std::abs(p.rmsDb-ref.rmsDb)<=2.f
        &&std::abs(p.lowDb-ref.lowDb)<=4.5f&&std::abs(p.highDb-ref.highDb)<=4.5f
        &&std::abs(p.crest-ref.crest)<=5.f
        &&std::abs(std::max(-60.f,p.sideDb)-std::max(-60.f,ref.sideDb))<=6.f
        &&std::abs(p.correlation-ref.correlation)<=.35f&&bandError(p,ref)<=4.5f
        &&(!p.detailed||!ref.detailed||(std::abs(p.envelopeContrast-ref.envelopeContrast)<=10.f&&temporalError(p,ref)<=3.5f));
}
// Worker-only bandwise stereo evidence. Broad complementary splits are
// diagnostics, not new audio processing or a calibrated spectrum analyzer.
struct StereoBands {
    std::array<double,3> mid{},side{},balance{};
    bool valid=false;
};
inline StereoBands stereoBands(const float* samples,size_t frames,double rate,const std::atomic<bool>* cancel=nullptr) noexcept {
    StereoBands out;
    if(!samples||frames<rate*.65||!std::isfinite(rate)||rate<8000||rate>192000)return out;
    const double low=1.-std::exp(-6.283185307179586*300./rate),high=1.-std::exp(-6.283185307179586*3000./rate);
    std::array<double,2> lo{},hi{};
    for(size_t i=0;i<frames;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const double l=samples[2*i],r=samples[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const std::array<double,2> x{{.5*(l+r),.5*(l-r)}};
        std::array<std::array<double,3>,2> band{};
        for(size_t c=0;c<2;++c){lo[c]+=low*(x[c]-lo[c]);hi[c]+=high*(x[c]-hi[c]);band[c]={{lo[c],hi[c]-lo[c],x[c]-hi[c]}};}
        for(size_t k=0;k<3;++k){const double m=band[0][k],d=band[1][k];out.mid[k]+=m*m;out.side[k]+=d*d;out.balance[k]+=2.*m*d;}
    }
    double total=0;for(size_t k=0;k<3;++k){out.mid[k]/=frames;out.side[k]/=frames;out.balance[k]/=frames;total+=out.mid[k]+out.side[k];}
    out.valid=total>1.e-8&&!(cancel&&cancel->load(std::memory_order_relaxed));return out;
}
inline float stereoBandError(const StereoBands& value,const StereoBands& target) noexcept {
    if(!value.valid||!target.valid)return 1.e6f;
    double total=0,error=0,weight=0;
    for(size_t k=0;k<3;++k)total+=target.mid[k]+target.side[k];
    for(size_t k=0;k<3;++k){
        const double t=target.mid[k]+target.side[k],v=value.mid[k]+value.side[k];
        if(t<total*.025)continue; // don't amplify estimates from near-empty bands
        const double w=std::sqrt(t/total);
        const double a=value.side[k]/std::max(v,1.e-12),b=target.side[k]/t;
        const double pan=value.balance[k]/std::max(v,1.e-12),refPan=target.balance[k]/t;
        error+=w*(std::abs(a-b)+.35*std::abs(pan-refPan));weight+=w;
    }
    return weight>0?(float)(error/weight):1.e6f;
}
struct Optimization {
    Recipe recipe{};
    float initial=1.e6f,final=1.e6f,holdoutInitial=1.e6f,holdoutFinal=1.e6f,dryScore=1.e6f,dryHoldout=1.e6f;
    int tested=0,accepted=0,renderedCandidates=0,cacheHits=0,prefixHits=0;bool valid=false,referenceRejected=false;
    // Separate focus objective: legacy score is still reported on its own scale.
    float focusBefore=0.f,focusAfter=0.f; int focusMode=0; // 1 universal, 2 paired, 3 cross-song lead, 4 stereo-only
};
inline constexpr int plainBudget=25,baseReferenceBudget=132,stereoReferenceBudget=168,echoReferenceBudget=180,bandReferenceBudget=198,motionReferenceBudget=206,orderReferenceBudget=209,referenceBudget=221;
// Explicit values, not object bytes (padding and inactive state are not hashes).
// Reference-mode output is recalibrated, so callers zero it before keying.
inline std::array<float,72> trialKey(const Recipe& r) noexcept {
    std::array<float,72> k{};size_t i=0;
    for(float v:{r.low,r.high,r.threshold,r.ratio,r.makeup,float(r.deess),r.selectiveDeess,r.output,float(r.modulation),r.attackMs,r.releaseMs,r.highpassHz,float(r.delayBeforeMod),r.bodyDb,r.presenceDb})k[i++]=v;
    for(float v:r.contourDb)k[i++]=v;
    for(float v:r.deessControls)k[i++]=v;
    for(float v:r.gatePolicy.key())k[i++]=v;
    for(const auto* e:{&r.mod,&r.delay,&r.room,&r.rider,&r.harshness,&r.saturation,&r.doubler,&r.width,&r.leveler}){k[i++]=e->wet;for(float v:e->p)k[i++]=v;}
    return k;
}
// Final safety veto across ALL input samples, not just active analysis windows.
// No gain calibration or model selection on the held-out recording.
inline bool fullRenderSafe(const Audio& a,const Recipe& recipe,const std::atomic<bool>* cancel=nullptr) {
    NativeCandidate chain(a.rate,recipe);
    for(size_t i=0;i<a.frames();++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return false;
        const auto v=chain.process(a.stereo[i*2],a.stereo[i*2+1]);
        if(!std::isfinite(v[0])||!std::isfinite(v[1])||std::max(std::abs(v[0]),std::abs(v[1]))>=.999f)return false;
    }
    return !(cancel&&cancel->load(std::memory_order_relaxed));
}
// Reference dispatch calls this after all post-search refinements. Keep the
// ordinary Match path's existing behavior; this worker render never runs in processBlock.
inline bool referenceFullRenderSafe(const Audio& a,const Recipe& recipe,const std::atomic<bool>* cancel=nullptr) {
    if(!validMatchAudio(a,cancel))return false;
    return skellcore::soundmatch::referenceStressSafe(a.stereo.data(),a.frames(),[&] {
        return [chain=std::make_unique<NativeCandidate>(a.rate,recipe)](float l,float r) {
            return chain->process(l,r);
        };
    },cancel);
}
inline Optimization optimize(const Audio& a,const Profile& dry,const Profile* ref=nullptr,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,const Audio* referenceAudio=nullptr,bool reuseIdentical=true,const EchoEvidence* knownEcho=nullptr) {
    Optimization o;
    if(!dry.valid()||(ref&&!ref->valid())||!validMatchAudio(a,cancel))return o;
    const auto train=ref?selectReferenceSegment(a,0,a.frames()/2):selectSegment(a,0,a.frames()/2),hold=ref?selectReferenceSegment(a,a.frames()/2,a.frames()):selectSegment(a,a.frames()/2,a.frames());
    const auto d1=measure(a,train,nullptr,cancel,ref!=nullptr),d2=measure(a,hold,nullptr,cancel,ref!=nullptr);
    if(!usableSegment(d1)||!usableSegment(d2))return o;
    Profile refTrain,refHold;const Profile* rt=ref;const Profile* rh=ref;
    Segment bt{},bh{}; EchoEvidence pairedEcho{};
    if(ref&&referenceAudio){const auto& b=*referenceAudio;if(!validMatchAudio(b,cancel))return o;
        // Verify aligned direct identity using TRAIN only, then compare matching
        // time intervals instead of unrelated loudest phrases of a paired take.
        pairedEcho=knownEcho?*knownEcho:estimateEchoEvidence(a,b,a.frames()/2,cancel);
        bt=pairedEcho.paired?train:selectReferenceSegment(b,0,b.frames()/2);
        bh=pairedEcho.paired?hold:selectReferenceSegment(b,b.frames()/2,b.frames());
        refTrain=measure(b,bt,nullptr,cancel,true);refHold=measure(b,bh,nullptr,cancel,true);
        if(!usableSegment(refTrain)||!usableSegment(refHold))return o;
        rt=&refTrain;rh=&refHold;
    }else if(ref&&!comparable(dry,*ref))return o;
    auto t1=targetFor(d1,rt),t2=targetFor(d2,rh);if(rt){t1.level=rt->rmsDb;t2.level=rh->rmsDb;}
    o.dryScore=referenceLoss(d1,t1,rt);o.dryHoldout=referenceLoss(d2,t2,rh);
    o.recipe=fit(dry,ref);
    std::vector<float> rendered;
    PrefixCache prefix;
    struct Trial {std::array<float,72> key;float score,output;};
    std::vector<Trial> trials;bool cacheActive=rt&&reuseIdentical;
    if(cacheActive)trials.reserve(baseReferenceBudget);
    auto evaluate=[&](Recipe& r){++o.tested;if(progress)progress->store(o.tested,std::memory_order_relaxed);
        if(cancel&&cancel->load(std::memory_order_relaxed))return 1.e6f;
        std::array<float,72> key{};
        if(cacheActive){r.output=0;key=trialKey(r);for(const auto& trial:trials)if(trial.key==key){r.output=trial.output;++o.cacheHits;return trial.score;}}
        ++o.renderedCandidates;
        // Calibration needs only level, activity and peak. The detailed pass
        // still runs on the calibrated PCM, with identical scoring features.
        if(rt){r.output=0;const auto unscaled=measure(a,train,&r,cancel,false,&rendered,reuseIdentical?&prefix:nullptr);if(!unscaled.finite()||unscaled.invalid>0||unscaled.active<.65f||unscaled.peak<=0)return 1.e6f;
            // Independent train-only output gain, capped by sample headroom. Holdout never adjusts gain.
            const float ceiling=20.f*std::log10(.94f/std::max(1.e-8f,unscaled.peak));r.output=std::clamp(std::min(rt->rmsDb-unscaled.rmsDb,ceiling),-12.f,12.f);}
        const float score=referenceLoss(rt?measureScaled(rendered,a.rate,r.output,cancel):measure(a,train,&r,cancel,false),t1,rt);
        if(cacheActive&&score<1.e5f&&!(cancel&&cancel->load(std::memory_order_relaxed)))trials.push_back({key,score,r.output});
        return score;};
    auto validate=[&](const Recipe& r){return measure(a,hold,&r,cancel,rh!=nullptr);};
    o.initial=o.final=evaluate(o.recipe);
    const auto starter=o.recipe;const auto starterHold=validate(starter);o.holdoutInitial=o.holdoutFinal=referenceLoss(starterHold,t2,rh);
#if defined(SKELL_LIVE_MATCH_EXPERIMENTAL_SEED_TOURNAMENT)
    // Opt-in until exact-head native quality and performance are validated.
    // Keep the existing score, budget and qualification gates unchanged.
    std::optional<Recipe> seedAlternate;
#endif
    if(rt){
        // Feature-conditioned native seeds: a near-neutral seed protects
        // references that mostly differ in level; dry tone is a second seed.
        Recipe neutral;neutral.ratio=1.f;neutral.threshold=-9.f;neutral.output=0.f;
#if defined(SKELL_LIVE_MATCH_EXPERIMENTAL_SEED_TOURNAMENT)
        std::array<Recipe,3> seedRecipes{{starter,neutral,fit(dry)}};
        std::array<skellcore::soundmatch::SeedRank,3> seedRanks{};
        seedRanks[0]={o.initial,0,0};
        for(unsigned i=1;i<seedRecipes.size();++i){
            auto& seed=seedRecipes[i];const float score=evaluate(seed);
            unsigned id=i;for(unsigned j=0;j<i;++j)if(trialKey(seed)==trialKey(seedRecipes[j])){id=seedRanks[j].id;break;}
            seedRanks[i]={score,i,id};
            if(score+.015f<o.final){o.recipe=seed;o.final=score;++o.accepted;}
        }
        const auto survivors=skellcore::soundmatch::selectSeedSurvivors(seedRanks);
        if(survivors.runner>=0)seedAlternate=seedRecipes[std::size_t(survivors.runner)];
#else
        for(auto seed:{neutral,fit(dry)}){const float score=evaluate(seed);if(score+.015f<o.final){o.recipe=seed;o.final=score;++o.accepted;}}
#endif
    }
    // The previous fixed gate remains the default for ordinary Match. Only
    // verified paired reference input can propose a different gate. Full
    // earlier-prefix statistics prevent a loud short phrase from hiding
    // missing quiet sections. Later material is never used to set the gate.
    if(rt&&referenceAudio&&pairedEcho.paired&&a.rate==referenceAudio->rate&&a.frames()==referenceAudio->frames()){
        const Segment earlier{0,a.frames()/2};
        const auto fullTarget=measure(*referenceAudio,earlier,nullptr,cancel,true);
        auto incumbent=measure(a,earlier,&o.recipe,cancel,true);
        if(usableSegment(fullTarget)&&usableSegment(incumbent)){
            auto target=targetFor(d1,&fullTarget);target.level=fullTarget.rmsDb;
            auto fullLoss=referenceLoss(incumbent,target,&fullTarget);
            const auto base=o.recipe;
            const auto proposals=skellcore::soundmatch::pairedGateProposals(a.stereo.data(),referenceAudio->stereo.data(),earlier.end,a.rate);
            for(const auto& gate:proposals){
                if(cancel&&cancel->load(std::memory_order_relaxed))return {};
                auto candidate=base;candidate.gatePolicy=gate;
                const auto score=evaluate(candidate);
                if(score+.015f>=o.final)continue;
                const auto measured=measure(a,earlier,&candidate,cancel,true);
                const auto error=referenceLoss(measured,target,&fullTarget);
                if(error+.025f<fullLoss&&
                    std::abs(measured.activeContrast-fullTarget.activeContrast)<=std::abs(incumbent.activeContrast-fullTarget.activeContrast)+.1f&&
                    std::abs(measured.quietDb-fullTarget.quietDb)<=std::abs(incumbent.quietDb-fullTarget.quietDb)+.1f){
                    o.recipe=candidate;o.final=score;++o.accepted;fullLoss=error;incumbent=measured;
                }
            }
        }
    }
    // Only train selects parameters. Holdout is evaluated once, after search.
    // Two coordinate passes; bounded finite candidate count.
    for(float scale:{1.f,.45f}){
        for(int dim=0;dim<(rt?5:6);++dim){
            for(float sign:{-1.f,1.f}){
                if(cancel&&cancel->load(std::memory_order_relaxed))return {};
                auto r=o.recipe;
                switch(dim){
                    case 0:r.low=std::clamp(r.low+sign*2.f*scale,-6.f,5.f);break;
                    case 1:r.high=std::clamp(r.high+sign*2.f*scale,-5.f,6.f);break;
                    case 2:r.threshold=std::clamp(r.threshold+sign*6.f*scale,-45.f,-9.f);break;
                    case 3:r.ratio=std::clamp(r.ratio+sign*1.f*scale,1.f,5.f);break;
                    case 4:r.makeup=std::clamp(r.makeup+sign*2.f*scale,0.f,5.f);break;
                    case 5:r.output=std::clamp(r.output+sign*3.f*scale,-9.f,3.f);break;
                }
                const float score=evaluate(r);
                if(score+.015f<o.final){o.recipe=r;o.final=score;++o.accepted;}
            }
        }
    }
    if(rt){
        // Train-only structure search: compare single effects and serial combinations
        // using the same existing rack kernels and normalized controls.
        auto complexity=[](const Recipe& r){return .12f*((r.mod.wet>0)+(r.delay.wet>0)+(r.room.wet>0));};
        auto offer=[&](Recipe r){if(o.tested>=baseReferenceBudget|| (cancel&&cancel->load(std::memory_order_relaxed)))return;const float score=evaluate(r);if(score+complexity(r)+.015f<o.final+complexity(o.recipe)){o.recipe=r;o.final=score;++o.accepted;}};
        const auto tone=o.recipe;auto dryTone=fit(dry);
#if defined(SKELL_LIVE_MATCH_EXPERIMENTAL_SEED_TOURNAMENT)
        // Reuse an already measured alternate in the existing alternative
        // modulation budget. Ordinary Match and the default build are unchanged.
        if(seedAlternate&&trialKey(*seedAlternate)!=trialKey(tone))dryTone=*seedAlternate;
#endif
        dryTone.gatePolicy=tone.gatePolicy;
        for(int type:{1,2})for(float wet:{.30f,.65f,.90f})for(float rate:{.12f,.42f}){auto r=tone;r.modulation=type;r.mod={wet,{{rate,.65f,.5f,1.f}}};offer(r);auto alternative=dryTone;alternative.modulation=type;alternative.mod=r.mod;offer(alternative);}
        const auto modulationWinner=o.recipe;
        for(float time:{.04f,.22f,.50f})for(float wet:{.18f,.42f,.65f}){auto r=tone;r.delay={wet,{{time,.35f,.45f,.5f}}};offer(r);if(modulationWinner.mod.wet>0){r.modulation=modulationWinner.modulation;r.mod=modulationWinner.mod;offer(r);}}
        const auto delayWinner=o.recipe;
        for(float size:{.25f,.60f,.88f})for(float wet:{.20f,.48f,.75f}){auto r=tone;r.room={wet,{{size,.45f,.10f,.16f}}};offer(r);if(delayWinner.mod.wet>0||delayWinner.delay.wet>0){r.modulation=delayWinner.modulation;r.mod=delayWinner.mod;r.delay=delayWinner.delay;offer(r);}}
        for(int fx=0;fx<3;++fx){auto r=o.recipe;(fx==0?r.mod:fx==1?r.delay:r.room).wet=0;offer(r);}
        for(float scale:{1.f,.45f})for(int fx=0;fx<3;++fx)for(int dim=0;dim<3;++dim)for(float sign:{-1.f,1.f}){auto r=o.recipe;auto& e=fx==0?r.mod:fx==1?r.delay:r.room;if(e.wet==0)continue;if(dim==0)e.wet=std::clamp(e.wet+sign*.18f*scale,0.f,.98f);else e.p[dim-1]=std::clamp(e.p[dim-1]+sign*.18f*scale,0.f,1.f);offer(r);}
    }
    if(cancel&&cancel->load(std::memory_order_relaxed))return {};
    // Later paired echo and band measurements consume the actual rendered PCM;
    // never return a score-only cached entry for those stages.
    cacheActive=false;
    // If the training phrase still has a stereo mismatch, try a bounded
    // set of existing stereo/double inserts. Do not use holdout to pick
    // parameters. A failed challenger may fall back to the original winner.
    const auto original=o.recipe;const float originalScore=o.final;const int originalAccepted=o.accepted;
    if(rt){
        const auto originalTrain=measure(a,train,&original,cancel,true);
        const bool stereoMismatch=std::abs(originalTrain.correlation-rt->correlation)>.35f||std::abs(std::max(-60.f,originalTrain.sideDb)-std::max(-60.f,rt->sideDb))>6.f;
        if(stereoMismatch){
            auto offerStereo=[&](Recipe candidate){if(o.tested>=stereoReferenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))return;const float score=evaluate(candidate);if(score+.025f<o.final){o.recipe=candidate;o.final=score;++o.accepted;}};
            auto core=fit(dry,ref);core.gatePolicy=original.gatePolicy;
            // Decorrelated native taps, not pitch-shifted doubling.
            for(float wet:{.55f,.90f,1.f})for(float depth:{.15f,.65f})for(float motion:{.18f,.65f}){
                auto candidate=core;candidate.doubler={wet,{{.85f,depth,motion,.85f}}};offerStereo(candidate);
            }
            const auto stereoWinner=o.recipe;
            for(float amount:{0.f,.20f,.40f,.70f,1.f}){auto candidate=stereoWinner;candidate.width={1.f,{{amount,.35f,.5f,0.f}}};offerStereo(candidate);candidate=original;candidate.width={1.f,{{amount,.35f,.5f,0.f}}};offerStereo(candidate);}
        }
    }
    if(cancel&&cancel->load(std::memory_order_relaxed))return {};
    auto finalHold=validate(o.recipe);o.holdoutFinal=referenceLoss(finalHold,t2,rh);
    if(rh&&(o.recipe.doubler.wet>0.f||o.recipe.width.wet>0.f)){
        const auto originalHold=validate(original);const float originalError=referenceLoss(originalHold,t2,rh);
        if(!referencePass(finalHold,*rh)||o.holdoutFinal+.025f>=originalError){o.recipe=original;o.final=originalScore;o.accepted=originalAccepted;finalHold=originalHold;o.holdoutFinal=originalError;}
    }
    bool qualifiedEcho=false;
    // Sound Match transfer: infer an echo period only from the earlier paired
    // audio. The previous recipe and the existing holdout remain the anchors.
    if(rt&&rh&&referenceAudio){
        const auto echo=pairedEcho;
        if(echo.seconds>0.f){
            const auto anchor=o.recipe;const float anchorScore=o.final,anchorHoldout=o.holdoutFinal;const int anchorAccepted=o.accepted;
            const auto anchorProfile=finalHold;
            const float time=std::clamp((echo.seconds-.055f)/.85f,0.f,1.f);
            const float targetRatio=pairedEchoRatio(a,referenceAudio->stereo.data()+2*train.begin,train.begin,train.end,echo.seconds);
            // The normal score misses isolated echoes outside its four fixed
            // envelope lags. Add a gain-invariant paired return measurement
            // only after direct-signal identity has passed on training audio.
            const auto anchorTrainProfile=measure(a,train,&anchor,cancel,true,&rendered);
            const float anchorRatio=usableSegment(anchorTrainProfile)?pairedEchoRatio(a,rendered.data(),train.begin,train.end,echo.seconds):-1.f;
            const float anchorEchoError=echoRatioError(anchorRatio,targetRatio);
            float best=anchorScore+.45f*anchorEchoError;
            if(targetRatio>=.025f&&anchorEchoError<1.e5f){
                for(float wet:{.05f,.10f,.18f,.25f,.5f,.75f})for(float feedback:{.2f,.5f}){
                    if(o.tested>=echoReferenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))break;
                    auto challenger=anchor;challenger.delay={wet,{{time,feedback,.45f,.5f}}};
                    const float score=evaluate(challenger);
                    if(score>=1.e5f)continue;
                    const float actualRatio=pairedEchoRatio(a,rendered.data(),train.begin,train.end,echo.seconds);
                    const float combined=score+.45f*echoRatioError(actualRatio,targetRatio);
                    if(combined+.025f<best){best=combined;o.recipe=challenger;o.final=score;++o.accepted;}
                }
                if(o.accepted!=anchorAccepted){
                    finalHold=measure(a,hold,&o.recipe,cancel,true,&rendered);o.holdoutFinal=referenceLoss(finalHold,t2,rh);
                    const float heldTarget=pairedEchoRatio(a,referenceAudio->stereo.data()+2*hold.begin,hold.begin,hold.end,echo.seconds);
                    const float heldCandidate=pairedEchoRatio(a,rendered.data(),hold.begin,hold.end,echo.seconds);
                    const auto heldAnchorProfile=measure(a,hold,&anchor,cancel,true,&rendered);
                    const float heldAnchor=usableSegment(heldAnchorProfile)?pairedEchoRatio(a,rendered.data(),hold.begin,hold.end,echo.seconds):-1.f;
                    // A verified paired return may improve the actual echo
                    // while the generic spectral/envelope score moves slightly.
                    // Retain the hard reference gates, cap that tradeoff, and
                    // require the SAME combined objective used on training.
                    const float heldError=echoRatioError(heldCandidate,heldTarget);
                    const float oldError=echoRatioError(heldAnchor,heldTarget);
                    if(!referencePass(finalHold,*rh)||heldError>=1.e5f||oldError>=1.e5f||
                       o.holdoutFinal>anchorHoldout+.25f||heldError+.025f>=oldError||
                       o.holdoutFinal+.45f*heldError+.025f>=anchorHoldout+.45f*oldError){
                        o.recipe=anchor;o.final=anchorScore;o.holdoutFinal=anchorHoldout;o.accepted=anchorAccepted;finalHold=anchorProfile;
                    }else qualifiedEcho=true;
                }
            }
        }
    }
    // Frequency-dependent stereo refinement: use the existing Width insert's
    // mono-bass and balance controls, never a learned or reference-fed filter.
    // Preserve a qualified echo reconstruction; this search cannot replace it.
    if(rt&&rh&&referenceAudio&&o.recipe.delay.wet==0.f){
        const auto& b=*referenceAudio;
        const auto targetBands=stereoBands(b.stereo.data()+2*bt.begin,bt.end-bt.begin,b.rate,cancel);
        const auto bandAnchor=o.recipe;const float bandAnchorScore=o.final,bandAnchorHold=o.holdoutFinal;const int bandAnchorAccepted=o.accepted;
        const auto bandAnchorProfile=finalHold;
        const auto anchorMeasured=measure(a,train,&bandAnchor,cancel,true,&rendered);
        const float initialBand=usableSegment(anchorMeasured)?stereoBandError(stereoBands(rendered.data(),rendered.size()/2,a.rate,cancel),targetBands):1.e6f;
        if(initialBand>.035f&&initialBand<1.e5f){
            float bestBand=initialBand,bestCombined=bandAnchorScore+8.f*initialBand;
            auto offerBand=[&](Recipe candidate){
                if(o.tested>=bandReferenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))return;
                const float score=evaluate(candidate);if(score>=1.e5f||score>bandAnchorScore+.025f)return;
                const float error=stereoBandError(stereoBands(rendered.data(),rendered.size()/2,a.rate,cancel),targetBands);
                if(error+.005f<bestBand&&score+8.f*error+.015f<bestCombined){bestBand=error;bestCombined=score+8.f*error;o.recipe=candidate;o.final=score;++o.accepted;}
            };
            const float baseWidth=bandAnchor.width.wet>0.f?bandAnchor.width.p[0]:.5f;
            for(float amount:{std::clamp(baseWidth*.75f,0.f,1.f),baseWidth,std::clamp(baseWidth*1.4f,0.f,1.f)})
                for(float cutoff:{.35f,1.f})for(float bass:{.5f,1.f}){
                    auto candidate=bandAnchor;candidate.width={1.f,{{amount,cutoff,.5f,bass}}};offerBand(candidate);
                }
            // Test a second tone seed: the first fit may have compensated for
            // missing stereo processing with EQ or compressor settings.
            auto drySeed=fit(dry);drySeed.gatePolicy=o.recipe.gatePolicy;
            for(float amount:{.5f,.7f,.9f})for(float pan:{.35f,.5f,.65f}){
                auto candidate=drySeed;candidate.width={1.f,{{amount,1.f,pan,1.f}}};offerBand(candidate);
            }
            const auto bandWinner=o.recipe;
            for(float pan:{.35f,.425f,.575f,.65f}){auto candidate=bandWinner;if(candidate.width.wet==0.f)candidate.width={1.f,{{.5f,.35f,.5f,0.f}}};candidate.width.p[2]=pan;offerBand(candidate);}
            if(o.accepted!=bandAnchorAccepted){
                const auto targetHeld=stereoBands(b.stereo.data()+2*bh.begin,bh.end-bh.begin,b.rate,cancel);
                finalHold=measure(a,hold,&o.recipe,cancel,true,&rendered);o.holdoutFinal=referenceLoss(finalHold,t2,rh);
                const float heldBand=stereoBandError(stereoBands(rendered.data(),rendered.size()/2,a.rate,cancel),targetHeld);
                const auto anchorHeld=measure(a,hold,&bandAnchor,cancel,true,&rendered);
                const float anchorBand=usableSegment(anchorHeld)?stereoBandError(stereoBands(rendered.data(),rendered.size()/2,a.rate,cancel),targetHeld):1.e6f;
                if(!referencePass(finalHold,*rh)||o.holdoutFinal>bandAnchorHold+.025f||heldBand+.025f>=anchorBand||anchorBand>=1.e5f||
                   o.holdoutFinal+8.f*heldBand+.05f>=bandAnchorHold+8.f*anchorBand){
                    o.recipe=bandAnchor;o.final=bandAnchorScore;o.holdoutFinal=bandAnchorHold;o.accepted=bandAnchorAccepted;finalHold=bandAnchorProfile;
                }
            }
        }
    }
    // A late, bounded modulation refinement covers feedback/base delay and
    // stereo spread, which the original two-control search never optimized.
    // Do not disturb independently qualified echo or stereo reconstructions.
    if(rt&&rh&&o.recipe.mod.wet>0.f&&o.recipe.delay.wet==0.f&&o.recipe.width.wet==0.f&&o.recipe.doubler.wet==0.f&&o.final>.05f){
        const auto anchor=o.recipe;const float anchorScore=o.final,anchorHold=o.holdoutFinal;const int anchorAccepted=o.accepted;
        for(float scale:{1.f,.4f})for(size_t dim:{2u,3u})for(float sign:{-1.f,1.f}){
            if(o.tested>=motionReferenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))continue;
            auto candidate=o.recipe;candidate.mod.p[dim]=std::clamp(candidate.mod.p[dim]+sign*.25f*scale,0.f,1.f);
            if(candidate.mod.p[dim]==o.recipe.mod.p[dim])continue;
            const float score=evaluate(candidate);if(score+.015f<o.final){o.recipe=candidate;o.final=score;++o.accepted;}
        }
        if(o.accepted!=anchorAccepted){const auto held=validate(o.recipe);const float error=referenceLoss(held,t2,rh);
            if(referencePass(held,*rh)&&error+.025f<anchorHold){finalHold=held;o.holdoutFinal=error;}
            else{o.recipe=anchor;o.final=anchorScore;o.holdoutFinal=anchorHold;o.accepted=anchorAccepted;}
        }
    }
    // Order and ablation: change only a qualified two-effect chain. Train
    // proposes one winner; an independent phrase may veto it, never retune it.
    if(rt&&rh&&!qualifiedEcho&&o.recipe.mod.wet>0.f&&o.recipe.delay.wet>0.f&&o.recipe.width.wet==0.f&&o.recipe.doubler.wet==0.f){
        const auto anchor=o.recipe;const float anchorScore=o.final,anchorHold=o.holdoutFinal;const int anchorAccepted=o.accepted;
        float best=anchorScore+.12f*2.f;
        for(int operation:{0,1,2}){
            if(o.tested>=orderReferenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))break;
            auto c=anchor;if(operation==0)c.delayBeforeMod=!c.delayBeforeMod;
            else if(operation==1)c.mod.wet=0.f;else c.delay.wet=0.f;
            const float score=evaluate(c),rank=score+.12f*((c.mod.wet>0.f)+(c.delay.wet>0.f));
            if(rank+.025f<best){best=rank;o.recipe=c;o.final=score;++o.accepted;}
        }
        if(o.accepted!=anchorAccepted){const auto held=validate(o.recipe);const float error=referenceLoss(held,t2,rh);
            if(referencePass(held,*rh)&&error+.025f<anchorHold){finalHold=held;o.holdoutFinal=error;}
            else{o.recipe=anchor;o.final=anchorScore;o.holdoutFinal=anchorHold;o.accepted=anchorAccepted;}
        }
    }
    // Coarse-to-fine LFO search with real spectral movement evidence. Only
    // one training-selected finalist is measured on the held-out phrase.
    if(rt&&rh&&referenceAudio&&o.recipe.mod.wet>0.f&&o.recipe.delay.wet==0.f&&o.recipe.width.wet==0.f&&o.recipe.doubler.wet==0.f){
        const auto& b=*referenceAudio;
        const auto targetMotion=spectralMotion(b.stereo.data()+2*bt.begin,bt.end-bt.begin,b.rate,cancel);
        const auto anchor=o.recipe;const float anchorScore=o.final,anchorHold=o.holdoutFinal;const int anchorAccepted=o.accepted;
        measure(a,train,&anchor,cancel,true,&rendered);
        const float anchorMotion=motionError(spectralMotion(rendered.data(),rendered.size()/2,a.rate,cancel),targetMotion);
        if(anchorMotion>.008f&&anchorMotion<1.e5f){
            float best=anchorScore+12.f*anchorMotion;
            auto offerMotion=[&](Recipe c){
                if(o.tested>=referenceBudget||(cancel&&cancel->load(std::memory_order_relaxed)))return;
                const float score=evaluate(c);if(score>anchorScore+.08f)return;
                const float m=motionError(spectralMotion(rendered.data(),rendered.size()/2,a.rate,cancel),targetMotion);
                if(score+12.f*m+.015f<best){best=score+12.f*m;o.recipe=c;o.final=score;++o.accepted;}
            };
            for(float rate:{.08f,.25f,.55f,.85f}){auto c=anchor;c.mod.p[0]=rate;offerMotion(c);}
            const auto coarse=o.recipe;
            for(size_t dim:{0u,1u})for(float step:{-.12f,-.045f,.045f,.12f}){auto c=coarse;c.mod.p[dim]=std::clamp(c.mod.p[dim]+step,0.f,1.f);if(c.mod.p[dim]!=coarse.mod.p[dim])offerMotion(c);}
            if(o.accepted!=anchorAccepted){
                const auto targetHeld=spectralMotion(b.stereo.data()+2*bh.begin,bh.end-bh.begin,b.rate,cancel);
                const auto held=measure(a,hold,&o.recipe,cancel,true,&rendered);const float e=referenceLoss(held,t2,rh),m=motionError(spectralMotion(rendered.data(),rendered.size()/2,a.rate,cancel),targetHeld);
                measure(a,hold,&anchor,cancel,true,&rendered);const float old=motionError(spectralMotion(rendered.data(),rendered.size()/2,a.rate,cancel),targetHeld);
                if(referencePass(held,*rh)&&e<=anchorHold+.025f&&m+.003f<old&&e+12.f*m+.025f<anchorHold+12.f*old){finalHold=held;o.holdoutFinal=e;}
                else{o.recipe=anchor;o.final=anchorScore;o.holdoutFinal=anchorHold;o.accepted=anchorAccepted;}
            }
        }
    }
    o.prefixHits=prefix.hits;
    // Reject a trained winner that regresses on unseen material or cannot
    // improve on dry input. Keep the starter only if it independently wins.
    if(o.holdoutFinal>o.holdoutInitial+.025f||o.holdoutFinal+.025f>=o.dryHoldout||
       (rh&&!referencePass(finalHold,*rh))){
        o.recipe=starter;o.final=o.initial;o.holdoutFinal=o.holdoutInitial;o.accepted=0;finalHold=starterHold;
    }
    if(cancel&&cancel->load(std::memory_order_relaxed))return {};
    o.referenceRejected=rh&&!referencePass(finalHold,*rh);
    o.valid=!o.referenceRejected&&o.final<1.e5f&&o.holdoutFinal<1.e5f&&o.final+.025f<o.dryScore&&o.holdoutFinal+.025f<o.dryHoldout;
    if(o.valid&&!fullRenderSafe(a,o.recipe,cancel))o.valid=false;
    return o;
}
}

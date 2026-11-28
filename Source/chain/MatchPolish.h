#pragma once
#include "MatchPolishDSP.h"
#include "LiveMatchOptimizer.h"
#include "MatchCaptureWindow.h"
namespace skellpreset::liveMatch {
struct PolishEvidence {
    Profile profile;float sibBurst=0,normalAir=0,peak=0;unsigned bursts=0,normals=0;
};
// Fixed, inexpensive worker-only relative-energy probe. Classify frames by
// the input, not the candidate, so suppressing a frame cannot hide evidence.
inline PolishEvidence polishMeasure(const Audio& a,Segment s,const PolishSettings& settings,const std::atomic<bool>* cancel=nullptr,const Audio* rendered=nullptr) {
    PolishEvidence o; if(s.begin>=s.end||s.end>a.frames()||(rendered&&(rendered->rate!=a.rate||rendered->stereo.size()!=a.stereo.size())))return o;
    PolishDSP processor;processor.prepare(a.rate);processor.set(settings);
    Analyzer z;z.prepare(a.rate,true);
    dsp::Biquad inBand,outBand;inBand.setPeak(a.rate,7800.,0.,1.); // use explicit bandpass below
    const double w=2*dsp::pi*std::min(7800.,a.rate*.43)/a.rate,alpha=std::sin(w)/2.,n=1/(1+alpha);
    inBand.b0=alpha*n;inBand.b1=0;inBand.b2=-alpha*n;inBand.a1=-2*std::cos(w)*n;inBand.a2=(1-alpha)*n;outBand=inBand;
    double ix=0,ib=0,ox=0,ob=0;const size_t frame=std::max<size_t>(1,size_t(.02*a.rate));
    const size_t start=s.begin>size_t(.2*a.rate)?s.begin-size_t(.2*a.rate):0;
    for(size_t i=start;i<s.end;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const float l=a.stereo[2*i],r=a.stereo[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const auto v=rendered?std::array<float,2>{rendered->stereo[2*i],rendered->stereo[2*i+1]}:processor.process(l,r);if(i<s.begin)continue;
        if(!std::isfinite(v[0])||!std::isfinite(v[1]))return {};
        z.push(v.data(),v.data()+1,1);o.peak=std::max({o.peak,std::abs(v[0]),std::abs(v[1])});
        const double bl=inBand.process(l,0),br=inBand.process(r,1),cl=outBand.process(v[0],0),cr=outBand.process(v[1],1);
        ix+=.5*(double(l)*l+double(r)*r);ib+=.5*(bl*bl+br*br);ox+=.5*(double(v[0])*v[0]+double(v[1])*v[1]);ob+=.5*(cl*cl+cr*cr);
        if((i-s.begin+1)%frame==0){if(ix/frame>1.e-5){const double input=ib/std::max(ix,1.e-20),output=ob/std::max(ox,1.e-20);const float db=float(10*std::log10(std::max(output,1.e-12)));if(input>.10){o.sibBurst+=db;++o.bursts;}else if(input<.035){o.normalAir+=db;++o.normals;}}ix=ib=ox=ob=0;}
    }
    o.profile=z.result();if(o.bursts)o.sibBurst/=o.bursts;if(o.normals)o.normalAir/=o.normals;return o;
}
struct PolishResult {PolishSettings settings;bool valid=false,changed=false;int tested=0;float before=0,after=0;};
inline float polishLoss(const PolishEvidence& p) noexcept {
    // Broad comfort ranges, not a genre template or a loudness target. When
    // the signal is already inside these ranges, return identity.
    const auto& x=p.profile;const auto excess=[](float v,float lo,float hi){return std::max({0.f,lo-v,v-hi});};
    return excess(x.lowDb,-19.f,-6.f)*.25f+excess(x.highDb,-26.f,-12.f)*.35f+
        std::max(0.f,x.crest-15.f)*.20f+(p.bursts>=4?std::max(0.f,p.sibBurst+12.f)*.30f:0.f);
}
inline bool polishSafe(const PolishEvidence& base,const PolishEvidence& next) noexcept {
    if(!usableSegment(next.profile)||!std::isfinite(next.peak)||next.peak>std::max(.89f,base.peak+1.e-5f)||next.peak>1.f)return false;
    if(std::abs(next.profile.rmsDb-base.profile.rmsDb)>1.6f||next.profile.crest<base.profile.crest-1.5f||next.profile.crest>base.profile.crest+.8f)return false;
    if(std::abs(next.profile.correlation-base.profile.correlation)>.035f||std::abs(std::max(-60.f,next.profile.sideDb)-std::max(-60.f,base.profile.sideDb))>1.5f)return false;
    if(base.normals>=4&&next.normalAir<base.normalAir-.75f)return false;
    return true;
}
inline PolishResult optimizePolish(const Audio& a,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr) {
    PolishResult o;const auto stopped=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    const auto window=chooseCaptureWindow(a,cancel);if(!window.valid||stopped())return o;
    const auto split=window.begin+(window.end-window.begin)/2;
    const auto train=selectReferenceSegment(a,window.begin,split),hold=selectReferenceSegment(a,split,window.end);
    const auto base=polishMeasure(a,train,{},cancel),validation=polishMeasure(a,hold,{},cancel);
    if(!usableSegment(base.profile)||!usableSegment(validation.profile)||stopped())return o;
    o.valid=true;o.before=o.after=polishLoss(validation);float best=polishLoss(base);
    PolishSettings winner;
    auto offer=[&](PolishSettings s){if(stopped())return;++o.tested;if(progress)progress->store(o.tested,std::memory_order_relaxed);const auto v=polishMeasure(a,train,s,cancel);if(!polishSafe(base,v))return;float movement=0;for(size_t i=0;i<4;++i)movement+=std::abs(s.p[i]-PolishSettings{}.p[i]);const float loss=polishLoss(v)+.035f*movement;if(loss+.018f<best){best=loss;winner=s;}};
    for(size_t d=0;d<4;++d){const auto anchor=winner;for(float v:{0.f,.25f,.5f,.75f,1.f}){auto s=anchor;s.p[d]=v;if(s.p!=anchor.p)offer(s);}}
    if(stopped())return {};
    if(winner.neutral())return o;
    const auto v=polishMeasure(a,hold,winner,cancel);if(stopped())return {};
    if(!polishSafe(validation,v)||polishLoss(v)+.015f>=o.before)return o;
    // Whole captured take check. Never apply a candidate that clips elsewhere.
    const auto entireBase=polishMeasure(a,{0,a.frames()},{},cancel),entire=polishMeasure(a,{0,a.frames()},winner,cancel);
    if(stopped())return {};
    if(!polishSafe(entireBase,entire))return o;
    o.changed=true;o.settings=winner;o.after=polishLoss(v);return o;
}
}

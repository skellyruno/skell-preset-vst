#pragma once
#include "LiveMatchOptimizer.h"
namespace skellpreset::liveMatch {
// Center-focused lead-vocal refinement. Reference stems can contain layered
// voices and separator artifacts; they are not evidence of a specific chorus.
// Compare time-varying side-energy distributions, and penalize direct-path
// smearing relative to a same-source, spatial-effects-off render. No pitch,
// timing or reference waveform is transferred to the source.
struct LeadSpace {
    float side=0,median=0,p90=0,centerError=0;
    bool valid=false;
};
inline LeadSpace leadSpace(const std::vector<float>& pcm,const std::vector<float>* center,double rate,const std::atomic<bool>* cancel=nullptr){
    LeadSpace o;
    if(!std::isfinite(rate)||rate<8000||rate>192000||pcm.size()%2||pcm.size()<rate*1.3||(center&&center->size()!=pcm.size()))return o;
    const size_t n=pcm.size()/2,w=std::max<size_t>(1,(size_t)std::round(rate*.02));
    std::vector<float> windowSide;windowSide.reserve(n/w);
    double m2=0,s2=0,winM=0,winS=0,xx=0,yy=0,xy=0,prevM=0,prevC=0;
    for(size_t i=0;i<n;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const double l=pcm[2*i],r=pcm[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const double m=.5*(l+r),s=.5*(l-r);winM+=m*m;winS+=s*s;
        if(center){const double c=.5*((*center)[2*i]+(*center)[2*i+1]);if(!std::isfinite(c))return {};const double a=m-prevM,b=c-prevC;xx+=a*a;yy+=b*b;xy+=a*b;prevM=m;prevC=c;}
        if((i+1)%w==0){if(winM+winS>w*1.e-5){m2+=winM;s2+=winS;windowSide.push_back((float)std::sqrt(winS/(winM+winS)));}winM=winS=0;}
    }
    if(windowSide.size()<30||m2+s2<1.e-8)return o;
    std::sort(windowSide.begin(),windowSide.end());o.side=(float)std::sqrt(s2/(m2+s2));
    o.median=windowSide[(windowSide.size()-1)/2];o.p90=windowSide[(windowSide.size()-1)*9/10];
    if(center){if(xx<1.e-12||yy<1.e-12)return {};const double correlation=std::clamp(xy/std::sqrt(xx*yy),-1.,1.);o.centerError=(float)(1.-correlation);}
    o.valid=true;return o;
}
inline Recipe leadCore(Recipe r) noexcept {r.mod.wet=r.doubler.wet=r.delay.wet=r.room.wet=r.width.wet=0;return r;}
struct LeadStats {Profile p;LeadSpace space;StereoBands bands;};
inline LeadStats leadStats(const Audio& a,Segment s,const Recipe* r,const std::atomic<bool>* cancel=nullptr,PrefixCache* cache=nullptr){
    LeadStats o;std::vector<float> pcm,core;
    o.p=measure(a,s,r,cancel,true,&pcm,cache);
    if(!usableSegment(o.p)||pcm.empty())return o;
    const bool spatial=r&&(r->mod.wet>0||r->doubler.wet>0||r->room.wet>0||r->delay.wet>0||r->width.wet>0);
    if(spatial){auto dry=leadCore(*r);measure(a,s,&dry,cancel,false,&core);}
    o.space=leadSpace(pcm,spatial?&core:nullptr,a.rate,cancel);
    o.bands=stereoBands(pcm.data(),pcm.size()/2,a.rate,cancel);
    return o;
}
inline float leadSpatialLoss(const LeadStats& p,const LeadStats& target,const LeadStats& dry) noexcept {
    if(!p.space.valid||!target.space.valid||!dry.space.valid||!p.bands.valid||!target.bands.valid)return 1.e6f;
    // Use amplitude shares rather than unbounded side dB for nearly mono audio.
    // Preserve the direct center; source-dependent micro-doubling is optional.
    const auto& s=p.space;const auto& t=target.space;
    const bool narrow=t.side<.20f;
    const float expected=std::min(t.side,std::max(narrow?.085f:.17f,dry.space.side+.06f));
    const float median=std::min(t.median,std::max(narrow?.07f:.15f,dry.space.median+.06f));
    const float p90=std::min(t.p90,std::max(narrow?.15f:.28f,dry.space.p90+.12f));
    return 3.f*std::abs(s.side-expected)+2.f*std::abs(s.median-median)+1.5f*std::abs(s.p90-p90)
        +(narrow?32.f:14.f)*s.centerError+(narrow?1.5f:3.f)*stereoBandError(p.bands,target.bands);
}
inline float universalLeadLoss(const LeadStats& p,const LeadStats& dry) noexcept {
    if(!usableSegment(p.p)||!p.space.valid||!dry.space.valid||p.p.peak>.96f||p.p.active<.82f*dry.p.active||p.p.crest<std::max(5.f,dry.p.crest-5.f)||p.p.activeContrast<std::max(1.f,dry.p.activeContrast-3.5f))return 1.e6f;
    const auto& a=p.p;const auto& d=dry.p;
    // Adaptive modest presence and air; avoid prescribing a single genre curve.
    const float body=std::clamp(d.bands[1]-.45f,-10.f,-8.8f);
    const float presence=std::clamp(d.bands[3]+.85f,-11.8f,-9.5f);
    const float air=std::clamp(d.bands[5]+.7f,-21.5f,-17.5f);
    const float level=std::clamp(-19.5f,d.rmsDb-2.f,d.rmsDb+8.f);
    const float crest=std::clamp(d.crest-2.f,9.f,14.f);
    return .48f*std::abs(a.bands[1]-body)+.85f*std::abs(a.bands[3]-presence)+.4f*std::abs(a.bands[5]-air)
       +.32f*std::abs(a.rmsDb-level)+.22f*std::abs(a.crest-crest)+.12f*std::max(0.f,a.highDb-d.highDb-2.8f)
       +.10f*std::max(0.f,a.quietDb-d.quietDb-4.f)+.13f*std::max(0.f,d.activeContrast-a.activeContrast-2.f)
       +3.f*std::max(0.f,p.space.side-dry.space.side-.035f)+12.f*p.space.centerError;
}
inline float leadReferenceLoss(const LeadStats& p,const LeadStats& target,const LeadStats& dry) noexcept {
    if(!usableSegment(p.p)||!usableSegment(target.p)||!p.space.valid||p.p.peak>.97f||p.p.active<.80f*dry.p.active||p.p.crest<std::max(5.f,dry.p.crest-5.f)||p.p.activeContrast<std::max(1.f,dry.p.activeContrast-3.5f))return 1.e6f;
    const auto& a=p.p;const auto& b=target.p;
    // Compare tone/dynamics distributions, never silence timing or note identity.
    // Reference active level may be much hotter than source; cap the desired rise.
    const float level=std::clamp(b.rmsDb,dry.p.rmsDb-5.f,dry.p.rmsDb+10.f);
    return .50f*bandError(a,b)+.23f*std::abs(a.lowDb-b.lowDb)+.32f*std::abs(a.highDb-b.highDb)
        +.27f*std::abs(a.rmsDb-level)+.17f*std::abs(a.crest-b.crest)
        +.07f*std::abs(a.activeContrast-b.activeContrast)+.08f*std::max(0.f,a.quietDb-dry.p.quietDb-8.f)
        +leadSpatialLoss(p,target,dry);
}
inline constexpr int leadRefinementBudget=118;
struct LeadResult {Recipe recipe{};bool accepted=false;float rejectedTrain=0,rejectedHold=0,rejectedWide=0;bool rejectedUnsafe=false;int tested=0,cacheHits=0,prefixHits=0;float trainBefore=1.e6f,trainAfter=1.e6f,holdBefore=1.e6f,holdAfter=1.e6f,wideBefore=1.e6f,wideAfter=1.e6f,spaceBefore=0,spaceAfter=0,centerBefore=0,centerAfter=0;};
inline LeadResult refineLeadMix(const Audio& a,const Recipe& incumbent,const Audio* reference=nullptr,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0,bool centerOnly=false){
    LeadResult o;o.recipe=incumbent;
    if(!validMatchAudio(a,cancel)||(reference&&!validMatchAudio(*reference,cancel)))return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    const Segment tr=selectReferenceSegment(a,0,a.frames()/2),ho=selectReferenceSegment(a,a.frames()/2,a.frames()),wide{a.frames()/2,a.frames()};
    const auto dr=leadStats(a,tr,nullptr,cancel),dh=leadStats(a,ho,nullptr,cancel),dw=leadStats(a,wide,nullptr,cancel);
    LeadStats rt,rh;if(reference){rt=leadStats(*reference,{0,reference->frames()/2},nullptr,cancel);rh=leadStats(*reference,{reference->frames()/2,reference->frames()},nullptr,cancel);}
    auto score=[&](const LeadStats& x,const LeadStats& d,const LeadStats& t){return reference?leadReferenceLoss(x,t,d):universalLeadLoss(x,d);};
    const auto anchorTrain=leadStats(a,tr,&incumbent,cancel),anchorHold=leadStats(a,ho,&incumbent,cancel),anchorWide=leadStats(a,wide,&incumbent,cancel);
    o.trainBefore=o.trainAfter=score(anchorTrain,dr,rt);o.holdBefore=o.holdAfter=score(anchorHold,dh,rh);o.wideBefore=o.wideAfter=score(anchorWide,dw,rh);
    o.spaceBefore=o.spaceAfter=anchorHold.space.side;o.centerBefore=o.centerAfter=anchorHold.space.centerError;
    if(o.trainBefore>=1.e5f||o.holdBefore>=1.e5f||o.wideBefore>=1.e5f||stop())return o;
    PrefixCache cache;std::vector<std::array<float,67>> keys;keys.reserve(leadRefinementBudget);
    auto offer=[&](Recipe r){if(stop()||o.tested>=leadRefinementBudget)return;r.delay.wet=0.f;if(centerOnly)r=leadCore(r);const auto key=trialKey(r);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);if(std::find(keys.begin(),keys.end(),key)!=keys.end()){++o.cacheHits;return;}keys.push_back(key);
        const auto p=leadStats(a,tr,&r,cancel,&cache);const float v=score(p,dr,rt);if(v+.008f<o.trainAfter){o.recipe=r;o.trainAfter=v;}};
    // Stage 1: direct-centered alternatives and small wet returns, then tone.
    auto core=leadCore(incumbent);offer(core);for(float x:{.25f,.5f,.75f}){auto c=incumbent;c.mod.wet*=x;c.doubler.wet*=x;c.room.wet*=x;offer(c);}
    if(reference&&!centerOnly){for(float wet:{.06f,.12f,.20f})for(float speed:{.06f,.35f}){auto c=core;c.modulation=1;c.mod={wet,{{speed,.25f,.25f,.85f}}};offer(c);c=core;c.doubler={wet,{{.65f,.15f,speed,.35f}}};offer(c);}for(float wet:{.035f,.075f,.12f}){auto c=core;c.room={wet,{{.18f,.5f,.03f,.12f}}};offer(c);}}
    // Stage 2: jointly refine EQ, dynamics and gain. Direct gain is kept fixed
    // per offer; no recalibration that could conceal transient loss.
    for(float step:{1.f,.4f})for(int dim=0;dim<11;++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=sign*step;switch(dim){case 0:c.low=std::clamp(c.low+1.4f*x,-6.f,5.f);break;case 1:c.high=std::clamp(c.high+1.4f*x,-5.f,6.f);break;case 2:c.bodyDb=std::clamp(c.bodyDb+1.6f*x,-5.f,5.f);break;case 3:c.presenceDb=std::clamp(c.presenceDb+1.6f*x,-5.f,5.f);break;case 4:c.contourDb[0]=std::clamp(c.contourDb[0]+1.4f*x,-4.f,4.f);break;case 5:c.contourDb[1]=std::clamp(c.contourDb[1]+1.4f*x,-4.f,4.f);break;case 6:c.contourDb[2]=std::clamp(c.contourDb[2]+1.4f*x,-4.f,4.f);break;case 7:c.output=std::clamp(c.output+1.1f*x,-12.f,12.f);break;case 8:c.ratio=std::clamp(c.ratio+.6f*x,1.f,5.f);break;case 9:c.attackMs=std::clamp(c.attackMs+10.f*x,2.f,100.f);break;case 10:c.releaseMs=std::clamp(c.releaseMs+40.f*x,20.f,500.f);break;}offer(c);}
    // Stage 3: small changes to dynamic cleanup, never add echo or tune.
    for(float amount:{0.f,.10f,.22f}){auto c=o.recipe;c.harshness={amount,{{.55f,.32f,.45f,.30f}}};offer(c);c=o.recipe;c.rider={amount,{{.65f,.5f,.25f,0.f}}};offer(c);c=o.recipe;c.saturation={amount,{{.2f,.10f,.5f,.5f}}};offer(c);}
    o.prefixHits=cache.hits;
    // One finalist: later phrase and full later half only veto; do not rank
    // candidates on them. Check the entire clip for unsafe sample peaks.
    const auto held=leadStats(a,ho,&o.recipe,cancel),later=leadStats(a,wide,&o.recipe,cancel);
    o.holdAfter=score(held,dh,rh);o.wideAfter=score(later,dw,rh);o.spaceAfter=held.space.side;o.centerAfter=held.space.centerError;
    const bool safe=fullRenderSafe(a,o.recipe,cancel);
    o.accepted=!stop()&&o.trainAfter+.02f<o.trainBefore&&o.holdAfter+.02f<o.holdBefore&&o.wideAfter<=o.wideBefore+.02f&&o.centerAfter<=o.centerBefore+.004f&&safe;
    if(!o.accepted){o.rejectedTrain=o.trainAfter;o.rejectedHold=o.holdAfter;o.rejectedWide=o.wideAfter;o.rejectedUnsafe=!safe;}
    if(!o.accepted){o.recipe=incumbent;o.trainAfter=o.trainBefore;o.holdAfter=o.holdBefore;o.wideAfter=o.wideBefore;o.spaceAfter=o.spaceBefore;o.centerAfter=o.centerBefore;}
    return o;
}
// When the full tone/spatial challenger fails, isolate spatial correction.
// Hold the original vocal tone and compression fixed; only compare actual
// native spatial processors, with train-only calibration to incumbent level.
inline LeadResult refineLeadSpace(const Audio& a,const Audio& b,const Recipe& incumbent,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    LeadResult o;o.recipe=incumbent;
    if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel))return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    const auto tr=selectReferenceSegment(a,0,a.frames()/2),ho=selectReferenceSegment(a,a.frames()/2,a.frames());const Segment wide{a.frames()/2,a.frames()};
    const auto d=leadStats(a,tr,nullptr,cancel),dh=leadStats(a,ho,nullptr,cancel),dw=leadStats(a,wide,nullptr,cancel);
    const auto ref=leadStats(b,{0,b.frames()/2},nullptr,cancel),heldRef=leadStats(b,{b.frames()/2,b.frames()},nullptr,cancel);
    const auto prior=leadStats(a,tr,&incumbent,cancel),ph=leadStats(a,ho,&incumbent,cancel),pw=leadStats(a,wide,&incumbent,cancel);
    auto loss=[&](const LeadStats& v,const LeadStats& baseline,const LeadStats& t,const LeadStats& source){
        if(!usableSegment(v.p)||!usableSegment(baseline.p)||v.p.peak>.97f||v.p.active<.82f*source.p.active||std::abs(v.p.rmsDb-baseline.p.rmsDb)>.85f||bandError(v.p,baseline.p)>.85f||std::abs(v.p.crest-baseline.p.crest)>2.f)return 1.e6f;
        return leadSpatialLoss(v,t,source)+.18f*bandError(v.p,baseline.p)+.12f*std::abs(v.p.rmsDb-baseline.p.rmsDb);
    };
    o.trainBefore=o.trainAfter=loss(prior,prior,ref,d);o.holdBefore=o.holdAfter=loss(ph,ph,heldRef,dh);o.wideBefore=o.wideAfter=loss(pw,pw,heldRef,dw);o.spaceBefore=o.spaceAfter=ph.space.side;o.centerBefore=o.centerAfter=ph.space.centerError;
    if(o.trainBefore>=1.e5f||o.holdBefore>=1.e5f||o.wideBefore>=1.e5f||stop())return o;
    PrefixCache cache;std::vector<std::array<float,67>> keys;
    auto offer=[&](Recipe c){if(stop()||o.tested>=48)return;c.delay.wet=0;const auto key=trialKey(c);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);if(std::find(keys.begin(),keys.end(),key)!=keys.end()){++o.cacheHits;return;}keys.push_back(key);
        // Match only the incumbent's training level; never the reference's
        // peak or later phrase. An increased level cannot win by itself.
        const auto p=measure(a,tr,&c,cancel,false,nullptr,&cache);if(!usableSegment(p))return;
        c.output=std::clamp(c.output+std::clamp(prior.p.rmsDb-p.rmsDb,-1.2f,1.2f),-12.f,12.f);
        const auto x=leadStats(a,tr,&c,cancel,&cache);const float v=loss(x,prior,ref,d);if(v+.006f<o.trainAfter){o.recipe=c;o.trainAfter=v;}
    };
    const auto core=leadCore(incumbent);offer(core);
    for(float amount:{.25f,.5f,.7f,.85f}){auto c=incumbent;c.mod.wet*=amount;c.room.wet*=amount;c.doubler.wet*=amount;offer(c);}
    for(float wet:{.08f,.14f,.20f})for(float depth:{.15f,.40f}){auto c=core;c.modulation=1;c.mod={wet,{{.12f,depth,.15f,.95f}}};offer(c);c=core;c.doubler={wet,{{.8f,.1f,depth,.25f}}};offer(c);}
    for(float wet:{.04f,.08f,.14f}){auto c=core;c.room={wet,{{.2f,.45f,.01f,.12f}}};offer(c);}
    // Existing Width module can adjust only the side component, preserving
    // the actual center rather than replacing it with another delayed voice.
    const auto best=o.recipe;
    for(float width:{.35f,.6f,.85f,1.15f})for(float bass:{0.f,.7f}){auto c=best;c.width={1.f,{{width*.5f,.6f,.5f,bass}}};offer(c);}
    o.prefixHits=cache.hits;
    const auto x=leadStats(a,ho,&o.recipe,cancel),w=leadStats(a,wide,&o.recipe,cancel);
    o.holdAfter=loss(x,ph,heldRef,dh);o.wideAfter=loss(w,pw,heldRef,dw);o.spaceAfter=x.space.side;o.centerAfter=x.space.centerError;
    const bool safe=fullRenderSafe(a,o.recipe,cancel);
    o.accepted=!stop()&&o.trainAfter+.015f<o.trainBefore&&o.holdAfter+.015f<o.holdBefore&&o.wideAfter<=o.wideBefore+.015f&&o.centerAfter<=o.centerBefore+.001f&&safe;
    if(!o.accepted){o.rejectedTrain=o.trainAfter;o.rejectedHold=o.holdAfter;o.rejectedWide=o.wideAfter;o.rejectedUnsafe=!safe;o.recipe=incumbent;o.trainAfter=o.trainBefore;o.holdAfter=o.holdBefore;o.wideAfter=o.wideBefore;o.spaceAfter=o.spaceBefore;o.centerAfter=o.centerBefore;}
    return o;
}

}

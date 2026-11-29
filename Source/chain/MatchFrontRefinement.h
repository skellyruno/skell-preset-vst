#pragma once
#include "MatchLeadRefinement.h"
#include "MatchPairedLead.h"
namespace skellpreset::liveMatch {
// Worker-only vocal-center analysis: narrower, overlapping bandpass measurements
// supplement (not replace) the previous broadband and stereo objectives.
struct FrontProfile {
    std::array<float,7> bands{};
    std::array<float,3> levels{}; // active 20ms level quantiles
    bool valid=false;
};
inline FrontProfile frontProfile(const std::vector<float>& x,double rate,const std::atomic<bool>* cancel=nullptr){
    FrontProfile out;
    if(!std::isfinite(rate)||rate<8000||rate>192000||x.size()%2||x.size()<rate*1.3)return out;
    struct Band {double b=0,a1=0,a2=0,z1=0,z2=0;double run(double v) noexcept {const double y=b*v+z1;z1=z2-a1*y;z2=-b*v-a2*y;return y;}};
    std::array<Band,7> filters{};constexpr std::array<double,7> hz{{180,380,800,1250,2500,4200,7200}};
    for(size_t k=0;k<filters.size();++k){const double w=6.283185307179586*std::min(hz[k],rate*.42)/rate,alpha=std::sin(w)/(2.*1.15);filters[k].b=alpha/(1.+alpha);filters[k].a1=-2.*std::cos(w)/(1.+alpha);filters[k].a2=(1.-alpha)/(1.+alpha);}
    std::array<double,7> sums{},local{};double total=0,energy=0;std::vector<float> levels;
    const size_t win=(size_t)std::round(rate*.02);levels.reserve(x.size()/2/win);
    for(size_t i=0;i<x.size()/2;++i){if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const float l=x[2*i],r=x[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const double m=.5*((double)l+r);energy+=m*m;for(size_t k=0;k<filters.size();++k){const double v=filters[k].run(m);local[k]+=v*v;}
        if((i+1)%win==0){if(energy/win>=1.e-5){total+=energy;for(size_t k=0;k<local.size();++k)sums[k]+=local[k];levels.push_back((float)(10.*std::log10(energy/win)));}energy=0;local.fill(0);}}
    if(levels.size()<30||total<=1.e-10)return out;
    for(size_t k=0;k<sums.size();++k)out.bands[k]=(float)(10.*std::log10(std::max(1.e-9,sums[k]/total)));
    std::sort(levels.begin(),levels.end());for(size_t k=0;k<3;++k)out.levels[k]=levels[(levels.size()-1)*(1+4*k)/10];out.valid=true;return out;
}
struct FrontStats {LeadStats lead;FrontProfile front;float envelope=0;};
inline FrontStats frontStats(const Audio& a,Segment s,const Recipe* r,const Audio* paired=nullptr,const std::atomic<bool>* cancel=nullptr,PrefixCache* cache=nullptr){
    FrontStats o;std::vector<float> pcm,core;o.lead.p=measure(a,s,r,cancel,true,&pcm,cache);if(!usableSegment(o.lead.p)||pcm.empty())return o;
    const bool spatial=r&&(r->mod.wet>0||r->doubler.wet>0||r->room.wet>0||r->delay.wet>0||r->width.wet>0);
    if(spatial){auto c=leadCore(*r);measure(a,s,&c,cancel,false,&core);}
    o.lead.space=leadSpace(pcm,spatial?&core:nullptr,a.rate,cancel);o.lead.bands=stereoBands(pcm.data(),pcm.size()/2,a.rate,cancel);o.front=frontProfile(pcm,a.rate,cancel);
    if(paired){if(paired->rate!=a.rate||s.end>paired->frames())return {};o.envelope=pairedEnvelopeError(pcm,paired->stereo.data()+2*s.begin,s.end-s.begin,a.rate);}
    return o;
}
struct FrontErrors {float tone=1.e6f,dynamics=1.e6f,space=1.e6f,broad=1.e6f,total=1.e6f;};
inline FrontErrors frontErrors(const FrontStats& p,const FrontStats& d,const FrontStats* ref,bool paired) noexcept {
    FrontErrors e;if(!p.front.valid||!d.front.valid||!p.lead.space.valid||!d.lead.space.valid||p.lead.p.peak>=.97f||p.lead.p.active<.82f*d.lead.p.active||p.lead.p.crest<std::max(5.f,d.lead.p.crest-5.f))return e;
    if(ref&&(!ref->front.valid||!ref->lead.space.valid))return e;
    auto target=ref?ref->front:d.front;
    if(!ref){ // Broadly usable lead vocal, no genre-specific pitch or spatial assumption.
        constexpr std::array<float,7> changes{{-.65f,-.3f,.55f,1.65f,1.55f,1.0f,.65f}};
        for(size_t k=0;k<7;++k)target.bands[k]+=changes[k];
        const float lift=std::clamp(-18.5f-d.front.levels[1],0.f,8.f);
        target.levels[0]+=lift*.95f+1.5f;target.levels[1]+=lift;target.levels[2]+=lift*.60f;
    }
    constexpr std::array<float,7> weights{{.45f,.65f,1.f,1.5f,1.15f,.8f,.55f}};
    e.tone=0;for(size_t k=0;k<7;++k)e.tone+=weights[k]*std::abs(p.front.bands[k]-target.bands[k])/6.1f;
    e.dynamics=0;for(size_t k=0;k<3;++k){const float want=std::clamp(target.levels[k],d.front.levels[k]-6.f,d.front.levels[k]+12.f);e.dynamics+=std::abs(p.front.levels[k]-want)/3.f;}
    if(paired){e.dynamics=.55f*e.dynamics+.45f*p.envelope;}
    e.space=ref?leadSpatialLoss(p.lead,ref->lead,d.lead):3.f*std::max(0.f,p.lead.space.side-d.lead.space.side-.025f)+16.f*p.lead.space.centerError;
    // The previous broadband objective remains an independent gate. Avoid
    // trading a large tonal regression for a nominal stereo improvement.
    e.broad=ref?leadReferenceLoss(p.lead,ref->lead,d.lead):universalLeadLoss(p.lead,d.lead);
    e.total=1.25f*e.tone+.55f*e.dynamics+.8f*e.space+.35f*e.broad;
    return e;
}
inline constexpr int frontRefinementBudget=112;
struct FrontResult {Recipe recipe;FrontErrors trainBefore,trainAfter,holdBefore,holdAfter,wideBefore,wideAfter;int tested=0,cacheHits=0,prefixHits=0;bool accepted=false;};
inline FrontResult refineFront(const Audio& a,const Recipe& anchor,const Audio* b=nullptr,bool paired=false,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0,bool toneOnly=false){
    FrontResult o;o.recipe=anchor;if(!validMatchAudio(a,cancel)||(b&&!validMatchAudio(*b,cancel))||(paired&&(!b||!estimateEchoEvidence(a,*b,a.frames()/2,cancel).paired)))return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    // Use the entire earlier half to keep fit from cherry-picking one vowel.
    const Segment tr{0,a.frames()/2},ho=selectReferenceSegment(a,a.frames()/2,a.frames()),wi{a.frames()/2,a.frames()};
    const auto dt=frontStats(a,tr,nullptr,nullptr,cancel),dh=frontStats(a,ho,nullptr,nullptr,cancel),dw=frontStats(a,wi,nullptr,nullptr,cancel);
    FrontStats rt,rh,rw;if(b){rt=frontStats(*b,paired?tr:Segment{0,b->frames()/2},nullptr,nullptr,cancel);rh=frontStats(*b,paired?ho:Segment{b->frames()/2,b->frames()},nullptr,nullptr,cancel);rw=paired?frontStats(*b,wi,nullptr,nullptr,cancel):rh;}
    auto get=[&](const Recipe& r,Segment s,const FrontStats& d,const FrontStats& t,PrefixCache* cache=nullptr){return frontErrors(frontStats(a,s,&r,paired?b:nullptr,cancel,cache),d,b?&t:nullptr,paired);};
    o.trainBefore=o.trainAfter=get(anchor,tr,dt,rt);o.holdBefore=o.holdAfter=get(anchor,ho,dh,rh);o.wideBefore=o.wideAfter=get(anchor,wi,dw,rw);
    if(o.trainBefore.total>=1.e5f||o.holdBefore.total>=1.e5f||o.wideBefore.total>=1.e5f||stop())return o;
    const auto anchorTrainProfile=measure(a,tr,&anchor,cancel,false);
    PrefixCache cache;std::vector<std::array<float,67>> keys;keys.reserve(frontRefinementBudget);
    auto guard=[&](const FrontErrors& x,const FrontErrors& base){return x.total<1.e5f&&x.broad<=base.broad+.10f&&x.space<=base.space+.045f&&x.tone<=base.tone+.05f&&x.dynamics<=base.dynamics+.12f;};
    auto offer=[&](Recipe c){if(stop()||o.tested>=frontRefinementBudget)return;if(!paired)c.delay.wet=0;
        if(toneOnly){ // Level match the incumbent on training only, so added gain cannot masquerade as presence.
            const auto p=measure(a,tr,&c,cancel,false,nullptr,&cache);const auto prior=anchorTrainProfile;
            if(!usableSegment(p)||!usableSegment(prior))return;
            c.output=std::clamp(c.output+std::clamp(prior.rmsDb-p.rmsDb,-2.f,2.f),-12.f,12.f);
        }
        auto key=trialKey(c);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);if(std::find(keys.begin(),keys.end(),key)!=keys.end()){++o.cacheHits;return;}keys.push_back(key);
        const auto x=get(c,tr,dt,rt,&cache);if(guard(x,o.trainBefore)&&x.total+.008f<o.trainAfter.total){o.recipe=c;o.trainAfter=x;}};
    // Search actual EQ and dynamics, including the previously omitted 1.25 kHz
    // projection band. Couple presence boost with a small output adjustment.
    for(float s:{1.f,.4f})for(int dim=0;dim<(toneOnly?7:13);++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=s*sign;switch(dim){case 0:c.contourDb[1]=std::clamp(c.contourDb[1]+1.5f*x,-4.f,4.f);break;case 1:c.presenceDb=std::clamp(c.presenceDb+1.5f*x,-5.f,5.f);break;case 2:c.bodyDb=std::clamp(c.bodyDb+1.4f*x,-5.f,5.f);break;case 3:c.low=std::clamp(c.low+1.1f*x,-6.f,5.f);break;case 4:c.high=std::clamp(c.high+1.2f*x,-5.f,6.f);break;case 5:c.contourDb[0]=std::clamp(c.contourDb[0]+x,-4.f,4.f);break;case 6:c.contourDb[2]=std::clamp(c.contourDb[2]+x,-4.f,4.f);break;case 7:c.threshold=std::clamp(c.threshold+4.f*x,-45.f,-9.f);break;case 8:c.ratio=std::clamp(c.ratio+.6f*x,1.f,5.f);break;case 9:c.attackMs=std::clamp(c.attackMs+10.f*x,2.f,100.f);break;case 10:c.releaseMs=std::clamp(c.releaseMs+50.f*x,20.f,500.f);break;case 11:c.output=std::clamp(c.output+.8f*x,-12.f,12.f);break;case 12:c.makeup=std::clamp(c.makeup+.8f*x,-6.f,8.f);break;}offer(c);}
    const auto tone=o.recipe;
    if(!toneOnly){
    for(float x:{.5f,.8f,1.15f}){auto c=tone;c.mod.wet=std::clamp(c.mod.wet*x,0.f,.35f);c.doubler.wet=std::clamp(c.doubler.wet*x,0.f,.35f);c.room.wet=std::clamp(c.room.wet*x,0.f,.25f);offer(c);}
    if(b&&!paired){for(float depth:{.12f,.3f,.55f})for(float spread:{.25f,.7f,1.f}){auto c=tone;if(c.mod.wet>0){c.mod.p[1]=depth;c.mod.p[3]=spread;offer(c);}}}
    for(float wet:{.06f,.14f,.25f}){auto c=o.recipe;c.saturation={wet,{{.18f,.16f,.5f,.5f}}};offer(c);c=o.recipe;c.rider={wet,{{.5f,.65f,.25f,.2f}}};offer(c);}
    }
    o.prefixHits=cache.hits;
    // Later material vetoes a single train-selected finalist. No rank selection
    // or retry on the holdout. Guard every objective independently.
    o.holdAfter=get(o.recipe,ho,dh,rh);o.wideAfter=get(o.recipe,wi,dw,rw);
    o.accepted=!stop()&&o.trainAfter.total+.015f<o.trainBefore.total&&o.holdAfter.total+.015f<o.holdBefore.total&&o.wideAfter.total+.005f<o.wideBefore.total&&guard(o.holdAfter,o.holdBefore)&&guard(o.wideAfter,o.wideBefore)&&fullRenderSafe(a,o.recipe,cancel);
    if(!o.accepted)o.recipe=anchor;
    return o;
}
// Explicit "more upfront" refinement: a bounded direct-midrange lift and
// lower diffuse energy, rather than matching the unrelated singer's dynamics.
// This is a user-intent objective, not a reference-fidelity claim.
inline FrontResult refineProjection(const Audio& a,const Audio& b,const Recipe& anchor,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    FrontResult o;o.recipe=anchor;if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel))return o;
    const Segment tr{0,a.frames()/2},ho=selectReferenceSegment(a,a.frames()/2,a.frames()),wi{a.frames()/2,a.frames()};
    const auto dt=frontStats(a,tr,nullptr,nullptr,cancel),dh=frontStats(a,ho,nullptr,nullptr,cancel),dw=frontStats(a,wi,nullptr,nullptr,cancel);
    const auto rt=frontStats(b,{0,b.frames()/2},nullptr,nullptr,cancel),rh=frontStats(b,{b.frames()/2,b.frames()},nullptr,nullptr,cancel);
    const auto at=frontStats(a,tr,&anchor,nullptr,cancel),ah=frontStats(a,ho,&anchor,nullptr,cancel),aw=frontStats(a,wi,&anchor,nullptr,cancel);
    auto score=[&](const FrontStats& x,const FrontStats& d,const FrontStats& ref,const FrontStats& prior){auto e=frontErrors(x,d,&ref,false);if(e.total>=1.e5f||!prior.front.valid)return e;
        // Preserve the same-source vocal's level and timbre while increasing
        // 0.8-1.25 kHz articulation (not simply high-shelf brightness).
        const float want800=prior.front.bands[2]+std::clamp(ref.front.bands[2]-prior.front.bands[2],.35f,1.4f);
        const float want1250=prior.front.bands[3]+std::clamp(ref.front.bands[3]-prior.front.bands[3],.65f,1.8f);
        e.tone=.6f*std::abs(x.front.bands[2]-want800)+.9f*std::abs(x.front.bands[3]-want1250)+.35f*std::abs(x.front.bands[4]-prior.front.bands[4])+.3f*std::abs(x.front.bands[6]-prior.front.bands[6]);
        e.dynamics=std::abs(x.front.levels[1]-prior.front.levels[1])+.3f*std::abs((x.front.levels[2]-x.front.levels[0])-(prior.front.levels[2]-prior.front.levels[0]));
        e.space=10.f*x.lead.space.centerError+2.f*std::max(0.f,x.lead.space.side-prior.lead.space.side);
        e.total=e.tone+.4f*e.dynamics+e.space+.15f*e.broad;return e;};
    o.trainBefore=o.trainAfter=score(at,dt,rt,at);o.holdBefore=o.holdAfter=score(ah,dh,rh,ah);o.wideBefore=o.wideAfter=score(aw,dw,rh,aw);
    if(o.trainBefore.total>=1.e5f||o.holdBefore.total>=1.e5f||o.wideBefore.total>=1.e5f)return o;
    PrefixCache cache;const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    auto offer=[&](Recipe c){if(stop()||o.tested>=36)return;c.delay.wet=0;
        // Match the earlier incumbent level only. No peak-maximizing gain.
        const auto p=measure(a,tr,&c,cancel,false,nullptr,&cache);if(!usableSegment(p))return;
        c.output=std::clamp(c.output+std::clamp(at.lead.p.rmsDb-p.rmsDb,-2.f,2.f),-12.f,12.f);
        ++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);
        const auto e=score(frontStats(a,tr,&c,nullptr,cancel,&cache),dt,rt,at);
        if(e.total+.01f<o.trainAfter.total&&e.broad<=o.trainBefore.broad+.25f){o.recipe=c;o.trainAfter=e;}};
    for(float boost:{.8f,1.5f,2.2f})for(float cut:{0.f,-.6f,-1.2f})for(float wet:{.65f,.85f,1.f}){auto c=anchor;c.contourDb[1]=std::clamp(c.contourDb[1]+boost,-4.f,4.f);c.bodyDb=std::clamp(c.bodyDb+.45f*boost,-5.f,5.f);c.presenceDb=std::clamp(c.presenceDb+cut,-5.f,5.f);c.mod.wet*=wet;c.doubler.wet*=wet;c.room.wet*=wet;offer(c);}
    o.prefixHits=cache.hits;o.holdAfter=score(frontStats(a,ho,&o.recipe,nullptr,cancel),dh,rh,ah);o.wideAfter=score(frontStats(a,wi,&o.recipe,nullptr,cancel),dw,rh,aw);
    o.accepted=!stop()&&o.trainAfter.total+.02f<o.trainBefore.total&&o.holdAfter.total+.02f<o.holdBefore.total&&o.wideAfter.total+.02f<o.wideBefore.total&&o.holdAfter.broad<=o.holdBefore.broad+.25f&&o.wideAfter.broad<=o.wideBefore.broad+.25f&&o.holdAfter.space<=o.holdBefore.space+.015f&&fullRenderSafe(a,o.recipe,cancel);
    if(!o.accepted)o.recipe=anchor;
    return o;
}
// Same-take dynamics polish. Compare the complete earlier half's aligned
// 20ms envelopes, peak and crest; all later material is a safety veto.
inline FrontResult refinePairedPolish(const Audio& a,const Audio& b,const Recipe& anchor,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    FrontResult o;o.recipe=anchor;if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel)||!estimateEchoEvidence(a,b,a.frames()/2,cancel).paired)return o;
    const Segment tr{0,a.frames()/2},ho=selectReferenceSegment(a,a.frames()/2,a.frames()),wi{a.frames()/2,a.frames()};
    const auto dt=frontStats(a,tr,nullptr,nullptr,cancel),dh=frontStats(a,ho,nullptr,nullptr,cancel),dw=frontStats(a,wi,nullptr,nullptr,cancel);
    const auto rt=frontStats(b,tr,nullptr,nullptr,cancel),rh=frontStats(b,ho,nullptr,nullptr,cancel),rw=frontStats(b,wi,nullptr,nullptr,cancel);
    auto score=[&](const FrontStats& x,const FrontStats& d,const FrontStats& t){auto e=frontErrors(x,d,&t,true);if(e.total>=1.e5f)return e;
        e.dynamics=x.envelope+.30f*std::abs(x.lead.p.crest-t.lead.p.crest)+.15f*std::abs(x.front.levels[2]-t.front.levels[2]);
        e.total=e.dynamics+.85f*e.tone+.30f*e.broad+e.space;return e;};
    auto get=[&](const Recipe& c,Segment s,const FrontStats& d,const FrontStats& t,PrefixCache* cache=nullptr){return score(frontStats(a,s,&c,&b,cancel,cache),d,t);};
    o.trainBefore=o.trainAfter=get(anchor,tr,dt,rt);o.holdBefore=o.holdAfter=get(anchor,ho,dh,rh);o.wideBefore=o.wideAfter=get(anchor,wi,dw,rw);
    if(o.trainBefore.total>=1.e5f||o.holdBefore.total>=1.e5f||o.wideBefore.total>=1.e5f)return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};PrefixCache cache;
    auto offer=[&](Recipe c){if(stop()||o.tested>=76)return;const auto p=measure(a,tr,&c,cancel,false,nullptr,&cache);if(!usableSegment(p))return;c.output=std::clamp(c.output+std::clamp(rt.lead.p.rmsDb-p.rmsDb,-1.4f,1.4f),-12.f,12.f);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);
        const auto e=get(c,tr,dt,rt,&cache);if(e.total+.01f<o.trainAfter.total&&e.tone<=o.trainBefore.tone+.05f&&e.broad<=o.trainBefore.broad+.08f){o.recipe=c;o.trainAfter=e;}};
    for(float ratio:{.85f,1.f,1.20f,1.45f})for(float threshold:{-3.f,0.f,3.f})for(float attack:{.6f,1.f,1.6f}){auto c=anchor;c.ratio=std::clamp(c.ratio*ratio,1.f,5.f);c.threshold=std::clamp(c.threshold+threshold,-45.f,-9.f);c.attackMs=std::clamp(c.attackMs*attack,2.f,100.f);offer(c);}
    const auto chosen=o.recipe;for(float release:{.6f,.8f,1.2f,1.5f}){auto c=chosen;c.releaseMs=std::clamp(c.releaseMs*release,20.f,500.f);offer(c);}
    // Refit the tone after compression because the dynamics change spectral
    // weighting. Use only the earlier paired half, not the later veto.
    for(float step:{.65f,.25f})for(int dim:{0,1,2,3,4,5,6})for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=step*sign;switch(dim){case 0:c.low=std::clamp(c.low+x,-6.f,5.f);break;case 1:c.high=std::clamp(c.high+x,-5.f,6.f);break;case 2:c.bodyDb=std::clamp(c.bodyDb+x,-5.f,5.f);break;case 3:c.presenceDb=std::clamp(c.presenceDb+x,-5.f,5.f);break;default:c.contourDb[(size_t)(dim-4)]=std::clamp(c.contourDb[(size_t)(dim-4)]+x,-4.f,4.f);break;}offer(c);}
    o.prefixHits=cache.hits;o.holdAfter=get(o.recipe,ho,dh,rh);o.wideAfter=get(o.recipe,wi,dw,rw);
    o.accepted=!stop()&&o.trainAfter.total+.015f<o.trainBefore.total&&o.holdAfter.total+.015f<o.holdBefore.total&&o.wideAfter.total+.015f<o.wideBefore.total&&o.holdAfter.tone<=o.holdBefore.tone+.05f&&o.wideAfter.tone<=o.wideBefore.tone+.05f&&o.holdAfter.broad<=o.holdBefore.broad+.10f&&o.wideAfter.broad<=o.wideBefore.broad+.10f&&fullRenderSafe(a,o.recipe,cancel);
    if(!o.accepted)o.recipe=anchor;
    return o;
}
}

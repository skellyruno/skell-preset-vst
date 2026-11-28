#pragma once
#include "LiveMatchOptimizer.h"
namespace skellpreset::liveMatch {
// Only enabled when direct source identity is established. These aligned
// window statistics are invalid for cross-song transfer; no target waveform
// ever enters the native processor.
inline float pairedEnvelopeError(const std::vector<float>& x,const float* ref,size_t frames,double rate) noexcept {
    if(!ref||x.size()!=frames*2||!std::isfinite(rate)||rate<8000||rate>192000)return 1.e6f;
    const size_t win=(size_t)std::round(rate*.020);double err=0.,weight=0.;
    for(size_t at=0;at+win<=frames;at+=win){double ex=0.,ey=0.;for(size_t i=2*at;i<2*(at+win);++i){if(!std::isfinite(x[i])||!std::isfinite(ref[i]))return 1.e6f;ex+=(double)x[i]*x[i];ey+=(double)ref[i]*ref[i];}ex/=2*win;ey/=2*win;if(ey<1.e-5)continue;const double w=std::clamp(std::sqrt(ey)/.08,.25,2.);err+=w*std::abs(10*std::log10(std::max(ex,1.e-10)/ey));weight+=w;}
    return weight>8?(float)(err/weight):1.e6f;
}
inline constexpr int pairedLeadBudget=64;
struct PairedLeadResult {Recipe recipe;float trainBefore=1.e6f,trainAfter=1.e6f,holdBefore=1.e6f,holdAfter=1.e6f,envelopeBefore=1.e6f,envelopeAfter=1.e6f;int tested=0,cacheHits=0,prefixHits=0;bool accepted=false;};
inline PairedLeadResult refinePairedLead(const Audio& a,const Audio& b,const Recipe& anchor,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    PairedLeadResult o;o.recipe=anchor;
    if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel)||!estimateEchoEvidence(a,b,a.frames()/2,cancel).paired)return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    const auto tr=selectReferenceSegment(a,0,a.frames()/2),ho=selectReferenceSegment(a,a.frames()/2,a.frames());
    const Segment wide{a.frames()/2,a.frames()};
    const auto d=measure(a,tr,nullptr,cancel,true),dh=measure(a,ho,nullptr,cancel,true),dw=measure(a,wide,nullptr,cancel,true);
    const auto r=measure(b,tr,nullptr,cancel,true),rh=measure(b,ho,nullptr,cancel,true),rw=measure(b,wide,nullptr,cancel,true);
    auto t=targetFor(d,&r),th=targetFor(dh,&rh),tw=targetFor(dw,&rw);t.level=r.rmsDb;th.level=rh.rmsDb;tw.level=rw.rmsDb;
    std::vector<float> rendered;PrefixCache cache;std::vector<std::array<float,62>> keys;
    auto loss=[&](const Recipe& c,Segment s,const Target& target,const Profile& ref,PrefixCache* pc,float* env){const auto p=measure(a,s,&c,cancel,true,&rendered,pc);const float e=pairedEnvelopeError(rendered,b.stereo.data()+2*s.begin,s.end-s.begin,a.rate);if(env)*env=e;return referenceLoss(p,target,&ref)+.65f*e;};
    o.trainBefore=o.trainAfter=loss(anchor,tr,t,r,nullptr,nullptr);o.holdBefore=o.holdAfter=loss(anchor,ho,th,rh,nullptr,&o.envelopeBefore);o.envelopeAfter=o.envelopeBefore;
    const float oldWide=loss(anchor,wide,tw,rw,nullptr,nullptr);
    if(o.trainBefore>=1.e5f||o.holdBefore>=1.e5f||oldWide>=1.e5f||stop())return o;
    auto offer=[&](Recipe c){if(stop()||o.tested>=pairedLeadBudget)return;const auto key=trialKey(c);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);if(std::find(keys.begin(),keys.end(),key)!=keys.end()){++o.cacheHits;return;}keys.push_back(key);const float v=loss(c,tr,t,r,&cache,nullptr);if(v+.008f<o.trainAfter){o.recipe=c;o.trainAfter=v;}};
    for(float step:{1.f,.35f})for(int dim=0;dim<12;++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=sign*step;switch(dim){case 0:c.low=std::clamp(c.low+x,-6.f,5.f);break;case 1:c.high=std::clamp(c.high+x,-5.f,6.f);break;case 2:c.bodyDb=std::clamp(c.bodyDb+x,-5.f,5.f);break;case 3:c.presenceDb=std::clamp(c.presenceDb+x,-5.f,5.f);break;case 4:c.contourDb[0]=std::clamp(c.contourDb[0]+x,-4.f,4.f);break;case 5:c.contourDb[1]=std::clamp(c.contourDb[1]+x,-4.f,4.f);break;case 6:c.contourDb[2]=std::clamp(c.contourDb[2]+x,-4.f,4.f);break;case 7:c.output=std::clamp(c.output+.6f*x,-12.f,12.f);break;case 8:c.threshold=std::clamp(c.threshold+3.f*x,-45.f,-9.f);break;case 9:c.ratio=std::clamp(c.ratio+.55f*x,1.f,5.f);break;case 10:c.attackMs=std::clamp(c.attackMs+7.f*x,2.f,100.f);break;case 11:c.releaseMs=std::clamp(c.releaseMs+45.f*x,20.f,500.f);break;}offer(c);}
    o.prefixHits=cache.hits;o.holdAfter=loss(o.recipe,ho,th,rh,nullptr,&o.envelopeAfter);
    const float newWide=loss(o.recipe,wide,tw,rw,nullptr,nullptr);
    o.accepted=!stop()&&o.trainAfter+.02f<o.trainBefore&&o.holdAfter+.02f<o.holdBefore&&o.envelopeAfter<=o.envelopeBefore&&newWide<=oldWide+.025f&&referencePass(measure(a,ho,&o.recipe,cancel,true),rh)&&fullRenderSafe(a,o.recipe,cancel);
    if(!o.accepted){o.recipe=anchor;o.trainAfter=o.trainBefore;o.holdAfter=o.holdBefore;o.envelopeAfter=o.envelopeBefore;}
    return o;
}
}

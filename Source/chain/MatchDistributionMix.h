#pragma once
#include "MatchFrontRefinement.h"
namespace skellpreset::liveMatch {
// Worker-only distributional features: match timbre and density across voiced
// windows instead of allowing a few loud vowels to dominate the long-term EQ.
struct MixDistribution {
    std::array<std::array<float,3>,7> tone{};
    std::array<float,3> level{};
    float side=0,spread=0,crest=0,active=0;
    bool valid=false;
};
inline MixDistribution mixDistribution(const std::vector<float>& pcm,double rate,const std::atomic<bool>* cancel=nullptr){
    MixDistribution d;
    if(!std::isfinite(rate)||rate<8000||rate>192000||pcm.size()%2||pcm.size()<rate*1.3)return d;
    struct Filter{double b=0,a1=0,a2=0,z1=0,z2=0;double run(double x){double y=b*x+z1;z1=z2-a1*y;z2=-b*x-a2*y;return y;}};
    std::array<Filter,7> f{};constexpr std::array<double,7> hz{{180,380,650,1250,2600,4400,7200}};
    std::array<std::vector<float>,7> band;std::vector<float> levels,sides;
    for(size_t k=0;k<f.size();++k){const double w=6.283185307179586*std::min(hz[k],rate*.42)/rate,al=std::sin(w)/2.4;f[k].b=al/(1+al);f[k].a1=-2*std::cos(w)/(1+al);f[k].a2=(1-al)/(1+al);}
    const size_t win=(size_t)std::round(rate*.04);std::array<double,7> sums{};double m2=0,s2=0,pk=0;size_t windows=0;
    for(size_t i=0;i<pcm.size()/2;++i){if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const float l=pcm[2*i],r=pcm[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const double m=.5*((double)l+r),s=.5*((double)l-r);m2+=m*m;s2+=s*s;pk=std::max(pk,std::max(std::abs((double)l),std::abs((double)r)));
        for(size_t k=0;k<f.size();++k){const double y=f[k].run(m);sums[k]+=y*y;}
        if((i+1)%win==0){++windows;if(m2/win>=1.e-5){levels.push_back((float)(10*std::log10(m2/win)));sides.push_back((float)std::sqrt(s2/std::max(1.e-12,m2+s2)));for(size_t k=0;k<f.size();++k)band[k].push_back((float)(10*std::log10(std::max(1.e-8,sums[k]/m2))));}m2=s2=0;sums.fill(0);}}
    if(levels.size()<16||pk>=.999||!windows)return d;
    auto quant=[](std::vector<float>& v){std::sort(v.begin(),v.end());return std::array<float,3>{{v[(v.size()-1)/5],v[(v.size()-1)/2],v[(v.size()-1)*4/5]}};};
    for(size_t k=0;k<band.size();++k)d.tone[k]=quant(band[k]);
    d.level=quant(levels);const auto q=quant(sides);d.side=q[1];d.spread=q[2]-q[0];d.active=float(levels.size())/float(windows);d.crest=float(20*std::log10(std::max(pk,1.e-9)))-d.level[1];d.valid=true;return d;
}
struct DistributionStats {MixDistribution dist;FrontStats front;};
inline DistributionStats distributionStats(const Audio& a,Segment s,const Recipe* r,const std::atomic<bool>* cancel=nullptr,PrefixCache* cache=nullptr){
    DistributionStats z;std::vector<float> pcm,core;z.front.lead.p=measure(a,s,r,cancel,true,&pcm,cache);if(!usableSegment(z.front.lead.p)||pcm.empty())return z;
    const bool spatial=r&&(r->mod.wet>0||r->doubler.wet>0||r->room.wet>0||r->delay.wet>0||r->width.wet>0);
    if(spatial){auto c=leadCore(*r);measure(a,s,&c,cancel,false,&core);}
    z.front.lead.space=leadSpace(pcm,spatial?&core:nullptr,a.rate,cancel);z.front.lead.bands=stereoBands(pcm.data(),pcm.size()/2,a.rate,cancel);z.front.front=frontProfile(pcm,a.rate,cancel);z.dist=mixDistribution(pcm,a.rate,cancel);return z;
}
struct DistributionError {float tone=1.e6f,density=1.e6f,space=1.e6f,broad=1.e6f,total=1.e6f;};
inline DistributionError distributionError(const DistributionStats& p,const DistributionStats& d,const DistributionStats* ref){
    DistributionError o;if(!p.dist.valid||!d.dist.valid||(ref&&!ref->dist.valid)||!p.front.lead.space.valid||!d.front.lead.space.valid||p.front.lead.p.peak>.97f||p.dist.active<.82f*d.dist.active||p.dist.crest<std::max(4.f,d.dist.crest-6.f))return o;
    auto t=ref?ref->dist:d.dist;
    // Source-adaptive targets: preserve voice identity, prevent a dark singer's
    // reference from imposing excessive EQ, and avoid fixed compression presets.
    constexpr std::array<float,7> boost{{-.8f,-.6f,-.3f,1.8f,2.2f,1.0f,.6f}};
    constexpr std::array<float,7> weight{{.65f,.8f,.9f,1.25f,1.4f,.85f,.6f}};
    o.tone=0;for(size_t k=0;k<7;++k)for(size_t j=0;j<3;++j){const float base=d.dist.tone[k][j];float want=ref?std::clamp(t.tone[k][j],base-7.f,base+8.f):base+boost[k];o.tone+=weight[k]*std::abs(p.dist.tone[k][j]-want)/19.35f;}
    const float targetRms=ref?std::clamp(ref->front.lead.p.rmsDb,d.front.lead.p.rmsDb-5.f,d.front.lead.p.rmsDb+10.f):std::clamp(-19.5f,d.front.lead.p.rmsDb-2.f,d.front.lead.p.rmsDb+8.f);
    const float offset=ref?std::clamp(t.level[1]-ref->front.lead.p.rmsDb,-8.f,3.f):std::clamp(d.dist.level[1]-d.front.lead.p.rmsDb,-8.f,3.f);
    const float lift=std::clamp(targetRms+offset-d.dist.level[1],-5.f,10.f);
    const float srcRange=d.dist.level[2]-d.dist.level[0],targetRange=ref?std::clamp(t.level[2]-t.level[0],std::max(3.f,srcRange-5.f),std::max(3.f,srcRange+2.f)):std::max(3.f,srcRange*.80f);
    const float med=d.dist.level[1]+lift;
    const float wantLo=med-targetRange*.5f,wantHi=med+targetRange*.5f;
    o.density=.55f*std::abs(p.dist.level[1]-med)+.30f*std::abs((p.dist.level[2]-p.dist.level[0])-targetRange)+.075f*(std::abs(p.dist.level[0]-wantLo)+std::abs(p.dist.level[2]-wantHi));
    const float side=ref?std::min(t.side,d.dist.side+.16f):d.dist.side;
    o.space=2.f*std::abs(p.dist.side-side)+1.2f*std::abs(p.dist.spread-(ref?std::min(t.spread,d.dist.spread+.12f):d.dist.spread))+18.f*p.front.lead.space.centerError;
    o.broad=ref?leadReferenceLoss(p.front.lead,ref->front.lead,d.front.lead):universalLeadLoss(p.front.lead,d.front.lead);
    o.total=1.4f*o.tone+.65f*o.density+1.0f*o.space+.85f*o.broad;return o;
}
inline constexpr int distributionBudget=94;
struct DistributionResult {Recipe recipe,diagnostic;DistributionError trainBefore,trainAfter,holdBefore,holdAfter,phraseBefore,phraseAfter;int tested=0,cacheHits=0,prefixHits=0;bool accepted=false;};
inline DistributionResult refineDistributionMix(const Audio& a,const Recipe& anchor,const Audio* ref=nullptr,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    DistributionResult o;o.recipe=o.diagnostic=anchor;if(!validMatchAudio(a,cancel)||(ref&&!validMatchAudio(*ref,cancel)))return o;
    const auto stop=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    const Segment tr{0,a.frames()/2},ho{a.frames()/2,a.frames()},ph=selectReferenceSegment(a,ho.begin,ho.end);
    const auto dt=distributionStats(a,tr,nullptr,cancel),dh=distributionStats(a,ho,nullptr,cancel),dp=distributionStats(a,ph,nullptr,cancel);
    DistributionStats rt,rh;if(ref){rt=distributionStats(*ref,{0,ref->frames()/2},nullptr,cancel);rh=distributionStats(*ref,{ref->frames()/2,ref->frames()},nullptr,cancel);}
    PrefixCache cache;auto get=[&](const Recipe& r,Segment s,const DistributionStats& d,const DistributionStats& target,PrefixCache* c=nullptr){return distributionError(distributionStats(a,s,&r,cancel,c),d,ref?&target:nullptr);};
    o.trainBefore=o.trainAfter=get(anchor,tr,dt,rt,&cache);o.holdBefore=o.holdAfter=get(anchor,ho,dh,rh);o.phraseBefore=o.phraseAfter=get(anchor,ph,dp,rh);
    if(stop()||o.trainBefore.total>=1.e5f||o.holdBefore.total>=1.e5f||o.phraseBefore.total>=1.e5f)return o;
    std::vector<std::array<float,62>> keys;keys.reserve(distributionBudget);
    auto guard=[](const DistributionError& x,const DistributionError& base){return x.total<1.e5f&&x.tone<=base.tone+.10f&&x.density<=base.density+.14f&&x.space<=base.space+.055f&&x.broad<=base.broad+.18f;};
    auto offer=[&](Recipe c){if(stop()||o.tested>=distributionBudget)return;c.delay.wet=0;const auto k=trialKey(c);++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);if(std::find(keys.begin(),keys.end(),k)!=keys.end()){++o.cacheHits;return;}keys.push_back(k);const auto e=get(c,tr,dt,rt,&cache);if(guard(e,o.trainBefore)&&e.total+.009f<o.trainAfter.total){o.trainAfter=e;o.recipe=c;}};
    // Joint density/gain moves prevent the old coordinate search getting stuck
    // when either a compressor or makeup change alone temporarily scores worse.
    for(float ratio:{1.3f,2.2f,3.2f})for(float th:{-28.f,-20.f}){auto c=anchor;c.ratio=ratio;c.threshold=th;c.attackMs=12;c.releaseMs=95;c.output=std::clamp(c.output+(anchor.threshold-th)*.18f+(ratio-anchor.ratio)*.6f,-12.f,12.f);offer(c);}
    for(float scale:{1.f,.4f})for(int dim=0;dim<15;++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=sign*scale;switch(dim){case 0:c.presenceDb=std::clamp(c.presenceDb+1.4f*x,-5.f,5.f);break;case 1:c.contourDb[1]=std::clamp(c.contourDb[1]+1.4f*x,-4.f,4.f);break;case 2:c.bodyDb=std::clamp(c.bodyDb+1.4f*x,-5.f,5.f);break;case 3:c.low=std::clamp(c.low+1.3f*x,-6.f,5.f);break;case 4:c.high=std::clamp(c.high+1.4f*x,-5.f,6.f);break;case 5:c.contourDb[0]=std::clamp(c.contourDb[0]+1.2f*x,-4.f,4.f);break;case 6:c.contourDb[2]=std::clamp(c.contourDb[2]+1.2f*x,-4.f,4.f);break;case 7:c.threshold=std::clamp(c.threshold+4.f*x,-45.f,-9.f);c.output=std::clamp(c.output-.4f*x,-12.f,12.f);break;case 8:c.ratio=std::clamp(c.ratio+.65f*x,1.f,5.f);c.output=std::clamp(c.output+.45f*x,-12.f,12.f);break;case 9:c.attackMs=std::clamp(c.attackMs+12.f*x,2.f,100.f);break;case 10:c.releaseMs=std::clamp(c.releaseMs+45.f*x,20.f,500.f);break;case 11:c.output=std::clamp(c.output+1.f*x,-12.f,12.f);break;case 12:c.highpassHz=std::clamp(c.highpassHz+25.f*x,0.f,125.f);break;case 13:c.saturation={std::clamp(c.saturation.wet+.12f*x,0.f,.35f),{{.18f,.16f,.5f,.5f}}};break;case 14:c.rider={std::clamp(c.rider.wet+.15f*x,0.f,.5f),{{.5f,.65f,.25f,.2f}}};break;}offer(c);}
    const auto tone=o.recipe;for(float amount:{0.f,.35f,.7f,1.f}){auto c=tone;c.mod.wet*=amount;c.doubler.wet*=amount;c.room.wet*=amount;offer(c);}
    for(float wet:{.05f,.10f,.18f}){auto c=tone;c.modulation=1;c.mod={wet,{{.16f,.22f,.5f,.85f}}};c.doubler.wet=0;offer(c);}
    o.prefixHits=cache.hits;
    if(stop())return o;
    o.holdAfter=get(o.recipe,ho,dh,rh);o.phraseAfter=get(o.recipe,ph,dp,rh);
    o.accepted=o.trainAfter.total+.02f<o.trainBefore.total&&o.holdAfter.total+.02f<o.holdBefore.total&&o.phraseAfter.total+.01f<o.phraseBefore.total&&guard(o.holdAfter,o.holdBefore)&&guard(o.phraseAfter,o.phraseBefore)&&fullRenderSafe(a,o.recipe,cancel)&&!stop();
    o.diagnostic=o.recipe;
    if(!o.accepted)o.recipe=anchor;
    return o;
}
}

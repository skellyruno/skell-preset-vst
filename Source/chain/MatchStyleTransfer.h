#pragma once
#include "LiveMatchOptimizer.h"
namespace skellpreset::liveMatch {
// Explicit different-performance mode. This is style transfer, not an exact
// reconstruction: reference silence, timing, F0 and singer are not targets.
// Keep source phrasing intact; use independent earlier/later statistics.
inline float transferSideAmplitude(const Profile& p) noexcept {
    const float ratio=std::pow(10.f,std::clamp(p.sideDb,-120.f,24.f)/10.f);
    return std::sqrt(ratio/(1.f+ratio));
}
inline float transferLoss(const Profile& p,const Profile& ref,const Profile& dry) noexcept {
    if(!usableSegment(p)||!usableSegment(ref)||p.peak>=.999f||p.active<.80f*dry.active||p.correlation<std::min(.35f,dry.correlation-.20f))return 1.e6f;
    // Weight gain-invariant tone; absolute stereo energy rather than a
    // huge log-ratio penalty on mono. Don't reward rewriting phrase gaps.
    return .32f*bandError(p,ref)+.15f*std::abs(p.lowDb-ref.lowDb)+.25f*std::abs(p.highDb-ref.highDb)
        +.24f*std::abs(p.rmsDb-ref.rmsDb)+.13f*std::abs(p.crest-ref.crest)
        +8.f*std::abs(transferSideAmplitude(p)-transferSideAmplitude(ref))
        +.06f*std::abs(p.activeContrast-ref.activeContrast)
        +.10f*std::max(0.f,p.quietDb-dry.quietDb-12.f)
        +.04f*std::max(0.f,dry.activeContrast-p.activeContrast-4.f);
}
inline constexpr int transferBudget=104;
inline Optimization optimizeStyleTransfer(const Audio& a,const Audio& b,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr) {
    Optimization o;
    const auto stopped=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel))return o;
    const Segment train=selectReferenceSegment(a,0,a.frames()/2),hold=selectReferenceSegment(a,a.frames()/2,a.frames());
    const Segment bt{0,b.frames()/2},bh{b.frames()/2,b.frames()};
    const auto d1=measure(a,train,nullptr,cancel,true),d2=measure(a,hold,nullptr,cancel,true);
    const auto r1=measure(b,bt,nullptr,cancel,true),r2=measure(b,bh,nullptr,cancel,true);
    if(!usableSegment(d1)||!usableSegment(d2)||!usableSegment(r1)||!usableSegment(r2)||stopped())return o;
    o.dryScore=transferLoss(d1,r1,d1);o.dryHoldout=transferLoss(d2,r2,d2);
    PrefixCache prefix;std::vector<float> pcm;
    struct Entry {std::array<float,62> key;float score,output;};std::vector<Entry> cache;cache.reserve(transferBudget);
    auto evaluate=[&](Recipe& c){
        if(stopped()||o.tested>=transferBudget)return 1.e6f;
        ++o.tested;if(progress)progress->store(o.tested,std::memory_order_relaxed);
        c.output=0;const auto key=trialKey(c);for(const auto& t:cache)if(t.key==key){++o.cacheHits;c.output=t.output;return t.score;}
        ++o.renderedCandidates;const auto unscaled=measure(a,train,&c,cancel,false,&pcm,&prefix);
        if(!usableSegment(unscaled)||stopped())return 1.e6f;
        // A 3 s training phrase may not include the loudest syllables.
        // Reserve headroom; do not fit on later phrases.
        c.output=std::clamp(std::min(r1.rmsDb-unscaled.rmsDb,20.f*std::log10(.52f/std::max(1.e-8f,unscaled.peak))),-12.f,12.f);
        const float score=transferLoss(measureScaled(pcm,a.rate,c.output,cancel),r1,d1);
        if(score<1.e5f&&!stopped())cache.push_back({key,score,c.output});
        return score;
    };
    Recipe neutral;neutral.ratio=1;neutral.threshold=-9;neutral.output=0;neutral.highpassHz=0;
    o.recipe=neutral;o.initial=o.final=evaluate(o.recipe);const auto start=o.recipe;
    o.holdoutInitial=transferLoss(measure(a,hold,&start,cancel,true),r2,d2);
    auto offer=[&](Recipe c){const float score=evaluate(c);if(score+.015f<o.final){o.recipe=c;o.final=score;++o.accepted;}};
    offer(fit(d1,&r1));auto shaped=neutral;shaped.highpassHz=75;offer(shaped);
    // Coarse then fine tone/dynamics. Allow ratio 1 to preserve a naturally
    // dynamic delivery instead of compressing toward an unrelated singer.
    for(float step:{1.f,.4f})for(int dim=0;dim<5;++dim)for(float sign:{-1.f,1.f}){
        auto c=o.recipe;switch(dim){case 0:c.low=std::clamp(c.low+sign*3.f*step,-6.f,5.f);break;case 1:c.high=std::clamp(c.high+sign*3.f*step,-5.f,6.f);break;case 2:c.ratio=std::clamp(c.ratio+sign*step,1.f,5.f);break;case 3:c.threshold=std::clamp(c.threshold+sign*7.f*step,-45.f,-9.f);break;case 4:c.attackMs=std::clamp(c.attackMs+sign*18.f*step,2.f,100.f);break;}offer(c);
    }
    const auto tone=o.recipe;
    // Cross-song spatial evidence only: no paired echo lag, phase or pitch
    // transfer. Small native stereo effects may reproduce the perceived width.
    for(int type:{1,2})for(float wet:{.08f,.16f,.28f,.42f})for(float rate:{.12f,.42f}){
        auto c=tone;c.modulation=type;c.mod={wet,{{rate,.45f,.5f,1.f}}};offer(c);
    }
    for(float wet:{.12f,.24f,.40f,.65f})for(float depth:{.15f,.65f}){auto c=tone;c.doubler={wet,{{.85f,depth,.25f,.85f}}};offer(c);}
    const auto space=o.recipe;
    for(float wet:{.04f,.10f,.20f})for(float size:{.3f,.65f}){auto c=space;c.room={wet,{{size,.45f,.10f,.16f}}};offer(c);}
    // Unpaired recordings cannot establish a source-to-return echo.
    // Do not invent a delay merely to match envelope or stereo statistics.
    for(float step:{.12f,.05f})for(size_t k:{0u,1u,2u,3u})for(float sign:{-1.f,1.f}){
        auto c=o.recipe;if(c.mod.wet>0.f)c.mod.p[k]=std::clamp(c.mod.p[k]+sign*step,0.f,1.f);else if(c.doubler.wet>0.f)c.doubler.p[k]=std::clamp(c.doubler.p[k]+sign*step,0.f,1.f);else continue;offer(c);
    }
    for(int ablation:{0,1,2,3}){auto c=o.recipe;auto& e=ablation==0?c.mod:ablation==1?c.doubler:ablation==2?c.delay:c.room;if(e.wet<=0.f)continue;e.wet=0;offer(c);}
    if(stopped())return {};
    o.prefixHits=prefix.hits;
    // One final candidate. Holdout can only veto; no fitting or threshold
    // relaxation using the withheld phrase. Whole-clip peak is a safety gate.
    o.holdoutFinal=transferLoss(measure(a,hold,&o.recipe,cancel,true),r2,d2);
    o.valid=o.final+.025f<o.dryScore&&o.holdoutFinal+.025f<o.dryHoldout&&o.final<1.e5f&&o.holdoutFinal<1.e5f&&fullRenderSafe(a,o.recipe,cancel)&&!stopped();
    return o;
}
}

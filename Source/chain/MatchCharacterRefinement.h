#pragma once
#include "MatchStyleTransfer.h"
namespace skellpreset::liveMatch {
// Cross-performance character evidence. Unlike a paired waveform error, this
// compares distributions of bandwise M/S energy and spectral motion. Neither
// reference samples nor phase trajectories are used as processing input.
struct CharacterEvidence {Profile profile;StereoBands stereo;MotionEvidence motion;};
inline CharacterEvidence characterEvidence(const Audio& a,Segment s,const Recipe* c,const std::atomic<bool>* cancel=nullptr,PrefixCache* cache=nullptr){
    std::vector<float> pcm;CharacterEvidence e;e.profile=measure(a,s,c,cancel,true,&pcm,cache);
    if(!usableSegment(e.profile)||pcm.empty())return e;
    e.stereo=stereoBands(pcm.data(),pcm.size()/2,a.rate,cancel);e.motion=spectralMotion(pcm.data(),pcm.size()/2,a.rate,cancel);return e;
}
inline float characterLoss(const CharacterEvidence& c,const CharacterEvidence& target,const Profile& dry) noexcept {
    const auto base=transferLoss(c.profile,target.profile,dry);if(base>=1.e5f)return base;
    if(!c.stereo.valid||!target.stereo.valid||!c.motion.valid||!target.motion.valid)return 1.e6f;
    // Weight stereo localization and modulation as independent, gain-invariant
    // evidence, rather than assigning extra echo to fix broad spectrum errors.
    return base+6.f*stereoBandError(c.stereo,target.stereo)+3.f*motionError(c.motion,target.motion);
}
inline constexpr int characterBudget=80;
struct CharacterRefinement {Recipe recipe{};float trainBefore=1.e6f,trainAfter=1.e6f,holdBefore=1.e6f,holdAfter=1.e6f,stereoBefore=1.e6f,stereoAfter=1.e6f,motionBefore=1.e6f,motionAfter=1.e6f,plainBefore=1.e6f,plainAfter=1.e6f;int tested=0,prefixHits=0,cacheHits=0;bool accepted=false;};
inline CharacterRefinement refineReferenceCharacter(const Audio& a,const Audio& b,const Recipe& incumbent,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int offset=0){
    CharacterRefinement o;o.recipe=incumbent;o.recipe.delay.wet=0;const auto anchor=o.recipe;
    const auto stopped=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel)||stopped())return o;
    const Segment train{0,a.frames()/2},hold{a.frames()/2,a.frames()},bt{0,b.frames()/2},bh{b.frames()/2,b.frames()};
    const auto dr=measure(a,train,nullptr,cancel,true),dh=measure(a,hold,nullptr,cancel,true);
    const auto target=characterEvidence(b,bt,nullptr,cancel),heldTarget=characterEvidence(b,bh,nullptr,cancel);
    const auto h=selectReferenceSegment(a,a.frames()/2,a.frames());const auto hp=measure(a,h,nullptr,cancel,true);
    if(!usableSegment(dr)||!usableSegment(dh)||!usableSegment(hp)||stopped())return o;
    PrefixCache cache;std::vector<std::array<float,67>> tried;tried.reserve(characterBudget);
    auto eval=[&](const Recipe& c){if(stopped()||o.tested>=characterBudget)return 1.e6f;++o.tested;if(progress)progress->store(offset+o.tested,std::memory_order_relaxed);const auto key=trialKey(c);if(std::find(tried.begin(),tried.end(),key)!=tried.end()){++o.cacheHits;return 1.e6f;}tried.push_back(key);return characterLoss(characterEvidence(a,train,&c,cancel,&cache),target,dr);};
    o.trainBefore=o.trainAfter=eval(anchor);
    if(o.trainBefore>=1.e5f)return o;
    auto offer=[&](Recipe c){c.delay.wet=0;const auto score=eval(c);if(score+.008f<o.trainAfter){o.recipe=c;o.trainAfter=score;}};
    // Independent effect families and removal trials. Preserve the tone first.
    auto tone=anchor;tone.mod.wet=0;tone.doubler.wet=0;tone.room.wet=0;offer(tone);
    for(int type:{1,2})for(float wet:{.16f,.28f,.40f})for(float rate:{.15f,.40f}){auto c=tone;c.modulation=type;c.mod={wet,{{rate,.45f,.5f,1.f}}};offer(c);}
    for(float wet:{.16f,.30f,.44f})for(float depth:{.15f,.55f}){auto c=tone;c.doubler={wet,{{.85f,depth,.2f,.85f}}};offer(c);}
    for(float wet:{.04f,.09f,.16f}){auto c=tone;c.room={wet,{{.25f,.42f,.04f,.12f}}};offer(c);}
    for(float step:{.12f,.045f})for(int dim=0;dim<4;++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;if(c.mod.wet>0){if(dim==0)c.mod.wet=std::clamp(c.mod.wet+step*sign,0.f,.5f);else c.mod.p[(size_t)(dim-1)]=std::clamp(c.mod.p[(size_t)(dim-1)]+step*sign,0.f,1.f);}else if(c.doubler.wet>0){if(dim==0)c.doubler.wet=std::clamp(c.doubler.wet+step*sign,0.f,.5f);else c.doubler.p[(size_t)(dim-1)]=std::clamp(c.doubler.p[(size_t)(dim-1)]+step*sign,0.f,1.f);}else continue;offer(c);}
    // Existing EQ has three additional neutral bands. Search them only on
    // broad spectral statistics (not pitch or singer-specific harmonics).
    for(float step:{2.f,.75f,.3f})for(size_t band=0;band<3;++band)for(float sign:{-1.f,1.f}){auto c=o.recipe;c.contourDb[band]=std::clamp(c.contourDb[band]+step*sign,-4.f,4.f);offer(c);}
    o.prefixHits=cache.hits;
    const auto before=characterEvidence(a,hold,&anchor,cancel),after=characterEvidence(a,hold,&o.recipe,cancel);
    o.holdBefore=characterLoss(before,heldTarget,dh);o.holdAfter=characterLoss(after,heldTarget,dh);
    o.stereoBefore=stereoBandError(before.stereo,heldTarget.stereo);o.stereoAfter=stereoBandError(after.stereo,heldTarget.stereo);
    o.motionBefore=motionError(before.motion,heldTarget.motion);o.motionAfter=motionError(after.motion,heldTarget.motion);
    o.plainBefore=transferLoss(measure(a,h,&anchor,cancel,true),heldTarget.profile,hp);o.plainAfter=transferLoss(measure(a,h,&o.recipe,cancel,true),heldTarget.profile,hp);
    o.accepted=!stopped()&&o.trainAfter+.008f<o.trainBefore&&o.holdAfter+.008f<o.holdBefore&&o.plainAfter<=o.plainBefore+.025f&&o.stereoAfter<=o.stereoBefore+.008f&&o.motionAfter<=o.motionBefore+.012f&&fullRenderSafe(a,o.recipe,cancel);
    if(!o.accepted){o.recipe=anchor;o.trainAfter=o.trainBefore;o.holdAfter=o.holdBefore;o.stereoAfter=o.stereoBefore;o.motionAfter=o.motionBefore;o.plainAfter=o.plainBefore;}
    return o;
}
}

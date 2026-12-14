#pragma once
#include "AutoVocalMix.h"
#include "MatchStyleTransfer.h"
#include "MatchCharacterRefinement.h"
#include "MatchPairedLead.h"
#include "../shared/intelligence/MatchRegressionGate.h"
namespace skellpreset::liveMatch {
// Separate mix-only refinement. No tuning or singer/pitch estimation.
// Train on both the selected phrase and a wider earlier interval, so isolated
// bright syllables cannot dominate. The later interval only vetoes a finalist.
inline constexpr int mixRefinementBudget=176;
// Safety-only output attenuation: no reference features or fit on held-out audio.
// The 4-point cubic estimate is a conservative local intersample check, not
// an ITU-compliant true-peak meter. Offline listening packs also use 4x FIR.
inline bool reserveMatchHeadroom(const Audio& a,Recipe& r,const std::atomic<bool>* cancel=nullptr){
    NativeCandidate chain(a.rate,r);std::array<std::array<double,4>,2> hist{};double peak=0;
    for(size_t i=0;i<a.frames()+2;++i){if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return false;
        const auto v=i<a.frames()?chain.process(a.stereo[2*i],a.stereo[2*i+1]):std::array<float,2>{0,0};
        for(size_t c=0;c<2;++c){if(!std::isfinite(v[c]))return false;auto& h=hist[c];h[0]=h[1];h[1]=h[2];h[2]=h[3];h[3]=v[c];peak=std::max(peak,std::abs(h[3]));
            for(double t:{.25,.5,.75}){const double y=h[0]*(-t*(t-1)*(t-2)/6)+h[1]*((t+1)*(t-1)*(t-2)/2)-h[2]*((t+1)*t*(t-2)/2)+h[3]*((t+1)*t*(t-1)/6);peak=std::max(peak,std::abs(y));}}
    }
    if(peak>.84){r.output-=float(20.*std::log10(peak/.84));if(r.output< -12.f)return false;}
    return !(cancel&&cancel->load(std::memory_order_relaxed));
}
struct MixRefinement {Recipe recipe{}; float trainBefore=0,trainAfter=0,holdBefore=0,holdAfter=0,wideBefore=0,wideAfter=0;int tested=0,prefixHits=0,cacheHits=0;bool accepted=false;};
inline MixRefinement refineReferenceMix(const Audio& a,const Audio& b,const Recipe& incumbent,bool paired,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,int progressOffset=0){
    MixRefinement o;o.recipe=incumbent;
    // No guessed echoes for a different performance. Preserve a paired echo
    // only when direct identity and an isolated return period are supported.
    Recipe clean=incumbent;
    const bool allowDelay=paired&&validMatchAudio(a,cancel)&&validMatchAudio(b,cancel)&&estimateEchoEvidence(a,b,a.frames()/2,cancel).seconds>0.f;
    if(!allowDelay)clean.delay.wet=0.f;
    o.recipe=clean;
    if(!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel))return o;
    if(paired&&!estimateEchoEvidence(a,b,a.frames()/2,cancel).paired)return o;
    const Segment tr=selectReferenceSegment(a,0,a.frames()/2),held=selectReferenceSegment(a,a.frames()/2,a.frames());
    const Segment wide{0,a.frames()/2},wideHeld{a.frames()/2,a.frames()};
    const Segment rt=paired?tr:Segment{0,b.frames()/2},rh=paired?held:Segment{b.frames()/2,b.frames()};
    const Segment rw{0,b.frames()/2},rwh{b.frames()/2,b.frames()};
    const auto d=measure(a,tr,nullptr,cancel,true),dh=measure(a,held,nullptr,cancel,true),dw=measure(a,wide,nullptr,cancel,true),dwh=measure(a,wideHeld,nullptr,cancel,true);
    const auto r=measure(b,rt,nullptr,cancel,true),h=measure(b,rh,nullptr,cancel,true),w=measure(b,rw,nullptr,cancel,true),wh=measure(b,rwh,nullptr,cancel,true);
    if(!usableSegment(d)||!usableSegment(dh)||!usableSegment(dw)||!usableSegment(dwh)||!usableSegment(r)||!usableSegment(h)||!usableSegment(w)||!usableSegment(wh))return o;
    const auto score=[&](const Profile& p,const Profile& target,const Profile& dry){if(!paired)return transferLoss(p,target,dry);auto t=targetFor(dry,&target);t.level=target.rmsDb;return referenceLoss(p,t,&target);};
    const auto stopped=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    PrefixCache cache,wideCache; std::vector<float> pcm;
    struct Trial {std::array<float,67> key;bool calibrated;float score,output;};
    std::vector<Trial> trials;trials.reserve(mixRefinementBudget);
    auto training=[&](Recipe& c,bool calibrate){
        if(stopped())return 1.e6f;
        ++o.tested;if(progress)progress->store(progressOffset+o.tested,std::memory_order_relaxed);
        auto keyRecipe=c;if(calibrate)keyRecipe.output=0;
        const auto key=trialKey(keyRecipe);for(const auto& trial:trials)if(trial.calibrated==calibrate&&trial.key==key){++o.cacheHits;c.output=trial.output;return trial.score;}
        if(calibrate){c.output=0;const auto raw=measure(a,tr,&c,cancel,false,&pcm,&cache);if(!usableSegment(raw))return 1.e6f;
            // Preserve headroom from the source's peak variability, not from
            // the reference's (possibly already clipped) loudest sample.
            const float cap=paired?.80f:.62f;
            if(!paired){const auto full=measure(a,wide,&c,cancel,false,nullptr,&wideCache);if(!usableSegment(full))return 1.e6f;
                c.output=std::clamp(std::min(.65f*(r.rmsDb-raw.rmsDb)+.35f*(w.rmsDb-full.rmsDb),20.f*std::log10(cap/std::max({1.e-8f,raw.peak,full.peak}))),-12.f,12.f);}
            else c.output=std::clamp(std::min(r.rmsDb-raw.rmsDb,20.f*std::log10(cap/std::max(1.e-8f,raw.peak))),-12.f,12.f);
        }
        const auto p=measure(a,tr,&c,cancel,true,nullptr,&cache),q=measure(a,wide,&c,cancel,true,nullptr,&wideCache);
        const float v=.65f*score(p,r,d)+.35f*score(q,w,dw);if(v<1.e5f&&!stopped())trials.push_back({key,calibrate,v,c.output});return v;
    };
    auto old=clean;o.trainBefore=o.trainAfter=training(old,false);
    const auto oldHold=measure(a,held,&old,cancel,true),oldWide=measure(a,wideHeld,&old,cancel,true);
    o.holdBefore=o.holdAfter=score(oldHold,h,dh);o.wideBefore=o.wideAfter=score(oldWide,wh,dwh);
    if(o.trainBefore>=1.e5f||o.holdBefore>=1.e5f||o.wideBefore>=1.e5f)return o;
    auto offer=[&](Recipe c){if(!allowDelay)c.delay.wet=0.f;if(o.tested>=mixRefinementBudget)return;const float v=training(c,true);if(v+.012f<o.trainAfter){o.recipe=c;o.trainAfter=v;}};
    if(!paired){offer(clean);for(float makeup:{0.f,2.f,4.f}){auto c=clean;c.makeup=makeup;offer(c);}for(float ratio:{1.f,1.35f,1.75f,2.5f}){auto c=o.recipe;c.ratio=ratio;offer(c);}}
    for(float scale:{1.f,.4f,.16f})for(int dim=0;dim<9;++dim)for(float sign:{-1.f,1.f}){
        auto c=o.recipe;const float x=scale*sign;
        switch(dim){case 0:c.bodyDb=std::clamp(c.bodyDb+2.5f*x,-5.f,5.f);break;case 1:c.presenceDb=std::clamp(c.presenceDb+2.5f*x,-5.f,5.f);break;case 2:c.low=std::clamp(c.low+1.5f*x,-6.f,5.f);break;case 3:c.high=std::clamp(c.high+1.5f*x,-5.f,6.f);break;case 4:c.attackMs=std::clamp(c.attackMs+18.f*x,2.f,100.f);break;case 5:c.releaseMs=std::clamp(c.releaseMs+65.f*x,20.f,500.f);break;case 6:c.ratio=std::clamp(c.ratio+.75f*x,1.f,5.f);break;case 7:c.threshold=std::clamp(c.threshold+5.f*x,-45.f,-9.f);break;case 8:c.highpassHz=std::clamp(c.highpassHz+25.f*x,0.f,150.f);break;}offer(c);
    }
    // Compare more than chorus: separate direct doubling, short ambience,
    // and tone/dynamics coloration. Small wet levels preserve intelligibility.
    const auto tone=o.recipe;
    for(float wet:{.08f,.18f,.32f}){
        auto c=tone;c.saturation={wet,{{.20f,.12f,.5f,.5f}}};offer(c);
        c=tone;c.rider={wet,{{.6f,.5f,.25f,0.f}}};offer(c);
        c=tone;c.harshness={wet,{{.55f,.32f,.45f,.30f}}};offer(c);
        if(!paired){c=tone;c.mod.wet=0;c.delay.wet=0;c.doubler={wet,{{.85f,.2f,.18f,.85f}}};offer(c);c=tone;c.room={wet*.5f,{{.3f,.45f,.08f,.12f}}};offer(c);}
    }
    if(!paired){for(float wet:{0.f,.06f,.12f,.20f,.35f}){auto c=o.recipe;c.mod.wet=wet;offer(c);}for(float amount:{.6f,.8f,1.f}){auto c=o.recipe;c.width={1.f,{{amount,.35f,.5f,0.f}}};offer(c);}}
    // Independent stage-removal tests: no-effect is always a real challenger.
    for(int fx=0;fx<7;++fx){auto c=o.recipe;auto& e=fx==0?c.mod:fx==1?c.room:fx==2?c.doubler:fx==3?c.saturation:fx==4?c.rider:fx==5?c.harshness:c.width;if(e.wet>0){e.wet=0;offer(c);}}
    // Learn harshness and sibilance from the earlier dry vocal, not its pitch.
    const auto presence=learnPresence(a,tr,cancel);
    if(presence.sibilantHz>0)for(float reduction:{.12f,.28f}){auto c=o.recipe;c.deess=true;c.deessControls={{std::clamp((presence.sibilantHz*.85f-3500.f)/8000.f,0.f,1.f),.5f,reduction,.25f}};offer(c);}
    if(presence.harshHz>0)for(float wet:{.1f,.24f}){auto c=o.recipe;c.harshness={wet,{{std::clamp(std::log(presence.harshHz/1800.f)/std::log(4.2f),0.f,1.f),.32f,.45f,.30f}}};offer(c);}
    // Small local refinements around the fitted modulation/color rather than
    // restarting a wide effect search. The train phrase selects the recipe.
    for(float step:{.10f,.04f})for(int fx=0;fx<4;++fx)for(float sign:{-1.f,1.f}){auto c=o.recipe;auto& e=fx==0?c.mod:fx==1?c.saturation:fx==2?c.rider:c.harshness;if(e.wet>0.f){e.wet=std::clamp(e.wet+sign*step,0.f,.65f);offer(c);}}
    // Preserve gain when fine-tuning character: recalibrating every stage can
    // mask subtle tone changes and unnecessarily undo a safe incumbent level.
    if(!paired){auto offerFixed=[&](Recipe c){c.delay.wet=0.f;if(o.tested>=mixRefinementBudget-1)return;const float v=training(c,false);if(v+.012f<o.trainAfter){o.recipe=c;o.trainAfter=v;}};
        for(float step:{1.f,.4f})for(int dim=0;dim<8;++dim)for(float sign:{-1.f,1.f}){auto c=o.recipe;const float x=step*sign;switch(dim){case 0:c.bodyDb=std::clamp(c.bodyDb+x,-5.f,5.f);break;case 1:c.presenceDb=std::clamp(c.presenceDb+x,-5.f,5.f);break;case 2:c.high=std::clamp(c.high+x,-5.f,6.f);break;case 3:c.low=std::clamp(c.low+x,-6.f,5.f);break;case 4:c.output=std::clamp(c.output+x,-12.f,12.f);break;case 5:c.attackMs=std::clamp(c.attackMs+12.f*x,2.f,100.f);break;case 6:c.ratio=std::clamp(c.ratio+.5f*x,1.f,5.f);break;case 7:c.mod.wet=std::clamp(c.mod.wet+.07f*x,0.f,.45f);break;}offerFixed(c);}
    }
    if(stopped())return {};
    o.prefixHits=cache.hits+wideCache.hits;
    if(!paired){if(!reserveMatchHeadroom(a,o.recipe,cancel))return {};if(o.tested<mixRefinementBudget)o.trainAfter=training(o.recipe,false);else return o;}
    const auto p=measure(a,held,&o.recipe,cancel,true),q=measure(a,wideHeld,&o.recipe,cancel,true);
    o.holdAfter=score(p,h,dh);o.wideAfter=score(q,wh,dwh);
    o.accepted=o.trainAfter+.025f<o.trainBefore&&o.holdAfter+.025f<o.holdBefore&&o.wideAfter<=o.wideBefore+.025f&&(!paired||referencePass(p,h))&&fullRenderSafe(a,o.recipe,cancel)&&!stopped();
    if(!o.accepted){o.recipe=clean;o.trainAfter=o.trainBefore;o.holdAfter=o.holdBefore;o.wideAfter=o.wideBefore;}
    return o;
}
// Reference mode dispatch. Direct identity is a prerequisite for paired
// reconstruction; unrelated performances are never aligned or pitch-corrected.
// Final cumulative gate uses the same native Core comparator as offline
// research. Live profile units are intentionally not paired composite units.
inline bool cumulativeReferencePass(const Audio& a,const Audio& b,const Recipe& anchor,const Recipe& candidate,bool paired,const std::atomic<bool>* cancel){
    if(trialKey(anchor)==trialKey(candidate))return true;
    const std::array<double,8> budget{{.10,.25,.15,.30,.30,paired?.30:.015,.05,.15}};
    for(int part=0;part<2;++part){
        if(cancel&&cancel->load(std::memory_order_relaxed))return false;
        const auto s=part==0?selectReferenceSegment(a,0,a.frames()/2):selectReferenceSegment(a,a.frames()/2,a.frames());
        const auto rs=paired?s:(part==0?Segment{0,b.frames()/2}:Segment{b.frames()/2,b.frames()});
        const auto dry=measure(a,s,nullptr,cancel,true),ref=measure(b,rs,nullptr,cancel,true);
        const auto base=measure(a,s,&anchor,cancel,true),trial=measure(a,s,&candidate,cancel,true);
        if(!usableSegment(dry)||!usableSegment(ref)||!usableSegment(base)||!usableSegment(trial)
           ||!ref.detailed||!base.detailed||!trial.detailed)return false;
        auto target=targetFor(dry,&ref);target.level=ref.rmsDb;
        auto errors=[&](const Profile& p)->std::array<double,8>{
            return {{paired?referenceLoss(p,target,&ref):transferLoss(p,ref,dry),
                std::abs(p.rmsDb-ref.rmsDb),bandError(p,ref),std::abs(p.crest-ref.crest),
                std::abs(p.activeContrast-ref.activeContrast),
                paired?std::abs(std::max(-60.f,p.sideDb)-std::max(-60.f,ref.sideDb)):std::abs(transferSideAmplitude(p)-transferSideAmplitude(ref)),
                paired?std::abs(p.correlation-ref.correlation):0.,
                paired?temporalError(p,ref):0.}};
        };
        const auto x=errors(base),y=errors(trial);
        if(x[0]>=1.e5||y[0]>=1.e5||skellcore::soundmatch::componentRegressions(x.data(),y.data(),budget.data(),budget.size())!=0)return false;
    }
    return !(cancel&&cancel->load(std::memory_order_relaxed));
}
struct ReferenceMixResult {Optimization result;bool paired=false;};
inline ReferenceMixResult optimizeReferenceMix(const Audio& a,const Profile& dry,const Audio& b,const Profile& target,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,bool reuseSourceMeasurements=true){
    SourceMeasureScope measurements(reuseSourceMeasurements);
    ReferenceMixResult out;
    if(!dry.valid()||!target.valid()||!validMatchAudio(a,cancel)||!validMatchAudio(b,cancel))return out;
    // A same-take print may contain an extra tail. Crop only a longer
    // reference at its end, and only accept the crop if train identity passes.
    // Never align independent performances or truncate the source.
    std::optional<Audio> cropped;const Audio* use=&b;
    if(b.rate==a.rate&&b.frames()>a.frames()){
        cropped.emplace();cropped->rate=b.rate;cropped->stereo.assign(b.stereo.begin(),b.stereo.begin()+a.stereo.size());
        if(estimateEchoEvidence(a,*cropped,a.frames()/2,cancel).paired)use=&*cropped;
    }
    const auto echo=estimateEchoEvidence(a,*use,a.frames()/2,cancel);
    out.paired=echo.paired;
    if(!out.paired)use=&b;
    auto& o=out.result;
    o=out.paired?optimize(a,dry,&target,cancel,progress,use,true,&echo):optimizeStyleTransfer(a,b,cancel,progress);
    if(!o.valid||(cancel&&cancel->load(std::memory_order_relaxed)))return out;
    const bool delayAllowed=out.paired&&echo.seconds>0.f;
    if(!delayAllowed&&o.recipe.delay.wet>0.f){
        auto clean=o.recipe;clean.delay.wet=0.f;
        const auto tr=selectReferenceSegment(a,0,a.frames()/2),held=selectReferenceSegment(a,a.frames()/2,a.frames());
        const auto rt=out.paired?tr:Segment{0,use->frames()/2},rh=out.paired?held:Segment{use->frames()/2,use->frames()};
        const auto d=measure(a,tr,nullptr,cancel,true),dh=measure(a,held,nullptr,cancel,true),r=measure(*use,rt,nullptr,cancel,true),h=measure(*use,rh,nullptr,cancel,true);
        auto t=targetFor(d,&r),th=targetFor(dh,&h);t.level=r.rmsDb;th.level=h.rmsDb;
        const auto cp=measure(a,tr,&clean,cancel,true),ch=measure(a,held,&clean,cancel,true);
        o.final=out.paired?referenceLoss(cp,t,&r):transferLoss(cp,r,d);o.holdoutFinal=out.paired?referenceLoss(ch,th,&h):transferLoss(ch,h,dh);
        o.recipe=clean;o.valid=o.final+.025f<o.dryScore&&o.holdoutFinal+.025f<o.dryHoldout&&(!out.paired||referencePass(ch,h))&&fullRenderSafe(a,clean,cancel);
        if(!o.valid)return out;
    }
    const auto refinementAnchor=o.recipe;
    const auto refined=refineReferenceMix(a,*use,o.recipe,out.paired,cancel,progress,o.tested);
    if(cancel&&cancel->load(std::memory_order_relaxed))return {};
    o.tested+=refined.tested;o.renderedCandidates+=refined.tested-refined.cacheHits;o.cacheHits+=refined.cacheHits;o.prefixHits+=refined.prefixHits;
    if(refined.accepted){
        const auto tr=selectReferenceSegment(a,0,a.frames()/2);
        const auto rt=out.paired?tr:Segment{0,b.frames()/2};
        const auto d=measure(a,tr,nullptr,cancel,true),r=measure(*use,rt,nullptr,cancel,true),p=measure(a,tr,&refined.recipe,cancel,true);
        auto t=targetFor(d,&r);t.level=r.rmsDb;
        const float next=out.paired?referenceLoss(p,t,&r):transferLoss(p,r,d);
        if(next+.015f<o.final){o.recipe=refined.recipe;o.final=next;o.holdoutFinal=refined.holdAfter;++o.accepted;}
    }
    if(!out.paired&&o.valid){
        const auto character=refineReferenceCharacter(a,*use,o.recipe,cancel,progress,o.tested);
        if(cancel&&cancel->load(std::memory_order_relaxed))return {};
        o.tested+=character.tested;o.cacheHits+=character.cacheHits;o.renderedCandidates+=character.tested-character.cacheHits;o.prefixHits+=character.prefixHits;
        if(character.accepted){const auto tr=selectReferenceSegment(a,0,a.frames()/2),held=selectReferenceSegment(a,a.frames()/2,a.frames());
            const auto d=measure(a,tr,nullptr,cancel,true),dh=measure(a,held,nullptr,cancel,true),r=measure(*use,{0,use->frames()/2},nullptr,cancel,true),h=measure(*use,{use->frames()/2,use->frames()},nullptr,cancel,true);
            const float t=transferLoss(measure(a,tr,&character.recipe,cancel,true),r,d),v=transferLoss(measure(a,held,&character.recipe,cancel,true),h,dh);
            if(t<=o.final+.025f&&v<=o.holdoutFinal+.025f&&t+.025f<o.dryScore&&v+.025f<o.dryHoldout){o.recipe=character.recipe;o.final=t;o.holdoutFinal=v;++o.accepted;}}
    }
    // Refine the actual mix according to its verified relationship to the
    // reference. Same-take windows permit aligned envelope fitting; unrelated
    // recordings require distribution and direct-center preservation.
    if(o.valid){
        const auto tr=selectReferenceSegment(a,0,a.frames()/2),held=selectReferenceSegment(a,a.frames()/2,a.frames());
        const auto d=measure(a,tr,nullptr,cancel,true),dh=measure(a,held,nullptr,cancel,true);
        const auto r=measure(*use,out.paired?tr:Segment{0,use->frames()/2},nullptr,cancel,true),h=measure(*use,out.paired?held:Segment{use->frames()/2,use->frames()},nullptr,cancel,true);
        auto t=targetFor(d,&r),th=targetFor(dh,&h);t.level=r.rmsDb;th.level=h.rmsDb;
        auto adopt=[&](const Recipe& c,float before,float after,int mode){const auto p=measure(a,tr,&c,cancel,true),ph=measure(a,held,&c,cancel,true);
            const float f=out.paired?referenceLoss(p,t,&r):transferLoss(p,r,d),v=out.paired?referenceLoss(ph,th,&h):transferLoss(ph,h,dh);
            if(f+.025f<o.dryScore&&v+.025f<o.dryHoldout&&(!out.paired||referencePass(ph,h))){o.recipe=c;o.final=f;o.holdoutFinal=v;o.focusBefore=before;o.focusAfter=after;o.focusMode=mode;++o.accepted;return true;}return false;};
        auto account=[&](const auto& x){o.tested+=x.tested;o.cacheHits+=x.cacheHits;o.renderedCandidates+=x.tested-x.cacheHits;o.prefixHits+=x.prefixHits;};
        if(out.paired){const auto aligned=refinePairedLead(a,*use,o.recipe,cancel,progress,o.tested);account(aligned);if(aligned.accepted)adopt(aligned.recipe,aligned.holdBefore,aligned.holdAfter,2);}
        else{const auto lead=refineLeadMix(a,o.recipe,use,cancel,progress,o.tested);account(lead);const bool adopted=lead.accepted&&adopt(lead.recipe,lead.holdBefore,lead.holdAfter,3);
            if(!adopted){const auto spatial=refineLeadSpace(a,*use,o.recipe,cancel,progress,o.tested);account(spatial);if(spatial.accepted)adopt(spatial.recipe,spatial.holdBefore,spatial.holdAfter,4);}}
        if(cancel&&cancel->load(std::memory_order_relaxed))return {};
        // Independent narrow-band center and dynamics fit. Retain the prior
        // broad objective as a veto, rather than letting a spatial score hide
        // a large spectral regression. The explicit projection experiment
        // remains available to auditions, not forced on every reference.
        const auto front=out.paired?refinePairedPolish(a,*use,o.recipe,cancel,progress,o.tested):refineFront(a,o.recipe,use,false,cancel,progress,o.tested);
        account(front);
        if(cancel&&cancel->load(std::memory_order_relaxed))return {};
        if(front.accepted){const auto p=measure(a,tr,&front.recipe,cancel,true),ph=measure(a,held,&front.recipe,cancel,true);
            const float f=out.paired?referenceLoss(p,t,&r):transferLoss(p,r,d),v=out.paired?referenceLoss(ph,th,&h):transferLoss(ph,h,dh);
            if(!out.paired||(f<=o.final+.10f&&v<=o.holdoutFinal+.10f))adopt(front.recipe,front.holdBefore.total,front.holdAfter.total,5);}
        if(!out.paired){const auto dist=refineDistributionMix(a,o.recipe,use,cancel,progress,o.tested);account(dist);
            if(cancel&&cancel->load(std::memory_order_relaxed))return {};
            if(dist.accepted)adopt(dist.recipe,dist.holdBefore.total,dist.holdAfter.total,6);}
    }
    // All paired and cross-performance refinements have finished. A later
    // recipe change must not escape the shared full-capture stress veto.
    // Later diagnostics may veto the final chain, never select a fallback.
    if(o.valid&&!cumulativeReferencePass(a,*use,refinementAnchor,o.recipe,out.paired,cancel)){
        o.valid=false;o.referenceRejected=true;
    }
    if(o.valid&&!referenceFullRenderSafe(a,o.recipe,cancel))o.valid=false;
    return out;
}

}

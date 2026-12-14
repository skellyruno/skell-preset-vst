#pragma once
#include "LiveMatchOptimizer.h"
#include "MatchFrontRefinement.h"
#include "MatchDistributionMix.h"
#include "MatchPolish.h"
#include "MatchLevelMeter.h"
#include <string>
#include <cctype>
namespace skellpreset::liveMatch {
// Local mixing preferences, not a genre classifier or measured reference.
enum class MixStyle { Balanced, Underground, Mainstream, RnB, Pop, Rap, Natural, Rock, Count };
struct StyleGuide {const char* name;float low,high,crest,level,chorus,delay,room;float drive=.10f,ride=.20f,tame=.18f;};
inline constexpr std::array<StyleGuide,8> styleGuides{{
    {"Balanced",-8,-15,12,-20,0,0,.10f}, {"Underground",-10,-12,9,-17,.26f,.17f,.12f,.28f,.28f,.20f},
    {"Mainstream",-9,-13,10,-18,.08f,.08f,.13f}, {"R&B",-7,-16,12,-20,.12f,.13f,.21f},
    {"Pop",-9,-12,10,-18,.09f,.07f,.17f}, {"Rap",-10,-14,10,-18,0,.08f,.07f,.18f,.30f,.22f},
    {"Natural",-7,-16,15,-22,0,0,.04f,.0f,.10f,.10f}, {"Rock",-9,-15,11,-19,0,.05f,.13f}
}};
inline const StyleGuide& guideFor(MixStyle style) noexcept {
    const int i=static_cast<int>(style);return styleGuides[(size_t)(i>=0&&i<(int)styleGuides.size()?i:0)];
}
// Bounded local intent controls. No arbitrary model-generated parameters.
struct MixIntent {float aggression=0,brightness=0,space=0,width=0,level=0;bool clarity=false;};
inline bool parseMixIntent(const std::string& text,MixIntent& intent) {
    if(text.empty()||text.size()>240)return false;
    std::string normalized=" ";for(unsigned char ch:text){if(std::isalnum(ch))normalized+=(char)std::tolower(ch);else if(normalized.back()!=' ')normalized+=' ';}if(normalized.back()!=' ')normalized+=' ';
    const auto has=[&](const char* term){return normalized.find(std::string(" ")+term+" ")!=std::string::npos;};
    // Unsupported or potentially destructive requests must not silently map to an effect.
    if(has("pitch")||has("autotune")||has("tune")||has("key")||has("not")||has("never")||has("no")||has("don t")||has("without"))return false;
    MixIntent next=intent;bool recognized=false;
    auto axis=[&](bool up,bool down,float& value){if(up&&down)return false;if(up||down){value=std::clamp(value+(up?.5f:-.5f),-1.f,1.f);recognized=true;}return true;};
    if(!axis(has("aggressive")||has("gritty")||has("more saturation"),has("less aggressive")||has("less saturation")||has("softer"),next.aggression)){
        if(has("less aggressive")&&!has("more aggressive")&&!has("gritty")&&!has("more saturation")){next.aggression=std::max(-1.f,intent.aggression-.5f);recognized=true;}else return false;
    }
    if(!axis(has("brighter")||has("more air"),has("darker")||has("less brightness"),next.brightness))return false;
    if(!axis(has("more reverb")||has("more space")||has("wetter"),has("less reverb")||has("less space")||has("drier"),next.space))return false;
    if(!axis(has("wider"),has("narrower")||has("less width"),next.width))return false;
    if(!axis(has("louder"),has("quieter"),next.level))return false;
    if(has("clear")||has("clearer")||has("less harsh")){next.clarity=true;recognized=true;}
    if(recognized)intent=next;
    return recognized;
}
inline StyleGuide contextualGuide(MixStyle style,const Profile& dry,const MixIntent& intent,const Profile* beat) noexcept {
    auto g=guideFor(style);
    g.crest-=2.f*intent.aggression;g.high+=2.f*intent.brightness;g.drive=std::clamp(g.drive+.22f*intent.aggression,0.f,.45f);
    g.room=std::clamp(g.room+.16f*intent.space,0.f,.45f);g.delay=std::clamp(g.delay+.09f*intent.space,0.f,.30f);
    g.chorus=std::clamp(g.chorus+.18f*intent.width,0.f,.45f);
    if(intent.clarity){g.tame=std::max(g.tame,.32f);g.room=std::min(g.room,.18f);g.delay=std::min(g.delay,.15f);}
    if(beat&&beat->valid()&&beat->detailed){
        // Context only: no aligned masking or musical-key inference.
        g.level=std::clamp(beat->rmsDb+1.5f,g.level-3.f,g.level+3.f);
        const float congestion=std::clamp((beat->bands[3]+18.f)/12.f,0.f,1.f);
        g.high+=.8f*congestion;g.room*=1.f-.35f*congestion;g.delay*=1.f-.25f*congestion;
    }
    g.level+=3.f*intent.level;
    if(dry.correlation<.8f)g.chorus*=.35f;
    if(dry.quietDb>-22.f){g.delay*=.5f;g.room*=.5f;}
    // Echo is a creative choice, not an automatic mixing requirement.
    g.delay=0.f;
    // Room is optional; only an explicit positive space request opts in.
    if(intent.space<=0.f)g.room=0.f;
    return g;
}
inline Target styleTarget(const Profile& dry,const StyleGuide& guide) noexcept {
    return {std::clamp(guide.low,dry.lowDb-4.f,dry.lowDb+3.f),std::clamp(guide.high,dry.highDb-3.f,dry.highDb+4.f),
            std::clamp(guide.crest,dry.crest-4.f,dry.crest),std::clamp(guide.level,dry.rmsDb-6.f,dry.rmsDb+8.f)};
}
inline bool autoMixSafe(const Profile& p,const Profile& dry) noexcept {
    return usableSegment(p)&&p.peak<=.97f&&p.active>=dry.active*.82f&&p.correlation>=std::min(.25f,dry.correlation-.15f)
        &&bandError(p,dry)<=4.f&&p.activeContrast>=std::max(0.f,dry.activeContrast-6.f)&&p.crest>=std::max(3.f,dry.crest-7.f);
}
inline float styleLoss(const Profile& p,const Profile& dry,const Target& target,const Recipe& recipe,const StyleGuide& guide) noexcept {
    if(!autoMixSafe(p,dry))return 1.e6f;
    const float space=std::abs(recipe.mod.wet-guide.chorus)+std::abs(recipe.delay.wet-guide.delay)+std::abs(recipe.room.wet-guide.room);
    const float desiredRide=guide.ride*std::clamp((dry.activeContrast-2.f)/4.f,0.f,1.f);
    const float desiredTame=guide.tame*std::clamp((dry.highDb+22.f)/12.f,0.f,1.f);
    const float color=std::abs(recipe.saturation.wet-guide.drive)+std::abs(recipe.rider.wet-desiredRide)+std::abs(recipe.harshness.wet-desiredTame);
    const float dynamics=.12f*std::abs(p.activeContrast-std::max(1.f,dry.activeContrast-2.f*desiredRide));
    return loss(p,target)+dynamics+.8f*color+.18f*bandError(p,dry)+1.3f*space+.08f*std::max(0.f,p.quietDb-dry.quietDb-12.f)+.6f*std::max(0.f,dry.correlation-p.correlation-.12f);
}
// Original, worker-only spectral probe. Learn short bursts of upper-band
// energy relative to the whole vocal, rather than permanently EQing all highs.
struct PresenceLearn {float harshHz=0,sibilantHz=0;};
inline PresenceLearn learnPresence(const Audio& a,Segment phrase,const std::atomic<bool>* cancel=nullptr) noexcept {
    if(!std::isfinite(a.rate)||a.rate<8000||a.rate>192000||phrase.begin>=phrase.end||phrase.end>a.frames())return {};
    // Two cascaded narrow band-pass sections and non-overlapping category
    // centers. A 20 ms burst histogram measures relative energy, not pitch.
    constexpr std::array<float,12> frequencies{{1800,2200,2700,3200,3800,4400,5100,6000,7200,8400,9800,11500}};
    struct Probe {double b=0,a1=0,a2=0;std::array<std::array<double,2>,2> z1{},z2{};double energy=0;std::array<unsigned,81> hist{};unsigned count=0;};
    std::array<Probe,frequencies.size()> probes{};
    for(size_t k=0;k<probes.size();++k){if(frequencies[k]>=a.rate*.44)continue;auto& q=probes[k];const double w=6.283185307179586*frequencies[k]/a.rate,alpha=std::sin(w)/10.;q.b=alpha/(1.+alpha);q.a1=-2.*std::cos(w)/(1.+alpha);q.a2=(1.-alpha)/(1.+alpha);}
    const size_t window=std::max<size_t>(1,(size_t)(a.rate*.020));double total=0;size_t n=0;
    for(size_t i=phrase.begin;i<phrase.end;++i){if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        for(size_t c=0;c<2;++c){const double x=a.stereo[2*i+c];if(!std::isfinite(x))return {};total+=x*x;
            for(auto& q:probes){if(q.b==0)continue;double v=x;for(size_t section=0;section<2;++section){const double y=q.b*v+q.z1[section][c];q.z1[section][c]=q.z2[section][c]-q.a1*y;q.z2[section][c]=-q.b*v-q.a2*y;v=y;}q.energy+=v*v;}}
        if(++n==window){if(total/(2.*window)>=1.e-5){for(auto& q:probes){if(q.b==0)continue;const double db=10.*std::log10(std::max(1.e-8,q.energy/std::max(total,1.e-12)));++q.hist[(size_t)std::clamp((int)(db+80.),0,80)];++q.count;}}for(auto& q:probes)q.energy=0;total=0;n=0;}
    }
    PresenceLearn result;float bestHarsh=0,bestSib=0;
    std::array<float,frequencies.size()> upper{},scores{};upper.fill(-80.f);
    for(size_t k=0;k<probes.size();++k){const auto& q=probes[k];if(q.count<20)continue;
        auto percentile=[&](unsigned goal){unsigned sum=0;for(size_t b=0;b<q.hist.size();++b){sum+=q.hist[b];if(sum>=goal)return -80.f+(float)b;}return 0.f;};
        const float typical=percentile((q.count+1)/2);upper[k]=percentile((9*q.count+9)/10);
        scores[k]=std::max(0.f,upper[k]+26.f)*std::clamp((upper[k]-typical-4.f)/8.f,0.f,1.f);
    }
    for(size_t k=0;k<probes.size();++k){
        // Require a local spectral maximum; a skirt of a stronger adjacent
        // burst cannot independently trigger the other treatment family.
        if((k>0&&upper[k]<upper[k-1])||(k+1<probes.size()&&upper[k]<=upper[k+1]))continue;
        const float score=scores[k];
        if(k<5&&score>bestHarsh){bestHarsh=score;result.harshHz=frequencies[k];}
        if(k>=5&&score>bestSib){bestSib=score;result.sibilantHz=frequencies[k];}
    }
    return result;
}
// Conservative sub-bass detector for the optional clean-input fallback. Four
// cascaded low-pass poles suppress voiced fundamentals; never sum L/R first.
inline float rumbleDb(const Audio& a,Segment phrase,const std::atomic<bool>* cancel=nullptr) noexcept {
    if(!std::isfinite(a.rate)||a.rate<8000||a.rate>192000||phrase.begin>=phrase.end||phrase.end>a.frames())return 0.f;
    const double pole=1.-std::exp(-6.283185307179586*35./a.rate);
    std::array<std::array<double,4>,2> state{};double sub=0,total=0;
    for(size_t i=phrase.begin;i<phrase.end;++i){if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return 0.f;
        for(size_t ch=0;ch<2;++ch){double x=a.stereo[2*i+ch];if(!std::isfinite(x))return 0.f;total+=x*x;
            for(auto& z:state[ch]){z+=pole*(x-z);x=z;}sub+=x*x;}}
    return (float)(10.*std::log10(std::max(1.e-12,sub/std::max(1.e-20,total))));
}
inline constexpr int autoMixCoreBudget=71,autoMixBudget=autoMixCoreBudget+leadRefinementBudget+frontRefinementBudget+distributionBudget+3;
inline Optimization optimizeAutoMix(const Audio& a,const Profile& dry,MixStyle style,const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,const MixIntent& intent={},const Profile* beat=nullptr,const Recipe* previous=nullptr,bool deep=true) {
    Optimization o;
    const auto canceled=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    if(canceled()||!dry.valid()||!validMatchAudio(a,cancel))return o;
    const auto train=selectReferenceSegment(a,0,a.frames()/2),hold=selectReferenceSegment(a,a.frames()/2,a.frames());
    const auto d1=measure(a,train,nullptr,cancel,true),d2=measure(a,hold,nullptr,cancel,true);
    if(!usableSegment(d1)||!usableSegment(d2)||canceled())return o;
    const auto guide=contextualGuide(style,d1,intent,beat);
    auto t1=styleTarget(d1,guide),t2=styleTarget(d2,guide);
    if(intent.level>=0.f && (!deep || previous)){
        // Preserve useful recording gain and aim for a forward vocal, not a fixed quiet target.
        auto lift=[](Target& t,const Profile& d){t.level=std::max(t.level,std::min(-16.f,d.rmsDb+6.f));t.level=std::max(t.level,d.rmsDb-.5f);};
        lift(t1,d1);lift(t2,d2);
    }
    Recipe neutral;neutral.ratio=1;neutral.threshold=-9;neutral.output=0;
    o.dryScore=styleLoss(d1,d1,t1,neutral,guide);o.dryHoldout=styleLoss(d2,d2,t2,neutral,guide);
    std::vector<float> rendered; PrefixCache prefix;
    auto evaluate=[&](Recipe& r){
        if(canceled()||o.tested>=autoMixCoreBudget)return 1.e6f;
        ++o.tested;if(progress)progress->store(o.tested,std::memory_order_relaxed);
        r.output=0;++o.renderedCandidates;const auto measured=measure(a,train,&r,cancel,false,&rendered,&prefix);
        if(!usableSegment(measured)||canceled())return 1.e6f;
        // Short captures have less evidence about loud syllables. Reserve
        // extra peak headroom before holdout validation, not after it.
        const float peakCap=!deep?.83f:(a.frames()<a.rate*9.? .65f : .90f);
        r.output=std::clamp(std::min(t1.level-measured.rmsDb,20.f*std::log10(peakCap/std::max(measured.peak,1.e-8f))),-12.f,12.f);
        return styleLoss(measureScaled(rendered,a.rate,r.output,cancel),d1,t1,r,guide);
    };
    auto offer=[&](Recipe r){r.delay.wet=0.f;if(intent.space<=0.f)r.room.wet=0.f;const auto score=evaluate(r);if(score+.015f<o.final){o.recipe=r;o.final=score;++o.accepted;}};
    Recipe seed=fit(d1);seed.low=std::clamp((t1.low-d1.lowDb)*.55f,-4.f,3.f);seed.high=std::clamp((t1.high-d1.highDb)*.65f,-3.f,4.f);
    seed.ratio=std::clamp(1.4f+(d1.crest-t1.crest)*.4f,1.2f,4.f);seed.deess=d1.highDb>-10.f&&seed.high<=0;
    o.recipe=seed;o.initial=o.final=evaluate(o.recipe);
    const auto starter=o.recipe;
    o.holdoutInitial=styleLoss(measure(a,hold,&starter,cancel,true),d2,t2,starter,guide);
    offer(neutral);auto shaped=seed;shaped.threshold=std::clamp(d1.rmsDb-4.f,-45.f,-9.f);offer(shaped);
    // Predeclare a low-complexity fallback using training only. The original
    // voiced seed is not always the safest choice for a narrow-band signal.
    const auto safeSeed=o.recipe;const float safeTrain=o.final;
    Recipe cleanFallback=neutral;float cleanTrain=1.e6f;
    // A narrow, clean vocal need not lose low-register energy to a fixed
    // high-pass. Fit only the output level of this predeclared alternative.
    if(d1.highDb<-24.f&&rumbleDb(a,train,cancel)<-20.f){cleanFallback.highpassHz=0.f;cleanTrain=evaluate(cleanFallback);}
    for(float scale:{1.f,.5f})for(int dim=0;dim<5;++dim)for(float sign:{-1.f,1.f}){
        auto r=o.recipe;switch(dim){case 0:r.low=std::clamp(r.low+sign*2.f*scale,-6.f,5.f);break;
        case 1:r.high=std::clamp(r.high+sign*2.f*scale,-5.f,6.f);break;
        case 2:r.threshold=std::clamp(r.threshold+sign*6.f*scale,-45.f,-9.f);break;
        case 3:r.ratio=std::clamp(r.ratio+sign*scale,1.f,5.f);break;case 4:r.deess=sign>0;break;}offer(r);
    }
    if(previous)offer(*previous);
    const auto core=o.recipe;
    const float ride=guide.ride*std::clamp((d1.activeContrast-2.f)/4.f,0.f,1.f);
    const float tame=guide.tame*std::clamp((d1.highDb+22.f)/12.f,0.f,1.f);
    for(float amount:{.5f,1.f,1.5f}){
        auto r=core;r.rider={std::min(.65f,ride*amount),{{.65f,.50f,.25f,0.f}}};if(r.rider.wet>.015f)offer(r);
        r=core;r.saturation={std::min(.50f,guide.drive*amount),{{.28f,.10f,.5f,.5f}}};if(r.saturation.wet>.015f)offer(r);
        r=core;r.harshness={std::min(.65f,tame*amount),{{d1.bands[4]>d1.bands[5]?.42f:.76f,.32f,.45f,.30f}}};if(r.harshness.wet>.015f)offer(r);
        r=o.recipe;r.rider={ride,{{.65f,.50f,.25f,0.f}}};r.saturation={guide.drive,{{.28f,.10f,.5f,.5f}}};r.harshness={tame,{{.55f,.32f,.45f,.30f}}};offer(r);
    }
    const auto tone=o.recipe;
    for(float amount:{.5f,1.f,1.5f}){
        auto r=tone;r.modulation=guide.chorus>0?1:0;r.mod={guide.chorus*amount,{{.12f,.45f,.5f,1.f}}};offer(r);
        r=tone;r.room={guide.room*amount,{{.45f,.52f,.08f,.14f}}};offer(r);
        r=tone;r.modulation=guide.chorus>0?1:0;r.mod={guide.chorus*amount,{{.12f,.45f,.5f,1.f}}};r.delay={guide.delay*amount,{{.18f,.24f,.36f,.5f}}};r.room={guide.room*amount,{{.45f,.52f,.08f,.14f}}};offer(r);
    }
    if(canceled())return {};
    o.holdoutFinal=styleLoss(measure(a,hold,&o.recipe,cancel,true),d2,t2,o.recipe,guide);
    if(o.holdoutFinal>=o.dryHoldout-.025f){
        const float safeHold=styleLoss(measure(a,hold,&safeSeed,cancel,true),d2,t2,safeSeed,guide);
        o.recipe=safeSeed;o.final=safeTrain;o.holdoutFinal=safeHold;o.accepted=0;
        // Neither fallback is fitted on holdout; this only vetoes unsafe work.
        if(safeHold>=o.dryHoldout-.025f){o.recipe=starter;o.final=o.initial;o.holdoutFinal=o.holdoutInitial;}
        if(o.holdoutFinal>=o.dryHoldout-.025f&&cleanTrain+.025f<o.dryScore&&rumbleDb(a,hold,cancel)<-20.f){
            const float cleanHold=styleLoss(measure(a,hold,&cleanFallback,cancel,true),d2,t2,cleanFallback,guide);
            if(cleanHold+.025f<o.dryHoldout){o.recipe=cleanFallback;o.final=cleanTrain;o.holdoutFinal=cleanHold;}
        }
    }
    // Preserve the original search winner as a predeclared fallback. The
    // timing challenger is selected solely on train; holdout only vetoes it.
    const auto timingBase=o.recipe;const float timingBaseTrain=o.final,timingBaseHold=o.holdoutFinal;
    const int timingBaseAccepted=o.accepted;
    if(timingBase.ratio>1.05f){
        // The fast/slow response families are intentionally broad, not fixed
        // genre presets. The dry dynamics and rendered score decide the winner.
        for(float attack:{5.f,24.f,40.f})for(float release:{65.f,190.f}){
            auto candidate=timingBase;candidate.attackMs=attack;candidate.releaseMs=release;offer(candidate);
        }
        const auto timingWinner=o.recipe;
        for(float release:{90.f,280.f}){auto candidate=timingWinner;candidate.releaseMs=release;offer(candidate);}
        if(canceled())return {};
        const float challengerHold=styleLoss(measure(a,hold,&o.recipe,cancel,true),d2,t2,o.recipe,guide);
        if(o.final+.025f<timingBaseTrain&&challengerHold+.025f<timingBaseHold){o.holdoutFinal=challengerHold;}
        else{o.recipe=timingBase;o.final=timingBaseTrain;o.holdoutFinal=timingBaseHold;o.accepted=timingBaseAccepted;}
    }
    // Learn from the dry training phrase only. Keep the timing winner as a
    // fallback; a new frequency setting must improve both measured phrases.
    const auto learned=learnPresence(a,train,cancel);
    if(learned.harshHz>0||learned.sibilantHz>0){
        const auto incumbent=o.recipe;const float incumbentTrain=o.final,incumbentHold=o.holdoutFinal;const int incumbentAccepted=o.accepted;
        if(learned.harshHz>0){for(float amount:{.5f,1.f,1.5f}){auto candidate=incumbent;candidate.harshness={std::min(.65f,std::max(.08f,tame)*amount),{{std::clamp(std::log(learned.harshHz/1800.f)/std::log(4.2f),0.f,1.f),.32f,.45f,.30f}}};offer(candidate);}}
        if(learned.sibilantHz>0){for(float reduction:{.10f,.25f,.40f}){auto candidate=o.recipe;candidate.deess=true;candidate.deessControls={{std::clamp((learned.sibilantHz*.85f-3500.f)/8000.f,0.f,1.f),.50f,reduction,.25f}};offer(candidate);}}
        if(canceled())return {};
        const float challengerHold=styleLoss(measure(a,hold,&o.recipe,cancel,true),d2,t2,o.recipe,guide);
        if(o.final+.025f<incumbentTrain&&challengerHold+.025f<incumbentHold)o.holdoutFinal=challengerHold;
        else{o.recipe=incumbent;o.final=incumbentTrain;o.holdoutFinal=incumbentHold;o.accepted=incumbentAccepted;}
    }
    // A refinement must beat the currently applied recipe on both phrases,
    // measured under the NEW intent; otherwise the rack remains untouched.
    if(previous){const float priorTrain=styleLoss(measure(a,train,previous,cancel,true),d1,t1,*previous,guide);
        const float priorHold=styleLoss(measure(a,hold,previous,cancel,true),d2,t2,*previous,guide);
        if(o.final+.025f>=priorTrain||o.holdoutFinal+.025f>=priorHold)return o;}
    o.valid=!canceled()&&o.final+.025f<o.dryScore&&o.holdoutFinal+.025f<o.dryHoldout&&o.final<1.e5f&&o.holdoutFinal<1.e5f;
    o.prefixHits=prefix.hits;
    if(deep&&o.valid&&!fullRenderSafe(a,o.recipe,cancel))o.valid=false;
    // No genre or extra questions needed. Respect explicit style, beat and
    // user refinement preferences; only the universal default uses this pass.
    if(deep&&o.valid&&style==MixStyle::Balanced&&!previous&&!beat&&intent.aggression==0.f&&intent.brightness==0.f&&intent.space==0.f&&intent.width==0.f&&intent.level==0.f&&!intent.clarity){
        const auto lead=refineLeadMix(a,o.recipe,nullptr,cancel,progress,o.tested);
        if(canceled())return {};
        o.tested+=lead.tested;o.cacheHits+=lead.cacheHits;o.renderedCandidates+=lead.tested-lead.cacheHits;o.prefixHits+=lead.prefixHits;
        if(lead.accepted){const float t=styleLoss(measure(a,train,&lead.recipe,cancel,true),d1,t1,lead.recipe,guide),h=styleLoss(measure(a,hold,&lead.recipe,cancel,true),d2,t2,lead.recipe,guide);
            if(t+.025f<o.dryScore&&h+.025f<o.dryHoldout){o.recipe=lead.recipe;o.final=t;o.holdoutFinal=h;o.focusBefore=lead.holdBefore;o.focusAfter=lead.holdAfter;o.focusMode=1;++o.accepted;}}
        const auto front=refineFront(a,o.recipe,nullptr,false,cancel,progress,o.tested);
        if(canceled())return {};
        o.tested+=front.tested;o.cacheHits+=front.cacheHits;o.renderedCandidates+=front.tested-front.cacheHits;o.prefixHits+=front.prefixHits;
        if(front.accepted){const float t=styleLoss(measure(a,train,&front.recipe,cancel,true),d1,t1,front.recipe,guide),h=styleLoss(measure(a,hold,&front.recipe,cancel,true),d2,t2,front.recipe,guide);
            if(t+.025f<o.dryScore&&h+.025f<o.dryHoldout){o.recipe=front.recipe;o.final=t;o.holdoutFinal=h;o.focusBefore=front.holdBefore.total;o.focusAfter=front.holdAfter.total;o.focusMode=5;++o.accepted;}}
        // The fixed style-guide scalar includes parameter-distance penalties.
        // A validated audio-distribution improvement must still beat dry on
        // both old scores and pass physical safety, but need not beat the old
        // parameter preferences. The new worker guards tone, density, space,
        // and the broad lead objective independently on both later intervals.
        const auto dist=refineDistributionMix(a,o.recipe,nullptr,cancel,progress,o.tested);
        if(canceled())return {};
        o.tested+=dist.tested;o.cacheHits+=dist.cacheHits;o.renderedCandidates+=dist.tested-dist.cacheHits;o.prefixHits+=dist.prefixHits;
        if(dist.accepted){const auto p=measure(a,train,&dist.recipe,cancel,true),q=measure(a,hold,&dist.recipe,cancel,true);
            const float t=styleLoss(p,d1,t1,dist.recipe,guide),h=styleLoss(q,d2,t2,dist.recipe,guide);
            if(autoMixSafe(p,d1)&&autoMixSafe(q,d2)&&t+.025f<o.dryScore&&h+.025f<o.dryHoldout){o.recipe=dist.recipe;o.final=t;o.holdoutFinal=h;o.focusBefore=dist.holdBefore.total;o.focusAfter=dist.holdAfter.total;o.focusMode=6;++o.accepted;}}
    }
    if(o.valid){
        // The incumbent is a complete mix. Only treat evidence of residual
        // sibilance; classify candidate and baseline using the same frames.
        const auto incumbent=o.recipe;
        Audio baseTrain,baseHold;baseTrain.rate=baseHold.rate=a.rate;
        measure(a,train,&incumbent,cancel,true,&baseTrain.stereo);
        measure(a,hold,&incumbent,cancel,true,&baseHold.stereo);
        const auto bt=polishMeasure(baseTrain,{0,baseTrain.frames()},{},cancel);
        const auto bv=polishMeasure(baseHold,{0,baseHold.frames()},{},cancel);
        auto guarded=[](const PolishEvidence& b,const PolishEvidence& v){
            return b.bursts>=4&&b.normals>=4&&b.sibBurst>-12.f&&
                v.bursts==b.bursts&&v.normals==b.normals&&polishSafe(b,v)&&
                v.sibBurst<b.sibBurst-.35f&&v.normalAir>=b.normalAir-.35f;
        };
        Recipe chosen=incumbent;float best=0.f,score=o.final;
        if(bt.bursts>=4&&bt.normals>=4&&bt.sibBurst>-12.f){
            for(float amount:{.3f,.6f,1.f}){
                if(canceled())return {};
                auto c=incumbent;c.selectiveDeess=amount;c.deess=false;
                ++o.tested;++o.renderedCandidates;if(progress)progress->store(o.tested,std::memory_order_relaxed);
                Audio candidateTrain;candidateTrain.rate=a.rate;
                const auto cp=measure(a,train,&c,cancel,true,&candidateTrain.stereo);
                const auto ev=polishMeasure(baseTrain,{0,baseTrain.frames()},{},cancel,&candidateTrain);
                const float t=styleLoss(cp,d1,t1,c,guide),improvement=bt.sibBurst-ev.sibBurst-.20f*amount;
                if(guarded(bt,ev)&&t<=o.final+.18f&&t+.025f<o.dryScore&&improvement>best){chosen=c;best=improvement;score=t;}
            }
        }
        if(chosen.selectiveDeess!=incumbent.selectiveDeess){
            Audio candidateHold;candidateHold.rate=a.rate;
            const auto cp=measure(a,hold,&chosen,cancel,true,&candidateHold.stereo);
            const auto ev=polishMeasure(baseHold,{0,baseHold.frames()},{},cancel,&candidateHold);
            const float h=styleLoss(cp,d2,t2,chosen,guide);
            if(guarded(bv,ev)&&h<=o.holdoutFinal+.18f&&h+.025f<o.dryHoldout&&fullRenderSafe(a,chosen,cancel)){
                o.recipe=chosen;o.final=score;o.holdoutFinal=h;++o.accepted;
            }
        }
        if(canceled())return {};
        // Defensive final gate, including late refinements. Do not silently
        // strip an effect after scoring a different render.
        if(o.recipe.delay.wet>0.f||(intent.space<=0.f&&o.recipe.room.wet>0.f)||(deep&&!fullRenderSafe(a,o.recipe,cancel)))o.valid=false;
    }
    return o;
}
// Worker-only full-take gate. Accumulate wet and dry energy on the SAME
// active dry windows, and estimate intersample peaks in the same pass.
// Output trim is the final linear stage, so a second DSP render is unnecessary.
struct AutoMixLevelEvidence {double dry=-100.,wet=-100.,target=-100.,peak=0.;};
inline bool validateAutoMixFullTake(const Audio& audio,Recipe& recipe,const MixIntent& intent,const std::atomic<bool>* cancel=nullptr,AutoMixLevelEvidence* level=nullptr){
    if(!validMatchAudio(audio,cancel))return false;
    NativeCandidate chain(audio.rate,recipe);
    MatchLevelMeter dryMeter(audio.rate),wetMeter(audio.rate);
    const size_t window=std::max<size_t>(1,(size_t)std::round(audio.rate*.020));
    double dryEnergy=0.,wetEnergy=0.,dryWindow=0.,wetWindow=0.,peak=0.;size_t n=0,active=0;
    std::array<std::array<double,4>,2> history{};
    for(size_t i=0;i<audio.frames()+2;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return false;
        const bool real=i<audio.frames();const float l=real?audio.stereo[2*i]:0.f,r=real?audio.stereo[2*i+1]:0.f;
        const auto v=real?chain.process(l,r):std::array<float,2>{0.f,0.f};
        for(size_t c=0;c<2;++c){
            if(!std::isfinite(v[c]))return false;
            auto& h=history[c];h[0]=h[1];h[1]=h[2];h[2]=h[3];h[3]=v[c];peak=std::max(peak,std::abs(h[3]));
            for(double t:{.25,.5,.75}){const double y=h[0]*(-t*(t-1)*(t-2)/6)+h[1]*((t+1)*(t-1)*(t-2)/2)-h[2]*((t+1)*t*(t-2)/2)+h[3]*((t+1)*t*(t-1)/6);peak=std::max(peak,std::abs(y));}
        }
        if(!real)continue;
        if(level){dryMeter.push(l,r);wetMeter.push(v[0],v[1]);}
        dryWindow+=.5*((double)l*l+(double)r*r);wetWindow+=.5*((double)v[0]*v[0]+(double)v[1]*v[1]);
        if(++n==window||i+1==audio.frames()){
            if(dryWindow/n>=1.e-5){dryEnergy+=dryWindow;wetEnergy+=wetWindow;active+=n;}
            dryWindow=wetWindow=0.;n=0;
        }
    }
    if(active==0||wetEnergy<=1.e-20||!std::isfinite(peak)||peak<=0.)return false;
    const double dryDb=10.*std::log10(dryEnergy/active),wetDb=10.*std::log10(wetEnergy/active);
    const double target=std::max(dryDb-.5,std::min(-16.,dryDb+6.));
    const double peakGain=20.*std::log10(.839/peak); // margin for .001-dB serialization
    double wanted=intent.level>=0.f?std::max(0.,target-wetDb):0.;
    if(level){
        level->dry=dryMeter.lufs();level->wet=wetMeter.lufs();
        // Use the Skelliere main-vocal loudness envelope as an aspirational
        // ceiling, not a normalization mandate. Never sacrifice headroom or
        // artificially amplify an unusually quiet recording by >8 LU.
        level->target=std::max(level->dry-.5,std::min(-12.,level->dry+8.));
        if(intent.level>=0.f&&level->dry>-60.&&level->wet>-60.)wanted=std::max(wanted,level->target-level->wet);
    }
    if(recipe.leveler.wet>0.f)wanted=0.; // do not undo the final stage ceiling
    const double correction=std::min(peakGain,wanted);
    const float output=rackOutputDb((float)std::clamp((double)recipe.output+correction,-12.,12.));
    const double actualGain=output-rackOutputDb(recipe.output);
    if(peak*std::pow(10.,actualGain/20.)>.84|| (intent.level>=0.f&&wetDb+actualGain<dryDb-1.))return false;
    if(cancel&&cancel->load(std::memory_order_relaxed))return false;
    recipe.output=output;
    if(level){level->wet=wetMeter.lufs(actualGain);level->peak=peak*std::pow(10.,actualGain/20.);}
    return true;
}
// Default recording only: a bounded gain / compressor timing sweep on the
// actual take, analogous to Skelliere's measured main vocal drive calibration.
// Use Skelliere stereo-linked zero-latency peak control, appended only
// to newly generated default Match chains. Holdout may veto changes.
inline void calibrateMatchRecordingLevel(const Audio& full,const Audio& clip,Optimization& o,const MixIntent& intent,const std::atomic<bool>* cancel){
    if(!o.valid|| (cancel&&cancel->load()))return;
    Recipe base=o.recipe;AutoMixLevelEvidence best;
    if(!validateAutoMixFullTake(full,base,intent,cancel,&best))return;
    o.recipe=base;
    if(best.wet>=best.target-.75||best.dry<-40.)return;
    const auto train=selectReferenceSegment(clip,0,clip.frames()/2),hold=selectReferenceSegment(clip,clip.frames()/2,clip.frames());
    const auto dryT=measure(clip,train,nullptr,cancel,true),dryH=measure(clip,hold,nullptr,cancel,true);
    const auto baseT=measure(clip,train,&base,cancel,true),baseH=measure(clip,hold,&base,cancel,true);
    if(!usableSegment(baseT)||!usableSegment(baseH))return;
    const auto safe=[](const Profile& p,const Profile& d,const Profile& b){return autoMixSafe(p,d)&&bandError(p,b)<=1.0f&&p.activeContrast>=b.activeContrast-2.f&&p.crest>=b.crest-3.f&&p.rmsDb>=b.rmsDb-.25f;};
    for(float extra:{2.f,4.f,6.f}){
        if(cancel&&cancel->load())return;
        Recipe r=base;r.output=0.f;r.leveler.wet=1.f;r.leveler.p=dsp::RecordingLeveler::controls(base.output+extra,-2.f,65.f);
        AutoMixLevelEvidence trial;++o.tested;++o.renderedCandidates;
        if(!validateAutoMixFullTake(full,r,intent,cancel,&trial)||trial.wet<best.wet+.4||trial.wet>trial.target+1.5)continue;
        const auto t=measure(clip,train,&r,cancel,true),h=measure(clip,hold,&r,cancel,true);
        if(!safe(t,dryT,baseT)||!safe(h,dryH,baseH))continue;
        if(cancel&&cancel->load())return;
        o.recipe=r;best=trial;++o.accepted;
        if(best.wet>=best.target-.75)break;
    }
}
// Default fast mix: never apply an unverified result. A single conservative
// dynamics fallback is derived from the training phrase, not selected by
// searching the held-out phrase. It must preserve both phrases and pass
// the same full-take peak/active-level guard before rack replacement.
inline Optimization optimizeAutoMixReady(const Audio& full,const Audio& clip,const Profile& measured,MixStyle style,
    const std::atomic<bool>* cancel=nullptr,std::atomic<int>* progress=nullptr,const MixIntent& intent={},
    const Profile* beat=nullptr,const Recipe* previous=nullptr,bool deep=false){
    auto o=optimizeAutoMix(clip,measured,style,cancel,progress,intent,beat,previous,deep);
    const bool defaultRecording=!deep&&!previous&&!beat&&style==MixStyle::Balanced&&intent.aggression==0&&intent.brightness==0&&intent.space==0&&intent.width==0&&intent.level==0&&!intent.clarity;
    if(o.valid&&validateAutoMixFullTake(full,o.recipe,intent,cancel)){
        if(defaultRecording)calibrateMatchRecordingLevel(full,clip,o,intent,cancel);
        return o;
    }
    o.valid=false;
    if(deep||previous||beat||style!=MixStyle::Balanced||intent.aggression!=0||intent.brightness!=0||intent.space!=0||intent.width!=0||intent.level!=0||intent.clarity||(cancel&&cancel->load()))return o;
    const auto train=selectReferenceSegment(clip,0,clip.frames()/2),hold=selectReferenceSegment(clip,clip.frames()/2,clip.frames());
    const auto d1=measure(clip,train,nullptr,cancel,true),d2=measure(clip,hold,nullptr,cancel,true);
    if(!usableSegment(d1)||!usableSegment(d2)||d1.crest<14.f)return o;
    Recipe r;r.output=0.f;r.threshold=std::clamp(d1.rmsDb-5.f,-30.f,-12.f);r.ratio=2.f;r.attackMs=2.f;r.releaseMs=90.f;
    if(rumbleDb(clip,train,cancel)<-20.f)r.highpassHz=0.f;
    ++o.tested;++o.renderedCandidates;
    if(!validateAutoMixFullTake(full,r,intent,cancel))return o;
    const auto p1=measure(clip,train,&r,cancel,true),p2=measure(clip,hold,&r,cancel,true);
    const auto safe=[](const Profile& p,const Profile& d){return autoMixSafe(p,d)&&bandError(p,d)<=2.5f&&p.rmsDb>=d.rmsDb-1.f&&p.crest<=d.crest+.25f;};
    if(!safe(p1,d1)||!safe(p2,d2)||d1.crest-p1.crest<0.f||d2.crest-p2.crest<.5f||(cancel&&cancel->load()))return o;
    o.recipe=r;o.valid=true;++o.accepted;o.focusMode=7;o.focusBefore=d2.crest;o.focusAfter=p2.crest;
    calibrateMatchRecordingLevel(full,clip,o,intent,cancel);
    return o;
}

}

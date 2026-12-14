#pragma once
#include "VoicePresetCommand.h"
#include <array>
#include <cmath>

namespace skellpreset::voice {
enum class MixAction { none, brighter, darker, moreReverb, lessReverb, moreDelay, lessDelay,
                       wider, narrower, moreCompression, lessCompression, moreDeess, lessDeess };
inline MixAction mixAction(std::string_view speech) {
    if(speech.size()>256)return MixAction::none;
    while(!speech.empty()&&(speech.back()=='.'||speech.back()=='!'||speech.back()==' '))speech.remove_suffix(1);
    auto s=normalize(speech);
    if(s.rfind("please ",0)==0)s.erase(0,7);
    if(s.size()>7&&s.compare(s.size()-7,7," please")==0)s.resize(s.size()-7);
    using A=MixAction;
    if(s=="make my vocals brighter"||s=="make it brighter")return A::brighter;
    if(s=="make my vocals darker"||s=="make it darker")return A::darker;
    if(s=="more reverb"||s=="give me more reverb")return A::moreReverb;
    if(s=="less reverb"||s=="give me less reverb")return A::lessReverb;
    if(s=="more delay"||s=="give me more delay")return A::moreDelay;
    if(s=="less delay"||s=="give me less delay")return A::lessDelay;
    if(s=="make my vocals wider"||s=="make it wider"||s=="more width")return A::wider;
    if(s=="make my vocals narrower"||s=="make it narrower"||s=="less width")return A::narrower;
    if(s=="more compression"||s=="give me more compression")return A::moreCompression;
    if(s=="less compression"||s=="give me less compression")return A::lessCompression;
    if(s=="reduce sibilance"||s=="more de essing"||s=="more deessing")return A::moreDeess;
    if(s=="less de essing"||s=="less deessing")return A::lessDeess;
    return A::none;
}
// Stable processor IDs, checked against PluginProcessor::ModuleType by UI adapter.
struct MixSlot { int id=-1,type=0; bool enabled=false; float wet=0; std::array<float,16> p{}; };
enum class MixStatus { unsupported, missing, ambiguous, atLimit, ready };
struct MixEdit { MixStatus status=MixStatus::unsupported; int slot=-1,type=0,param=-1; float before=0,after=0; const char* label=""; };
inline MixEdit planMix(MixAction action,const std::vector<MixSlot>& slots) {
    using A=MixAction;
    if(action==A::none||slots.size()>16)return {};
    bool seen[16]{};
    std::vector<MixEdit> edits;
    for(const auto& s:slots){
        if(s.id<0||s.id>=16||seen[s.id])return {};
        seen[s.id]=true;
        const auto valid=[](float x){return std::isfinite(x)&&x>=0.f&&x<=1.f;};
        if(!valid(s.wet)||!std::all_of(s.p.begin(),s.p.end(),valid))return {};
        if(!s.enabled||s.wet<=.001f)continue;
        int param=-1;float step=0;const char* label="";
        switch(action){
        case A::brighter:case A::darker:
            // Only existing high-frequency Classic EQ bells: do not retune a low bell.
            if(s.type==1&&40.*std::pow(300.,s.p[0])>=2000.){param=1;step=(action==A::brighter?1.f:-1.f)/24.f;label="Classic EQ high-frequency gain";}break;
        case A::moreReverb:case A::lessReverb:
            if(s.type==6||s.type==18){step=action==A::moreReverb?.05f:-.05f;label="Reverb wet mix";}break;
        case A::moreDelay:case A::lessDelay:
            if(s.type==7||s.type==24){step=action==A::moreDelay?.05f:-.05f;label="Delay wet mix";}break;
        case A::wider:case A::narrower:
            if(s.type==16){param=0;step=action==A::wider?.05f:-.05f;label="Stereo width";}break;
        case A::moreCompression:case A::lessCompression:
            if(s.type==2||s.type==19){param=0;step=(action==A::moreCompression?-2.f:2.f)/(s.type==2?42.f:53.f);label="Compressor threshold";}break;
        case A::moreDeess:case A::lessDeess:
            if(s.type==11){param=1;step=(action==A::moreDeess?-2.f:2.f)/39.f;label="De-esser threshold";}break;
        default:break;
        }
        if(step==0.f)continue;
        const float before=param<0?s.wet:s.p[(size_t)param];
        // Native slot values use a 0.001 normalized automation grid.
        const float after=std::round(std::clamp(before+step,0.f,1.f)*1000.f)/1000.f;
        edits.push_back({std::abs(after-before)<.0005f?MixStatus::atLimit:MixStatus::ready,s.id,s.type,param,before,after,label});
    }
    if(edits.empty())return {MixStatus::missing};
    if(edits.size()!=1)return {MixStatus::ambiguous};
    return edits.front();
}
inline bool sameMixEdit(const MixEdit& a,const MixEdit& b) noexcept {
    return a.status==MixStatus::ready&&b.status==MixStatus::ready&&a.slot==b.slot&&a.type==b.type&&a.param==b.param&&a.before==b.before&&a.after==b.after;
}
} // namespace skellpreset::voice

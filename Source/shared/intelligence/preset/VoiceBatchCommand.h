#pragma once
#include "VoiceMixCommand.h"

namespace skellpreset::voice {
// Values 1..12 match MixAction; the last two are explicit additional intents.
enum class BatchIntent { none, brighter, darker, moreReverb, lessReverb, moreDelay, lessDelay,
    wider, narrower, moreCompression, lessCompression, moreDeess, lessDeess, aggressive, beatDelay };
inline std::vector<BatchIntent> parseBatch(std::string_view speech) {
    if(speech.size()>256)return {};
    while(!speech.empty()&&(speech.back()=='.'||speech.back()=='!'||speech.back()==' '))speech.remove_suffix(1);
    std::string s(speech);
    for(char& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    if(s.rfind("please ",0)==0)s.erase(0,7);
    for(std::string_view prefix:{"make my vocals ","make it ","give me "})
        if(s.rfind(prefix,0)==0){s.erase(0,prefix.size());break;}
    if(s.size()>7&&s.compare(s.size()-7,7," please")==0)s.resize(s.size()-7);
    std::vector<BatchIntent> out;
    while(!s.empty()){
        const auto comma=s.find(',');const auto conjunction=s.find(" and ");
        const auto split=std::min(comma,conjunction);
        auto part=normalize(s.substr(0,split));
        if(part.rfind("and ",0)==0)part.erase(0,4);
        using I=BatchIntent;
        I intent=I::none;
        if(part=="brighter")intent=I::brighter;
        else if(part=="darker")intent=I::darker;
        else if(part=="wider")intent=I::wider;
        else if(part=="narrower")intent=I::narrower;
        else if(part=="more aggressive"||part=="aggressive")intent=I::aggressive;
        else if(part=="tempo synced delay"||part=="beat synced delay"||part=="sync delay to the beat")intent=I::beatDelay;
        else intent=static_cast<I>(mixAction(part));
        if(intent==I::none||out.size()>=4)return {};
        // Reject duplicate/conflicting families, including free-time vs synced delay.
        auto family=[](I a){const int v=static_cast<int>(a);return a==I::beatDelay?3:(v+1)/2;};
        for(auto previous:out)if(family(previous)==family(intent))return {};
        out.push_back(intent);
        if(split==std::string::npos)break;
        s.erase(0,split+(split==comma?1:5));
        if(s.empty())return {};
    }
    return out;
}
struct BatchChange { MixSlot before,after; const char* label=""; };
struct MixBatch { MixStatus status=MixStatus::unsupported; std::vector<BatchChange> changes; };
inline bool sameSlot(const MixSlot& a,const MixSlot& b) noexcept {
    return a.id==b.id&&a.type==b.type&&a.enabled==b.enabled&&a.wet==b.wet&&a.p==b.p;
}
inline MixBatch planBatch(const std::vector<BatchIntent>& intents,std::vector<MixSlot> rack) {
    using I=BatchIntent;using S=MixStatus;
    if(intents.empty()||intents.size()>4||rack.size()>16)return {};
    bool seen[16]{};std::vector<BatchChange> changes;
    for(const auto& s:rack){
        auto valid=[](float x){return std::isfinite(x)&&x>=0&&x<=1;};
        if(s.id<0||s.id>=16||seen[s.id]||!valid(s.wet)||!std::all_of(s.p.begin(),s.p.end(),valid))return {};
        seen[s.id]=true;
    }
    auto quant=[](float v){return std::round(std::clamp(v,0.f,1.f)*1000.f)/1000.f;};
    for(auto intent:intents){
        MixEdit edit;
        if(intent==I::aggressive||intent==I::beatDelay){
            const int type=intent==I::aggressive?5:24;
            int matches=0;
            for(const auto& s:rack)if(s.type==type&&s.enabled&&s.wet>.001f){
                ++matches;const auto next=intent==I::aggressive?quant(s.p[0]+.05f):.375f;
                edit={next==s.p[0]?S::atLimit:S::ready,s.id,s.type,0,s.p[0],next,intent==I::aggressive?"Saturation drive":"Tempo delay: eighth note"};
            }
            if(matches>1)edit.status=S::ambiguous;
            if(matches==0)edit.status=S::missing;
        }else edit=planMix(static_cast<MixAction>(intent),rack);
        if(edit.status==S::ready){
            auto it=std::find_if(rack.begin(),rack.end(),[&](const auto& s){return s.id==edit.slot;});
            if(it==rack.end())return {};
            auto before=*it;
            if(edit.param<0)it->wet=edit.after;else it->p[(size_t)edit.param]=edit.after;
            changes.push_back({before,*it,edit.label});continue;
        }
        if(edit.status!=S::missing)return {edit.status,{}};
        int type=0;const char* label="";std::array<float,16> p{};p.fill(.5f);float wet=1;
        switch(intent){
        case I::brighter:case I::darker:type=1;p[0]=quant((float)(std::log(3500./40.)/std::log(300.)));p[1]=quant(.5f+(intent==I::brighter?1.f:-1.f)/24.f);p[2]=.08f;p[3]=0;label="Insert high-frequency EQ";break;
        case I::moreReverb:type=6;p[0]=.14f;p[1]=.5f;wet=.1f;label="Insert subtle reverb";break;
        case I::moreDelay:type=7;p[0]=.206f;p[1]=.28f;p[2]=.286f;wet=.12f;label="Insert delay";break;
        case I::wider:type=16;p[0]=.575f;p[1]=.176f;p[2]=.5f;p[3]=.75f;wet=.75f;label="Insert stereo width";break;
        case I::moreCompression:type=2;p[0]=.714f;p[1]=.136f;p[2]=.184f;p[3]=.208f;p[4]=.5f;label="Insert gentle compressor";break;
        case I::moreDeess:type=11;p[0]=.375f;p[1]=.59f;p[2]=.1f;p[3]=.224f;label="Insert de-esser";break;
        case I::aggressive:type=5;p[0]=.1f;wet=.12f;label="Insert subtle saturation";break;
        case I::beatDelay:type=24;p[0]=.375f;p[1]=.28f;p[2]=.65f;p[3]=.5f;wet=.12f;label="Insert host-tempo eighth-note delay";break;
        default:return {S::missing,{}};
        }
        // Never replace bypassed or incompatible instances, nor append after a limiter.
        auto conflicts=[&](int t){return t==type||(type==1&&(t==26||t==34))||(type==2&&(t==17||t==19||t==27||t==36))||(type==6&&t==18)||((type==7||type==24)&&(t==7||t==9||t==24))||(type==5&&t==37);};
        size_t tail=0;
        for(size_t i=0;i<rack.size();++i){
            const auto& s=rack[i];
            if(conflicts(s.type)||s.type==3||s.type==35)return {S::ambiguous,{}};
            if(s.type!=0||s.enabled)tail=i+1;
        }
        if(tail>=rack.size())return {S::missing,{}};
        auto before=rack[tail];rack[tail]={before.id,type,true,wet,p};
        changes.push_back({before,rack[tail],label});
    }
    return {S::ready,std::move(changes)};
}
inline bool sameBatch(const MixBatch& a,const MixBatch& b) noexcept {
    if(a.status!=MixStatus::ready||b.status!=MixStatus::ready||a.changes.size()!=b.changes.size())return false;
    for(size_t i=0;i<a.changes.size();++i)if(!sameSlot(a.changes[i].before,b.changes[i].before)||!sameSlot(a.changes[i].after,b.changes[i].after))return false;
    return true;
}
} // namespace skellpreset::voice

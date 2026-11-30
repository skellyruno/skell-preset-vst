#pragma once
// Bounded, offline FL preset inventory and native control translation. Never
// execute wrapper payloads, infer identity from payload length, or alter a source file.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <optional>
#include "FlRawState.h"
#include <vector>
#include "SkellFlangusAdapter.h"
#include "StudioChorusDSP.h"

namespace skellpreset::flimport {
using Bytes=std::vector<std::uint8_t>;
enum class Effect { unknown, eq2, flangus, chorus };
inline constexpr int module(Effect e) noexcept {return e==Effect::eq2?34:e==Effect::flangus?47:e==Effect::chorus?49:0;}
inline constexpr Effect effectForModule(int id) noexcept {return id==34?Effect::eq2:id==47?Effect::flangus:(id==20||id==49)?Effect::chorus:Effect::unknown;}
inline const char* label(Effect e) noexcept {return e==Effect::eq2?"Fruity Parametric EQ 2":e==Effect::flangus?"Fruity Flangus":e==Effect::chorus?"Fruity Chorus":"Unknown effect";}
inline Effect namedEffect(const std::string& s) noexcept {return s==label(Effect::eq2)?Effect::eq2:s==label(Effect::flangus)?Effect::flangus:s==label(Effect::chorus)?Effect::chorus:Effect::unknown;}
struct Record {std::string name;Bytes payload;int mixerSlot=-1;};
struct MixerSlot {bool enabled=false;float wet=1.f;};
struct Inventory {
    std::vector<Record> records;bool mixer=false;std::string error;
    std::array<MixerSlot,10> mixerSlots{};bool mixerSettingsValid=false;
    std::optional<int> stereoSeparation;
};
inline constexpr std::size_t maxFileBytes=32u*1024u*1024u;
inline std::uint32_t u32(const Bytes& b,std::size_t i) noexcept {
    std::uint32_t x=0;for(unsigned k=0;k<4;++k)x|=std::uint32_t(b[i+k])<<(8*k);return x;
}
inline int i32(const Bytes& b,std::size_t i) noexcept {
    const auto x=u32(b,i);return static_cast<int>(static_cast<std::int64_t>(x)-(x>=0x80000000u?4294967296LL:0LL));
}
inline std::string nameAt(const Bytes& b,std::size_t pos,std::size_t n) {
    // Existing FL named-record fixtures use UTF16LE. ASCII plugin identities
    // are sufficient for our whitelist; other names are displayed as unknown.
    if(n==0||n>1024||n%2!=0)return "(unsupported plugin name)";
    std::string name;bool ended=false;
    for(std::size_t k=0;k<n;k+=2){const unsigned lo=b[pos+k],hi=b[pos+k+1];
        if(lo==0&&hi==0){ended=true;continue;}
        if(ended||hi!=0||lo<32||lo>126)return "(unsupported plugin name)";
        name+=static_cast<char>(lo);
    }
    return name.empty()?"(unsupported plugin name)":name;
}
inline Inventory inspect(const Bytes& b) {
    Inventory out;
    const auto fail=[](const char* message){Inventory bad;bad.error=message;return bad;};
    if(b.size()<22||b.size()>maxFileBytes)return fail("Invalid or oversized FL preset.");
    constexpr std::uint8_t h[]{'F','L','h','d',6,0,0,0};
    constexpr std::uint8_t d[]{'F','L','d','t'};
    if(!std::equal(std::begin(h),std::end(h),b.begin())||!std::equal(std::begin(d),std::end(d),b.begin()+14)||u32(b,18)!=b.size()-22)
        return fail("Unsupported or truncated FL preset container.");
    out.mixer=b[8]==0x40;
    std::string name;int pendingRecord=-1;
    bool sawMixerSettings=false,ambiguousMixer=false,emptySlotRun=false;
    std::array<bool,10> seenSlots{};
    for(std::size_t pos=22;pos<b.size();){
        const auto eventStart=pos;const unsigned id=b[pos++];std::size_t n=id<64?1:id<128?2:4;
        if(id>=192){n=0;bool complete=false;for(unsigned shift=0;shift<=28;shift+=7){
            if(pos>=b.size())return fail("Truncated FL event length.");
            const unsigned v=b[pos++];if(shift==28&&(v&0xf0u))return fail("Oversized FL event length.");
            n|=std::size_t(v&127u)<<shift;if(!(v&128u)){complete=true;break;}
        }if(!complete)return fail("Oversized FL event length.");}
        if(n>b.size()-pos)return fail("Truncated FL event.");
        if(id==201){if(!name.empty())return fail("Ambiguous FL plugin identity.");name=nameAt(b,pos,n);}
        else if(id==213){
            if(out.records.size()>=64)return fail("Too many FL effect records.");
            if(pendingRecord>=0)ambiguousMixer=true;
            out.records.push_back({name,Bytes(b.begin()+static_cast<std::ptrdiff_t>(pos),b.begin()+static_cast<std::ptrdiff_t>(pos+n))});name.clear();
            pendingRecord=static_cast<int>(out.records.size()-1);
        }else if(id==98&&out.mixer){
            const unsigned slot=b[pos]|(unsigned(b[pos+1])<<8);
            if(slot>=10||seenSlots[slot])ambiguousMixer=true;
            else {seenSlots[slot]=true;if(pendingRecord>=0)out.records[static_cast<std::size_t>(pendingRecord)].mixerSlot=static_cast<int>(slot);}
            pendingRecord=-1;
        }else if(id==225){
            out.mixer=true;
            if(sawMixerSettings||n!=384)ambiguousMixer=true;
            else {
                // Validated 32x12-byte mixer parameter block. Only the first
                // twenty slot bypass/wet entries are translated here.
                // Accept a validated empty ten-slot marker run only for mixer-only settings.
                if(b[8]==0x40&&out.records.empty()&&eventStart>=52){
                    emptySlotRun=true;
                    for(unsigned k=0;k<10;++k){const auto at=eventStart-30+3*k;
                        if(b[at]!=98||b[at+1]!=k||b[at+2]!=0)emptySlotRun=false;}
                }
                const unsigned base=b[pos+6],track=b[pos+7];
                if((base&15u)!=0)ambiguousMixer=true;
                for(unsigned k=0;k<20;++k){
                    const auto offset=pos+12*k;const int value=i32(b,offset+8);
                    if(u32(b,offset)!=0||b[offset+4]!=(k&1u)||b[offset+5]!=0x1f||b[offset+6]!=base+k/2||b[offset+7]!=track)ambiguousMixer=true;
                    if(k%2==0){if(value!=0&&value!=1)ambiguousMixer=true;out.mixerSlots[k/2].enabled=value==1;}
                    else {if(value<0||value>12800)ambiguousMixer=true;out.mixerSlots[k/2].wet=static_cast<float>(value)/12800.f;}
                }
                const auto stereoAt=pos+22*12;
                const int separation=i32(b,stereoAt+8);
                if(u32(b,stereoAt)==0&&b[stereoAt+4]==0xc2&&b[stereoAt+5]==0x1f&&b[stereoAt+6]==base&&b[stereoAt+7]==track&&separation>=-64&&separation<=64)
                    out.stereoSeparation=static_cast<int>(std::lround(separation*1.5));
                sawMixerSettings=true;
            }
        }
        pos+=n;
    }
    out.mixerSettingsValid=out.mixer&&sawMixerSettings&&!ambiguousMixer&&pendingRecord<0&&
        (std::all_of(seenSlots.begin(),seenSlots.end(),[](bool seen){return seen;})||(out.records.empty()&&emptySlotRun));
    if(!name.empty())return fail("FL plugin name has no state record.");
    if(out.records.size()>1)out.mixer=true;
    if(!out.mixerSettingsValid)out.stereoSeparation.reset();
    if(out.records.empty()&&!out.stereoSeparation)out.error="No supported effect-state or mixer stereo records.";
    return out;
}
// Read-only wrapper identity. A version-12 FL wrapper has length-bounded
// identity/name/path/vendor records. Never execute or use the saved path to
// locate a binary. Multiple plausible headers are rejected as ambiguous.
struct WrapperInfo {std::string name,vendor,format;Bytes identity;std::size_t stateOffset=0,stateSize=0;};
inline std::optional<WrapperInfo> wrapperInfo(const Record& rec){
    const auto& b=rec.payload;
    if(rec.name!="Fruity Wrapper"||b.size()<192||u32(b,0)!=12)return {};
    std::optional<WrapperInfo> result;
    const auto field=[&](std::size_t& at,unsigned tag,std::size_t max)->std::optional<Bytes>{
        if(at>b.size()||b.size()-at<12||u32(b,at)!=tag||u32(b,at+8)!=0)return {};
        const auto n=u32(b,at+4);at+=12;
        if(n==0||n>max||n>b.size()-at)return {};
        Bytes data(b.begin()+static_cast<std::ptrdiff_t>(at),b.begin()+static_cast<std::ptrdiff_t>(at+n));at+=n;return data;
    };
    const auto str=[](const Bytes& v)->std::string{
        if(!std::all_of(v.begin(),v.end(),[](auto x){return x>=32&&x<=126;}))return {};
        return std::string(v.begin(),v.end());
    };
    for(std::size_t pos=12;pos+12<=std::min<std::size_t>(512,b.size());++pos){
        const auto tag=u32(b,pos);if(tag!=0x33&&tag!=0x34)continue;
        auto at=pos;auto id=field(at,tag,16);
        if(!id||id->size()!=(tag==0x33?4u:16u))continue;
        if(tag==0x33){const auto extra=field(at,0x39,4);if(!extra||extra->size()!=4)continue;}
        auto name=field(at,0x36,256),path=field(at,0x37,4096),vendor=field(at,0x38,256);
        if(!name||!path||!vendor||str(*name).empty()||str(*vendor).empty())continue;
        const auto pathname=str(*path),suffix=tag==0x33?std::string(".dll"):std::string(".vst3");
        if(pathname.size()<suffix.size()||pathname.compare(pathname.size()-suffix.size(),suffix.size(),suffix)!=0)continue;
        if(result)return {};
        result=WrapperInfo{str(*name),str(*vendor),tag==0x33?"VST2":"VST3",std::move(*id)};
        // Recognize an exact terminal state envelope without copying its bytes,
        // interpreting vendor data, loading a path or invoking a plug-in.
        if(b.size()-at>=12&&u32(b,at)==0x35&&u32(b,at+8)==0){
            const auto size=u32(b,at+4);
            if(size>0&&size==b.size()-at-12){result->stateOffset=at+12;result->stateSize=size;}
        }
    }
    return result;
}
inline std::string recordDisplayName(const Record& record){
    if(const auto w=wrapperInfo(record))return w->name+" ("+w->vendor+", "+w->format+"; state not imported)";
    return record.name;
}
// Verified raw-state inventory only. These are not mapped rack controls.
// Delay bounds from the recovered Skellay codec; Soundgoodizer bounds from
// the supplied soundgoodizer.rs. No private raw state is embedded here.
inline std::string unmappedState(const Record& r){
    const auto& b=r.payload;
    if(r.name=="Fruity Delay 2"||r.name=="Fruity Delay 3"){
        const bool classic=r.name=="Fruity Delay 2";
        constexpr int lo2[]{-128,0,0,0,1,-512,0,0},hi2[]{128,160,160,127,768,512,2,128};
        constexpr int lo3[]{0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-3000,0},hi3[]{6000,3,1,1,768,6000,1000,6000,6000,6000,6000,6000,6000,1,6000,3,6000,6000,6000,6000,6000,60000,6000,6000,3000,6000};
        if((classic&&b.size()!=32)||(!classic&&(b.size()!=108||i32(b,0)!=1)))return "Unsupported delay state version or size.";
        for(int i=0;i<(classic?8:26);++i){const auto v=i32(b,std::size_t(4*i+(classic?0:4)));if(v<(classic?lo2[i]:lo3[i])||v>(classic?hi2[i]:hi3[i]))return "Invalid delay control range.";}
        return classic?"8 raw Delay 2 controls validated; Skellay rack adapter not connected.":"26 raw Delay 3 controls validated; Skellay rack adapter not connected.";
    }
    if(r.name=="Fruity Limiter"){
        const auto v=skell::state::decode(skell::state::Kind::limiter,b);
        return v?"18 raw Limiter controls validated; full dynamics and sidechain mapping not connected.":"Invalid or unsupported Limiter state.";
    }
    if(r.name=="Soundgoodizer"){
        if(b.size()!=12||i32(b,0)!=3||i32(b,4)<0||i32(b,4)>3||i32(b,8)<0||i32(b,8)>1000)return "Unsupported Soundgoodizer state.";
        return std::string("Soundgoodizer mode ")+char('A'+i32(b,4))+", amount "+std::to_string(i32(b,8))+"/1000 validated; Maximus rack engine not connected.";
    }
    if(r.name=="Fruity Reeverb 2"&&b.size()==66&&i32(b,0)==10001)return "Recognized Reeverb 2 layout; parameter mapping unverified.";
    if(r.name=="Fruity Wrapper"){
        if(const auto w=wrapperInfo(r))return w->stateSize?
            "Wrapper identity and bounded opaque state envelope validated ("+std::to_string(w->stateSize)+" bytes); vendor state conversion not verified.":
            "Wrapper identity validated; state envelope unsupported.";
        return "Unsupported wrapper identity layout.";
    }
    return "This FL effect or third-party wrapper is not supported yet.";
}
struct Settings {
    Effect effect=Effect::unknown;
    std::array<float,16> params{};
    std::array<float,8> q{},shape{};
    std::array<int,8> kind{};
    std::array<bool,8> on{};
    float mainDb=0.f;
    std::string notes,error;
};
inline Settings translate(const Record& record,Effect requested=Effect::unknown) {
    Settings s;s.params.fill(.5f);s.q.fill(.5f);
    const auto fail=[&](const char* why){s.effect=Effect::unknown;s.error=why;return s;};
    const auto named=namedEffect(record.name);
    if(!record.name.empty()&&named==Effect::unknown){s.error=unmappedState(record);return s;}
    if(named!=Effect::unknown&&requested!=Effect::unknown&&named!=requested)return fail("The FL preset belongs to a different effect.");
    s.effect=named!=Effect::unknown?named:requested;
    if(s.effect==Effect::unknown)return fail("Unnamed FL state: explicitly choose the corresponding native effect.");
    const auto& b=record.payload;
    if(s.effect==Effect::flangus){
        using A=skell::private_research::FlangusAdapter;A::State raw{};
        if(!A::decodeState(b.data(),b.size(),raw))return fail("Invalid or unsupported Flangus state.");
        for(std::size_t i=0;i<raw.size();++i)s.params[i]=float(raw[i]-skell::flangusfx::rawMin[i])/float(skell::flangusfx::rawMax[i]-skell::flangusfx::rawMin[i]);
        s.notes="All eight raw Flangus controls transferred to the native engine. FL audio parity is not certified.";
    }else if(s.effect==Effect::chorus){
        using C=skellpreset::studio::Chorus;
        if(b.size()!=52||i32(b,0)!=1)return fail("Unsupported Fruity Chorus state version.");
        for(std::size_t i=0;i<C::maxima.size();++i){const int v=i32(b,4+i*4);
            if(v<0||v>C::maxima[i])return fail("Invalid Fruity Chorus raw control.");
            s.params[i]=float(v)/float(C::maxima[i]);
        }
        s.notes="All twelve Fruity Chorus controls transferred to the extended native Chorus engine. Source LFO phases and FL audio parity are not certified.";
    }else if(s.effect==Effect::eq2){
        if(b.size()!=354||(i32(b,0)!=7&&i32(b,0)!=8))return fail("Unsupported Parametric EQ 2 state version.");
        const auto mask=u32(b,0x13e);const auto main=i32(b,4+35*4);
        if(mask>127u||main < -1800||main>1800)return fail("Invalid EQ mask or gain.");
        constexpr int kinds[]{0,2,0,1,0,3,0,4};
        for(int band=0;band<7;++band){
            const auto read=[&](int group){return i32(b,4+std::size_t(band+7*group)*4);};
            const int gain=read(0),freq=read(1),width=read(2),kind=read(3),order=read(4);
            if(gain< -1800||gain>1800||freq<0||freq>65536||width<0||width>65536||kind<0||kind>7||order< -3||order>3)return fail("Invalid EQ band controls.");
            const auto k=std::size_t(band);s.on[k]=(mask&(1u<<band))&&kind!=0;s.kind[k]=kinds[kind];
            s.shape[k]=kind==2?2.f:kind==4?1.f:0.f;
            double w=double(width)/65536.;
            if(kind>=1&&kind<=4){const double q=(std::pow(1.-w,3.)*9.9+.1)/std::sqrt(2.);w=std::log(q/.35)/std::log(12.);}
            s.q[k]=static_cast<float>(std::clamp(w,0.,1.));
            s.params[k*2]=float(freq)/65536.f;s.params[k*2+1]=.5f+float(gain)/3600.f;
        }
        s.mainDb=float(main)/100.f;
        s.notes="Approximate EQ2 translation: seven bands, frequency, gain, width, shape and enabled state. Native filter slopes, HQ/linear-phase modes and response may differ.";
    }
    if(record.name.empty())s.notes+="\nThis file contains no plugin name; the effect identity is explicitly selected by you.";
    return s;
}
struct RackEntry {int slot=-1;Settings settings;bool enabled=false;float wet=1.f;};
struct RackPlan {std::vector<RackEntry> entries;std::vector<std::string> omitted;std::string error;std::optional<int> stereoSeparation;bool stereoOnly=false;};
inline RackPlan planRack(const Inventory& inv){
    RackPlan plan;
    if(!inv.error.empty()||!inv.mixerSettingsValid){plan.error="Mixer slot and wet/bypass metadata cannot be safely mapped. Extract an individual effect instead.";return plan;}
    plan.stereoSeparation=inv.stereoSeparation;
    plan.stereoOnly=inv.records.empty()&&plan.stereoSeparation.has_value();
    for(const auto& record:inv.records){
        if(record.mixerSlot<0||record.mixerSlot>=10){plan.entries.clear();plan.error="Unbound mixer effect record.";return plan;}
        auto s=translate(record);const auto slot=static_cast<std::size_t>(record.mixerSlot);
        if(!s.error.empty()||s.mainDb!=0.f){
            plan.omitted.push_back("Slot "+std::to_string(slot+1)+": "+(record.name.empty()?"Unnamed effect":recordDisplayName(record))+(s.mainDb!=0.f?" (EQ main gain needs standalone import)":" ("+s.error+")"));
            continue;
        }
        plan.entries.push_back({record.mixerSlot,std::move(s),inv.mixerSlots[slot].enabled,inv.mixerSlots[slot].wet});
    }
    if(plan.entries.empty()&&!plan.stereoOnly)plan.error="No mapped mixer effects.";
    return plan;
}
} // namespace skellpreset::flimport

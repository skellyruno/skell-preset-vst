#pragma once
// Bounded FL inventory, independent of JUCE and all effect engines.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace skellpreset::flimport {
using Bytes=std::vector<std::uint8_t>;
struct Record {std::string name;Bytes payload;int mixerSlot=-1;};
struct MixerSlot {bool enabled=false;float wet=1.f;};
struct Inventory {
    std::vector<Record> records;bool mixer=false;std::string error;
    std::array<MixerSlot,10> mixerSlots{};bool mixerSettingsValid=false;
    std::optional<int> stereoSeparation;
    Bytes sourceMixer; // original bytes, only for a bounded validated mixer
};
inline constexpr std::size_t maxFileBytes=32u*1024u*1024u;
inline constexpr std::size_t maxArchivedMixerBytes=64u*1024u;
inline std::uint32_t u32(const Bytes& b,std::size_t i) noexcept {
    std::uint32_t x=0;for(unsigned k=0;k<4;++k)x|=std::uint32_t(b[i+k])<<(8*k);return x;
}
inline int i32(const Bytes& b,std::size_t i) noexcept {
    const auto x=u32(b,i);return static_cast<int>(static_cast<std::int64_t>(x)-(x>=0x80000000u?4294967296LL:0LL));
}
inline std::string nameAt(const Bytes& b,std::size_t pos,std::size_t n) {
    // FloopHole's standalone native FST writer uses a NUL-terminated ASCII
    // name in event 201 (upstream 6f368fa). FL's recovered mixer fixtures use
    // UTF-16LE. The encodings are distinguished by their byte structure,
    // never by a guessed plugin identity or payload size.
    constexpr const char* unsupported="(unsupported plugin name)";
    if(n==0||n>1024||pos>b.size()||n>b.size()-pos)return unsupported;
    const auto printable=[](unsigned c){return c>=32&&c<=126;};
    if(n>1 && b[pos+n-1]==0 && std::all_of(b.begin()+static_cast<std::ptrdiff_t>(pos),b.begin()+static_cast<std::ptrdiff_t>(pos+n-1),printable))
        return std::string(b.begin()+static_cast<std::ptrdiff_t>(pos),b.begin()+static_cast<std::ptrdiff_t>(pos+n-1));
    if(n%2!=0)return unsupported;
    std::string name;bool ended=false;
    for(std::size_t k=0;k<n;k+=2){const unsigned lo=b[pos+k],hi=b[pos+k+1];
        if(lo==0&&hi==0){ended=true;continue;}
        if(ended||hi!=0||!printable(lo))return unsupported;
        name+=static_cast<char>(lo);
    }
    return name.empty()?unsupported:name;
}
inline Inventory inspectLayout(const Bytes& b, bool shortPreambleAC) {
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
        if(shortPreambleAC&&eventStart==48&&id==0xac)n=3;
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
    if(out.error.empty()&&out.mixerSettingsValid&&!out.records.empty()&&b.size()<=maxArchivedMixerBytes)out.sourceMixer=b;
    return out;
}
// FL Studio 26.1.6.5639 mixer exports observed with a three-byte AC
// preamble. Match the complete version/preamble and following UTF-16LE
// producer marker, not arbitrary AC events or plugin payload contents.
inline bool hasShortMixerPreamble(const Bytes& b){
    constexpr std::uint8_t prefix[]{0xc7,12,'2','6','.','1','.','6','.','5','6','3','9',0,0x9f,7,22,0,0,0xa9,15,0,0,0,0x1c,1,0xac,1,1,0,0xc0,54};
    constexpr char producer[]="FL Studio 26.1.6.5639.5639";
    if(b.size()<108||b[8]!=0x40||!std::equal(std::begin(prefix),std::end(prefix),b.begin()+22))return false;
    for(std::size_t i=0;i<sizeof(producer);++i)
        if(b[54+2*i]!=static_cast<std::uint8_t>(producer[i])||b[55+2*i]!=0)return false;
    return true;
}
inline Inventory inspect(const Bytes& b){
    if(!hasShortMixerPreamble(b))return inspectLayout(b,false);
    auto candidate=inspectLayout(b,true);
    // Only accept the alternate interpretation with a fully validated mixer
    // and explicit identities. Never infer names from lengths or state bytes.
    if(candidate.error.empty()&&candidate.mixerSettingsValid&&
        std::all_of(candidate.records.begin(),candidate.records.end(),[](const Record& r){
            return !r.name.empty()&&r.name!="(unsupported plugin name)"&&r.mixerSlot>=0&&r.mixerSlot<10;
        }))return candidate;
    Inventory rejected;rejected.error="Invalid FL 26 mixer preamble or effect inventory.";return rejected;
}

}

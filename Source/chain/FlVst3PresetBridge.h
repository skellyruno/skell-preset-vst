#pragma once
// FL wrapper -> standard VST3 preset candidate. Format traced to Skell Studio
// os-flp/wrapper.rs, os-vst3/fl_state.rs and os-vst3/preset.rs. No plugin loading.
#include "FlMixerInventory.h"
#include <array>
#include <cctype>
#include <string>
#include <utility>

namespace skellpreset::flimport {
struct Vst3PresetCandidate { Bytes bytes; std::string error; };
namespace vst3bridge {
struct Span { std::size_t offset=0, size=0; bool present=false; };
inline bool records(const Bytes& b, std::size_t p, std::size_t end,
                    std::array<Span,64>& spans, bool nested) {
    unsigned count=0;
    while(p<end) {
        if(++count>256 || end-p<12) return false;
        const auto tag=u32(b,p);
        const auto length=std::uint64_t(u32(b,p+4))|(std::uint64_t(u32(b,p+8))<<32);
        p+=12;
        if(length>end-p) return false;
        if(nested && (tag<1 || tag>4)) return false;
        if(tag<spans.size()) {
            if(spans[tag].present) return false;
            spans[tag]={p,static_cast<std::size_t>(length),true};
        }
        p+=static_cast<std::size_t>(length);
    }
    return p==end;
}
inline void put(Bytes& b, std::uint64_t v, unsigned n) {
    for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(8*i)));
}
inline void text(Bytes& b,const char* s,std::size_t n) { b.insert(b.end(),s,s+n); }
}
inline Vst3PresetCandidate makeVst3PresetCandidate(const Record& r) {
    using namespace vst3bridge;
    const auto fail=[](const char* e){return Vst3PresetCandidate{{},e};};
    const auto& b=r.payload;
    if(r.name!="Fruity Wrapper" || b.size()<4 || b.size()>maxFileBytes || (u32(b,0)!=12 && u32(b,0)!=10))
        return fail("Expected a supported FL VST3 wrapper.");
    std::array<Span,64> outer{},inner{};
    if(!records(b,4,b.size(),outer,false))return fail("Invalid or ambiguous FL wrapper records.");
    const auto id=outer[52], state=outer[53], path=outer[55];
    if(!id.present || id.size!=16 || outer[51].present || outer[3].present || outer[4].present ||
       !state.present || state.size<4 || !path.present || path.size<5 || path.size>4096)
        return fail("Unsupported VST3 identity or state layout.");
    if(std::all_of(b.begin()+id.offset,b.begin()+id.offset+id.size,[](auto x){return x==0;}))
        return fail("Missing VST3 class identity.");
    std::string extension(b.begin()+path.offset,b.begin()+path.offset+path.size);
    if(!extension.empty() && extension.back()==0)extension.pop_back();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(extension.size()<5 || extension.compare(extension.size()-5,5,".vst3")!=0)
        return fail("The wrapper does not identify a VST3 effect.");
    if(u32(b,state.offset)!=1 || !records(b,state.offset+4,state.offset+state.size,inner,true))
        return fail("Unsupported VST3 state envelope.");
    const auto head=inner[1], comp=inner[3], ctrl=inner[2], ids=inner[4];
    // Require the canonical header and whole parameter table rather than
    // treating any opaque vendor record as a component stream.
    if(!head.present || head.size!=64 || u32(b,head.offset)!=1 ||
       !std::all_of(b.begin()+head.offset+4,b.begin()+head.offset+64,[](auto x){return x==0;}) ||
       !comp.present || !comp.size || !ids.present || ids.size<4 ||
       std::uint64_t(u32(b,ids.offset))*4+4!=ids.size)
        return fail("Incomplete or unrecognized FL VST3 state.");
    Bytes out;out.reserve(96+comp.size+ctrl.size);
    text(out,"VST3",4);put(out,1,4);
    constexpr char hex[]="0123456789ABCDEF";
    // FL's Windows wrapper stores a COM-layout TUID. Standard .vstpreset
    // class strings use FUID::toString: GUID Data1/Data2/Data3 are numeric
    // fields, while the final eight bytes retain their original order.
    constexpr std::size_t canonical[]{3,2,1,0,5,4,7,6,8,9,10,11,12,13,14,15};
    for(const auto i:canonical){const auto x=b[id.offset+i];out.push_back(hex[x>>4]);out.push_back(hex[x&15]);}
    const std::uint64_t list=48+comp.size+ctrl.size;
    put(out,list,8);
    out.insert(out.end(),b.begin()+comp.offset,b.begin()+comp.offset+comp.size);
    if(ctrl.size)out.insert(out.end(),b.begin()+ctrl.offset,b.begin()+ctrl.offset+ctrl.size);
    text(out,"List",4);put(out,ctrl.size?2:1,4);
    text(out,"Comp",4);put(out,48,8);put(out,comp.size,8);
    if(ctrl.size){text(out,"Cont",4);put(out,48+comp.size,8);put(out,ctrl.size,8);}
    return {std::move(out),{}};
}
} // namespace skellpreset::flimport

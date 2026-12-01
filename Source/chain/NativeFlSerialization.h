#pragma once
#include <JuceHeader.h>
#include "NativeFlRack.h"
#include "BoundedStateEncoding.h"
namespace skellpreset::nativeFl {
// Framed original state and the selected Soundgoodizer bank. Never serialize
// an installation path as an instruction to load executable code.
inline juce::String encode(const State& s){
    juce::MemoryOutputStream out;
    out.writeInt(0x3158464e);out.writeInt(static_cast<int>(s.kind));
    out.writeInt(static_cast<int>(s.original.size()));out.writeInt(static_cast<int>(s.bank.size()));
    out.write(s.original.data(),s.original.size());out.write(s.bank.data(),s.bank.size());
    return out.getMemoryBlock().toBase64Encoding();
}
inline std::optional<State> decode(int type,const juce::String& text){
    if(!isType(type)||text.isEmpty()||text.length()>180000)return {};
    const auto size=stateEncoding::declaredSize(text.toRawUTF8(),17,131088);
    if(!size)return {};
    juce::MemoryBlock bytes;
    if(!bytes.fromBase64Encoding(text)||bytes.getSize()!=*size)return {};
    juce::MemoryInputStream in(bytes,false);
    if(in.readInt()!=0x3158464e||in.readInt()!=type-firstType)return {};
    const int raw=in.readInt(),bank=in.readInt();
    if(raw<1||raw>65536||bank<0||bank>65536||16u+static_cast<std::size_t>(raw)+static_cast<std::size_t>(bank)!=bytes.getSize()||
       (type!=56&&bank!=0)||(type==56&&bank==0))return {};
    State s;s.kind=kind(type);s.original.resize(static_cast<std::size_t>(raw));s.bank.resize(static_cast<std::size_t>(bank));
    if(in.read(s.original.data(),raw)!=raw||in.read(s.bank.data(),bank)!=bank||encode(s)!=text)return {};
    std::string error;if(!validate(s,error))return {};
    return s;
}
}

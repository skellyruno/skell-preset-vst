#pragma once
#include <JuceHeader.h>
#include "NativeDelayRack.h"
namespace skellpreset::nativeDelay {
inline juce::String encode(const std::vector<std::uint8_t>& bytes){return juce::MemoryBlock(bytes.data(),bytes.size()).toBase64Encoding();}
inline std::optional<Rack::State> decode(int type,const juce::String& text){
    if(!isType(type)||text.isEmpty()||text.length()>2048||text.upToFirstOccurrenceOf(".",false,false)!=juce::String(stateBytes(type)))return {};
    juce::MemoryBlock b;
    if(!b.fromBase64Encoding(text)||b.getSize()!=static_cast<std::size_t>(stateBytes(type)))return {};
    const auto* p=static_cast<const std::uint8_t*>(b.getData());
    Rack::State s{type,{p,p+b.getSize()}};
    if(!validState(type,s.bytes)||encode(s.bytes)!=text)return {};
    return s;
}
}

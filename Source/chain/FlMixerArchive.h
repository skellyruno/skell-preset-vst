#pragma once
#include <JuceHeader.h>
#include "FlMixerInventory.h"
namespace skellpreset::flimport {
// Original source, not a regenerated FL preset or an executable wrapper.
// Never decode it on the audio thread. Bound the encoded length and claimed
// allocation before JUCE's base64 reader. Reject non-canonical encodings.
inline juce::String encodeMixerArchive(const Bytes& bytes){
    if(bytes.empty()||bytes.size()>maxArchivedMixerBytes)return {};
    return juce::MemoryBlock(bytes.data(),bytes.size()).toBase64Encoding();
}
inline std::optional<Bytes> decodeMixerArchive(const juce::String& text){
    if(text.isEmpty()||text.length()>static_cast<int>(maxArchivedMixerBytes*2))return {};
    const auto prefix=text.upToFirstOccurrenceOf(".",false,false);
    if(prefix.isEmpty()||prefix.length()>5||!prefix.containsOnly("0123456789"))return {};
    const int size=prefix.getIntValue();
    if(size<22||size>static_cast<int>(maxArchivedMixerBytes)||prefix!=juce::String(size))return {};
    juce::MemoryBlock b;
    if(!b.fromBase64Encoding(text)||b.getSize()!=static_cast<std::size_t>(size))return {};
    const auto* data=static_cast<const std::uint8_t*>(b.getData());
    Bytes bytes(data,data+b.getSize());
    if(encodeMixerArchive(bytes)!=text)return {};
    const auto inventory=inspect(bytes);
    if(inventory.sourceMixer!=bytes)return {};
    return bytes;
}
}

#pragma once
#include <JuceHeader.h>
#include "BoundedStateEncoding.h"
#include <cstring>
#include <cstdint>
#include <optional>

namespace skellpreset::hostedPreset {
constexpr std::size_t maxBytes=2*1024*1024-1;
inline juce::String fullClassKey(const juce::MemoryBlock& preset){
    return preset.getSize()>=40?"vst3-class:fuid:"+juce::String::fromUTF8(static_cast<const char*>(preset.getData())+8,32):juce::String{};
}
inline std::optional<std::uint32_t> classHash(const juce::String& identity){
    if(!identity.startsWith("vst3-class:fuid:"))return {};
    const auto cid=identity.substring(16);if(cid.length()!=32||!cid.containsOnly("0123456789ABCDEFabcdef"))return {};
    std::uint32_t hash=0;for(int word=0;word<4;++word)hash=hash*31u+static_cast<std::uint32_t>(cid.substring(word*8,word*8+8).getHexValue64());
    return hash; // JUCE 8 getHashForRange(getNormalisedTUID), full FUID still checked on restore
}
inline bool validBundle(const juce::String& name){
    return name.length()>5&&name.length()<=256&&name.endsWithIgnoreCase(".vst3")
        &&!name.containsAnyOf("/\\:*?\"<>|\r\n\t")&&name!=".vst3";
}
// Validate the standard VST3 envelope before passing opaque chunks to the
// installed vendor. No paths, extraction, allocation from untrusted sizes, or
// vendor-specific interpretation. JUCE verifies the full component FUID when
// applying this preset to the selected instance.
inline bool validBytes(const juce::MemoryBlock& bytes){
    const auto size=bytes.getSize();if(size<56||size>maxBytes)return false;
    const auto* p=static_cast<const unsigned char*>(bytes.getData());
    const auto u32=[&](std::size_t at){return juce::ByteOrder::littleEndianInt(p+at);};
    const auto u64=[&](std::size_t at){return juce::ByteOrder::littleEndianInt64(p+at);};
    if(std::memcmp(p,"VST3",4)!=0||u32(4)!=1)return false;
    bool nonzero=false;
    for(std::size_t i=8;i<40;++i){const auto c=p[i];if(!((c>='0'&&c<='9')||(c>='A'&&c<='F')))return false;nonzero|=c!='0';}
    if(!nonzero)return false;
    const auto list=u64(40);if(list<48||list>size-8||std::memcmp(p+list,"List",4)!=0)return false;
    const auto count=u32(static_cast<std::size_t>(list)+4);
    if(count==0||count>128||static_cast<std::uint64_t>(count)*20!=size-list-8)return false;
    bool component=false;
    for(std::uint32_t i=0;i<count;++i){const auto at=static_cast<std::size_t>(list)+8+20*i;
        const auto offset=u64(at+4),length=u64(at+12);
        if(offset<48||offset>list||length>list-offset)return false;
        if(std::memcmp(p+at,"Comp",4)==0){if(component)return false;component=true;}
        for(std::uint32_t j=0;j<i;++j){const auto previous=static_cast<std::size_t>(list)+8+20*j;
            if(std::memcmp(p+at,p+previous,4)==0)return false;
            const auto begin=u64(previous+4),end=begin+u64(previous+12);
            if(length&&offset<end&&begin<offset+length)return false;
        }
    }
    return component;
}
inline std::optional<juce::MemoryBlock> decode(const juce::String& text){
    if(!stateEncoding::declaredSize(text.toRawUTF8(),56,maxBytes))return {};
    juce::MemoryBlock bytes;
    if(!bytes.fromBase64Encoding(text)||bytes.toBase64Encoding()!=text||!validBytes(bytes))return {};
    return bytes;
}
inline bool valid(const juce::String& bundle,const juce::String& identity,const juce::String& state){
    const auto preset=decode(state);
    return validBundle(bundle)&&identity.startsWith("vst3-class:")&&identity.length()<=512
        &&!identity.containsAnyOf("\r\n\t")&&preset.has_value()
        &&(!identity.startsWith("vst3-class:fuid:")||(classHash(identity).has_value()&&fullClassKey(*preset)==identity));
}
}

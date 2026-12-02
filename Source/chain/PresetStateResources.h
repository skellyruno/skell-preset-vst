#pragma once
#include "PresetPackage.h"
#include <juce_cryptography/juce_cryptography.h>
#include <vector>
#include <cmath>
#include <cstring>

namespace skellpreset::package::resources {
constexpr int maxMemberBytes=3*1024*1024;
constexpr juce::int64 maxTotalBytes=48ll*1024*1024;
constexpr int maxEntries=slotCount*5+2;
struct Member{juce::String file,text;};
inline juce::String name(int slot,const char* field){return "states/"+(slot<0?juce::String("source"):juce::String(slot))+"."+field+".utf8";}

template<class Operation>juce::Result visit(juce::var& root,Operation&& operation){
    auto* object=root.getDynamicObject();if(!object)return juce::Result::fail("Invalid preset metadata");
    if(auto status=operation(*object,-1,"originalFlMixer");status.failed())return status;
    const auto chain=root.getProperty("chain",{});auto* slots=chain.getArray();
    if(!slots||slots->size()>slotCount)return juce::Result::fail("Invalid chain for state resources");
    for(auto& item:*slots){auto* slot=item.getDynamicObject();if(!slot)return juce::Result::fail("Invalid state resource slot");
        const auto id=slot->getProperty("slotId");if(!id.isInt()&&!id.isInt64()&&!id.isDouble())return juce::Result::fail("Invalid state resource slot ID");
        const auto physical=static_cast<double>(id);if(!std::isfinite(physical)||physical<0||physical>=slotCount||physical!=std::floor(physical))return juce::Result::fail("Invalid state resource slot ID");
        for(const auto* field:{"originalFLState","nativeFlState","nativeMatchState","nativeDelayState","hostState"})
            if(auto status=operation(*slot,static_cast<int>(physical),field);status.failed())return status;
    }
    return juce::Result::ok();
}

inline juce::Result encode(juce::var& root,std::vector<Member>& members){
    juce::int64 total=0;
    const auto result=visit(root,[&](juce::DynamicObject& object,int slot,const char* field){
        if(!object.hasProperty(field))return juce::Result::ok();
        const auto value=object.getProperty(field);if(!value.isString())return juce::Result::fail("Invalid opaque state encoding");
        const auto text=value.toString();const auto bytes=text.getNumBytesAsUTF8();
        if(bytes==0)return juce::Result::ok();
        total+=bytes;if(bytes>maxMemberBytes||total>maxTotalBytes)return juce::Result::fail("Preset state resource budget exceeded");
        auto* reference=new juce::DynamicObject;
        const auto file=name(slot,field);reference->setProperty("file",file);reference->setProperty("bytes",static_cast<int>(bytes));
        reference->setProperty("sha256",juce::SHA256(text.toRawUTF8(),bytes).toHexString());
        members.push_back({file,text});
        object.removeProperty(field);object.setProperty(juce::String(field)+"Resource",juce::var(reference));
        return juce::Result::ok();
    });
    if(result.wasOk())root.getDynamicObject()->setProperty("schemaVersion",resourceSchemaVersion);
    return result;
}

inline juce::Result decode(juce::var& root,juce::ZipFile& archive,int metadata){
    std::vector<bool> used(static_cast<size_t>(archive.getNumEntries()));used[static_cast<size_t>(metadata)]=true;
    const auto version=root.getProperty("schemaVersion",{});
    const bool extended=(version.isInt()||version.isInt64())&&static_cast<juce::int64>(version)==resourceSchemaVersion;
    const auto result=visit(root,[&](juce::DynamicObject& object,int slot,const char* field){
        const juce::Identifier key(juce::String(field)+"Resource");
        if(!object.hasProperty(key))return juce::Result::ok();
        if(!extended||object.hasProperty(field))return juce::Result::fail("Conflicting or unsupported state resource");
        const auto reference=object.getProperty(key);auto* info=reference.getDynamicObject();
        if(!info||info->getProperties().size()!=3)return juce::Result::fail("Invalid state resource reference");
        const auto file=info->getProperty("file"),size=info->getProperty("bytes"),hash=info->getProperty("sha256");
        if(!file.isString()||file.toString()!=name(slot,field)||(!size.isInt()&&!size.isInt64())||!hash.isString())return juce::Result::fail("Invalid state resource identity");
        const auto bytes=static_cast<juce::int64>(size);const auto expected=hash.toString();
        if(bytes<1||bytes>maxMemberBytes||expected.length()!=64||!expected.containsOnly("0123456789abcdef"))return juce::Result::fail("Invalid state resource bounds or digest");
        const int index=archive.getIndexOfFileName(file.toString(),false);
        if(index<0||used[static_cast<size_t>(index)]||archive.getEntry(index)->uncompressedSize!=bytes)return juce::Result::fail("Missing, duplicate or truncated state resource");
        std::unique_ptr<juce::InputStream> stream(archive.createStreamForEntry(index));if(!stream)return juce::Result::fail("Corrupted state resource");
        juce::MemoryBlock data;stream->readIntoMemoryBlock(data,static_cast<size_t>(bytes)+1);
        if(data.getSize()!=static_cast<size_t>(bytes)||juce::SHA256(data).toHexString()!=expected)return juce::Result::fail("State resource integrity check failed");
        const auto text=juce::String::fromUTF8(static_cast<const char*>(data.getData()),static_cast<int>(data.getSize()));
        if(text.getNumBytesAsUTF8()!=data.getSize()||std::memcmp(text.toRawUTF8(),data.getData(),data.getSize())!=0)return juce::Result::fail("Invalid state resource text encoding");
        used[static_cast<size_t>(index)]=true;object.removeProperty(key);object.setProperty(field,text);
        return juce::Result::ok();
    });
    if(result.failed())return result;
    for(bool referenced:used)if(!referenced)return juce::Result::fail("Unreferenced preset archive member");
    return juce::Result::ok();
}
}

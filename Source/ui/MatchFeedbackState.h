#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
namespace skellpreset::matchFeedback {
constexpr size_t slots=16;
using SlotMask=std::array<bool,slots>;
// Match validates sound state; resizing, theme, dock and graph presentation
// must not discard a valid result. Full snapshots remain intact for Undo.
inline bool equivalentSound(const juce::XmlElement& a,const juce::XmlElement& b){
    juce::XmlElement left(a),right(b);
    for(const auto* name:{"uiScale","uiTheme","uiRackOnRight","uiPreviousMode","effectPresentation"}){left.removeAttribute(name);right.removeAttribute(name);}
    return left.isEquivalentTo(&right,true);
}
inline int slotOf(const juce::String& id){
    if(!id.startsWithChar('s'))return -1;const int split=id.indexOfChar('_');if(split<2)return -1;
    const auto digits=id.substring(1,split);if(digits.length()>2||!digits.containsOnly("0123456789"))return -1;
    const int n=digits.getIntValue();return n>=1&&n<=static_cast<int>(slots)?n-1:-1;
}
inline std::uint64_t entryHash(const juce::String& key,const juce::String& value){
    std::uint64_t hash=14695981039346656037ull;
    const auto fold=[&](const juce::String& s){for(const auto* p=reinterpret_cast<const unsigned char*>(s.toRawUTF8());*p;++p){hash^=*p;hash*=1099511628211ull;}};
    fold(key);hash^=255u;hash*=1099511628211ull;fold(value);return hash;
}
struct SlotState {std::array<std::uint64_t,slots> hash{};std::array<unsigned,slots> entries{};std::array<int,slots> position{},type{};};
inline SlotState describe(const juce::XmlElement& root){
    SlotState state;state.position.fill(-1);state.type.fill(-1);
    const auto visit=[&](auto&& self,const juce::XmlElement& node)->void{
        const auto id=node.getStringAttribute("id");const int parameterSlot=slotOf(id);
        if(parameterSlot>=0&&id.endsWith("_type"))state.type[static_cast<size_t>(parameterSlot)]=node.getIntAttribute("value",-1);
        for(int i=0;i<node.getNumAttributes();++i){const auto name=node.getAttributeName(i),value=node.getAttributeValue(i);const int propertySlot=slotOf(name);
            if(propertySlot>=0){const auto s=static_cast<size_t>(propertySlot);state.hash[s]^=entryHash(name,value);++state.entries[s];}
            if(parameterSlot>=0&&name!="id"){const auto s=static_cast<size_t>(parameterSlot);state.hash[s]^=entryHash(id+"/"+name,value);++state.entries[s];}
        }
        for(auto* child=node.getFirstChildElement();child;child=child->getNextElement())self(self,*child);
    };visit(visit,root);
    const auto order=juce::StringArray::fromTokens(root.getStringAttribute("slotOrder"),",","");
    for(int row=0;row<juce::jmin(static_cast<int>(slots),order.size());++row){const auto token=order[row].trim();if(token.isNotEmpty()&&token.containsOnly("0123456789")){const int s=token.getIntValue();if(s>=0&&s<static_cast<int>(slots))state.position[static_cast<size_t>(s)]=row;}}
    return state;
}
inline SlotMask changedSlots(const juce::XmlElement& before,const juce::XmlElement& after){
    const auto a=describe(before),b=describe(after);SlotMask changed{};
    // Resetting unused parameters in two empty slots is not a changed effect.
    for(size_t s=0;s<slots;++s)changed[s]=!(a.type[s]==0&&b.type[s]==0)&&(a.hash[s]!=b.hash[s]||a.entries[s]!=b.entries[s]||a.position[s]!=b.position[s]);return changed;
}
}

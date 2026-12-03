#pragma once
#include <JuceHeader.h>
#include "../chain/FlMixerInventory.h"
#include "NativeHostPaths.h"
namespace skellpreset::flimport {
inline Bytes installedSoundgoodizerBank(int index){
    if(index<0||index>3)return {};
   #if JUCE_WINDOWS
    const auto imageLine=juce::File::getSpecialLocation(juce::File::globalApplicationsDirectory).getChildFile("Image-Line");
    auto roots=imageLine.findChildFiles(juce::File::findDirectories,false,"FL Studio*");
    for(const auto& effect:skellpreset::nativecatalog::installedEffects())if(skellpreset::nativecatalog::displayPath(effect.name)=="Soundgoodizer")roots.addIfNotAlreadyThere(juce::File(skellpreset::nativecatalog::displayPath(effect.root)));
    roots.sort();
    // Studio's explicit factory root supports non-default FL installations.
    // This is a local environment choice, never a path from a preset.
    const auto custom=juce::SystemStats::getEnvironmentVariable("OPENSTUDIO_FACTORY",{});
    if(custom.isNotEmpty()&&juce::File::isAbsolutePath(custom)){
        const juce::File root(custom);
        if(root.getChildFile("Plugins/Fruity").isDirectory())roots.addIfNotAlreadyThere(root);
    }
    for(int i=roots.size();--i>=0;){
        const auto file=roots[i].getChildFile("Plugins/Fruity/Effects/Soundgoodizer/Data/Presets/"+juce::String::charToString(static_cast<juce::juce_wchar>('a'+index))+".dat");
        juce::FileInputStream stream(file);const auto length=stream.getTotalLength();
        if(!stream.openedOk()||length<1||length>65536)continue;
        Bytes bank(static_cast<std::size_t>(length));
        if(stream.read(bank.data(),static_cast<int>(length))==length&&stream.isExhausted())return bank;
    }
   #endif
    return {};
}
}

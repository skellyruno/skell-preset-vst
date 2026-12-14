#pragma once
#include <JuceHeader.h>
#include "NativeEffectCatalog.h"
namespace skellpreset::nativecatalog {
inline fs::path pathOf(const juce::String& s){
   #if JUCE_WINDOWS
    return fs::path(s.toWideCharPointer());
   #else
    return fs::u8path(s.toRawUTF8());
   #endif
}
inline juce::String displayPath(const fs::path& p){
   #if JUCE_WINDOWS
    return juce::String(p.wstring().c_str());
   #else
    return juce::String::fromUTF8(p.u8string().c_str());
   #endif
}
inline std::vector<Effect> installedEffects(){
    const auto preferred=pathOf(juce::SystemStats::getEnvironmentVariable("OPENSTUDIO_FACTORY",{}));
    const auto program=pathOf(juce::SystemStats::getEnvironmentVariable("ProgramFiles","C:\\Program Files"));
    auto roots=installations(preferred,program);
    // Custom roots are machine-local preferences, never executable paths from
    // a DAW project or portable preset. Folder selection is an explicit action.
    const auto settings=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Skell/NativeBridge/installations.txt");
    if(settings.getSize()>0&&settings.getSize()<32768){
        juce::StringArray lines;lines.addLines(settings.loadFileAsString());
        for(const auto& line:lines){const auto root=nativecatalog::canonical(pathOf(line));
            if(!root.empty()&&directory(effectsDirectory(root))&&std::find(roots.begin(),roots.end(),root)==roots.end())roots.push_back(root);
        }
    }
    std::vector<Effect> found;
    for(const auto& root:roots){auto list=scan(root);found.insert(found.end(),list.begin(),list.end());}
    return found;
}
inline bool addInstallation(const juce::File& folder){
    const auto root=nativecatalog::canonical(pathOf(folder.getFullPathName()));if(root.empty()||!directory(effectsDirectory(root)))return false;
    const auto settings=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Skell/NativeBridge/installations.txt");
    juce::StringArray lines;if(settings.getSize()<32768)lines.addLines(settings.loadFileAsString());
    lines.removeEmptyStrings();lines.addIfNotAlreadyThere(displayPath(root));
    if(lines.size()>32)return false;
    return settings.getParentDirectory().createDirectory().wasOk()&&settings.replaceWithText(lines.joinIntoString("\n"));
}
}

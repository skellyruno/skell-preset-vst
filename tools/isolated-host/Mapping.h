#pragma once
#include "../../Source/host/IsolatedAudioTransport.h"
#include <JuceHeader.h>
#include <windows.h>
#include <new>
namespace trial {
using namespace skellpreset::isolated;
class Mapping {
    HANDLE handle=nullptr;
public:
    Shared* shared=nullptr;
    Mapping()=default;
    Mapping(const Mapping&)=delete;
    Mapping& operator=(const Mapping&)=delete;
    ~Mapping(){if(shared)UnmapViewOfFile(shared);if(handle)CloseHandle(handle);}
    bool create(const juce::String& name,std::uint32_t rate){
        if(handle)return false;
        handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,static_cast<DWORD>(sizeof(Shared)),name.toWideCharPointer());
        if(!handle||GetLastError()==ERROR_ALREADY_EXISTS)return false;
        auto* address=MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared));
        if(!address)return false;
        shared=new(address) Shared{};
        shared->sampleRate=rate;shared->parentPid=GetCurrentProcessId();
        return true;
    }
    bool open(const juce::String& name){
        if(handle||!name.startsWith("Local\\SkellTrial-"))return false;
        handle=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.toWideCharPointer());
        if(!handle)return false;
        shared=static_cast<Shared*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
        return shared&&shared->signature==magic&&shared->protocol==version&&shared->sampleRate>=8000&&shared->sampleRate<=192000;
    }
};
inline juce::File helperFolder(){
    const auto explicitRoot=juce::SystemStats::getEnvironmentVariable("SKELL_NATIVE_BRIDGE_DIR",{});
    if(explicitRoot.isNotEmpty()&&juce::File::isAbsolutePath(explicitRoot))return juce::File(explicitRoot);
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Skell/NativeBridge");
}
}

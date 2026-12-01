#pragma once
#include "IsolatedAudioTransport.h"
#include <JuceHeader.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// Legacy Windows/RPC keywords must not rewrite the plugin's C++ identifiers.
#ifdef small
#undef small
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include <new>
#include <string>
namespace skellpreset::isolated {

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
// Each worker belongs to a job whose last handle kills its process tree.
// Fail closed if the DAW's job policy prohibits nested jobs.
class WorkerProcess {
    HANDLE job=nullptr,process=nullptr;
    static std::wstring quote(const juce::String& value){
        std::wstring out=L"\"";unsigned slashes=0;
        for(const auto* c=value.toWideCharPointer();*c;++c){
            if(*c==L'\\'){++slashes;continue;}
            if(*c==L'"')out.append(2*slashes+1,L'\\');
            else out.append(slashes,L'\\');
            slashes=0;out.push_back(*c);
        }
        out.append(2*slashes,L'\\');out.push_back(L'"');return out;
    }
public:
    ~WorkerProcess(){if(job)CloseHandle(job);if(process)CloseHandle(process);}
    WorkerProcess()=default;
    WorkerProcess(const WorkerProcess&)=delete;WorkerProcess& operator=(const WorkerProcess&)=delete;
    bool start(const juce::File& exe,const juce::String& key,const juce::File& path){
        if(job||process)return false;
        job=CreateJobObjectW(nullptr,nullptr);if(!job)return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return false;
        std::wstring command=quote(exe.getFullPathName())+L" "+quote(key)+L" "+quote(path.getFullPathName());
        STARTUPINFOW info{};info.cb=sizeof(info);PROCESS_INFORMATION child{};
        if(!CreateProcessW(exe.getFullPathName().toWideCharPointer(),command.data(),nullptr,nullptr,FALSE,
             CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&info,&child))return false;
        process=child.hProcess;
        const bool assigned=AssignProcessToJobObject(job,process)!=FALSE;
        const bool resumed=assigned&&ResumeThread(child.hThread)!=static_cast<DWORD>(-1);
        CloseHandle(child.hThread);
        if(!resumed){TerminateProcess(process,3);return false;}
        return true;
    }
    bool isRunning()const noexcept{return process&&WaitForSingleObject(process,0)==WAIT_TIMEOUT;}
    DWORD processId()const noexcept{return process?GetProcessId(process):0;}
    bool waitForProcessToFinish(int ms)const noexcept{return !process||WaitForSingleObject(process,static_cast<DWORD>(ms))==WAIT_OBJECT_0;}
    bool kill()noexcept{return job&&TerminateJobObject(job,3)!=FALSE;}
};
inline juce::File helperFolder(){
    const auto module=juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    // For VST3 this location is supplied by the processor's module locator;
    // this fallback is used by the standalone trial and owned test executables.
    const auto adjacent=module.getSiblingFile("SkellNativeWorkers");
    if(adjacent.getChildFile("skell-preset-native-worker.exe").existsAsFile())return adjacent;
    const auto explicitRoot=juce::SystemStats::getEnvironmentVariable("SKELL_NATIVE_BRIDGE_DIR",{});
    if(explicitRoot.isNotEmpty()&&juce::File::isAbsolutePath(explicitRoot))return juce::File(explicitRoot);
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Skell/NativeBridge");
}
}

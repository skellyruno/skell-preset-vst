#pragma once
#include <JuceHeader.h>
#include "IsolatedAudioTransport.h"
#include "NativeHostPaths.h"
#include "../chain/BoundedStateEncoding.h"
#include <cstddef>
#include <memory>
namespace juce {class Component;}
namespace skellpreset::host {
struct OriginalFLState {juce::String identity,installation,payload;};
// Win32 mapping, job handles and process APIs are private to the implementation.
// Audio leases use fixed in-place storage; they never allocate or lock.
class HostedNativeFL {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    HostedNativeFL();~HostedNativeFL();
    HostedNativeFL(const HostedNativeFL&)=delete;HostedNativeFL& operator=(const HostedNativeFL&)=delete;
    static std::optional<juce::MemoryBlock> decodePayload(const juce::String& text){
        const auto utf8=text.toStdString();
        if(!skellpreset::stateEncoding::declaredSize(utf8,1,isolated::maxStateBytes))return {};
        juce::MemoryBlock bytes;
        if(!bytes.fromBase64Encoding(text)||bytes.toBase64Encoding()!=text)return {};
        return bytes;
    }
    static bool validIdentity(const juce::String& id){return id.isNotEmpty()&&id.length()<=128&&!id.containsAnyOf("/\\:\r\n\t")&&id!="."&&id!="..";}
    static bool valid(const OriginalFLState& s){
        return validIdentity(s.identity)&&s.installation.length()<=256&&
            (s.payload.isEmpty()||decodePayload(s.payload).has_value());
    }

    juce::Result load(int,const nativecatalog::Effect&,double,const juce::String& payload={});
    void setBlockSize(int) noexcept;
    juce::Result restore(int,const OriginalFLState&,double);
    void detach(int);void detachAll();void poll(int budget=65536);
    // Non-realtime preparation only: fresh native state, new-rate workers,
    // and bounded readiness before the first offline audio block.
    bool prepareOffline(const std::array<OriginalFLState,16>&,double,int);
    struct CaptureTicket {
        std::array<std::uint64_t,16> generation{},revision{};
    };
    // Message-thread control only. Never wait for a worker here. A response to
    // a save already in flight when requested cannot satisfy this ticket.
    juce::Result beginStateCapture(const std::array<OriginalFLState,16>&,CaptureTicket&);
    juce::Result pollStateCapture(const CaptureTicket&,std::array<OriginalFLState,16>&,bool& ready);
    int consumeLoadEvent(int);int totalLatency();
    OriginalFLState saved(int);juce::String status(int);void openEditor(int);int latency(int);
    unsigned receivedForTest(int);unsigned missedForTest(int);
    bool waitForAudioForTest(int);
    // Message-thread presentation only. The vendor GUI stays in its worker.
    void* editorWindowForUI(int);
    std::unique_ptr<juce::Component> createEditorView(int);
    static juce::File workerExecutable();
    class ReadScope {
        alignas(std::max_align_t) std::array<std::byte,256> storage{};
    public:
        explicit ReadScope(HostedNativeFL&)noexcept;~ReadScope();
        ReadScope(const ReadScope&)=delete;ReadScope& operator=(const ReadScope&)=delete;
        int latency(int)const noexcept;
        bool process(int,float*,float*,int,double,bool,bool)noexcept;
    };
};
}

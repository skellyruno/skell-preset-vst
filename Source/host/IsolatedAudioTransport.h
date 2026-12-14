#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <type_traits>
namespace skellpreset::isolated {
constexpr std::uint32_t magic=0x534b464c,version=6,quantum=512,slots=4,delayFrames=quantum*2,maxPluginLatency=65536-delayFrames;
constexpr std::uint32_t maxStateBytes=2*1024*1024;
// Protocol 6 adds a 2 MiB state mailbox to the negotiated 128–512-frame packets.
// Live packets wake the worker without waiting in the audio callback.
constexpr std::uint32_t playingFlag=1,offlineFlag=2;
enum : std::uint32_t { stateIdle,stateSave,stateSaving,stateSaved,stateRestore,stateRestoring,stateRestored,stateError };
enum : std::uint32_t { vacant,submitted,working,completed };
enum : std::uint32_t { starting,online,failed,stopped };
struct alignas(4) Slot {
    std::atomic<std::uint32_t> state{vacant};
    std::uint32_t sequence=0;
    std::array<float,quantum*2> input{},output{};
};
struct alignas(4) Shared {
    std::uint32_t signature=magic,protocol=version,sampleRate=48000,parentPid=0;
    std::atomic<std::uint32_t> status{starting},latency{0},quit{0},editor{0};
    // Worker increments heartbeat after its dispatch/audio loop. Transport
    // values are individually atomic and may be sampled at packet boundaries.
    std::atomic<std::uint32_t> heartbeat{0},tempoMilli{120000},playing{0};
    std::array<Slot,slots> audio{};
    // One bounded control mailbox. The worker alone calls vendor state APIs.
    // Bytes are accessed only by the owner of the release/acquire command.
    std::atomic<std::uint32_t> stateCommand{stateIdle};
    std::uint32_t stateSize=0;
    std::array<std::uint8_t,maxStateBytes> stateData{};
    std::atomic<std::uint32_t> sdkVersion{0};
    std::uint32_t blockFrames=quantum; // immutable after worker launch
};
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(sizeof(std::atomic<std::uint32_t>)==4 && alignof(std::atomic<std::uint32_t>)==4);
static_assert(std::is_standard_layout<Shared>::value && offsetof(Shared,audio)==44);
static_assert(sizeof(Slot)==8200 && offsetof(Shared,stateCommand)==32844 && sizeof(Shared)==2130012);
// Wrap-safe elapsed time; the caller runs on the message thread.
class WorkerWatchdog {
    std::uint32_t lastBeat=0,lastTime=0;
    bool seen=false;
public:
    bool stalled(std::uint32_t beat,std::uint32_t now,std::uint32_t timeout=3000) noexcept {
        if(!seen||beat!=lastBeat){seen=true;lastBeat=beat;lastTime=now;return false;}
        return std::uint32_t(now-lastTime)>=timeout;
    }
};
inline std::uint32_t tempoMilliBpm(double bpm) noexcept {
    return std::isfinite(bpm)&&bpm>=10.&&bpm<=999.?static_cast<std::uint32_t>(std::round(bpm*1000.)):120000u;
}
// Only the worker touches input/output while its slot is working. The
// producer can reclaim completed stale packets, never submitted/busy ones.
inline bool older(std::uint32_t a,std::uint32_t b) noexcept {
    return a!=b && std::uint32_t(b-a)<0x80000000u;
}
inline Slot* nextWork(Shared& s) noexcept {
    Slot* found=nullptr;
    for(auto& slot:s.audio)
        if(slot.state.load(std::memory_order_acquire)==submitted&&(!found||older(slot.sequence,found->sequence)))found=&slot;
    if(found)found->state.store(working,std::memory_order_release);
    return found;
}
inline void finishWork(Slot& s) noexcept {s.state.store(completed,std::memory_order_release);}
inline bool hasCompleted(const Shared& s,std::uint32_t sequence) noexcept {
    for(const auto& slot:s.audio)if(slot.state.load(std::memory_order_acquire)==completed&&slot.sequence==sequence)return true;
    return false;
}
// Fixed packet size handles arbitrary DAW buffer lengths. At a quantum
// boundary the wet packet is either ready or dropped. Missing/late packets
// use identically delayed dry, not zeros, waits, mutexes or another DSP graph.
class AudioEndpoint {
    std::array<float,quantum*2> input{},wet{};
    std::array<float,(delayFrames+maxPluginLatency)*2> dry{};
    std::uint32_t packet=0,offset=0,head=0,filled=0,latency=0,dryFilled=0,packetFrames=quantum;
    bool validWet=false,attached=false;
    bool smoothing=false;
    float wetBlend=0.f;
public:
    void reset(std::uint32_t pluginLatency,bool smooth=false,std::uint32_t frames=quantum) noexcept {
        packetFrames=std::clamp(frames,128u,quantum);
        packet=offset=head=filled=0;latency=std::min(pluginLatency,maxPluginLatency);
        // Reset the history logically, without clearing a half-MiB ring in
        // the first audio callback when a new worker becomes available.
        validWet=attached=false;dryFilled=missed=0;
        smoothing=smooth;wetBlend=0.f;lastResidualL=lastResidualR=0.f;received=0;
    }
    std::uint32_t totalLatency() const noexcept {return packetFrames*2+latency;}
    std::uint32_t missingPackets() const noexcept {return missed;}
    std::uint32_t receivedPackets()const noexcept{return received;}
    void process(Shared& s,float* l,float* r,std::uint32_t frames) noexcept {
        const auto noWait=[](std::uint32_t){return false;};const auto noSignal=[]{};
        (void)processPackets<false>(s,l,r,frames,noWait,noSignal);
    }
    template<class Notify>
    void processNotified(Shared& s,float* l,float* r,std::uint32_t frames,const Notify& notify) noexcept {
        const auto noWait=[](std::uint32_t){return false;};
        (void)processPackets<false>(s,l,r,frames,noWait,notify);
    }
    // Only an explicitly non-realtime caller may supply a bounded worker
    // wait. Keep identical packet timing/PDC across live and offline modes.
    template<class Await,class Notify>
    bool processOffline(Shared& s,float* l,float* r,std::uint32_t frames,Await&& await,Notify&& notify) noexcept {
        return processPackets<true>(s,l,r,frames,await,notify);
    }
private:
    template<bool Offline,class Await,class Notify>
    bool processPackets(Shared& s,float* l,float* r,std::uint32_t frames,const Await& await,const Notify& notify) noexcept {
        const bool healthy=s.status.load(std::memory_order_acquire)==online&&s.latency.load(std::memory_order_acquire)==latency&&s.blockFrames==packetFrames;
        if constexpr(Offline)if(!healthy)return false;
        for(std::uint32_t n=0;n<frames;++n){
            if(offset==0){
                validWet=false;
                if constexpr(Offline){
                    if(filled>=2&&!hasCompleted(s,packet-2)&&!await(packet-2))return false;
                    if(s.status.load(std::memory_order_acquire)!=online||s.latency.load(std::memory_order_acquire)!=latency)return false;
                }
                if(healthy){
                    for(auto& slot:s.audio){
                        if(slot.state.load(std::memory_order_acquire)!=completed)continue;
                        const auto seq=slot.sequence;
                        if(filled>=2&&seq==packet-2){wet=slot.output;validWet=true;++received;}
                        if(filled>=2&&(seq==packet-2||older(seq,packet-2)))slot.state.store(vacant,std::memory_order_release);
                    }
                    if(filled>=2&&!validWet)++missed;
                }
                if constexpr(Offline)if(filled>=2&&!validWet)return false;
                attached=healthy;
            }
            const float a=std::isfinite(l[n])?l[n]:0.f,b=std::isfinite(r[n])?r[n]:0.f;
            const auto k=offset*2,d=head*2;
            input[k]=a;input[k+1]=b;
            const bool historyReady=dryFilled>=totalLatency();
            const float dl=historyReady?dry[d]:0.f,dr=historyReady?dry[d+1]:0.f;
            if(!historyReady)++dryFilled;
            dry[d]=a;dry[d+1]=b;
            if(++head==totalLatency())head=0;
            const bool useWet=healthy&&attached&&validWet&&std::isfinite(wet[k])&&std::isfinite(wet[k+1]);
            if constexpr(Offline)if(validWet&&!useWet)return false;
            if(smoothing){
                wetBlend=useWet?std::min(1.f,wetBlend+1.f/64.f):std::max(0.f,wetBlend-1.f/64.f);
                // During a lost packet the old wet sample has no matching
                // timestamp. Fade the last wet-to-dry residual, not new dry
                // against an unrelated stale packet.
                if(useWet){lastResidualL=wet[k]-dl;lastResidualR=wet[k+1]-dr;}
                l[n]=dl+lastResidualL*wetBlend;r[n]=dr+lastResidualR*wetBlend;
            }else{l[n]=useWet?wet[k]:dl;r[n]=useWet?wet[k+1]:dr;}
            if(++offset==packetFrames){
                if(healthy&&attached){
                    bool accepted=false;
                    for(auto& slot:s.audio){
                        if(slot.state.load(std::memory_order_acquire)!=vacant)continue;
                        slot.sequence=packet;slot.input=input;
                        slot.state.store(submitted,std::memory_order_release);accepted=true;
                        notify();
                        break;
                    }
                    if(!accepted){if constexpr(Offline)return false;}
                }
                offset=0;++packet;if(filled<2)++filled;
            }
        }
        return true;
    }
    std::uint32_t missed=0;
    std::uint32_t received=0;
    float lastResidualL=0.f,lastResidualR=0.f;
};
}

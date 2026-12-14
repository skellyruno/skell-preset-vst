#pragma once
#include "SkellayEngine.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <algorithm>
#include <limits>

// Raw native delay payloads, owned by a control-thread prepared slot. Published
// engines never allocate or get destroyed inside the audio reader. Keep the
// original bytes (including Delay Bank's non-automatable tap routing fields).
namespace skellpreset::nativeDelay {
constexpr int firstType=50,lastType=52;
constexpr bool isType(int type) noexcept {return type>=firstType&&type<=lastType;}
constexpr skellay::Model model(int type) noexcept {return static_cast<skellay::Model>(type-firstType+2);}
constexpr int type(skellay::Model m) noexcept {return firstType+static_cast<int>(m)-2;}
constexpr int stateBytes(int t) noexcept {return t==50?32:t==51?108:t==52?792:0;}
constexpr int count=16;
inline std::int64_t signedWord(const std::vector<std::uint8_t>& b,std::size_t p) noexcept {
    const std::uint32_t u=std::uint32_t(b[p])|(std::uint32_t(b[p+1])<<8)|(std::uint32_t(b[p+2])<<16)|(std::uint32_t(b[p+3])<<24);
    return u<=0x7fffffffu?std::int64_t(u):std::int64_t(u)-0x100000000ll;
}
inline bool validState(int t,const std::vector<std::uint8_t>& bytes){
    if(!isType(t)||bytes.size()!=static_cast<std::size_t>(stateBytes(t)))return false;
    // Pinned Bank v15 migrates certain legacy controls by multiplying by ten.
    // Reject overflow before calling the shared decoder on untrusted input.
    if(t==52&&signedWord(bytes,0)==15)for(int i=12;i<133;i+=16){
        const auto x=signedWord(bytes,4+4*static_cast<std::size_t>(i));
        if(x<std::numeric_limits<std::int32_t>::min()/10||x>std::numeric_limits<std::int32_t>::max()/10)return false;
    }
    return skellay::validate({model(t),bytes});
}
// Only expose controls supported by the pinned engine without replacing it.
inline bool editableControl(int t,int index) noexcept {
    if(t==50)return index>=0&&index<8&&index!=6;
    if(t==51)return index==0||index==4||index==6||index==7||index==8||index==9||
        index==14||index==16||index==23||index==25;
    return t==52&&index>=0&&index<4; // global Bank controls; preserve every tap field
}
inline bool editRawControl(int t,std::vector<std::uint8_t>& bytes,int index,int value){
    if(!editableControl(t,index)||!validState(t,bytes))return false;
    const auto m=model(t);
    if(value<skellay::liveControlMin(m,index)||value>skellay::liveControlMax(m,index))return false;
    const auto pos=static_cast<std::size_t>((t==50?0:4)+4*index);
    const auto u=static_cast<std::uint32_t>(value);
    for(unsigned i=0;i<4;++i)bytes[pos+i]=static_cast<std::uint8_t>(u>>(8*i));
    return true;
}
inline constexpr std::size_t maxBankStorage=64u*1024u*1024u;
inline std::size_t reservedBankBytes(const std::vector<std::uint8_t>& b,int rate) noexcept {
    const auto levels=static_cast<unsigned>(signedWord(b,532));
    const auto os=std::size_t(rate)<<levels;
    std::size_t total=0;
    for(std::size_t i=0;i<8;++i){const auto o=536+32*i;
        if(b[o+29]&&signedWord(b,o+17)!=0)total+=8*((b[o+31]?13:5)*os/2+(512u<<levels)+5);
    }
    return total;
}
// Bounded retirement: no audio-thread destruction, no unbounded backlog.
class Rack {
    struct Entry {
        int type=0;
        std::unique_ptr<skellay::Engine> engine;
        // Control thread publishes only validated integer words. Audio owns
        // the engine and its applied version; never lock or allocate here.
        std::array<std::atomic<int>,133> pending{};
        std::atomic<unsigned> revision{0};
        unsigned audioRevision=0;
        skellay::LiveControls applied{};
        void init(const skellay::Configuration& c){
            applied=skellay::liveControls(c);
            for(std::size_t i=0;i<pending.size();++i)pending[i].store(applied.values[i],std::memory_order_relaxed);
        }
        bool applyPending() noexcept {
            const auto before=revision.load(std::memory_order_acquire);
            if(before==audioRevision||(before&1u))return true;
            auto next=applied;
            const int n=skellay::liveControlCount(next.model);
            for(int i=0;i<n;++i)next.values[static_cast<std::size_t>(i)]=pending[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
            if(revision.load(std::memory_order_acquire)!=before)return true;
            if(!engine->updateRealtimeControls(next))return false;
            applied=next;audioRevision=before;return true;
        }
    };
    using Entries=std::array<std::unique_ptr<Entry>,count>;
    std::array<std::atomic<Entry*>,count> active{};
    std::array<std::array<std::unique_ptr<Entry>,3>,count> owned{};
    std::atomic<unsigned> readers{0};
    std::mutex lifecycle;
    void reclaimLocked() noexcept {
        if(readers.load(std::memory_order_seq_cst)!=0)return;
        for(std::size_t i=0;i<owned.size();++i){
            auto* keep=active[i].load(std::memory_order_seq_cst);
            for(auto& e:owned[i])if(e.get()!=keep)e.reset();
        }
    }
    // This applies to imported configurations, not all possible automation.
    // Bank storage can be very large for long eight-bank chains at 192 kHz.
    static std::size_t storage(const Entry* e) noexcept {return e?e->engine->delayStorageBytes():0;}
    static std::unique_ptr<Entry> make(int t,const std::vector<std::uint8_t>& bytes,int rate) {
        if(rate<32000||rate>192000||!validState(t,bytes))return {};
        if(t==52&&reservedBankBytes(bytes,rate)>maxBankStorage)return {};
        // Match the processor's accepted 40–260 BPM host range. Chunking is
        // capped at 512 independently of the host's actual block size.
        auto engine=skellay::prepare({model(t),bytes},rate,120.,512,40.);
        if(!engine||engine->delayStorageBytes()>maxBankStorage)return {};
        auto e=std::make_unique<Entry>();e->type=t;e->engine=std::move(engine);e->init({model(t),bytes});return e;
    }
    bool install(Entries next,const std::array<bool,count>& replace){
        std::lock_guard<std::mutex> lock(lifecycle);reclaimLocked();
        std::size_t total=0,retired=0;
        for(std::size_t i=0;i<owned.size();++i){
            auto* current=active[i].load(std::memory_order_seq_cst);
            total+=storage(replace[i]?next[i].get():current);
            for(const auto& e:owned[i])retired+=storage(e.get());
            if(replace[i]&&next[i]&&std::none_of(owned[i].begin(),owned[i].end(),[](const auto& e){return !e;}))return false;
        }
        // Include still-live old bank storage in the transient memory budget.
        std::size_t incoming=0;for(const auto& e:next)incoming+=storage(e.get());
        if(total>maxBankStorage||retired+incoming>2*maxBankStorage)return false;
        for(std::size_t i=0;i<owned.size();++i)if(replace[i]){
            auto* ptr=next[i].get();
            if(ptr){for(auto& e:owned[i])if(!e){e=std::move(next[i]);break;}}
            active[i].store(ptr,std::memory_order_seq_cst);
        }
        reclaimLocked();return true;
    }
public:
    Rack() noexcept {for(auto& p:active)p.store(nullptr,std::memory_order_relaxed);}
    static_assert(std::atomic<Entry*>::is_always_lock_free&&std::atomic<unsigned>::is_always_lock_free&&std::atomic<int>::is_always_lock_free,"Native delay reader must be lock-free");
    struct State {int type=0;std::vector<std::uint8_t> bytes;};
    using States=std::array<State,count>;
    // Caller supplies a complete validated document. Build every engine first,
    // then publish; no partial mutation on failure.
    bool replaceAll(const States& states,int rate){
        Entries next;std::array<bool,count> replace{};replace.fill(true);
        std::size_t reserved=0;
        for(std::size_t i=0;i<states.size();++i)if(isType(states[i].type)){
            next[i]=make(states[i].type,states[i].bytes,rate);
            if(!next[i])return false;
            reserved+=storage(next[i].get());if(reserved>maxBankStorage)return false;
        }
        return install(std::move(next),replace);
    }
    bool replaceOne(int slot,const State& state,int rate){
        if(slot<0||slot>=count)return false;
        Entries next;std::array<bool,count> replace{};const auto k=static_cast<std::size_t>(slot);
        next[k]=make(state.type,state.bytes,rate);if(!next[k])return false;
        replace[k]=true;return install(std::move(next),replace);
    }
    // Single UI/control-thread edit, serialized with installation. No engine
    // replacement or loss of the running delay history.
    bool editControl(int slot,int t,int index,int value){
        if(slot<0||slot>=count||!editableControl(t,index)||
           value<skellay::liveControlMin(model(t),index)||value>skellay::liveControlMax(model(t),index))return false;
        std::lock_guard<std::mutex> lock(lifecycle);
        auto* e=active[static_cast<std::size_t>(slot)].load(std::memory_order_seq_cst);
        if(!e||e->type!=t)return false;
        auto& word=e->pending[static_cast<std::size_t>(index)];
        if(word.load(std::memory_order_relaxed)==value)return true;
        e->revision.fetch_add(1,std::memory_order_acq_rel);
        word.store(value,std::memory_order_relaxed);
        e->revision.fetch_add(1,std::memory_order_release);
        return true;
    }
    // Invalidating a published pointer does not free it; safe from state
    // recall paths. Reclamation is done by the message thread / prepare.
    void invalidate(int slot) noexcept {if(slot>=0&&slot<count)active[static_cast<std::size_t>(slot)].store(nullptr,std::memory_order_seq_cst);}
    void invalidateAll() noexcept {for(auto& p:active)p.store(nullptr,std::memory_order_seq_cst);}
    void reclaim(){std::lock_guard<std::mutex> lock(lifecycle);reclaimLocked();}
    bool ready(int slot)const noexcept {return slot>=0&&slot<count&&active[static_cast<std::size_t>(slot)].load(std::memory_order_seq_cst)!=nullptr;}
    class ReadScope {
        Rack& rack;std::array<Entry*,count> entries{};
    public:
        explicit ReadScope(Rack& r)noexcept:rack(r){rack.readers.fetch_add(1,std::memory_order_seq_cst);for(std::size_t i=0;i<entries.size();++i)entries[i]=rack.active[i].load(std::memory_order_seq_cst);}
        ~ReadScope(){rack.readers.fetch_sub(1,std::memory_order_seq_cst);}
        ReadScope(const ReadScope&)=delete;ReadScope& operator=(const ReadScope&)=delete;
        // Only write to the caller's scratch buffer. On failure it can pass
        // the original dry input instead of a partially modified output.
        bool process(int slot,int t,float* l,float* r,int n,double bpm) noexcept {
            if(slot<0||slot>=count||n<0||!l||!r||l==r)return false;
            auto* e=entries[static_cast<std::size_t>(slot)];if(!e||e->type!=t)return false;
            if(!e->applyPending())return false;
            e->engine->updateTempo(bpm);
            for(int offset=0;offset<n;offset+=512)if(!e->engine->process(l+offset,r+offset,std::min(512,n-offset)))return false;
            return true;
        }
    };
};
}

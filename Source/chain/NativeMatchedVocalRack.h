#pragma once
#include "NativeMatchedVocalDSP.h"
#include <array>
#include <atomic>
#include <mutex>
#include <optional>

namespace skellpreset::nativeMatch {
constexpr int firstType=59,lastType=59,slotCount=16;
constexpr bool isType(int t) noexcept {return t>=firstType&&t<=lastType;}
constexpr Kind kind(int t) noexcept {return static_cast<Kind>(t-firstType);}
// Prepared engines have one audio owner. Readers retain retired instances;
// construction, replacement and reclamation stay on the control thread.
class Rack {
    struct Entry {Kind kind;std::unique_ptr<Engine> engine;};
    using Entries=std::array<std::unique_ptr<Entry>,slotCount>;
    std::array<std::atomic<Entry*>,slotCount> active{};
    std::array<std::array<std::unique_ptr<Entry>,3>,slotCount> owned{};
    std::atomic<unsigned> readers{0};
    std::mutex lifecycle;
    struct Prepared {
        Entries next;
        int only=-1;
        std::unique_lock<std::mutex> lock;
        Prepared(Entries entries,std::mutex& mutex,int slot):next(std::move(entries)),only(slot),lock(mutex){}
    };
    void reclaimLocked() noexcept {
        if(readers.load(std::memory_order_seq_cst))return;
        for(std::size_t i=0;i<owned.size();++i){
            auto* keep=active[i].load(std::memory_order_seq_cst);
            for(auto& e:owned[i])if(e.get()!=keep)e.reset();
        }
    }
public:
    using States=std::array<std::optional<State>,slotCount>;
    static_assert(std::atomic<Entry*>::is_always_lock_free&&std::atomic<unsigned>::is_always_lock_free,"Matched vocal reader must be lock-free");
    Rack() noexcept {for(auto& p:active)p.store(nullptr,std::memory_order_relaxed);}
    // Prepare first. Exhausted retirement capacity leaves every active slot intact.
    std::unique_ptr<Prepared> stage(const States& states,double rate,int block,std::string& error,int only=-1,int latencyBudget=65536){
        if(latencyBudget<0||latencyBudget>65536){error="Invalid native FL PDC budget.";return {};}
        Entries next;
        for(std::size_t i=0;i<states.size();++i)if((only<0||static_cast<int>(i)==only)&&states[i]){
            auto engine=prepare(*states[i],rate,block,error);if(!engine)return {};
            next[i]=std::make_unique<Entry>(Entry{states[i]->kind,std::move(engine)});
        }
        auto staged=std::make_unique<Prepared>(std::move(next),lifecycle,only);reclaimLocked();
        int latency=0;
        for(std::size_t i=0;i<staged->next.size();++i){
            const auto* e=only<0||static_cast<int>(i)==only?staged->next[i].get():active[i].load(std::memory_order_seq_cst);
            if(e)latency+=e->engine->latency();
        }
        if(latency>latencyBudget){error="Matched vocal rack exceeds the PDC budget.";return {};}
        for(std::size_t i=0;i<staged->next.size();++i)if(staged->next[i]){
            bool free=false;for(const auto& e:owned[i])free|=!e;
            if(!free){error="Matched vocal replacement is still in use; retry after processing.";return {};}
        }
        return staged;
    }
    void publish(std::unique_ptr<Prepared> staged) noexcept {
        auto& next=staged->next;
        for(std::size_t i=0;i<next.size();++i){
            if(staged->only>=0&&static_cast<int>(i)!=staged->only)continue;
            auto* ptr=next[i].get();
            if(ptr)for(auto& e:owned[i])if(!e){e=std::move(next[i]);break;}
            active[i].store(ptr,std::memory_order_seq_cst);
        }
        reclaimLocked();
    }
    bool replaceAll(const States& states,double rate,int block,std::string& error){
        auto staged=stage(states,rate,block,error);if(!staged)return false;
        publish(std::move(staged));return true;
    }
    bool replaceOne(int slot,const State& state,double rate,int block,std::string& error,int latencyBudget=65536){
        if(slot<0||slot>=slotCount){error="Invalid native FL slot.";return false;}
        States wanted{};wanted[static_cast<std::size_t>(slot)]=state;
        auto staged=stage(wanted,rate,block,error,slot,latencyBudget);if(!staged)return false;
        publish(std::move(staged));return true;
    }
    void invalidate(int slot) noexcept {if(slot>=0&&slot<slotCount)active[static_cast<std::size_t>(slot)].store(nullptr,std::memory_order_seq_cst);}
    void invalidateAll() noexcept {for(auto& p:active)p.store(nullptr,std::memory_order_seq_cst);}
    void reclaim(){std::lock_guard<std::mutex> lock(lifecycle);reclaimLocked();}
    class ReadScope {
        Rack& rack;std::array<Entry*,slotCount> entries{};
    public:
        explicit ReadScope(Rack& r) noexcept:rack(r){rack.readers.fetch_add(1,std::memory_order_seq_cst);for(std::size_t i=0;i<entries.size();++i)entries[i]=rack.active[i].load(std::memory_order_seq_cst);}
        ~ReadScope(){rack.readers.fetch_sub(1,std::memory_order_seq_cst);}
        ReadScope(const ReadScope&)=delete;ReadScope& operator=(const ReadScope&)=delete;
        int latency(int slot,int type) const noexcept {
            if(slot<0||slot>=slotCount||!isType(type))return 0;
            const auto* e=entries[static_cast<std::size_t>(slot)];
            return e&&e->kind==kind(type)?e->engine->latency():0;
        }
        bool ready(int slot,int type)const noexcept {
            return slot>=0&&slot<slotCount&&isType(type)&&entries[static_cast<std::size_t>(slot)]&&entries[static_cast<std::size_t>(slot)]->kind==kind(type);
        }
        bool process(int slot,int type,float* l,float* r,int frames,double bpm,const float* controls=nullptr) noexcept {
            if(!ready(slot,type)||!l||!r||l==r||frames<0)return false;
            entries[static_cast<std::size_t>(slot)]->engine->process(l,r,frames,bpm,controls);return true;
        }
    };
    int latency(int slot,int type) {ReadScope read(*this);return read.latency(slot,type);}
    bool ready(int slot,int type) {ReadScope read(*this);return read.ready(slot,type);}
};
}

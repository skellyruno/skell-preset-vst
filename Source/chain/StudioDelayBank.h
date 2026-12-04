#pragma once
#include "StudioDelayDSP.h"
#include <array>
#include <cstddef>
#include <vector>

namespace skellpreset::studio {
// Non-realtime preparation, audio-thread-only binding. A slot owns its
// history until the next prepare, even when it temporarily selects another
// effect. No recycling of suspended tails, locks, clears or allocations in
// acquire(). Full reservation is required for unrestricted type automation.
template<std::size_t Slots>
class StudioDelayBank final {
public:
    void prepare(double rate,std::size_t reservation=Slots) {
        // Never call concurrently with acquire. Reuse same-geometry storage;
        // on a geometry change, release old histories BEFORE allocating new
        // ones to avoid a transient double-bank peak and retained capacity.
        const auto count=std::min(reservation,Slots);
        const double effectiveRate=std::clamp(std::isfinite(rate)&&rate>0.
            ?rate:48000.,8000.,384000.);
        binding.fill(Slots);
        used=0;
        if(count!=engines.size() || effectiveRate!=preparedRate){
            std::vector<StereoDelay>().swap(engines);
            engines.resize(count);
        }
        for(auto& engine:engines)engine.prepare(effectiveRate);
        preparedRate=effectiveRate;
    }
    StereoDelay* acquire(std::size_t slot) noexcept {
        if(slot>=Slots)return nullptr;
        auto& ix=binding[slot];
        if(ix==Slots){
            if(used>=engines.size())return nullptr;
            ix=used++;
        }
        return &engines[ix];
    }
    std::size_t reserved() const noexcept {return engines.size();}
    std::size_t bound() const noexcept {return used;}
    std::size_t storageBytes() const noexcept {
        std::size_t bytes=engines.capacity()*sizeof(StereoDelay);
        for(const auto& engine:engines)bytes+=engine.storageBytes();
        return bytes;
    }
private:
    std::vector<StereoDelay> engines;
    std::array<std::size_t,Slots> binding=[] {std::array<std::size_t,Slots> a{};a.fill(Slots);return a;}();
    std::size_t used=0;
    double preparedRate=0.;
};
} // namespace skellpreset::studio

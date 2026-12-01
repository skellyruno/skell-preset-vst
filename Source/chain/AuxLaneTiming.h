#pragma once
#include <array>
#include <cstddef>

namespace skellpreset::dsp {
// A lane may fork from the current main-chain timeline, or from post-MIC (legacy).
// Its return remains at the final summing junction. Every nonempty lane starts once.
template<std::size_t AuxCount>
struct AuxLaneTiming {
    std::array<int,AuxCount+1> latency{};
    std::array<bool,AuxCount> started{};
    int addStage(std::size_t lane,int stageLatency,bool tapMain) noexcept {
        if(lane>AuxCount)return 0;
        if(lane>0&&!started[lane-1]) {
            started[lane-1]=true;
            if(tapMain)latency[lane]=latency[0];
        }
        const int preceding=latency[lane];
        latency[lane]+=stageLatency;
        return preceding;
    }
};
}

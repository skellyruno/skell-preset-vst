#pragma once
#include <array>
#include <cstddef>

namespace skellpreset::dsp {
// A lane may fork from the current main-chain timeline, or from post-MIC (legacy).
// Every nonempty lane starts once. Inline returns join at their last assigned stage.
template<std::size_t AuxCount>
struct AuxLaneTiming {
    std::array<int,AuxCount+1> latency{};
    std::array<bool,AuxCount> started{};
    std::array<int,2> joinLane(std::size_t lane) noexcept {
        if(lane==0||lane>AuxCount||!started[lane-1])return {};
        const int joined=latency[0]>latency[lane]?latency[0]:latency[lane];
        const std::array<int,2> delays{joined-latency[0],joined-latency[lane]};
        latency[0]=joined;
        return delays;
    }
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
// An earlier completed pre-return rack can key a target only when its
// timeline is not later than the target's. Never introduce a feedback loop
// or silently read stale samples when a source has moved behind the target.
inline int rackKeyDelay(bool completed,int sourceLatency,int targetLatency) noexcept {
    return completed&&sourceLatency>=0&&targetLatency>=sourceLatency?targetLatency-sourceLatency:-1;
}
}

#pragma once
#include <array>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <vector>

namespace skellpreset::dsp {
constexpr int legacyAuxCount=3,expandedAuxCount=6;
// Keep existing four-choice host parameters at their exact old normalization.
inline int rackChoice(int legacy,int extra) noexcept {
    return extra>0&&extra<=legacyAuxCount?legacyAuxCount+extra:std::clamp(legacy,0,legacyAuxCount);
}
inline std::array<int,2> splitRackChoice(int lane) noexcept {
    lane=std::clamp(lane,0,expandedAuxCount);
    return {lane<=legacyAuxCount?lane:0,lane>legacyAuxCount?lane-legacyAuxCount:0};
}
// Relocate a whole rack as a contiguous group without changing stable slot IDs,
// internal order, other racks' relative order, or the inactive tail.
template<std::size_t N>
bool placeRack(std::array<int,N>& order,const std::array<int,N>& lanes,int count,int lane,int before) noexcept {
    if(count<1||count>static_cast<int>(N)||lane<1||lane>expandedAuxCount||
       before< -1||before>=static_cast<int>(N))return false;
    std::array<int,N> group{},rest{},next=order;
    int members=0,others=0,anchor=-1;
    std::array<bool,N> seen{};
    for(int i=0;i<count;++i){
        const int id=order[static_cast<std::size_t>(i)];
        if(id<0||id>=static_cast<int>(N)||seen[static_cast<std::size_t>(id)])return false;
        seen[static_cast<std::size_t>(id)]=true;
        if(lanes[static_cast<std::size_t>(id)]==lane)group[static_cast<std::size_t>(members++)]=id;
        else {
            if(id==before&&lanes[static_cast<std::size_t>(id)]==0)anchor=others;
            rest[static_cast<std::size_t>(others++)]=id;
        }
    }
    if(before==-1)anchor=others;
    if(members==0||anchor<0)return false;
    int out=0;
    for(int i=0;i<anchor;++i)next[static_cast<std::size_t>(out++)]=rest[static_cast<std::size_t>(i)];
    for(int i=0;i<members;++i)next[static_cast<std::size_t>(out++)]=group[static_cast<std::size_t>(i)];
    for(int i=anchor;i<others;++i)next[static_cast<std::size_t>(out++)]=rest[static_cast<std::size_t>(i)];
    order=next;return true;
}
// The wet ducker detects max(abs(L),abs(R)). Preserve that exact detector
// input using one mono history instead of two redundant channel histories.
class RackKeyHistory {
    std::vector<float> data;
    std::size_t head=0;
    bool used=false;
public:
    void prepare(int maxDelay,int maxChunk){
        data.assign(static_cast<std::size_t>(std::max(0,maxDelay))+static_cast<std::size_t>(std::max(1,maxChunk))+1,0.f);
        head=0;used=false;
    }
    std::size_t storageBytes() const noexcept {return data.size()*sizeof(float);}
    void pushBlock(const float* l,const float* r,int frames) noexcept {
        if(data.empty()||frames<=0)return;
        const auto capacity=data.size();
        if(!l&&!r&&!used){head=(head+static_cast<std::size_t>(frames))%capacity;return;}
        if(l||r)used=true;
        for(int n=0;n<frames;++n){
            const float a=l&&std::isfinite(l[n])?std::abs(l[n]):0.f;
            const float b=r&&std::isfinite(r[n])?std::abs(r[n]):0.f;
            data[head]=std::max(a,b);
            if(++head==capacity)head=0;
        }
    }
    float at(int frames,int n,int delay) const noexcept {
        if(data.empty()||n<0||n>=frames||delay<0)return 0.f;
        const auto age=static_cast<std::size_t>(frames-n)+static_cast<std::size_t>(delay);
        if(age>=data.size())return 0.f;
        return data[head>=age?head-age:data.size()-(age-head)];
    }
};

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

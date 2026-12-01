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

// Audio-thread-owned topology snapshot. Empty slots and inactive lane modes
// do not affect the graph; existing serial presets never enter this transition.
template<std::size_t N> struct RoutingSnapshot {
    std::array<unsigned,N> stages{};
    unsigned taps=0,joins=0;
    int latency=0;
    bool routed=false;
    bool operator==(const RoutingSnapshot& o) const noexcept {
        return stages==o.stages&&taps==o.taps&&joins==o.joins&&latency==o.latency&&routed==o.routed;
    }
};
// Short, stereo-linked additive residual ramp for same-host-latency graph
// changes. No duplicate engines, buffering or latency; not a dual-graph
// crossfade. A host PDC change deliberately cancels the residual instead of
// pretending samples on different timelines are aligned.
template<std::size_t N> class RoutingTransition {
    RoutingSnapshot<N> previous{};
    bool seen=false,armed=false,haveLast=false;
    int length=240,remaining=0;
    std::array<float,2> last{},residual{};
public:
    void prepare(double rate) noexcept {
        const auto sr=std::isfinite(rate)?std::clamp(rate,8000.,384000.):48000.;
        length=std::max(2,static_cast<int>(std::round(sr*.005)));
        seen=armed=haveLast=false;remaining=0;last={};residual={};previous={};
    }
    void begin(const RoutingSnapshot<N>& now) noexcept {
        if(seen&&!(now==previous)){
            if(now.latency!=previous.latency){remaining=0;armed=false;}
            else if(haveLast&&(now.routed||previous.routed)){armed=true;remaining=length;}
        }
        previous=now;seen=true;
    }
    bool active() const noexcept {return remaining>0;}
    void remember(float l,float r) noexcept {
        last={std::isfinite(l)?l:0.f,std::isfinite(r)?r:0.f};haveLast=true;
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!active())return {l,r};
        if(armed){
            armed=false;
            residual={last[0]-l,last[1]-r};--remaining;
            return last;
        }
        const float u=static_cast<float>(remaining)/static_cast<float>(length);
        const float w=u*u*(3.f-2.f*u);--remaining;
        return {l+w*residual[0],r+w*residual[1]};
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

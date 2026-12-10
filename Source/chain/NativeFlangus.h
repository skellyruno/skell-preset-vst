#pragma once
// The pinned owner-authorized Skell Flang engine is the sole wet algorithm.
#include "SkellFlangusAdapter.h"
#include <array>
#include <cmath>
#include <algorithm>

namespace skellpreset::dsp {
class NativeFlangus final {
public:
    using Adapter = skell::private_research::FlangusAdapter;
    using State = Adapter::State;
    static constexpr auto minimum = skell::flangusfx::rawMin;
    static constexpr auto maximum = skell::flangusfx::rawMax;
    static constexpr auto defaults = skell::flangusfx::defaults;
    static float normalized(int index, int raw) noexcept {
        return float(raw-minimum[index])/float(maximum[index]-minimum[index]);
    }
    static int raw(int index, float value) noexcept {
        if (!std::isfinite(value)) return defaults[index];
        return minimum[index]+int(std::lround(std::clamp(value,0.f,1.f)*(maximum[index]-minimum[index])));
    }
    bool prepare(double rate) {
        ready = false;
        if (!std::isfinite(rate) || rate<32000. || rate>192000. || std::floor(rate)!=rate) return false;
        ready = adapter.prepare(int(rate),defaults,true);
        return ready;
    }
    void reset() noexcept { if (ready) adapter.reset(); }
    bool set(const std::array<float,16>& p) noexcept {
        State next{};
        for (int i=0;i<8;++i) next[i]=raw(i,p[i]);
        return ready && adapter.setState(next);
    }
    // Caller supplies prepared, separate planar scratch. Unsupported rates
    // deliberately pass through the copied input, never a substitute effect.
    bool process(float* l,float* r,int frames) noexcept {
        return ready && adapter.process(l,r,frames);
    }
    static constexpr int latencySamples() noexcept { return 0; }
private:
    Adapter adapter;
    bool ready=false;
};
}

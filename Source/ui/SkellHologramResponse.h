#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace skellpreset::stage {
// Message-thread only. The existing processor telemetry supplies the samples;
// this envelope has no processor, parameter writes, audio callbacks or storage.
struct HologramResponse {
    float rms=0.f,transient=0.f,level=0.f;
    static float unit(float v) noexcept {return std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;}
    static float bipolar(float v) noexcept {return std::isfinite(v)?std::clamp(v,-1.f,1.f):0.f;}
    template<std::size_t N> void update(const std::array<float,N>& input) noexcept {
        static_assert(N>0);
        double sum=0.;
        for(float v:input){v=std::isfinite(v)?std::clamp(v,-4.f,4.f):0.f;sum+=static_cast<double>(v)*v;}
        rms=static_cast<float>(std::sqrt(sum/static_cast<double>(N)));
        const float next=unit(rms*2.3f);
        // Positive change in the measured envelope creates a short pulse;
        // constant audio cannot retrigger it. Fixed 30 Hz UI cadence.
        transient=std::max(transient*.67f,unit((next-level)*2.1f));
        level+=(next-level)*(next>level?.74f:.24f);
    }
    void reset() noexcept {rms=transient=level=0.f;}
    float pulse(float punch) const noexcept {return transient*(.18f*(1.f+std::min(0.f,bipolar(punch)))+.82f*unit(punch));}
    static float jitter(float grit) noexcept {return unit(grit)*3.2f;}
    static float hazeScale(float space) noexcept {return 1.f+.32f*bipolar(space);}
    static bool test() noexcept {
        HologramResponse v;
        std::array<float,128> b{};
        v.update(b);if(v.rms!=0.f||v.level!=0.f||v.transient!=0.f)return false;
        b.fill(.2f);v.update(b);const float attack=v.transient;
        if(std::abs(v.rms-.2f)>.0001f||attack<=0.f||v.pulse(1.f)<=v.pulse(0.f)||v.pulse(-1.f)!=0.f)return false;
        for(int i=0;i<32;++i)v.update(b);
        if(v.transient>=.001f||v.level<.45f||v.level>.47f)return false;
        b.fill(.01f);for(int i=0;i<32;++i)v.update(b);
        if(v.rms>.011f||v.level>=.03f)return false;
        if(jitter(0.f)!=0.f||jitter(1.f)<=jitter(.5f)||hazeScale(-1.f)>=hazeScale(0.f)||hazeScale(1.f)<=hazeScale(0.f))return false;
        v.reset();return v.rms==0.f&&v.level==0.f&&v.transient==0.f;
    }
};
} // namespace skellpreset::stage

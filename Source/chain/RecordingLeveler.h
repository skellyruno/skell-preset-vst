#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace skellpreset::dsp {
// Skelliere Brick gain law: stereo-linked instantaneous attack and
// exponential release, without lookahead or allocation. Sample-peak ceiling
// at full wet; the Match worker independently checks intersample peaks.
class RecordingLeveler {
public:
    static constexpr float driveDb(float p) noexcept {return -12.f+36.f*p;}
    static constexpr float ceilingDb(float p) noexcept {return -12.f+12.f*p;}
    static constexpr float releaseMs(float p) noexcept {return 20.f+230.f*p;}
    static constexpr std::array<float,4> controls(float drive,float ceiling=-2.f,float release=65.f) noexcept {
        return {{std::clamp((drive+12.f)/36.f,0.f,1.f),std::clamp((ceiling+12.f)/12.f,0.f,1.f),std::clamp((release-20.f)/230.f,0.f,1.f),0.f}};
    }
    void prepare(double sr) noexcept {rate=std::isfinite(sr)&&sr>=8000.&&sr<=384000.?sr:48000.;last={{-1.f,-1.f,-1.f}};set(controls(0.f));reset();}
    void reset() noexcept {gain=1.f;}
    template<size_t N> void set(const std::array<float,N>& p) noexcept {
        static_assert(N>=3);
        std::array<float,3> v{};for(size_t i=0;i<3;++i)v[i]=std::isfinite(p[i])?std::clamp(p[i],0.f,1.f):controls(0.f)[i];
        if(v==last)return;
        last=v;
        drive=std::pow(10.f,driveDb(v[0])/20.f);ceiling=std::pow(10.f,ceilingDb(v[1])/20.f);
        release=static_cast<float>(std::exp(-1./(rate*.001*releaseMs(v[2]))));
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!std::isfinite(l)||!std::isfinite(r)){reset();return {};}
        l*=drive;r*=drive;
        if(!std::isfinite(l)||!std::isfinite(r)){reset();return {};}
        const float peak=std::max(std::abs(l),std::abs(r));
        const float target=peak>ceiling?ceiling/peak:1.f;
        gain=target<gain?target:release*gain+(1.f-release)*target;
        return {{l*gain,r*gain}};
    }
    float appliedGain() const noexcept {return gain;}
private:
    double rate=48000.;float gain=1.f,drive=1.f,ceiling=.794328f,release=.99968f;
    std::array<float,3> last{{-1.f,-1.f,-1.f}};
};
}

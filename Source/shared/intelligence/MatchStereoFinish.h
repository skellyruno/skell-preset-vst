#pragma once
#include <array>
#include <cmath>

namespace skellcore::soundmatch {
// Fixed, causal two-band side gain. Prepare off callback; no allocation.
// Exact mono preservation and unity bypass; no automatic output compensation.
class MatchStereoFinish final {
public:
    bool prepare(int rate,double lowGain,double highGain) noexcept {
        if(rate<32000||rate>192000||!std::isfinite(lowGain)||!std::isfinite(highGain)||lowGain<.1||lowGain>4.||highGain<.1||highGain>4.)return false;
        const double k=std::tan(3.14159265358979323846*1800./rate);
        b=k/(1.+k);a=(k-1.)/(k+1.);hi=static_cast<float>(highGain);delta=static_cast<float>(lowGain-highGain);
        bypass=lowGain==1.&&highGain==1.;reset();return true;
    }
    void reset() noexcept { previous=low=0.; }
    std::array<float,2> process(float l,float r) noexcept {
        l=std::isfinite(l)?l:0.f;r=std::isfinite(r)?r:0.f;
        if(bypass)return {l,r};
        const float mid=.5f*(l+r),side=.5f*(l-r);
        low=b*(double(side)+previous)-a*low;previous=side;
        if(std::abs(low)<1.e-30)low=0.;
        const float s=side*hi+static_cast<float>(low)*delta;
        return {mid+s,mid-s};
    }
    static constexpr int latencySamples() noexcept{return 0;}
private:
    double b=0.,a=0.,previous=0.,low=0.;float hi=1.f,delta=0.f;bool bypass=true;
};
}

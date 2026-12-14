#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace skellcore::soundmatch {
// Worker-selected gate policy. Defaults reproduce the legacy Live Match gate.
// These are existing mic-gate controls, not a second DSP implementation.
struct MatchGatePolicy {
    bool enabled=true;
    float threshold=-65.f,depth=.55f,holdMs=55.f,releaseMs=160.f;
    bool valid() const noexcept {
        return std::isfinite(threshold)&&threshold>=-80.f&&threshold<=-10.f
            &&std::isfinite(depth)&&depth>=0.f&&depth<=1.f
            &&std::isfinite(holdMs)&&holdMs>=0.f&&holdMs<=250.f
            &&std::isfinite(releaseMs)&&releaseMs>=20.f&&releaseMs<=1000.f;
    }
    std::array<float,5> key() const noexcept {return {enabled?1.f:0.f,threshold,depth,holdMs,releaseMs};}
};
inline float gateQuantile(std::vector<float>& values,float q) {
    std::sort(values.begin(),values.end());
    const float pos=q*float(values.size()-1);const auto i=static_cast<std::size_t>(pos);
    return values[i]+(pos-float(i))*(values[std::min(i+1,values.size()-1)]-values[i]);
}
// Inputs must be verified aligned and restricted to training by the caller.
// No effect identity inference: a candidate is only a proposal for native scoring.
inline std::array<MatchGatePolicy,3> pairedGateProposals(const float* dry,const float* reference,std::size_t frames,double rate) {
    MatchGatePolicy off;off.enabled=false;
    MatchGatePolicy gentle{true,-60.f,.55f,80.f,180.f},deep{true,-54.f,1.f,45.f,125.f};
    if(!dry||!reference||!std::isfinite(rate)||rate<8000.||rate>192000.||frames>std::size_t(rate*20.+1))return {off,gentle,deep};
    const auto window=std::max<std::size_t>(1,std::size_t(rate*.02));
    std::vector<float> quiet,active;quiet.reserve(frames/window);active.reserve(frames/window);
    for(std::size_t i=0;i+window<=frames;i+=window){
        double d=0.,r=0.;for(std::size_t j=2*i;j<2*(i+window);++j){
            if(!std::isfinite(dry[j])||!std::isfinite(reference[j]))return {off,gentle,deep};
            d+=double(dry[j])*dry[j];r+=double(reference[j])*reference[j];
        }
        const float x=float(10.*std::log10(std::max(d/(2.*window),1.e-14))),y=float(10.*std::log10(std::max(r/(2.*window),1.e-14)));
        if(y< -60.f)quiet.push_back(x);
        if(y> -40.f)active.push_back(x);
    }
    float th=std::clamp(quiet.size()>4?gateQuantile(quiet,.85f)+3.f:-60.f,-70.f,-40.f);
    if(active.size()>4)th=std::min(th,gateQuantile(active,.10f)-8.f);
    th=std::clamp(th,-78.f,-40.f);gentle.threshold=th;deep.threshold=th+6.f;
    return {off,gentle,deep};
}
}

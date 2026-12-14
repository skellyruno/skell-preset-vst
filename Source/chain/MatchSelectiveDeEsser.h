#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace skellpreset::liveMatch {
// Opt-in, allocation-free, zero-lookahead spectral-burst tamer. The existing
// rack SplitDeEsser remains untouched for backwards compatibility. A linked
// ratio detector avoids reducing the entire high shelf on sustained vowels.
struct SelectiveDeEsser {
    struct Filter {
        double b0=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        double tick(double x) noexcept {const double y=b0*x+z1;z1=-a1*y+z2;z2=b2*x-a2*y;return y;}
    };
    std::array<Filter,2> filters{};
    double attack=.9,release=.999,detect=.99,bandEnergy=0,totalEnergy=0,gain=1;
    double ratioThreshold=.05,range=0,minimumEnergy=1.e-6;
    void prepare(double rate,double hz,double q,double ratioDb,double rangeDb,double releaseMs) noexcept {
        if(!std::isfinite(rate))rate=48000.;
        rate=std::clamp(rate,8000.,192000.);
        hz=std::clamp(std::isfinite(hz)?hz:7000.,1000.,rate*.43);q=std::clamp(std::isfinite(q)?q:1.5,.4,5.);
        const auto w=6.283185307179586*hz/rate, alpha=std::sin(w)/(2*q),norm=1/(1+alpha);
        for(auto& f:filters)f={alpha*norm,-alpha*norm,-2*std::cos(w)*norm,(1-alpha)*norm,0,0};
        ratioThreshold=std::pow(10.,std::clamp(std::isfinite(ratioDb)?ratioDb:-15.,-40.,-3.)/10.);
        range=1-std::pow(10.,-std::clamp(std::isfinite(rangeDb)?rangeDb:0.,0.,12.)/20.);
        attack=std::exp(-1/(rate*.0012));detect=std::exp(-1/(rate*.003));release=std::exp(-1/(rate*.001*std::clamp(std::isfinite(releaseMs)?releaseMs:40.,10.,200.)));
        bandEnergy=totalEnergy=0;gain=1;
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!std::isfinite(l)||!std::isfinite(r)){for(auto& f:filters)f.z1=f.z2=0;bandEnergy=totalEnergy=0;gain=1;return {0,0};}
        if(range==0)return {l,r};
        const auto a=filters[0].tick(l),b=filters[1].tick(r);const double e=.5*(a*a+b*b),t=.5*((double)l*l+(double)r*r);
        bandEnergy=detect*bandEnergy+(1-detect)*e;totalEnergy=detect*totalEnergy+(1-detect)*t;
        const double excess=std::clamp((bandEnergy/std::max(totalEnergy,1.e-20)/ratioThreshold-1.)*.8,0.,1.);
        const double floor=std::clamp((bandEnergy-minimumEnergy)/(minimumEnergy*4),0.,1.);
        const double target=1-range*excess*floor,pole=target<gain?attack:release;gain=pole*gain+(1-pole)*target;
        if(totalEnergy<1.e-24)totalEnergy=0;
        if(bandEnergy<1.e-24)bandEnergy=0;
        for(auto& f:filters){if(std::abs(f.z1)<1.e-24)f.z1=0;if(std::abs(f.z2)<1.e-24)f.z2=0;}
        return {float(l-a*(1-gain)),float(r-b*(1-gain))};
    }
};
}

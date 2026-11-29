#pragma once
// Worker-only stereo K-weighted loudness estimate, 400 ms blocks / 100 ms hop.
// No audio-thread integration; bounded for the existing 20-second capture.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
namespace skellpreset::liveMatch {
class MatchLevelMeter {
    struct Filter {
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        double tick(double x) noexcept {const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
    };
    std::array<Filter,2> shelf{},hp{};
    std::array<double,4> last{};
    std::array<double,201> blocks{};
    std::size_t hop=4800,n=0,hops=0,count=0;
    double energy=0;
public:
    explicit MatchLevelMeter(double rate) noexcept {
        constexpr double pi=3.14159265358979323846;
        rate=std::clamp(rate,8000.,192000.);hop=(std::size_t)std::round(rate*.1);
        const double k=std::tan(pi*1681.974450955533/rate),q=.7071752369554196;
        const double vh=std::pow(10.,3.999843853973347/20.),vb=std::pow(vh,.4996667741545416),a=1+k/q+k*k;
        const Filter s{(vh+vb*k/q+k*k)/a,2*(k*k-vh)/a,(vh-vb*k/q+k*k)/a,2*(k*k-1)/a,(1-k/q+k*k)/a};
        const double h=std::tan(pi*38.13547087602444/rate),hq=.5003270373238773,ha=1+h/hq+h*h;
        const Filter f{1,-2,1,2*(h*h-1)/ha,(1-h/hq+h*h)/ha};
        shelf.fill(s);hp.fill(f);
    }
    void push(float l,float r) noexcept {
        const double x=hp[0].tick(shelf[0].tick(l)),y=hp[1].tick(shelf[1].tick(r));
        energy+=x*x+y*y;if(++n<hop)return;
        last[hops%4]=energy/hop;++hops;n=0;energy=0;
        if(hops>=4&&count<blocks.size())blocks[count++]=.25*(last[0]+last[1]+last[2]+last[3]);
    }
    double lufs(double gainDb=0.) const noexcept {
        const double scale=std::pow(10.,gainDb/10.);constexpr double absolute=1.1724653045822981e-7;
        double sum=0;std::size_t used=0;
        for(std::size_t i=0;i<count;++i)if(blocks[i]*scale>=absolute){sum+=blocks[i]*scale;++used;}
        if(!used)return -100.;
        const double threshold=std::max(absolute,.1*sum/used);sum=0;used=0;
        for(std::size_t i=0;i<count;++i)if(blocks[i]*scale>=threshold){sum+=blocks[i]*scale;++used;}
        return used?-.691+10.*std::log10(sum/used):-100.;
    }
};
}

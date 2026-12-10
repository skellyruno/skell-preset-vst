#pragma once
#include "LiveVocalMatch.h"
namespace skellpreset::liveMatch {
// Worker-only gain-invariant spectral motion: track band shares and stereo
// energy through 20 ms windows. Compare distributions and lagged differences,
// not absolute LFO phase or unaligned samples from different performances.
struct MotionEvidence {
    std::array<double,4> deviation{};
    std::array<std::array<double,4>,4> movement{};
    bool valid=false;
};
inline MotionEvidence spectralMotion(const float* pcm,size_t frames,double rate,const std::atomic<bool>* cancel=nullptr) noexcept {
    MotionEvidence out;
    if(!pcm||!std::isfinite(rate)||rate<8000||rate>192000||frames<rate*1.||frames>rate*20.)return out;
    const size_t window=(size_t)std::round(rate*.02);
    constexpr std::array<size_t,4> lags{{3,6,12,24}};
    std::array<std::array<double,4>,25> history{};
    std::array<bool,25> audible{};
    std::array<unsigned,4> pairs{};
    std::array<double,4> sum{},square{},energy{};
    std::array<double,2> lo{},hi{};
    const double a=1.-std::exp(-6.283185307179586*350./rate),b=1.-std::exp(-6.283185307179586*2500./rate);
    size_t windows=0,active=0;
    for(size_t i=0;i<frames;++i){
        if((i&2047u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};
        const double l=pcm[2*i],r=pcm[2*i+1];if(!std::isfinite(l)||!std::isfinite(r))return {};
        const std::array<double,2> x{{l,r}};
        for(size_t c=0;c<2;++c){lo[c]+=a*(x[c]-lo[c]);hi[c]+=b*(x[c]-hi[c]);const double mid=hi[c]-lo[c],high=x[c]-hi[c];energy[0]+=lo[c]*lo[c];energy[1]+=mid*mid;energy[2]+=high*high;}
        energy[3]+=.5*(l-r)*(l-r);
        if((i+1)%window!=0)continue;
        const double total=energy[0]+energy[1]+energy[2];const bool on=total>1.e-7*window;
        std::array<double,4> v{};
        if(on){++active;for(size_t c=0;c<4;++c){v[c]=std::clamp(energy[c]/total,0.,1.);sum[c]+=v[c];square[c]+=v[c]*v[c];}
            for(size_t k=0;k<lags.size();++k)if(windows>=lags[k]){const auto idx=(windows-lags[k])%history.size();if(audible[idx]){++pairs[k];for(size_t c=0;c<4;++c){const double d=v[c]-history[idx][c];out.movement[k][c]+=d*d;}}}}
        const auto idx=windows%history.size();history[idx]=v;audible[idx]=on;++windows;energy.fill(0.);
    }
    if(active<35||pairs.back()<8||(cancel&&cancel->load(std::memory_order_relaxed)))return {};
    for(size_t c=0;c<4;++c){out.deviation[c]=std::sqrt(std::max(0.,square[c]/active-(sum[c]/active)*(sum[c]/active)));for(size_t k=0;k<lags.size();++k)out.movement[k][c]=std::sqrt(out.movement[k][c]/std::max(1u,pairs[k]));}
    out.valid=true;return out;
}
inline float motionError(const MotionEvidence& a,const MotionEvidence& b) noexcept {
    if(!a.valid||!b.valid)return 1.e6f;
    double error=0.;for(size_t c=0;c<4;++c){error+=std::abs(a.deviation[c]-b.deviation[c]);for(size_t k=0;k<4;++k)error+=.25*std::abs(a.movement[k][c]-b.movement[k][c]);}
    return (float)(error*.125);
}
}

#pragma once
#include "LiveVocalMatch.h"
namespace skellpreset::liveMatch {
struct CaptureWindow { size_t begin=0,end=0; bool valid=false; };
// Worker only. Select a bounded interval with independent evidence in each
// half; preserve original input offsets and render the untouched full take.
inline CaptureWindow chooseCaptureWindow(const Audio& a,const std::atomic<bool>* cancel=nullptr) {
    if(!std::isfinite(a.rate)||a.rate<8000||a.rate>192000||a.stereo.size()%2)return {};
    const auto w=std::max<size_t>(1,size_t(std::round(.02*a.rate)));const auto n=a.frames()/w;
    if(n<300)return {};
    std::vector<size_t> prefix(n+1,0);
    for(size_t i=0;i<a.frames();++i){if((i&4095u)==0&&cancel&&cancel->load(std::memory_order_relaxed))return {};if(!std::isfinite(a.stereo[2*i])||!std::isfinite(a.stereo[2*i+1]))return {};}
    for(size_t i=0;i<n;++i){if(cancel&&cancel->load(std::memory_order_relaxed))return {};double energy=0;for(size_t j=i*w;j<(i+1)*w;++j){const double l=a.stereo[j*2],r=a.stereo[j*2+1];energy+=(l*l+r*r)*.5;}prefix[i+1]=prefix[i]+(energy/w>=1.e-5);}
    const auto span=std::min<size_t>(700,n),half=span/2;
    size_t best=0,balance=0,total=0;
    for(size_t i=0;i+span<=n;++i){const size_t l=prefix[i+half]-prefix[i],r=prefix[i+span]-prefix[i+half],b=std::min(l,r);if(b>balance||(b==balance&&l+r>total)){best=i;balance=b;total=l+r;}}
    if(balance<100||total<200)return {};
    return {best*w,(best+span)*w,true};
}
}

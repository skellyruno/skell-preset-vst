#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fixtures/AdlibDoublerR12Reference.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <limits>
using namespace skellpreset::dsp;
static bool exact(float a,float b){return std::memcmp(&a,&b,sizeof(a))==0;}
static void verify(double sr){
    AdlibDoublerR12Reference prior; AdlibDoubler candidate, sampleApi;
    prior.prepare(sr);candidate.prepare(sr);sampleApi.prepare(sr);
    std::array<float,4> p{{.5f,.5f,.5f,.5f}};
    for(int i=0;i<300000;++i){
        if(i==40000)p={.12f,.95f,.7f,.02f};
        if(i==100000)p={0,0,0,0};
        if(i==175000)p={1,1,1,1};
        if(i==240000)p={std::numeric_limits<float>::quiet_NaN(),-1,3,std::numeric_limits<float>::infinity()};
        if(i>250000 && i%37==0)p={float(i%91)/90.f,float(i%73)/72.f,float(i%53)/52.f,float(i%31)/30.f};
        if(i==80000||i==200000){prior.reset();candidate.reset();sampleApi.reset();}
        if(i%256==0||i==40000||i==100000||i==175000||i==240000||i>250000)candidate.setControls(p[0],p[1],p[2],p[3]);
        const float l=i%911==0?std::numeric_limits<float>::infinity():.25f*std::sin(i*.091f);
        const float r=i%997==0?std::numeric_limits<float>::quiet_NaN():.18f*std::cos(i*.057f);
        auto a=prior.process(l,r,p[0],p[1],p[2],p[3]),b=candidate.processPrepared(l,r),c=sampleApi.process(l,r,p[0],p[1],p[2],p[3]);
        for(int k=0;k<2;++k){assert(exact(a[k],b[k]));assert(exact(a[k],c[k]));}
        assert(prior.phase==candidate.phase&&prior.phase==sampleApi.phase);
    }
}
int main(){for(double sr:{8000.,32000.,44100.,48000.,96000.,192000.})verify(sr);std::puts("PASS 1,800,000 stereo frames: R12 vs block-prepared and sample API exact");}

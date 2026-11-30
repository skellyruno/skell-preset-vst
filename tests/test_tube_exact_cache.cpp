#include "../Source/chain/TubePreampCandidate.h"
#include "fixtures/TubeR7Reference.h"
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>
#include <random>
using skellpreset::research::MicTubeStage;
using Ref=skellpreset::baseline::MicTubeStage;
static uint32_t bits(float x){uint32_t y;std::memcpy(&y,&x,4);return y;}
int main(){
    std::mt19937 gen(12345); std::uniform_real_distribution<float> dist(-.95f,.95f);
    unsigned long long frames=0;
    for(double sr:{8000.,32000.,44100.,48000.,96000.,192000.}){
        Ref ref;MicTubeStage cand;ref.prepare(sr,true,2.,.6,3.,-1.);cand.prepare(sr,true,2.,.6,3.,-1.);
        for(int i=0;i<240000;++i){
            if(i%7919==0){bool on=(i/7919)%4!=3; double d=(i%30000)/30000.;ref.set(on,2.,d,3.,-1.);cand.set(on,2.,d,3.,-1.);}
            if(i%20003==0){ref.tube.reset();cand.tube.reset();}
            float l=dist(gen),r=dist(gen);if(i%97<5){l=.12f;r=-.3f;}if(i%499==0)l=std::numeric_limits<float>::quiet_NaN();
            float a=l,b=r;ref.process(l,r);cand.process(a,b);
            if(bits(l)!=bits(a)||bits(r)!=bits(b)){std::printf("FAIL rate %.0f sample %d %08x %08x %08x %08x\n",sr,i,bits(l),bits(a),bits(r),bits(b));return 1;} ++frames;
        }
    }
    std::printf("PASS %llu stereo frames bit identical at six sample rates including bypass, ramps, resets, repeated and nonfinite samples\n",frames);
    std::vector<float> input(600000);for(auto& x:input)x=dist(gen);
    auto measure=[&](auto& stage){stage.prepare(96000.,true,2.,.6,3.,-1.);volatile float sum=0;auto start=std::chrono::steady_clock::now();for(auto x:input){float l=x,r=-x*.75f;stage.process(l,r);sum+=l+r;}return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
    for(int i=0;i<5;++i){Ref a;MicTubeStage b;double x,y;if(i%2==0){x=measure(a);y=measure(b);}else{y=measure(b);x=measure(a);}std::printf("pair %d baseline %.3f ms candidate %.3f ms\n",i+1,x,y);}
}

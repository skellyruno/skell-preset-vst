#include "../Source/chain/BasicDSP.h"
#include <cstdlib>
#include <cstdio>
#include <limits>
#include <vector>
#include <cstring>
using skellpreset::dsp::DetectorHistory;
int main(){
    DetectorHistory h;h.prepare(100,31);
    int cursor=0;
    for(int frames:{1,31,7,30,2,17,31,5,31,31,31,31}){
        for(int n=0;n<frames;++n){float x=static_cast<float>(cursor+n+1);h.push(x,-x);}
        for(int delay:{0,1,17,100})for(int n=0;n<frames;++n){
            float expected=static_cast<float>(std::max(0,cursor+n+1-delay));
            auto got=h.at(frames,n,delay);
            if(got[0]!=expected || got[1]!=-expected)return EXIT_FAILURE;
        }
        cursor+=frames;
    }
    // Compare the exact storage (not just recent taps) after wrapped and
    // oversized chunks, absent sidechains and nonfinite samples.
    DetectorHistory scalar,batch;
    for(const int delay:{0,17,100,4096}){
        scalar.prepare(delay,31);batch.prepare(delay,31);
        for(const int frames:{1,31,2,128,512,8193,17,0,35}){
            std::vector<float> l((size_t)frames),r((size_t)frames);
            for(int i=0;i<frames;++i){
                l[(size_t)i]=i%13==0?std::numeric_limits<float>::quiet_NaN():(i%2?-.25f:.125f);
                r[(size_t)i]=i%17==0?std::numeric_limits<float>::infinity():(i%3?-.5f:.0625f);
            }
            for(int buses=0;buses<4;++buses){
                const float* left=(buses&1)?l.data():nullptr;
                const float* right=(buses&2)?r.data():nullptr;
                for(int i=0;i<frames;++i)scalar.push(left?left[i]:0.f,right?right[i]:0.f);
                batch.pushBlock(left,right,frames);
                if(scalar.head!=batch.head)return EXIT_FAILURE;
                for(int ch=0;ch<2;++ch){
                    const auto& a=scalar.data[(size_t)ch];const auto& b=batch.data[(size_t)ch];
                    if(a.size()!=b.size()||std::memcmp(a.data(),b.data(),a.size()*sizeof(float))!=0)return EXIT_FAILURE;
                }
                for(int n=0;n<frames;++n)if(scalar.at(frames,n,delay)!=batch.at(frames,n,delay))return EXIT_FAILURE;
            }
        }
    }
    std::puts("PASS shared stereo detector history: scalar/block byte parity, wrap, absent buses, nonfinite, oversized chunks");
}

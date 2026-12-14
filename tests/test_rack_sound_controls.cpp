#include "../Source/chain/RackSoundControls.h"
#include <vector>
#include <memory>
#include <cstring>
#include <cstdio>
using skellpreset::dsp::RackSoundControls;
int main(){
    for(double rate:{32000.,44100.,48000.,96000.,192000.}){
        const int count=static_cast<int>(rate*.35);
        std::vector<float> l(count),r(count);
        for(int n=0;n<count;++n){const double t=n/rate;const float burst=(n%(int)(rate*.05))<rate*.006?.5f:.06f;l[n]=burst*std::sin(float(t*23000.));r[n]=.7f*burst*std::sin(float(t*19000.));}
        auto plain=std::make_unique<RackSoundControls>();plain->prepare(rate);auto a=l,b=r;
        plain->process(a.data(),b.data(),count,{});
        if(std::memcmp(a.data(),l.data(),count*sizeof(float))||std::memcmp(b.data(),r.data(),count*sizeof(float)))return 1;
        for(int k=0;k<4;++k)for(float sign:{-1.f,1.f}){
            std::array<float,4> values{};values[(size_t)k]=sign;
            auto first=std::make_unique<RackSoundControls>(),split=std::make_unique<RackSoundControls>();first->prepare(rate);split->prepare(rate);
            auto x=l,y=r,u=l,v=r;first->process(x.data(),y.data(),count,values);
            for(int n=0;n<count;n+=127)split->process(u.data()+n,v.data()+n,std::min(127,count-n),values);
            double change=0;
            for(int n=0;n<count;++n){if(!std::isfinite(x[n])||!std::isfinite(y[n])||std::abs(x[n])>8.f||std::abs(y[n])>8.f||x[n]!=u[n]||y[n]!=v[n])return 2;change+=std::abs(x[n]-l[n])+std::abs(y[n]-r[n]);}
            if(change<.01)return 3;
        }
    }
    std::puts("PASS centered rack controls: exact zero identity, both directions, finite stereo output and arbitrary-block parity at five rates");
}

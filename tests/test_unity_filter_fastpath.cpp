#include "../Source/chain/BasicDSP.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <iostream>
#if defined(NDEBUG)
#error "Assertions must remain enabled in Release"
#endif
using namespace skellpreset::dsp;
static void compare(double rate){
    SmoothedBiquad fast,reference;fast.prepare(rate);reference.prepare(rate);
    for(int n=0;n<(int)(rate*.8);++n){
        if(n%(int)(rate*.04)==0){
            const int mode=(n/(int)(rate*.04))%5;
            Biquad next;
            if(mode==1)next.setPeak(rate,390.,8.,1.8);
            if(mode==2)next.setPeak(rate,8500.,-5.,.75);
            if(mode==3)next.setPeak(rate,650.,0.,1.1);
            if(mode==4)next.setHighPass(rate,180.);
            fast.aim(next);reference.aim(next);
        }
        float l=.22f*std::sin((float)n*.019f),r=.15f*std::cos((float)n*.037f);
        if(n%137==0)l=std::numeric_limits<float>::quiet_NaN();
        if(n%149==0)r=std::numeric_limits<float>::infinity();
        const auto a=fast.process(l,r);reference.tick();
        const std::array<float,2> b{reference.current.process(l,0),reference.current.process(r,1)};
        assert(a==b);
        assert(fast.remaining==reference.remaining);
        assert(fast.current.z1==reference.current.z1&&fast.current.z2==reference.current.z2);
    }
}
int main(){for(double rate:{32000.,44100.,48000.,88200.,96000.,192000.})compare(rate);std::cout<<"PASS unity filter exact audio and filter-state parity at six rates\n";}

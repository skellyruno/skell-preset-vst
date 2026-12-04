#include "NativeFlangus.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <limits>
using Native=skellpreset::dsp::NativeFlangus;
#define REQUIRE(x) do { if(!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1; } } while(false)
int main(){
    const std::array<Native::State,3> states{{Native::defaults,{{4,512,768,8,128,-32,0,128}},{{4,188,768,8,128,-76,0,128}}}};
    for(int i=0;i<8;++i)for(int raw=Native::minimum[i];raw<=Native::maximum[i];++raw)
        REQUIRE(Native::raw(i,Native::normalized(i,raw))==raw);
    REQUIRE(Native::raw(0,std::numeric_limits<float>::quiet_NaN())==Native::defaults[0]);
    for(int rate:{32000,44100,48000,96000,192000})for(const auto& state:states){
        std::array<float,16> p{};for(int i=0;i<8;++i)p[i]=Native::normalized(i,state[i]);
        std::vector<float> l(6001),r(6001);for(size_t i=0;i<l.size();++i){l[i]=.2f*std::sin(float(i)*.045f);r[i]=.13f*std::cos(float(i)*.035f);}
        auto a=l,b=r;Native::Adapter reference;REQUIRE(reference.prepare(rate,state,true));REQUIRE(reference.process(a.data(),b.data(),int(a.size())));
        for(int block:{1,32,64,127,512}){
            Native fx;REQUIRE(fx.prepare(rate));REQUIRE(fx.set(p));fx.reset();auto x=l,y=r;
            for(int off=0;off<int(x.size());off+=block){REQUIRE(fx.set(p));REQUIRE(fx.process(x.data()+off,y.data()+off,std::min(block,int(x.size())-off)));}
            REQUIRE(x==a && y==b);fx.reset();x=l;y=r;REQUIRE(fx.process(x.data(),y.data(),int(x.size())));REQUIRE(x==a && y==b);
        }
    }
    Native fx;float l=.1f,r=-.2f;REQUIRE(!fx.prepare(22050));REQUIRE(!fx.process(&l,&r,1));REQUIRE(l==.1f&&r==-.2f);
    std::puts("Native Flangus: all raw values, 75 rate/state/block parity cases, reset and unsupported-rate passthrough passed");
}

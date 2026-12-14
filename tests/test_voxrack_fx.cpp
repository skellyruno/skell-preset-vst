#include "../Source/chain/VoxRackFX.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#if defined(NDEBUG)
#error "Assertions must stay enabled in VoxRack DSP tests"
#endif
using namespace skellpreset::dsp;
static void run(double rate) {
    VoxRackRoom room;
    VoxRackSmoothCompressor comp;
    room.prepare(rate);comp.prepare(rate);
    room.set(.65f,.45f,18.f,170.f);
    comp.set(-30.f,5.f,8.f,130.f);
    const int frames=(int)(rate*.65);
    double leftEnergy=0.,rightEnergy=0.,diff=0.;
    double compressed=0.,uncompressed=0.;
    for(int n=0;n<frames;++n) {
        const float input=n==0?1.f:0.f;
        const auto wet=room.process(input,input);
        assert(std::isfinite(wet[0])&&std::isfinite(wet[1]));
        assert(std::abs(wet[0])<=8.001&&std::abs(wet[1])<=8.001);
        leftEnergy+=std::abs(wet[0]);rightEnergy+=std::abs(wet[1]);
        diff+=std::abs(wet[0]-wet[1]);
        const float sine=.8f*std::sin((float)(2*pi*171.*n/rate));
        const auto output=comp.process(sine,sine);
        assert(std::isfinite(output[0])&&std::isfinite(output[1]));
        if(n>frames/2) {compressed+=std::abs(output[0]);uncompressed+=std::abs(sine);}
    }
    assert(leftEnergy>0.0001&&rightEnergy>0.0001);
    assert(diff>.0001); // decorrelated stereo Freeverb network
    assert(compressed<uncompressed*.65);
    // Unity ratio is sample-transparent when the smoothing has settled.
    comp.reset();comp.set(-40.f,1.f,0.f,100.f);
    for(int n=0;n<(int)(rate*.35);++n) {
        const auto out=comp.process(.45f,-.25f);
        if(n>(int)(rate*.27)) {
            assert(std::abs(out[0]-.45f)<.001);
            assert(std::abs(out[1]+.25f)<.001);
        }
    }
    for(float invalid:{std::numeric_limits<float>::infinity(),
                       std::numeric_limits<float>::quiet_NaN()}) {
        auto a=comp.process(invalid,invalid);
        auto b=room.process(invalid,invalid);
        assert(std::isfinite(a[0])&&std::isfinite(a[1]));
        assert(std::isfinite(b[0])&&std::isfinite(b[1]));
    }
    room.set(.28f,.6f,135.f,420.f);
    for(int n=0;n<(int)(rate*.2);++n) {
        const auto y=room.process(0.f,0.f);
        assert(std::isfinite(y[0])&&std::isfinite(y[1]));
    }
    room.reset();comp.reset();
    double silent=0.;
    for(int n=0;n<(int)(rate*.18);++n) {
        const auto y=room.process(0.f,0.f);
        silent+=std::abs(y[0])+std::abs(y[1]);
    }
    assert(silent<1.e-6);
}
int main() {
    // The optimized prepared tap recurrence must agree with the fully
    // defensive legacy tap for every bounded input and automation step.
    VoxRackRoom::Comb oldComb,newComb;oldComb.prepare(53);newComb.prepare(53);
    VoxRackRoom::Allpass oldPass,newPass;oldPass.prepare(23);newPass.prepare(23);
    for(int n=0;n<100000;++n){
        const float x=8.f*std::sin(n*.073f),d=.4f*(.5f+.5f*std::cos(n*.011f)),f=.7f+.28f*(.5f+.5f*std::sin(n*.003f));
        assert(oldComb.tick(x,d,f)==newComb.tickPrepared(x,d,f));
        assert(oldPass.tick(x)==newPass.tickPrepared(x));
    }
    // Test the entire SIMD bank against the original sequential recurrence.
    // Include unequal delay lengths, wrapping, resets and changing controls.
    for(double rate:{32000.,44100.,48000.,88200.,96000.,192000.}) {
        std::array<VoxRackRoom::Comb,8> scalar,batched;
        VoxRackRoom::PackedCombBank packed;
        std::array<int,8> lengths{};
        for(size_t i=0;i<scalar.size();++i){
            const int length=(int)(rate/44100.*VoxRackRoom::combLengths[i]);
            lengths[i]=length;scalar[i].prepare(length);batched[i].prepare(length);
        }
        packed.prepare(lengths);
        for(int n=0;n<100000;++n){
            if(n%17011==0){
                for(size_t i=0;i<scalar.size();++i){scalar[i].reset();batched[i].reset();}
                packed.reset();
            }
            const float x=8.f*std::sin(n*.037f),d=.4f*(.5f+.5f*std::cos(n*.005f)),f=.7f+.28f*(.5f+.5f*std::sin(n*.007f));
            float expected=0.f;for(auto& c:scalar)expected+=c.tickPrepared(x,d,f);
            assert(expected==VoxRackRoom::combBank(batched,x,d,f));
            assert(expected==packed.tick(x,d,f));
            for(size_t i=0;i<scalar.size();++i){
                assert(scalar[i].pos==batched[i].pos);assert(scalar[i].filter==batched[i].filter);
                assert(scalar[i].pos==static_cast<size_t>(packed.cursors[i]-packed.starts[i]));
                assert(scalar[i].filter==packed.filters[i]);
            }
        }
    }
    for(double rate:{32000.,44100.,48000.,88200.,96000.,192000.})run(rate);
    std::cout<<"PASS authorized VoxRack stereo Freeverb and smooth-knee compressor\n";
}

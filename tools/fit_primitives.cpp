// Offline fixed-parameter EQ/compressor subset; not the complete JUCE processor.
#include "BasicDSP.h"
#include <cstddef>
using namespace skellpreset::dsp;
extern "C" int skell_fit_render(const float* in,float* out,std::size_t frames,int rate,
                                const float* p,int eqOn,int compOn,float trimDb) noexcept {
    if(!in||!out||!p||frames==0||frames>5760000||rate<16000||rate>192000||
       (eqOn!=0&&eqOn!=1)||(compOn!=0&&compOn!=1)||!std::isfinite(trimDb)||trimDb < -24.f||trimDb>0.f)return 0;
    for(int i=0;i<9;++i)if(!std::isfinite(p[i])||p[i]<0.f||p[i]>1.f)return 0;
    Biquad eq,hp;Compressor comp;
    // Current Preset physical parameter mappings, with neutral macros.
    eq.setPeak(rate,40.*std::pow(300.,p[0]),(p[1]-.5)*24.,.3+7.*p[2]);
    hp.setHighPass(rate,20.+p[3]*250.);
    comp.set(-48.f+p[4]*42.f,1.f+p[5]*11.f,2.f+p[6]*98.f,20.f+p[7]*480.f,(p[8]-.5f)*24.f);
    comp.prepare(rate);
    const auto gain=dbToGain(trimDb);
    for(std::size_t i=0;i<frames;++i){
        float l=in[2*i],r=in[2*i+1];
        if(!std::isfinite(l)||!std::isfinite(r)||std::abs(l)>32.f||std::abs(r)>32.f)return 0;
        if(eqOn){l=eq.process(hp.process(l,0),0);r=eq.process(hp.process(r,1),1);}
        if(compOn){const float g=comp.gain(std::max(std::abs(l),std::abs(r)));l*=g;r*=g;}
        out[2*i]=l*gain;out[2*i+1]=r*gain;
        if(!std::isfinite(out[2*i])||!std::isfinite(out[2*i+1]))return 0;
    }
    return 1;
}

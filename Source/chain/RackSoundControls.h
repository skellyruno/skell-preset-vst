#pragma once
#include "BasicDSP.h"
#include "VoxRackFX.h"
namespace skellpreset::dsp {
// Post-rack finishing controls. Zero is an exact bypass, including old presets.
// Negative Space focuses stereo; negative Grit smooths brightness. Neither
// claims to reconstruct a signal before third-party reverb or distortion.
class RackSoundControls {
    std::array<float,4> current{};
    Biquad lowBright,highBright,lowDark,highDark;
    VoxRackRoom room;
    std::array<float,2> smoothHigh{};
    float step=1.f,fastStep=1.f,slowStep=1.f,highStep=1.f,fast=0.f,slow=0.f,gritNormalizer=1.f;
    bool roomUsed=false;
public:
    void prepare(double rate) {
        rate=std::clamp(rate,8000.,192000.);
        step=static_cast<float>(1.-std::exp(-1./(rate*.015)));
        fastStep=static_cast<float>(1.-std::exp(-1./(rate*.003)));
        slowStep=static_cast<float>(1.-std::exp(-1./(rate*.045)));
        highStep=static_cast<float>(1.-std::exp(-6.283185307179586*4500./rate));
        gritNormalizer=1.f/std::tanh(4.f);
        lowBright.setPeak(rate,240.,-3.,.35);highBright.setPeak(rate,3800.,4.,.35);
        lowDark.setPeak(rate,240.,3.,.35);highDark.setPeak(rate,3800.,-4.,.35);
        room.prepare(rate);room.set(.35f,.55f,12.f,150.f);
        reset();
    }
    void reset()noexcept {
        current.fill(0.f);smoothHigh.fill(0.f);fast=slow=0.f;roomUsed=false;
        lowBright.reset();highBright.reset();lowDark.reset();highDark.reset();room.reset();
    }
    void process(float* l,float* r,int frames,std::array<float,4> targets)noexcept {
        bool idle=true;
        for(size_t k=0;k<4;++k){targets[k]=std::isfinite(targets[k])?std::clamp(targets[k],-1.f,1.f):0.f;if(targets[k]!=0.f||current[k]!=0.f)idle=false;}
        if(idle){if(roomUsed){room.reset();roomUsed=false;}return;}
        for(int n=0;n<frames;++n){
            for(size_t k=0;k<4;++k){current[k]+=step*(targets[k]-current[k]);if(std::abs(current[k]-targets[k])<1.e-6f)current[k]=targets[k];}
            float a=l[n],b=r[n];
            if(current[0]!=0.f){
                const std::array<float,2> bright{{highBright.process(lowBright.process(a,0),0),highBright.process(lowBright.process(b,1),1)}};
                const std::array<float,2> dark{{highDark.process(lowDark.process(a,0),0),highDark.process(lowDark.process(b,1),1)}};
                const auto& v=current[0]>0.f?bright:dark;const float w=std::abs(current[0]);a+=(v[0]-a)*w;b+=(v[1]-b)*w;
            }
            const float detector=std::max(std::abs(a),std::abs(b));
            fast+=fastStep*(detector-fast);slow+=slowStep*(detector-slow);
            const float attack=std::clamp((fast-slow)/std::max(.01f,slow),0.f,1.f);
            const float gain=1.f+.45f*current[1]*attack;a*=gain;b*=gain;
            if(current[3]>0.f){
                const float w=.45f*current[3];a+=(std::tanh(a*4.f)*gritNormalizer-a)*w;b+=(std::tanh(b*4.f)*gritNormalizer-b)*w;
            }else if(current[3]<0.f){
                smoothHigh[0]+=highStep*(a-smoothHigh[0]);smoothHigh[1]+=highStep*(b-smoothHigh[1]);
                const float w=-current[3]*.8f;a+=(smoothHigh[0]-a)*w;b+=(smoothHigh[1]-b)*w;
            }
            if(current[2]>0.f){
                const auto wet=room.process(a,b);roomUsed=true;const float w=current[2]*.18f;a+=(wet[0]-a)*w;b+=(wet[1]-b)*w;
            }else if(roomUsed){room.reset();roomUsed=false;}
            const float mid=.5f*(a+b),side=.5f*(a-b)*(1.f+current[2]*(current[2]<0.f?.75f:.4f));
            // Avoid a mid/side round trip when Space is neutral.
            l[n]=current[2]!=0.f?mid+side:a;r[n]=current[2]!=0.f?mid-side:b;
        }
    }
};
}

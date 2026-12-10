#include "NativeMatchedVocalDSP.h"
#include "SkellFlangusAdapter.h"
#include "FullReverbRef.h"
#include <SkellCore/backends/vocal/PeakProjection4x.h>
#include <type_traits>
namespace skellpreset::nativeMatch {
namespace {
struct Mod {
    skell::private_research::FlangusAdapter adapter;
    bool prepare(double rate,const std::array<int,8>& p){return std::floor(rate)==rate&&adapter.prepare(int(rate),p,true);}
    void reset()noexcept{adapter.reset();}
    void process(float* l,float* r,int n)noexcept{adapter.process(l,r,n);}
};
struct HistoricalMod final:skellcore::matched::HistoricalWetModulation {
    Mod mod;
    bool prepare(int rate,const std::array<int,8>& p)override{return mod.prepare(rate,p);}
    void reset()noexcept override{mod.reset();}
    void resetWithSilentPreroll(int frames)noexcept override{mod.adapter.resetWithSilentPreroll(static_cast<std::uint32_t>(frames));}
    void process(float* l,float* r,int n)noexcept override{mod.process(l,r,n);}
};
struct Room {
    gl::fullrev::StudioReverb effect;gl::fullrev::StudioKnobs knobs;
    bool prepare(double rate,const std::array<int,15>& v){
        if(std::floor(rate)!=rate)return false;
        effect.init(rate);
        knobs.lowCut=v[0];knobs.highCut=v[1];knobs.predelay=v[2];knobs.room=v[3];knobs.diffusion=v[4];knobs.decay=v[5];knobs.damp=v[6];knobs.bass=v[7];knobs.cross=v[8];knobs.sep=v[9];knobs.dry=v[10];knobs.er=v[11];knobs.wet=v[12];knobs.modSpeed=v[13];knobs.modDepth=v[14];return true;
    }
    void reset()noexcept{effect.reset();}
    void process(float* l,float* r,int n)noexcept{effect.process(knobs,120.,l,r,n);}
};
template<class Model>struct Historical final:Engine {
    Model model;
    std::unique_ptr<skellcore::matched::PeakProjection4x> peakProjection;
    double pole=.001;float inputGain=1,outputGain=1;
    template<class Settings>bool init(double rate,const Settings& s){pole=-std::expm1(-1/(rate*.02));if constexpr(std::is_same_v<Model,skellcore::matched::HistoricalCascade>){if(s.wet.modulation)model.setModulation(std::make_unique<HistoricalMod>());if(s.postWet.modulation)model.setPostModulation(std::make_unique<HistoricalMod>());if(s.projectionDb!=0.){peakProjection=std::make_unique<skellcore::matched::PeakProjection4x>();if(!peakProjection->prepare(s.projectionDb))return false;}}return model.prepare(rate,s);}
    int latency()const noexcept override{return model.latency();}
    void reset()noexcept override{model.reset();if(peakProjection)peakProjection->reset();inputGain=outputGain=1;}
    void process(float* l,float* r,int n,double,const float* p)noexcept override {
        if(!l||!r||l==r||n<0)return;
        auto unit=[&](int i){return p&&std::isfinite(p[i])?std::clamp(p[i],0.f,1.f):.5f;};
        const float input=float(std::pow(10.,(unit(0)-.5)*36/20)),output=float(std::pow(10.,(unit(4)-.5)*24/20));
        for(int i=0;i<n;++i){inputGain+=float(pole*(input-inputGain));outputGain+=float(pole*(output-outputGain));l[i]*=inputGain;r[i]*=inputGain;model.process(l[i],r[i]);l[i]*=outputGain;r[i]*=outputGain;if(peakProjection){const auto y=peakProjection->process(l[i],r[i]);l[i]=y[0];r[i]=y[1];}}
    }
};
struct Vocal final:Engine {
    skellcore::matched::NativeVocalStyleChain<Mod,Room> chain;
    double pole=.001;float inputGain=1,outputGain=1;
    bool init(double rate,const State& s){pole=-std::expm1(-1/(rate*.02));return chain.prepare(rate,s.settings);}
    int latency()const noexcept override{return chain.latency();}
    void reset()noexcept override{chain.reset();inputGain=outputGain=1;}
    void process(float* l,float* r,int n,double,const float* p)noexcept override {
        if(!l||!r||l==r||n<0)return;
        auto unit=[&](int i){return p&&std::isfinite(p[i])?std::clamp(p[i],0.f,1.f):.5f;};
        const float input=float(std::pow(10.,(unit(0)-.5)*36/20)),output=float(std::pow(10.,(unit(4)-.5)*24/20));
        for(int i=0;i<n;++i){inputGain+=float(pole*(input-inputGain));l[i]*=inputGain;r[i]*=inputGain;}
        chain.process(l,r,n,2*unit(1),2*unit(2),2*unit(3));
        for(int i=0;i<n;++i){outputGain+=float(pole*(output-outputGain));l[i]*=outputGain;r[i]*=outputGain;}
    }
};
}
bool validate(const State& state,std::string& error){
    if(state.cascade){if(!state.historical&&state.kind==Kind::vocal&&skellcore::matched::validHistoricalCascade(*state.cascade))return true;error="Invalid historical cascade.";return false;}
    if(state.historical){if(state.kind==Kind::vocal&&skellcore::matched::validHistoricalModel(*state.historical))return true;error="Invalid historical model.";return false;}
    using skellcore::matched::in;const auto& s=state.settings;
    if(state.kind!=Kind::vocal||!skellcore::matched::valid(s,44100)){error="Invalid shared vocal chain settings.";return false;}
    for(int k=0;k<8;++k)if(s.modulation[k]<skell::flangusfx::rawMin[k]||s.modulation[k]>skell::flangusfx::rawMax[k]){error="Invalid native modulation state.";return false;}
    constexpr int lo[]{0,0,0,1,0,1,0,0,0,-64,0,0,0,0,0},hi[]{20000,221,1536,100,100,200,221,200,20000,64,160,160,160,2048,2048};
    for(int k=0;k<15;++k)if(!in(s.room[k],lo[k],hi[k])){error="Invalid native room controls.";return false;}
    if(s.room[10]!=0){error="Matched room must be a wet-only send.";return false;}return true;
}
std::unique_ptr<Engine> prepare(const State& state,double rate,int block,std::string& error){
    if(block<1||block>8192||!validate(state,error)){if(error.empty())error="Invalid shared vocal block size.";return {};}
    try{if(state.cascade){auto e=std::make_unique<Historical<skellcore::matched::HistoricalCascade>>();if(e->init(rate,*state.cascade))return e;error="Invalid historical cascade configuration.";return {};}if(state.historical){auto e=std::make_unique<Historical<skellcore::matched::HistoricalModel>>();if(e->init(rate,*state.historical))return e;error="Invalid historical model configuration.";return {};}auto e=std::make_unique<Vocal>();if(e->init(rate,state))return e;error="Shared vocal native engines do not support this configuration.";}
    catch(...){error="Shared vocal chain could not allocate its prepared buffers.";}return {};
}
}

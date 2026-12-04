#include "NativeFlFourDSP.h"
#include "FlRawState.h"
#include "core/Effects.h"
#include "core/FruityDynamics.h"
#include "core/HarmlessFx.h"
#include "core/Reeverb2.h"
#include "core/MaximusFx.h"
#include "core/CpuFeatures.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <cstring>
#include <cstdio>

namespace skellpreset::nativeFl {
namespace {
constexpr int chunk=512;
struct Dynamics final : Engine {
    lynx::EffectParams parameters{};
    std::unique_ptr<lynx::Effect> effect;
    Dynamics(const skell::state::State& state,double rate) {
        lynx::fldyn::LimiterState native;
        native.version=state.version;native.sidechain=state.sidechain;native.exactCeiling=state.exactCeiling;
        std::copy(state.controls.begin(),state.controls.end(),native.p.begin());
        lynx::fldyn::limiterToParams(native,parameters.data());
        effect=lynx::fldyn::makeLimiter(&parameters);effect->prepare(rate);effect->reset();
    }
    int latency() const noexcept override{return effect->latencySamples();}
    void reset() noexcept override{effect->reset();}
    void process(float* l,float* r,int n,double bpm,const float* sl,const float* sr) noexcept override {
        if(!l||!r||l==r||n<=0)return;
        for(int at=0;at<n;at+=chunk){
            effect->setSidechain(sl?sl+at:nullptr,sr?sr+at:nullptr);
            effect->process(l+at,r+at,std::min(chunk,n-at),parameters,bpm);
        }
    }
};
struct Multiband final : Engine {
    lynx::hlfx::MaximusProcessor effect;
    Multiband(std::shared_ptr<const lynx::hlfx::MaximusPreset> preset,double rate,int mix) {
        effect.prepare(std::move(preset),rate,mix,0);effect.reset();
    }
    int latency() const noexcept override{return effect.latencySamples();}
    void reset() noexcept override{effect.reset();}
    void process(float* l,float* r,int n,double,const float*,const float*) noexcept override {
        if(l&&r&&l!=r&&n>0)effect.process(l,r,n);
    }
};
struct Room final : Engine {
    lynx::reeverb2::Engine effect;
    lynx::reeverb2::Settings settings;
    double tempo=120.;
    Room(lynx::reeverb2::Settings s,int rate):settings(s) {
        effect.reserve(rate,chunk);
        // Reserve the imported synchronized predelay at the lowest host tempo
        // before publication. Later 40-260 BPM changes must reuse this storage.
        effect.prepare(rate,settings,40.,true);effect.set(settings,tempo);effect.flush();
    }
    int latency() const noexcept override{return 0;}
    void reset() noexcept override{effect.flush();}
    void process(float* l,float* r,int n,double bpm,const float*,const float*) noexcept override {
        if(!l||!r||l==r||n<=0)return;
        const double next=std::isfinite(bpm)?std::clamp(bpm,40.,260.):120.;
        if(next!=tempo){effect.set(settings,next);tempo=next;}
        for(int at=0;at<n;at+=chunk)effect.process(l+at,r+at,std::min(chunk,n-at));
    }
};
bool roomState(const std::vector<std::uint8_t>& bytes,lynx::reeverb2::Settings& s) {
    if(bytes.size()<4)return false;
    const auto version=skell::state::read32(bytes,0);
    const std::size_t offset=version<10000?0:4;
    const std::size_t count=version==10001?15:13;
    if(version>=10000&&version!=10000&&version!=10001)return false;
    if(bytes.size()!=offset+4*count+(version<10000?1:2))return false;
    for(std::size_t k=0;k<count;++k){
        const auto value=skell::state::read32(bytes,offset+4*k);
        const auto range=lynx::reeverb2::ranges[k];
        if(value<range.lo||value>range.hi)return false;
        s.p[k]=value;
    }
    if(version>=10000){
        const auto a=bytes[offset+4*count],b=bytes[offset+4*count+1];
        if(a>1||b>1)return false;
        s.tempoPredelay=a!=0;s.midSide=b!=0;
    }
    return true;
}
bool multibandState(const std::vector<std::uint8_t>& original) {
    if(original.size()<4)return false;
    const auto bytes=lynx::hlfx::maximusStateAsV3(original);
    if(bytes.size()<522||bytes.size()>65536)return false;
    const auto header=std::uint32_t(skell::state::read32(bytes,0));
    const auto version=header>65535?header>>16:header;
    if(version<3||version>15)return false;
    constexpr int low[]{0,0,0,0,0,0,-1},high[]{65536,1,65536,1,10000,1000,65536};
    for(std::size_t i=0;i<7;++i){const auto v=skell::state::read32(bytes,4+4*i);if(v<low[i]||v>high[i])return false;}
    constexpr int bandLow[]{0,0,0,-1000,-1000,0,0,0,1,0,1,0,0};
    constexpr int bandHigh[]{3,2000,2000,1000,1000,2000,10000,10000,8,10000,8,10000,1};
    for(std::size_t b=0;b<4;++b)for(std::size_t i=0;i<13;++i){
        const auto v=skell::state::read32(bytes,4+4*(7+13*b+i));
        if(v<bandLow[i]||v>bandHigh[i])return false;
    }
    if(version>=7){const auto os=skell::state::read32(bytes,0x1f4);if(os<0||os>1)return false;}
    const std::size_t fixed=version>=7?0x1fa:version==6?0x1f9:version==5?0x1f5:version==4?0x1f1:0x1ee;
    std::size_t at=4+fixed;
    if(version>=14){
        if(bytes.size()-at<29||(bytes[at+8]&1u))return false; // modern linear-phase engine unavailable
        at+=29;
    }
    if(version>=15){if(bytes.size()-at<4)return false;at+=4;}
    // Validate every envelope before entering upstream code, including its
    // version-option lookups. Reject poisoned numbers rather than sanitize
    // an owner's saved curve into a different transfer function.
    for(int env=0;env<8;++env){
        if(at>bytes.size()||bytes.size()-at<32)return false;
        const int points=skell::state::read32(bytes,at+8);
        if(points<1||points>4096||static_cast<std::size_t>(points)>(bytes.size()-at-32)/24)return false;
        for(int i=0;i<points;++i){const auto pos=at+12+24*static_cast<std::size_t>(i);
            double dx=0.,y=0.;float tension=0.f;
            std::memcpy(&dx,bytes.data()+pos,8);std::memcpy(&y,bytes.data()+pos+8,8);std::memcpy(&tension,bytes.data()+pos+16,4);
            if(!std::isfinite(dx)||dx<0.||dx>1.e6||!std::isfinite(y)||std::abs(y)>1.e6||!std::isfinite(tension)||std::abs(tension)>1.f)return false;
        }
        at+=32+24*static_cast<std::size_t>(points);
    }
    return true;
}
}
bool validate(const State& s,std::string& error) {
    error.clear();
    const auto fail=[&](const char* why){error=why;return false;};
    if(s.original.empty()||s.original.size()>65536||s.bank.size()>65536||
       (s.kind!=Kind::soundgoodizer&&!s.bank.empty()))return fail("Invalid native FL state framing.");
    try {
        if(s.kind==Kind::limiter){
            const auto raw=skell::state::decode(skell::state::Kind::limiter,s.original);
            return raw&&raw->sidechain==0?true:fail("Invalid Limiter state or unbound sidechain.");
        }
        if(s.kind==Kind::reeverb2){lynx::reeverb2::Settings settings;return roomState(s.original,settings)?true:fail("Invalid Reeverb 2 state.");}
        if(s.kind!=Kind::maximus&&s.kind!=Kind::soundgoodizer)return fail("Unknown native FL effect.");
        const bool sg=s.kind==Kind::soundgoodizer;
        if(sg&&(s.original.size()!=12||skell::state::read32(s.original,0)!=3||
            skell::state::read32(s.original,4)<0||skell::state::read32(s.original,4)>3||
            skell::state::read32(s.original,8)<0||skell::state::read32(s.original,8)>1000))return fail("Invalid Soundgoodizer state.");
        const auto& bytes=sg?s.bank:s.original;
        if(!multibandState(bytes)||!lynx::hlfx::makeMaximusPreset(bytes,sg?lynx::hlfx::MaximusBuild::soundgoodizer:lynx::hlfx::MaximusBuild::shared))
            return fail("Invalid Maximus bank, curves or controls.");
        return true;
    }catch(const std::exception&){return fail("Native FL state validation failed.");}
}
std::unique_ptr<Engine> prepare(const State& state,double sampleRate,int maxBlock,std::string& error) {
    if(!validate(state,error))return {};
    const auto fail=[&](const char* message)->std::unique_ptr<Engine>{error=message;return {};};
    if(!std::isfinite(sampleRate)||sampleRate<8000.||sampleRate>192000.||maxBlock<1||maxBlock>65536)
        return fail("Unsupported native FL preparation geometry.");
    if(state.original.empty()||state.original.size()>65536||state.bank.size()>65536)
        return fail("Invalid native FL state size.");
    try {
        (void)lynx::cpu::level(); // Initialize CPU dispatch outside processing.
        std::unique_ptr<Engine> result;
        switch(state.kind){
        case Kind::limiter:{
            auto decoded=skell::state::decode(skell::state::Kind::limiter,state.original);
            if(!decoded)return fail("Invalid original Fruity Limiter state.");
            if(decoded->sidechain!=0)return fail("Imported Limiter sidechain routing is not bound yet.");
            if(state.recording)decoded->controls[3]=0;
            result=std::make_unique<Dynamics>(*decoded,sampleRate);break;
        }
        case Kind::maximus:case Kind::soundgoodizer:{
            const bool sg=state.kind==Kind::soundgoodizer;
            int mix=-1;
            if(sg){
                if(state.original.size()!=12||skell::state::read32(state.original,0)!=3||
                   skell::state::read32(state.original,4)<0||skell::state::read32(state.original,4)>3)
                    return fail("Invalid original Soundgoodizer state.");
                mix=skell::state::read32(state.original,8);
                if(mix<0||mix>1000||state.bank.empty())return fail("Soundgoodizer needs its original A-D bank data.");
            } else if(!state.bank.empty())return fail("Unexpected Maximus bank data.");
            if(!multibandState(sg?state.bank:state.original))return fail("Invalid Maximus control ranges or state version.");
            auto renderState=sg?state.bank:state.original;
            if(state.recording){
                auto blob=lynx::maximusfx::pack({sg?lynx::hlfx::MaximusBuild::soundgoodizer:lynx::hlfx::MaximusBuild::shared,-1,renderState});
                for(int control:{4,52})blob=lynx::maximusfx::withStateParam(blob,control,0);
                const auto changed=lynx::maximusfx::unpack(blob);if(!changed)return fail("Recording-mode state unavailable.");
                renderState=changed->state;
            }
            auto preset=lynx::hlfx::makeMaximusPreset(renderState,
                sg?lynx::hlfx::MaximusBuild::soundgoodizer:lynx::hlfx::MaximusBuild::shared);
            if(!preset)return fail("Unsupported or corrupt Maximus curve/state data.");
            if(mix<0)mix=lynx::hlfx::maximusMixParameter(*preset);
            result=std::make_unique<Multiband>(std::move(preset),sampleRate,mix);break;
        }
        case Kind::reeverb2:{
            lynx::reeverb2::Settings settings;
            if(!roomState(state.original,settings))return fail("Invalid original Fruity Reeverb 2 state.");
            result=std::make_unique<Room>(settings,static_cast<int>(sampleRate));break;
        }
        default:return fail("Unknown native FL effect.");
        }
        if(result->latency()<0||result->latency()>65536)return fail("Native FL effect exceeds the PDC budget.");
        return result;
    } catch(const std::exception&){return fail("Native FL engine preparation failed.");}
}
std::string controlText(Kind kind,int index,int value){
    if(kind==Kind::maximus)return lynx::maximusfx::stateParamText(index,value);
    if(kind==Kind::limiter){if(index==18)return value?"On":"Off";if(index<0||index>=18)return {};
        const auto k=(size_t)index;return lynx::fldyn::limiterParamText(index,float(value-skell::state::limiterMin[k])/float(skell::state::limiterMax[k]-skell::state::limiterMin[k]));}
    if(kind==Kind::soundgoodizer){if(index==1)return std::string(1,char('A'+std::clamp(value,0,3)));char text[24];std::snprintf(text,sizeof(text),"%.1f%%",value/10.);return text;}
    if(index>=15)return value?"On":"Off";
    if(index<0)return {};const auto range=lynx::reeverb2::ranges[(size_t)index];return lynx::reeverb2ParamText(index,float(value-range.lo)/float(range.hi-range.lo));
}
std::vector<Control> controls(const State& s){
    std::string error;if(!validate(s,error))return {};
    std::vector<Control> out;
    if(s.kind==Kind::maximus){
        const auto blob=lynx::maximusfx::pack({lynx::hlfx::MaximusBuild::shared,-1,s.original});
        const auto& table=lynx::maximusfx::stateParams();
        for(int i=0;i<(int)table.size();++i)if(const auto v=lynx::maximusfx::stateParam(blob,i))
            out.push_back({table[(size_t)i].name,lynx::maximusfx::stateParamText(i,*v),table[(size_t)i].minimum,table[(size_t)i].maximum,*v});
    }else if(s.kind==Kind::limiter){
        for(int i=0;i<18;++i){const int v=skell::state::read32(s.original,4+4*(size_t)i),lo=skell::state::limiterMin[(size_t)i],hi=skell::state::limiterMax[(size_t)i];
            out.push_back({lynx::fldyn::limiterParamName(i),lynx::fldyn::limiterParamText(i,float(v-lo)/float(hi-lo)),lo,hi,v});}
        out.push_back({"Exact ceiling",(s.original[168]&1)?"On":"Off",0,1,s.original[168]&1});
    }else if(s.kind==Kind::soundgoodizer){
        const int amount=skell::state::read32(s.original,8),preset=skell::state::read32(s.original,4);
        out.push_back({"Amount",std::to_string(amount/10.f)+"%",0,1000,amount});
        out.push_back({"Character",std::string(1,char('A'+preset)),0,3,preset});
    }else{
        const char* names[]{"Low cut","High cut","Predelay","Room size","Diffusion","Decay","High damping","Bass multiplier","Crossover","Stereo separation","Dry","Early reflections","Wet","Modulation speed","Modulation depth"};
        const int version=skell::state::read32(s.original,0),offset=version<10000?0:4,count=version==10001?15:13;
        for(int i=0;i<count;++i){const auto r=lynx::reeverb2::ranges[(size_t)i];const int v=skell::state::read32(s.original,(size_t)(offset+4*i));
            out.push_back({names[i],lynx::reeverb2ParamText(i,float(v-r.lo)/float(r.hi-r.lo)),r.lo,r.hi,v});}
        if(version>=10000)for(int i=0;i<2;++i){const int v=s.original[(size_t)(offset+4*count+i)];out.push_back({i?"Mid / side":"Tempo predelay",v?"On":"Off",0,1,v,15+i});}
    }
    return out;
}
bool editControl(State& s,int index,int value,const std::vector<std::uint8_t>& bank,std::string& error){
    const auto table=controls(s);
    if(index<0||index>=(int)table.size()||value<table[(size_t)index].minimum||value>table[(size_t)index].maximum){error="Control outside the native range.";return false;}
    auto next=s;
    if(s.kind==Kind::maximus){
        const auto packed=lynx::maximusfx::pack({lynx::hlfx::MaximusBuild::shared,-1,s.original});
        const auto changed=lynx::maximusfx::unpack(lynx::maximusfx::withStateParam(packed,index,value));
        if(!changed){error="Unsupported Maximus edit.";return false;}next.original=changed->state;
    }else if(s.kind==Kind::limiter){
        if(index==18)next.original[168]=static_cast<std::uint8_t>((next.original[168]&~1u)|(unsigned)value);
        else skell::state::put32(next.original,4+4*(size_t)index,value);
    }else if(s.kind==Kind::soundgoodizer){
        skell::state::put32(next.original,index?4:8,value);
        if(index&&value!=table[1].value){if(bank.empty()){error="Selected Soundgoodizer bank is not installed.";return false;}next.bank=bank;}
    }else{
        const int version=skell::state::read32(s.original,0),offset=version<10000?0:4,count=version==10001?15:13;
        if(index<count)skell::state::put32(next.original,(size_t)(offset+4*index),value);
        else next.original[(size_t)(offset+4*count+index-count)]=(std::uint8_t)value;
    }
    if(!validate(next,error))return false;s=std::move(next);return true;
}
}

#include "../Source/chain/NativeFlFourDSP.h"
#include "../Source/chain/NativeFlRack.h"
#include "../Source/chain/FlRawState.h"
#include "../Source/chain/FlMixerInventory.h"
#include "fixtures/NativeFlStates.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <new>
static std::atomic<unsigned long long> allocations{0};
void* operator new(std::size_t n){allocations.fetch_add(1,std::memory_order_relaxed);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete[](void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
void operator delete[](void* p,std::size_t) noexcept{std::free(p);}
using namespace skellpreset;
static std::vector<std::uint8_t> read(const std::string& file){std::ifstream stream(file,std::ios::binary);return {std::istreambuf_iterator<char>(stream),{}};}
static bool exercise(const nativeFl::State& state,double rate){
    std::string error;
    auto effect=nativeFl::prepare(state,rate,1024,error);
    if(!effect){std::fprintf(stderr,"native kind=%d rate=%.0f: %s\n",int(state.kind),rate,error.c_str());return false;}
    std::array<float,1024> l{},r{};
    double peak=0.;
    const auto before=allocations.load(std::memory_order_relaxed);
    for(int block=0;block<180;++block){
        constexpr int sizes[]{32,64,128,256,512,777,1024};const int n=sizes[block%7];
        for(int i=0;i<n;++i){l[std::size_t(i)]=.12f*std::sin(float(block*1024+i)*.071f);r[std::size_t(i)]=-.8f*l[std::size_t(i)];}
        effect->process(l.data(),r.data(),n,block<60?120.:block<120?40.:260.);
        for(int i=0;i<n;++i){
            if(!std::isfinite(l[std::size_t(i)])||!std::isfinite(r[std::size_t(i)]))return false;
            peak=std::max(peak,double(std::max(std::abs(l[std::size_t(i)]),std::abs(r[std::size_t(i)]))));
        }
    }
    const auto extra=allocations.load(std::memory_order_relaxed)-before;
    std::printf("native kind=%d rate=%.0f peak=%.9g latency=%d callback_new=%llu\n",int(state.kind),rate,peak,effect->latency(),extra);
    return peak>0.&&extra==0;
}
int main(int argc,char** argv){
    using nativeFl::Kind;std::string error;
    for(auto kind:{Kind::limiter,Kind::maximus,Kind::soundgoodizer,Kind::reeverb2}){
        nativeFl::State invalid;invalid.kind=kind;invalid.original={1,2,3};
        if(nativeFl::prepare(invalid,48000.,512,error)||error.empty())return 1;
    }
    nativeFl::State limiter;limiter.kind=Kind::limiter;limiter.original.resize(169);
    skell::state::put32(limiter.original,0,7);
    constexpr int values[]{1000,1000,1000,1115,3,5000,3,2882,1000,0,0,0,6666,1,650,1000,0,4187};
    for(std::size_t k=0;k<18;++k)skell::state::put32(limiter.original,4+4*k,values[k]);
    nativeFl::State room;room.kind=Kind::reeverb2;room.original.resize(66);skell::state::put32(room.original,0,10001);
    constexpr int rv[]{75,40,0,50,100,15,40,100,500,0,128,64,64,684,0};
    for(std::size_t k=0;k<15;++k)skell::state::put32(room.original,4+4*k,rv[k]);
    for(double rate:{44100.,48000.,96000.,192000.})if(!exercise(limiter,rate)||!exercise(room,rate))return 2;
    for(int type:{55,56})for(double rate:{44100.,48000.,96000.,192000.})if(!exercise(nativeFlFixture::make(type),rate))return 14;
    // Editing must expose every stored control, reject invalid writes and
    // preserve every unrelated byte/curve when a setting is restored.
    for(const auto& initial:{limiter,room,nativeFlFixture::make(55),nativeFlFixture::make(56)}){
        const auto table=nativeFl::controls(initial);if(table.empty())return 17;
        if(initial.kind==Kind::maximus&&table.size()!=59)return 18;
        for(int i=0;i<(int)table.size();++i){auto edited=initial;const auto& c=table[(size_t)i];
            if(nativeFl::editControl(edited,i,c.maximum+1,{},error)||edited.original!=initial.original)return 19;
            const int value=c.value==c.maximum?c.minimum:c.value+1;
            if(!nativeFl::editControl(edited,i,value,initial.bank,error)||!nativeFl::validate(edited,error))return 20;
            if(!nativeFl::editControl(edited,i,c.value,initial.bank,error)||edited.original!=initial.original||edited.bank!=initial.bank)return 21;
        }
    }
    {
        auto state=nativeFlFixture::make(55);
        auto bad=state;bad.original.resize(522);skell::state::put32(bad.original,0,14);
        if(nativeFl::validate(bad,error))return 15;
        bad=state;const double poison=std::numeric_limits<double>::quiet_NaN();
        std::memcpy(bad.original.data()+498+12,&poison,8);
        if(nativeFl::validate(bad,error))return 16;
    }
    {
        nativeFl::Rack rack;nativeFl::Rack::States wanted{};wanted[0]=limiter;
        if(!rack.replaceAll(wanted,48000.,1024,error)||!rack.ready(0,54))return 6;
        {
            nativeFl::Rack::ReadScope held(rack);
            if(!rack.replaceAll(wanted,48000.,1024,error)||!rack.replaceAll(wanted,48000.,1024,error))return 7;
            if(rack.replaceAll(wanted,48000.,1024,error)||error.empty())return 8;
            std::array<float,64> l{},r{};l[0]=r[0]=.1f;
            const auto before=allocations.load();
            if(held.latency(0,54)!=96||held.process(0,55,l.data(),r.data(),64,120.)||
               !held.process(0,54,l.data(),r.data(),64,120.)||allocations.load()!=before)return 9;
            rack.invalidateAll();
            if(!held.process(0,54,l.data(),r.data(),64,120.))return 10;
        }
        rack.reclaim();
        if(!rack.replaceAll(wanted,48000.,1024,error))return 11;
        auto corrupt=limiter;corrupt.original={1,2,3};
        if(rack.replaceOne(0,corrupt,48000.,1024,error)||!rack.ready(0,54))return 12;
        // An unrelated slot import must retain the running first insert.
        if(!rack.replaceOne(1,room,48000.,1024,error)||!rack.ready(0,54)||!rack.ready(1,57))return 13;
    }
    if(argc==3){
        const auto source=read(argv[1]);const auto inventory=flimport::inspect(source);
        int found=0;
        for(const auto& record:inventory.records){
            nativeFl::State state;state.original=record.payload;
            if(record.name=="Fruity Limiter")state.kind=Kind::limiter;
            else if(record.name=="Maximus")state.kind=Kind::maximus;
            else if(record.name=="Fruity Reeverb 2")state.kind=Kind::reeverb2;
            else if(record.name=="Soundgoodizer"){
                state.kind=Kind::soundgoodizer;
                if(state.original.size()!=12)return 3;
                const auto preset=skell::state::read32(state.original,4);if(preset<0||preset>3)return 3;
                state.bank=read(std::string(argv[2])+"/"+char('a'+preset)+".dat");
            }else continue;
            const auto original=state.original;
            for(double rate:{44100.,48000.,96000.,192000.})if(!exercise(state,rate)||state.original!=original)return 4;
            ++found;
        }
        if(found!=4)return 5;
    }
    for(int type:{54,55,56}){
        auto state=nativeFlFixture::make(type);const auto original=state.original,bank=state.bank;state.recording=true;
        for(double rate:{44100.,48000.,96000.,192000.}){
            std::string error;auto engine=nativeFl::prepare(state,rate,512,error);
            if(!engine||engine->latency()!=0||state.original!=original||state.bank!=bank){std::fprintf(stderr,"Recording mode type=%d rate=%g failed: %s\n",type,rate,error.c_str());return 31;}
        }
    }
    std::puts("PASS native FL engine validation and reversible zero-lookahead recording mode");
}

#include "../Source/chain/FlMixerInventory.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace skellpreset::flimport;

static void le32(Bytes& b, std::size_t p, std::uint32_t n){
    for(unsigned k=0;k<4;++k)b[p+k]=static_cast<std::uint8_t>(n>>(8*k));
}
static void appendEvent(Bytes& b, unsigned id, const Bytes& payload){
    b.push_back(static_cast<std::uint8_t>(id));
    if(id>=192){auto n=payload.size();while(n>=128){b.push_back(static_cast<std::uint8_t>((n&127)|128));n>>=7;}b.push_back(static_cast<std::uint8_t>(n));}
    b.insert(b.end(),payload.begin(),payload.end());
}
static Bytes fixture(bool shortAC, bool named=true, bool duplicate=false){
    Bytes b{'F','L','h','d',6,0,0,0,0x40,0,0,0,0,0,'F','L','d','t',0,0,0,0};
    if(shortAC){
        const Bytes prefix{0xc7,12,'2','6','.','1','.','6','.','5','6','3','9',0,0x9f,7,22,0,0,0xa9,15,0,0,0,0x1c,1,0xac,1,1,0};
        b.insert(b.end(),prefix.begin(),prefix.end());
        Bytes marker;for(char c: "FL Studio 26.1.6.5639.5639"){marker.push_back(static_cast<std::uint8_t>(c));marker.push_back(0);}appendEvent(b,192,marker);
    }else appendEvent(b,172,{1,1,0,0});
    if(named)appendEvent(b,201,{'T','e','s','t',0});
    appendEvent(b,213,{1,2,3,4});
    for(unsigned s=0;s<10;++s)appendEvent(b,98,{static_cast<std::uint8_t>(duplicate&&s==1?0:s),0});
    Bytes controls(384);for(unsigned k=0;k<20;++k){const auto p=12*k;controls[p+4]=k&1;controls[p+5]=0x1f;controls[p+6]=k/2;le32(controls,p+8,k%2?12800:1);}
    le32(controls,8,0);le32(controls,20,6400); // nondefault bypass and wet
    appendEvent(b,225,controls);le32(b,18,static_cast<std::uint32_t>(b.size()-22));return b;
}
int main(int argc,char**argv){
    for(bool modern:{false,true}){
        const auto b=fixture(modern);const auto v=inspect(b);
        assert(v.error.empty()&&v.mixerSettingsValid&&v.records.size()==1);
        assert(v.records[0].name=="Test"&&v.records[0].payload==Bytes({1,2,3,4}));
        assert(v.records[0].mixerSlot==0&&!v.mixerSlots[0].enabled&&v.mixerSlots[0].wet==.5f&&v.sourceMixer==b);
        for(std::size_t cut=0;cut<b.size();++cut){const auto partial=inspect(Bytes(b.begin(),b.begin()+static_cast<std::ptrdiff_t>(cut)));assert(!partial.error.empty()||!partial.mixerSettingsValid);}
        auto bad=b;bad.pop_back();assert(!inspect(bad).error.empty());
    }
    assert(!inspect(fixture(true,false)).error.empty());
    assert(!inspect(fixture(true,true,true)).error.empty());
    for(int i=1;i<argc;++i){
        std::ifstream f(argv[i],std::ios::binary);Bytes b((std::istreambuf_iterator<char>(f)),{});
        const auto old=inspectLayout(b,false);assert(!old.records.empty()&&old.records.front().name.empty());
        const auto v=inspect(b);assert(v.error.empty()&&v.mixerSettingsValid);
        assert(i<=3);assert(v.records.size()==(i==1?2:i==2?6:10));
        std::cout<<argv[i]<<" validated slots:\n";
        for(auto&r:v.records){std::cout<<r.mixerSlot+1<<" "<<r.name<<" "<<r.payload.size()<<" bytes, wet="<<v.mixerSlots[r.mixerSlot].wet<<" enabled="<<v.mixerSlots[r.mixerSlot].enabled<<'\n';assert(!r.name.empty());}
        assert(v.records.front().name==(i==3?"Fruity Wrapper":"Fruity Parametric EQ 2"));
        if(i==1){assert(v.records[1].name=="Fruity Wrapper");assert(v.records[0].mixerSlot==0);assert(v.sourceMixer==b);}
        else if(i==2){assert(v.records.front().mixerSlot==1);assert(v.records.back().name=="Fruity Convolver"&&v.records.back().payload.size()==1090814);assert(!v.mixerSlots[9].enabled);assert(v.sourceMixer.empty());}
        else{
            const std::array<const char*,10> names{"Fruity Wrapper","Fruity Parametric EQ 2","Fruity Parametric EQ 2","Fruity Limiter","Fruity Wrapper","Fruity Wrapper","Soundgoodizer","Fruity Limiter","Fruity Wrapper","Fruity Convolver"};
            const std::array<std::size_t,10> sizes{13178,354,354,169,3352,6519,12,169,3445,1090814};
            const std::array<bool,10> enabled{false,true,true,true,true,true,true,false,false,false};
            for(std::size_t slot=0;slot<names.size();++slot){
                assert(v.records[slot].name==names[slot]&&v.records[slot].payload.size()==sizes[slot]);
                assert(v.records[slot].mixerSlot==static_cast<int>(slot)&&v.mixerSlots[slot].enabled==enabled[slot]);
                assert(std::abs(v.mixerSlots[slot].wet-(slot==9?1762.f/12800.f:1.f))<1.e-6f);
            }
            assert(i32(v.records[1].payload,144)==265&&v.sourceMixer.empty());
        }
        auto bad=b;bad.pop_back();assert(!inspect(bad).error.empty());
    }
    std::cout<<"PASS legacy/FL26 synthetic cases, malformed rejection and supplied fixtures\n";
}

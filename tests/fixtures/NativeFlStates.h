#pragma once
// Synthetic public fixtures. No vendor preset-bank or owner FST bytes.
#include "../../Source/chain/NativeFlFourDSP.h"
#include "../../Source/chain/FlRawState.h"
#include <cstring>
namespace nativeFlFixture {
inline skellpreset::nativeFl::State make(int type){
    using namespace skellpreset::nativeFl;
    State s;s.kind=static_cast<Kind>(type-54);
    if(type==54){
        s.original.resize(169);skell::state::put32(s.original,0,7);
        constexpr int raw[]{1000,1000,1000,1115,3,5000,3,2882,1000,0,0,0,6666,1,650,1000,0,4187};
        for(std::size_t i=0;i<18;++i)skell::state::put32(s.original,4+4*i,raw[i]);
    }else if(type==57){
        s.original.resize(66);skell::state::put32(s.original,0,10001);
        constexpr int raw[]{75,40,0,50,100,15,40,100,500,0,128,64,64,684,0};
        for(std::size_t i=0;i<15;++i)skell::state::put32(s.original,4+4*i,raw[i]);
    }else{
        std::vector<std::uint8_t> bank(498+8*80);skell::state::put32(bank,0,3);
        constexpr int globals[]{18000,0,48000,0,0,1000,-1};
        for(std::size_t i=0;i<7;++i)skell::state::put32(bank,4+4*i,globals[i]);
        constexpr int band[]{0,1000,1000,0,0,1000,1000,1000,1,1000,1,0,0};
        for(std::size_t b=0;b<4;++b)for(std::size_t i=0;i<13;++i)skell::state::put32(bank,4+4*(7+13*b+i),band[i]);
        for(std::size_t env=0;env<8;++env){const auto at=498+env*80;skell::state::put32(bank,at+8,2);
            const double one=1.;std::memcpy(bank.data()+at+36,&one,8);std::memcpy(bank.data()+at+44,&one,8);
        }
        if(type==55)s.original=std::move(bank);
        else{s.bank=std::move(bank);s.original.resize(12);skell::state::put32(s.original,0,3);skell::state::put32(s.original,8,500);}
    }
    return s;
}
}

#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../Source/chain/FlVst3PresetBridge.h"
#include <cassert>
#include <iostream>
using namespace skellpreset::flimport;
using vst3bridge::put;
static void chunk(Bytes& b,unsigned tag,const Bytes& data){put(b,tag,4);put(b,data.size(),8);b.insert(b.end(),data.begin(),data.end());}
static Record fixture(bool controller=true){
    Bytes payload,outer,head(64);head[0]=1;put(payload,1,4);
    chunk(payload,1,head);chunk(payload,3,{9,8,7});if(controller)chunk(payload,2,{4,5});chunk(payload,4,{1,0,0,0,42,0,0,0});
    put(outer,12,4);chunk(outer,52,{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15});chunk(outer,53,payload);chunk(outer,55,{'x','.','V','S','T','3'});
    return {"Fruity Wrapper",outer};
}
int main(){
    for(bool controller:{false,true}){
        const auto r=fixture(controller);auto result=makeVst3PresetCandidate(r);assert(result.error.empty());const auto& b=result.bytes;
        assert(std::string(b.begin(),b.begin()+4)=="VST3");assert(std::string(b.begin()+8,b.begin()+40)=="000102030405060708090A0B0C0D0E0F");
        assert(u32(b,40)==(controller?53:51));assert(b[48]==9&&b[49]==8&&b[50]==7);
        const auto list=u32(b,40);assert(std::string(b.begin()+list,b.begin()+list+4)=="List");assert(u32(b,list+4)==(controller?2u:1u));
        assert(u32(b,list+12)==48&&u32(b,list+20)==3);
        if(controller){assert(b[51]==4&&b[52]==5);assert(std::string(b.begin()+list+28,b.begin()+list+32)=="Cont");assert(u32(b,list+32)==51&&u32(b,list+40)==2);}
        for(std::size_t n=0;n<r.payload.size();++n){auto bad=r;bad.payload.resize(n);assert(!makeVst3PresetCandidate(bad).error.empty());}
        auto bad=r;chunk(bad.payload,52,Bytes(16,1));assert(!makeVst3PresetCandidate(bad).error.empty());
        bad=r;bad.name="Fruity Chorus";assert(!makeVst3PresetCandidate(bad).error.empty());
        bad=r;bad.payload[4+12+16+12+4+12]=2;assert(!makeVst3PresetCandidate(bad).error.empty());
    }
    std::cout<<"FL VST3 bridge framing and rejection tests passed\n";
}

#include <JuceHeader.h>
#include "../Source/chain/NativeMatchedVocalSerialization.h"
#include "../Source/chain/PresetPackage.h"
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <new>
static thread_local bool trackAllocations=false;
static thread_local std::size_t callbackAllocations=0;
void* operator new(std::size_t n){if(trackAllocations)++callbackAllocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
static juce::String recipe(){return R"JSON({"schema":"skell.native-vocal-style.v1","recipe":{"direct":{"highpass_hz":80,"input_db":0,"bells":[],"compressor":[3,90,-24,0.3],"deess":0.2,"drive":0.2},"flangus":[3,420,530,17,90,-18,76,80],"room_controls":[200,80,8,45,90,8,80,100,500,-30,0,70,100,400,20],"send_sos":[[1,0,0,1,0,0],[1,0,0,1,0,0]],"delay_s":0.12,"feedback":0.25,"offset_ms":13,"delay_mod":0.01,"send_high_hz":5100,"duck_depth":0.5,"duck_release_ms":180,"motion_mix":0.1,"echo_mix":0.15,"room_mix":0.2,"wet_width":1.2,"output_db":-6}})JSON";}
int main(){
    using namespace skellpreset;auto state=nativeMatch::decode(59,recipe());if(!state||nativeMatch::decode(58,recipe()))return 1;
    if(nativeMatch::decode(59,juce::String::repeatedString("[",20)+"0"+juce::String::repeatedString("]",20)))return 2;
    for(int rate:{32000,44100,48000,88200,96000,192000}){
        std::string error;auto a=nativeMatch::prepare(*state,rate,512,error),b=nativeMatch::prepare(*state,rate,127,error);if(!a||!b||a->latency()!=20)return 3;
        const int n=rate/2;std::vector<float> l(n),r(n);for(int i=0;i<n;++i){l[i]=float(.08*std::sin(i*.13));r[i]=float(.07*std::cos(i*.17));}auto u=l,v=r;std::array<float,16> p{};p.fill(.5f);
        callbackAllocations=0;trackAllocations=true;
        a->process(l.data(),r.data(),n,120,p.data());for(int i=0;i<n;i+=127)b->process(u.data()+i,v.data()+i,std::min(127,n-i),120,p.data());
        trackAllocations=false;if(callbackAllocations)return 9;
        float delta=0;for(int i=0;i<n;++i){delta=std::max({delta,std::abs(l[i]-u[i]),std::abs(r[i]-v[i])});if(!std::isfinite(l[i])||!std::isfinite(r[i]))return 4;}if(delta>2e-6f)return 5;
        a->reset();u=l;v=r;a->process(u.data(),v.data(),0,120,p.data());
        std::array<float,127> stressL{},stressR{};float stressPeak=0;
        callbackAllocations=0;trackAllocations=true;
        for(int block=0;block<32;++block){
            for(int i=0;i<127;++i){stressL[i]=float(.16*std::sin((block*127+i)*.13));stressR[i]=float(.14*std::cos((block*127+i)*.17));}
            p[1]=p[2]=p[3]=(block&1)?1.f:0.f;a->process(stressL.data(),stressR.data(),127,120,p.data());
            for(int i=0;i<127;++i){if(!std::isfinite(stressL[i])||!std::isfinite(stressR[i]))return 10;stressPeak=std::max({stressPeak,std::abs(stressL[i]),std::abs(stressR[i])});}
        }
        trackAllocations=false;if(callbackAllocations||stressPeak>1.f)return 11;
        std::printf("%d Hz actual native vocal chain: max block delta %.9g, PDC %d, zero callback C++ allocations; +6 dB/control stress peak %.9g\n",rate,double(delta),a->latency(),double(stressPeak));
    }
    package::Document doc;doc.slots[0].type=59;doc.slots[0].enabled=true;doc.slots[0].nativeMatchState=recipe();
    const auto path=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("skell-native-match",".skellpreset");
    if(package::write(path,doc).failed())return 6;package::Document copy;const auto read=package::read(path,copy);path.deleteFile();
    if(read.failed()||copy.slots[0].nativeMatchState!=recipe())return 7;
    doc.slots[0].nativeMatchState="{}";if(package::write(path,doc).wasOk()){path.deleteFile();return 8;}
    std::puts("PASS actual native chain, bounded recipe and preset roundtrip");
}

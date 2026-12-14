#include "../Source/chain/BasicDSP.h"
#include "../Source/chain/ModulationFX.h"
#include "../Source/chain/StudioDelayDSP.h"
#include "../Source/chain/VoxRackFX.h"
#include <cstdio>
#include <cstdlib>
#include <new>
static bool tracking=false;
static std::size_t allocations=0,frees=0;
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(p&&tracking)++frees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
int main(){
    using namespace skellpreset::dsp;
    std::vector<float> a;
    prepareZeroed(a,192000);a[19]=.8f;
    const auto high=a.capacity();
    tracking=true;prepareZeroed(a,192000);tracking=false;
    if(allocations||frees||a[19]!=0.f)return 1;
    prepareZeroed(a,48000);if(a.capacity()>=high||a.size()!=48000)return 2;
    const auto low=a.capacity();
    for(float x:a)if(x!=0.f)return 3;
    // Reprepared delay equals a clean new delay, including automation and
    // rate transitions. Capacity reclamation is confined to prepare().
    Delay d,ref; d.prepare(192000.,1.f);const auto old=d.memory[0].capacity()+d.memory[1].capacity();
    d.prepare(48000.,1.f);ref.prepare(48000.,1.f);
    const auto now=d.memory[0].capacity()+d.memory[1].capacity();
    if(now>=old)return 4;
    tracking=true;
    for(int i=0;i<100000;++i){
        if(i%127==0){d.configure(1+i%47990,.6f,3200.f);ref.configure(1+i%47990,.6f,3200.f);}
        const float x=i%97==0?.1f:0.f;
        if(d.process(x,-x)!=ref.process(x,-x))return 5;
    }
    tracking=false;if(allocations||frees)return 6;
    skellpreset::studio::StereoDelay studio;
    studio.prepare(192000.);const auto large=studio.storageBytes();
    studio.prepare(48000.);const auto small=studio.storageBytes();
    if(small>=large||small==0)return 7;
    tracking=true;studio.prepare(48000.);tracking=false;
    if(allocations||frees||studio.storageBytes()!=small)return 8;
    std::printf("PASS capacity reset: vector %zu -> %zu; classic stereo %zu -> %zu bytes; studio %zu -> %zu bytes; realtime allocations=%zu frees=%zu\n",high,low,old*sizeof(float),now*sizeof(float),large,small,allocations,frees);
}

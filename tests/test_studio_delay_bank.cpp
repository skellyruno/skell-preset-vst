#include "../Source/chain/StudioDelayBank.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <array>
#include <cmath>
#include <cstddef>

// Count ordinary allocations/deallocations in the binding/processing scope.
// No threads or over-aligned allocations are used by these DSP classes.
static bool tracking=false;
static std::size_t allocations=0, frees=0;
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(p&&tracking)++frees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}

int main(){
 using namespace skellpreset::studio;
 for(double rate:{44100.,48000.,96000.,192000.,384000.}){
  StudioDelayBank<16> bank;bank.prepare(rate);
  StereoDelay reference;reference.prepare(rate);
  if(bank.reserved()!=16||bank.bound()!=0)return 1;
  const auto full=bank.storageBytes();
  std::array<float,16> controls{.4f,.8f,.6f,1.f,.1f,.8f,.1f,.3f,.6f,1.f,.8f,.2f,1.f,0.f,.3f,.6f};
  tracking=true;
  auto* slot=bank.acquire(15);
  for(int k=14;k>=0;--k)if(!bank.acquire(static_cast<std::size_t>(k)))return 2;
  if(!slot||bank.bound()!=16||bank.acquire(16)||bank.acquire(15)!=slot)return 3;
  for(int n=0;n<static_cast<int>(rate*8.);++n){
   if(n%128==0){const double bpm=n<rate*6.5?40.:260.;reference.set(controls,bpm,true);slot->set(controls,bpm,true);}
   // Simulate type switching: don't process the old effect while suspended.
   if(n>rate*.5&&n<rate*.7)continue;
   const float l=n%971==0?.7f:.03f*std::sin(n*.017),r=n%1301==0?-.4f:.02f*std::cos(n*.025);
   std::array<float,2> a{},b{};
   if(reference.process(l,r,.71f,&a)!=slot->process(l,r,.71f,&b)||a!=b)return 4;
  }
  tracking=false;
  // All sixteen acquired effects must retain independent state and accept
  // the original slot binding after suspension. Same-rate prepare must
  // not allocate or release storage and must clear every history.
  for(std::size_t k=0;k<16;++k){
   auto* e=bank.acquire(k);e->set(controls,120.);
   auto probe=controls;probe[0]=0.f;probe[2]=.3f;probe[12]=0.f;probe[1]=0.f;probe[7]=0.f;
   probe[9]=0.f;probe[10]=1.f;probe[11]=0.f;probe[15]=0.f;probe[3]=0.f;
   e->reset();e->set(probe,120.);
   const float value=.03f*static_cast<float>(k+1);
   float echoSum=0.f;
   for(int n=0;n<static_cast<int>(rate*.025)+3;++n){
    const auto y=e->process(n==0?value:0.f,0.f);echoSum+=y[0];
    if(y[1]!=0.f)return 8;
   }
   if(std::abs(echoSum-value)>1.e-5f)return 8;
  }
  tracking=true;bank.prepare(rate);tracking=false;
  if(bank.bound()!=0||bank.storageBytes()!=full||allocations||frees)return 9;
  auto* cleared=bank.acquire(15);cleared->set(controls,40.);
  for(int n=0;n<256;++n)if(cleared->process(0.f,0.f)!=std::array<float,2>{})return 10;
  // Smaller bank is a research policy only. Exhaustion fails explicitly,
  // without replacing a previously bound slot or allocating more memory.
  bank.prepare(rate,4);const auto four=bank.storageBytes();
  tracking=true;
  auto* a=bank.acquire(1);
  if(!a||!bank.acquire(6)||!bank.acquire(12)||!bank.acquire(15)||bank.acquire(0)||bank.acquire(1)!=a)return 5;
  tracking=false;
  bank.prepare(rate,2);const auto two=bank.storageBytes();
  if(four*4!=full||two*8!=full||allocations||frees)return 6;
  bank.prepare(44100.,2);if(bank.bound()!=0||bank.storageBytes()>two)return 7;
  std::printf("Studio Delay bank %.0f Hz: full=%zu four=%zu two=%zu allocations=%zu frees=%zu\n",rate,full,four,two,allocations,frees);
 }
 return 0;
}

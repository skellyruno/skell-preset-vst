#include "../Source/chain/MatchPolish.h"
#include "../Source/chain/AutoVocalMix.h"
#include <cassert>
#include <iostream>
using namespace skellpreset::liveMatch;namespace dsp=skellpreset::dsp;
int main(){
 for(double sr:{44100.,48000.,96000.,192000.}){
  Recipe base;base.output=0;base.ratio=1;base.highpassHz=0;auto selected=base;selected.selectiveDeess=.6f;
  assert(trialKey(base)!=trialKey(selected)&&PrefixCache::controls(base)!=PrefixCache::controls(selected));
  NativeCandidate plain(sr,base),selective(sr,selected);PolishDSP parity;parity.prepare(sr);parity.set({{.5f,.5f,0,.6f}});
  for(int i=0;i<sr*.3;++i){const float x=.2f*std::sin(2*dsp::pi*7800*i/sr);const auto a=plain.process(x,x),b=selective.process(x,x),c=parity.process(a[0],a[1]);assert(std::abs(b[0]-c[0])<1.e-6f&&std::abs(b[1]-c[1])<1.e-6f);}
  PolishDSP neutral;neutral.prepare(sr);PolishDSP t;t.prepare(sr);t.set({{.5f,.5f,0,1}});
  double vowelDry=0,vowelWet=0,sibDry=0,sibWet=0;
  for(int i=0;i<sr*2;++i){const float x=.12f*std::sin(2*dsp::pi*(i<sr?300.:7800.)*i/sr);const auto u=neutral.process(x,x),v=t.process(x,x);assert(u[0]==x&&u[1]==x&&v[0]==v[1]&&std::isfinite(v[0]));if(i>sr*.25&&i<sr){vowelDry+=x*x;vowelWet+=v[0]*v[0];}if(i>sr*1.25){sibDry+=x*x;sibWet+=v[0]*v[0];}}
  assert(std::abs(10*std::log10(vowelWet/vowelDry))<.15);assert(10*std::log10(sibWet/sibDry)<-3.5);
  Audio a;a.rate=sr;a.stereo.resize(size_t(sr*10)*2);
  for(size_t i=size_t(sr*3);i<a.frames();++i){const double time=i/sr;const float x=.15f*std::sin(2*dsp::pi*220*time);a.stereo[2*i]=a.stereo[2*i+1]=x;}
  const auto w=chooseCaptureWindow(a);assert(w.valid&&w.end<=a.frames());std::atomic<bool> cancel{true};assert(!optimizePolish(a,&cancel).valid);
  a.stereo.back()=NAN;assert(!chooseCaptureWindow(a).valid);assert(!optimizePolish(a).valid);
  std::cout<<sr<<" neutral exact, vowel/sibilance separation, silence and cancellation passed\n";
 }
 Audio a;a.rate=44100;for(size_t i=0;i<size_t(a.rate*8);++i){const double t=i/a.rate;const float x=.12f*std::sin(2*dsp::pi*220*t)+(.02f+(std::fmod(t,1.)>.8?.15f:0.f))*std::sin(2*dsp::pi*7800*t);a.stereo.insert(a.stereo.end(),{x,x});}
 const auto result=optimizePolish(a);assert(result.valid);if(result.changed){assert(result.after<result.before);assert(result.tested<=18);}
 std::cout<<"Polish selection changed="<<result.changed<<" score "<<result.before<<" -> "<<result.after<<" tested "<<result.tested<<"\n";
}

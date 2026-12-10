#include "../Source/chain/AutoVocalMix.h"
#include "../Source/chain/MatchCaptureWindow.h"
#include <chrono>
#include <fstream>
#include <iostream>
using namespace skellpreset::liveMatch;
static Audio phrase(double rate){
    Audio a;a.rate=rate;a.stereo.resize(size_t(rate*8)*2);
    for(size_t i=0;i<a.frames();++i){const double t=i/rate,p=std::fmod(t,1.);const float e=p<.82?float(.13*(.5+.5*std::sin(3.14159*p/.82))):0.f;const float x=e*float(std::sin(1382.3*t)+.19*std::sin(4146.9*t)+.08*std::sin(25132.7*t));a.stereo[2*i]=a.stereo[2*i+1]=x;}
    return a;
}
static bool check(const Audio& a, bool compare){
    const auto w=chooseCaptureWindow(a);if(!w.valid){std::cerr<<"no active capture window\n";return false;}
    Audio clip;clip.rate=a.rate;clip.stereo.assign(a.stereo.begin()+w.begin*2,a.stereo.begin()+w.end*2);
    const auto d=measure(clip,{0,clip.frames()},nullptr,nullptr,true);
    auto begin=std::chrono::steady_clock::now();
    auto fast=optimizeAutoMixReady(a,clip,d,MixStyle::Balanced);
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    const bool safe=fast.valid;
    std::cout<<a.rate<<" Hz fast "<<fast.tested<<" candidates "<<ms<<" ms valid="<<fast.valid<<" safe="<<safe;
    if(compare){begin=std::chrono::steady_clock::now();auto slow=optimizeAutoMix(clip,d,MixStyle::Balanced); const bool slowSafe=slow.valid&&validateAutoMixFullTake(a,slow.recipe,{});std::cout<<" deep "<<slow.tested<<" candidates "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<" ms valid="<<slow.valid<<" safe="<<slowSafe<<" output="<<slow.recipe.output;}
    std::cout<<'\n';if(!safe||fast.tested>autoMixCoreBudget+4||fast.recipe.delay.wet>0.f||fast.recipe.room.wet>0.f)return false;
    NativeCandidate chain(a.rate,fast.recipe);double dry=0,wet=0,peak=0;
    for(size_t i=0;i<a.frames();++i){const auto x=a.stereo[2*i],y=a.stereo[2*i+1];const auto v=chain.process(x,y);if(!std::isfinite(v[0])||!std::isfinite(v[1]))return false;peak=std::max({peak,double(std::abs(v[0])),double(std::abs(v[1]))});dry+=double(x)*x+double(y)*y;wet+=double(v[0])*v[0]+double(v[1])*v[1];}
    const auto gain=10*std::log10(wet/dry);std::cout<<"  full RMS gain "<<gain<<" dB, peak "<<20*std::log10(peak)<<" dBFS\n";return gain>=-1.05&&peak<=.841;
}
int main(int argc,char** argv){
    if(argc==3){Audio a;a.rate=std::stod(argv[2]);std::ifstream f(argv[1],std::ios::binary|std::ios::ate);if(!f)return 8;const auto bytes=f.tellg();if(bytes<=0||bytes%8!=0||bytes>std::streamoff(a.rate*20*8))return 9;a.stereo.resize(size_t(bytes)/4);f.seekg(0);if(!f.read(reinterpret_cast<char*>(a.stereo.data()),bytes))return 10;return check(a,true)?0:1;}
    for(double rate:{44100.,48000.,96000.,192000.}){
        using L=skellpreset::dsp::RecordingLeveler;
        L a,b;a.prepare(rate);b.prepare(rate);const auto p=L::controls(6.f,-2.f,65.f);a.set(p);b.set(p);
        for(int n=0;n<(int)(rate*.2);++n){
            const float l=n%331==0?2.f:.16f*std::sin(n*.11f),r=l*.37f;
            if(n%127==0)b.set(p);
            auto x=a.process(l,r),y=b.process(l,r);
            if(x!=y||!std::isfinite(x[0])||std::abs(x[0])>.795f||std::abs(x[1]-.37f*x[0])>1.e-6f)return 11;
        }
        a.reset();const auto first=a.process(1.f,.2f);if(first[0]<.793f||first[0]>.795f)return 12;
    }
    auto a=phrase(44100.);if(!check(a,true))return 1;
    Recipe quiet;quiet.ratio=1;quiet.output=-9; if(!validateAutoMixFullTake(a,quiet,{}))return 2;
    Recipe intentional;intentional.ratio=1;intentional.output=-9;MixIntent softer;softer.level=-.5f;if(!validateAutoMixFullTake(a,intentional,softer)||intentional.output> -8.99f)return 3;
    std::atomic<bool> stop{true};if(validateAutoMixFullTake(a,quiet,{},&stop))return 4;
    a.stereo.back()=std::numeric_limits<float>::quiet_NaN();if(validateAutoMixFullTake(a,quiet,{}))return 5;
    return 0;
}

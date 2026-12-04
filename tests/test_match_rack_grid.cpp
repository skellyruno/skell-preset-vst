#include "../Source/chain/LiveMatchOptimizer.h"
#include <iostream>
#include <iomanip>
#include <limits>
#include <fstream>
#include <string>
using namespace skellpreset;
using namespace liveMatch;

// Independent fixture: the production APVTS normalized parameter range is
// [0,1] with .001f steps. Build rack-equivalent kernels directly from the
// legal values. Do not use Match's new snapping helpers in the reference.
static float hostUnit(float x) {
    return std::clamp(.001f*std::floor(x/.001f+.5f),0.f,1.f);
}
static EffectChoice legal(EffectChoice e) {
    e.wet=hostUnit(e.wet);for(auto& p:e.p)p=hostUnit(p);return e;
}
static float trim(float x) {
    // Symmetric dB grid; tolerance below accounts for JUCE's offset origin.
    return std::clamp((float)(std::round((double)x*1000.)/1000.),-24.f,24.f);
}
static std::array<float,2> blend(std::array<float,2> x,std::array<float,2> y,float w) {
    for(size_t k=0;k<2;++k)x[k]+=(y[k]-x[k])*w;
    return x;
}
struct Error {
    double squared=0.,energy=0.;float peak=0.f;
    void add(const std::array<float,2>& a,const std::array<float,2>& b) {
        for(size_t k=0;k<2;++k){const auto d=a[k]-b[k];peak=std::max(peak,std::abs(d));squared+=(double)d*d;energy+=(double)b[k]*b[k];}
    }
    double nrmse() const {return std::sqrt(squared/std::max(1.e-20,energy));}
};
int main(int argc,char** argv){
    // Optional local owner-recording fixture: interleaved float32 stereo PCM.
    // The automated test remains fully self-contained and needs no private audio.
    std::vector<float> recording;
    double recordingRate=0.;float recordingGain=1.f;
    if(argc!=1){
        if(argc!=4)return 2;
        recordingRate=std::stod(argv[2]);recordingGain=dsp::dbToGain(std::stof(argv[3]));
        if(!std::isfinite(recordingRate)||recordingRate<8000.||recordingRate>192000.||!std::isfinite(recordingGain))return 2;
        std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
        if(!f)return 2;
        const auto size=f.tellg();
        if(size<=0||size%8!=0||size>std::streamoff(192000*2*4*20))return 2;
        recording.resize((size_t)size/sizeof(float));f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(recording.data()),size))return 2;
        for(float x:recording)if(!std::isfinite(x))return 2;
    }
    bool pass=true;
    const auto rates=recording.empty()?std::vector<double>{44100.,48000.,96000.,192000.}:std::vector<double>{recordingRate};
    for(double rate:rates){
        Recipe r;r.output=2.73143f;r.modulation=0;
        r.highpassHz=71.337f;r.low=-1.739f;r.high=3.214f;r.bodyDb=1.337f;r.presenceDb=-2.473f;r.contourDb={{.817f,-1.253f,2.391f}};
        r.threshold=-23.735f;r.ratio=3.149f;r.makeup=2.517f;r.attackMs=18.361f;r.releaseMs=137.437f;
        r.deess=true;r.deessControls={{.36349f,.61651f,.72549f,.33851f}};
        r.rider={.51649f,{{.64251f,.36349f,.27351f,.91349f}}};
        r.saturation={.51749f,{{.64351f,.32349f,.27351f,.91349f}}};
        r.harshness={.57649f,{{.51451f,.31349f,.72351f,.61349f}}};
        r.delay={.21549f,{{.12351f,.31349f,.72351f,.61349f}}};
        r.room={.31651f,{{.51449f,.41351f,.07349f,.21351f}}};
        r.width={.41649f,{{.71451f,.61349f,.52351f,.41349f}}};
        r.doubler={.21651f,{{.61449f,.41351f,.32349f,.71351f}}};
        NativeCandidate candidate(rate,r);
        auto eqControls=EqControls(r);
        for(auto& x:eqControls.p)x=hostUnit(x);
        for(auto& x:eqControls.q)x=hostUnit(x);
        studio::ParametricEQ eq;eq.prepare(rate);eq.set(eqControls.p,eqControls.q,eqControls.kind,eqControls.on);
        dsp::Gate gate;gate.prepare(rate);gate.threshold=-65.f;gate.release=160.f;gate.holdMs=55.f;gate.attackMs=4.f;gate.hysteresisDb=3.f;
        auto cp=compControls(r);for(auto& x:cp)x=hostUnit(x);
        dsp::Compressor comp;comp.set(-48.f+cp[0]*42.f,1.f+cp[1]*11.f,2.f+cp[2]*98.f,20.f+cp[3]*480.f,(cp[4]-.5f)*24.f);comp.prepare(rate);
        auto ds=r.deessControls;for(auto& x:ds)x=hostUnit(x);
        dsp::SplitDeEsser deess;deess.prepare(rate);deess.set(3500.f+ds[0]*8000.f,-53.f+ds[1]*39.f,2.f+ds[2]*20.f,35.f+ds[3]*245.f);
        const auto ride=legal(r.rider),sat=legal(r.saturation),harsh=legal(r.harshness),echo=legal(r.delay),reverb=legal(r.room),stereo=legal(r.width),doubleVoice=legal(r.doubler);
        dsp::VocalRider rider;rider.prepare(rate);rider.set(ride.p[0],-26.f+14.f*ride.p[1],3.f+12.f*ride.p[2],ride.p[3]);
        dsp::DynamicHarshness harshness;harshness.prepare(rate);harshness.set(harsh.p[0],harsh.p[1],harsh.p[2],harsh.p[3]);
        const float drive=dsp::dbToGain(sat.p[0]*24.f),saturationBlend=.5f+sat.p[1],denom=std::max(.5f,drive*.6f);
        dsp::Delay delay;delay.prepare(rate);delay.configure((int)(rate*(.055+.85*echo.p[0])),echo.p[1]*.8f,500.f+17500.f*echo.p[2]);delay.reset();
        dsp::VoxRackRoom room;room.prepare(rate);room.set(reverb.p[0],reverb.p[1],200.f*reverb.p[2],20.f+980.f*reverb.p[3]);room.reset();
        dsp::AdlibDoubler doubler;doubler.prepare(rate);doubler.reset();
        dsp::VocalWidth width;width.prepare(rate);width.set(2.f*stereo.p[0],60.f+340.f*stereo.p[1],2.f*stereo.p[2]-1.f,stereo.p[3]);
        const float output=dsp::dbToGain(trim(r.output));
        Error core,full;
        const int frames=recording.empty()?(int)(rate*2.):(int)(recording.size()/2);
        for(int i=0;i<frames;++i){
            const double t=i/rate;const float amp=(i<(int)(rate*.4)?.009f:(i<(int)(rate*1.2)?.19f:.07f));
            const float l=recording.empty()?amp*(float)std::sin(1382.3*t)+.04f*(float)std::sin(44233.1*t):recording[(size_t)i*2]*recordingGain;
            const float rr=recording.empty()?amp*.83f*(float)std::cos(1266.7*t)+.03f*(float)std::sin(39015.9*t):recording[(size_t)i*2+1]*recordingGain;
            const float g=1.f+.55f*(gate.processGain(std::max(std::abs(l),std::abs(rr)))-1.f);
            auto v=eq.process(l*g,rr*g);const float c=comp.gain(std::max(std::abs(v[0]),std::abs(v[1])));v[0]*=c;v[1]*=c;
            v=deess.process(v[0],v[1]);v=blend(v,rider.process(v[0],v[1]),ride.wet);
            v=blend(v,{visual::saturatorCore(v[0],drive,saturationBlend,denom),visual::saturatorCore(v[1],drive,saturationBlend,denom)},sat.wet);
            v=blend(v,harshness.process(v[0],v[1]),harsh.wet);
            auto actual=candidate.processCore(l,rr);core.add(actual,v);
            v=blend(v,doubler.process(v[0],v[1],doubleVoice.p[0],doubleVoice.p[1],doubleVoice.p[2],doubleVoice.p[3]),doubleVoice.wet);
            v=blend(v,delay.process(v[0],v[1]),echo.wet);v=blend(v,room.process(v[0],v[1]),reverb.wet);v=blend(v,width.process(v[0],v[1]),stereo.wet);
            v[0]*=output;v[1]*=output;full.add(candidate.processTail(actual),v);
        }
        // A sub-grid wet value is effectively off after host serialization.
        Recipe neutral;neutral.output=0.f;Recipe tiny=neutral;tiny.delay={.00049f,{{.1f,.2f,.3f,.4f}}};
        NativeCandidate a(rate,neutral),b(rate,tiny);Error zero;
        for(int i=0;i<(int)rate;++i){const float x=.1f*(float)std::sin(i*.03);zero.add(b.processTail({x,x}),a.processTail({x,x}));}
        std::cout<<std::setprecision(9)<<rate<<" core_nrmse="<<core.nrmse()<<" full_nrmse="<<full.nrmse()<<" peak_error="<<full.peak<<" subgrid_nrmse="<<zero.nrmse()<<'\n';
        if(core.nrmse()>1.e-6||full.nrmse()>2.e-6||zero.peak!=0.f)pass=false;
    }
    return pass?0:1;
}

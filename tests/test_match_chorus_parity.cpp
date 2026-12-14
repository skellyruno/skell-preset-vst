#include "../Source/chain/LiveMatchOptimizer.h"
#include <iostream>
using namespace skellpreset;
// Compare independent rack-equivalent instances with Match, including host
// normalized rounding, initial LFO glide, silent offset and wet/dry blend.
int main(){
    using namespace liveMatch;
    for(double rate:{44100.,48000.,96000.,192000.}){
        for(int type:{1,2})for(float wet:{.15043f,.64976f,1.f}){
            for(std::size_t offset:{std::size_t{0},std::size_t{14991},std::size_t{786432}}){
                Recipe r;r.output=0.f;r.modulation=type;
                r.mod={wet,{{.1805665f,.4950334f,.50013f,.8334193f}}};
                const auto snap=[](float v){return .001f*std::floor(v/.001f+.5f);};
                auto p=r.mod.p;for(auto& v:p)v=snap(v);
                const auto blend=std::min(1.f,snap(wet));
                studio::Chorus chorus;dsp::VocalFlanger flanger;
                if(type==1){chorus.prepare(rate);chorus.set(.08f+3.9f*p[0],1.f+10.f*p[1],2.f+3.f*p[2],p[3]);}
                else {flanger.prepare(rate);flanger.set(.05f+4.95f*p[0],.3f+9.f*p[1],(p[2]*2.f-1.f)*.82f,p[3]);}
                auto rack=[&](float l,float rr){return type==1?chorus.process(l,rr):flanger.process(l,rr);};
                for(std::size_t i=0;i<offset;++i)rack(0.f,0.f);
                NativeCandidate candidate(rate,r,offset);
                for(int i=0;i<40000;++i){
                    const float l=i==0?.24f:.11f*std::sin(.017f*i);
                    const float rr=i==0?-.19f:.08f*std::cos(.021f*i);
                    const auto y=rack(l,rr);
                    const std::array<float,2> expected{l+(y[0]-l)*blend,rr+(y[1]-rr)*blend};
                    const auto actual=candidate.processTail({l,rr});
                    // Integer Studio LFO phase is exact; floating flanger
                    // phase may differ by rounding from the bulk silent seek.
                    const float error=std::max(std::abs(actual[0]-expected[0]),std::abs(actual[1]-expected[1]));
                    if(error>(type==1?0.f:1.e-5f)){std::cerr<<"Mismatch "<<rate<<' '<<type<<' '<<wet<<' '<<offset<<' '<<i<<' '<<error<<'\n';return 1;}
                    if(i==0&&type==1&&(actual[0]==0.f||actual[1]==0.f))return 2;
                }
            }
        }
        std::cout<<"PASS production modulation/matcher parity at "<<rate<<" Hz\n";
    }
}

#pragma once
#include "BasicDSP.h"
#include "MatchSelectiveDeEsser.h"

namespace skellpreset::liveMatch {
// End-of-chain mastering-style vocal corrections. Four independently bounded
// controls. No gate, pitch, saturation, space effects, or forced output gain.
struct PolishSettings {
    std::array<float,4> p{{.5f,.5f,0.f,0.f}};
    bool neutral() const noexcept {return p==PolishSettings{}.p;}
};
class PolishDSP {
public:
    void prepare(double rate) noexcept {
        sr=std::clamp(std::isfinite(rate)?rate:48000.,8000.,192000.);
        body.prepare(sr);presence.prepare(sr);comp.set(-18,1,18,120,0);comp.prepare(sr);
        ess.prepare(sr,7800.,1.,-10.,0.,35.);last={{-1,-1,-1,-1}};
        set(PolishSettings{});
    }
    void set(PolishSettings settings) noexcept {
        for(auto& x:settings.p)x=std::clamp(std::isfinite(x)?x:0.f,0.f,1.f);
        if(settings.p==last)return;
        last=settings.p;
        body.setPeak(sr,300.,(last[0]-.5f)*4.f,.8);
        presence.setPeak(sr,4200.,(last[1]-.5f)*4.f,.65);
        comp.set(-18.f,1.f+.65f*last[2],18.f,120.f,0.f);
        // The detector frequency and poles are fixed; changing range never
        // resets IIR/filter or envelope state. Its own gain slews per sample.
        ess.range=1.-std::pow(10.,-5.*last[3]/20.);
    }
    std::array<float,2> process(float l,float r) noexcept {
        auto v=body.process(l,r);v=presence.process(v[0],v[1]);
        const float g=comp.gain(std::max(std::abs(v[0]),std::abs(v[1])));
        return ess.process(v[0]*g,v[1]*g);
    }
    float compressionDb() const noexcept {return comp.lastReductionDb;}
    float sibilanceDb() const noexcept {return -20.f*std::log10(std::max(.0001f,float(ess.gain)));}
private:
    double sr=48000.;std::array<float,4> last{};dsp::SmoothedBiquad body,presence;dsp::Compressor comp;SelectiveDeEsser ess;
};
}

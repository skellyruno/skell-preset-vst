#pragma once
// Skell compatibility candidate for the measured FL Compressor control
// contract. Fixed 64-sample lookahead; no heap or host dependency.
// Reference-engine agreement is not certified stock-plugin audio parity.
#include "FlRawState.h"
#include <algorithm>
#include <array>
#include <cmath>
namespace skellpreset::dsp {
class FlCompressor final {
public:
    static constexpr int latency=64;
    static constexpr std::array<int,6> defaults{{0,10,0,150,200,0}};
    using Raw=std::array<int,6>;
    static float normalized(int k,int v) noexcept {
        if(k<0||k>=6)return 0.f;
        const auto i=static_cast<std::size_t>(k);
        return float(std::clamp(v,skell::state::compressorMin[i],skell::state::compressorMax[i])-skell::state::compressorMin[i])/float(skell::state::compressorMax[i]-skell::state::compressorMin[i]);
    }
    static int raw(int k,float v) noexcept {
        if(k<0||k>=6)return 0;
        const auto i=static_cast<std::size_t>(k);
        return skell::state::compressorMin[i]+int(std::lround(double(std::clamp(std::isfinite(v)?v:normalized(k,defaults[i]),0.f,1.f))*(skell::state::compressorMax[i]-skell::state::compressorMin[i])));
    }
    void prepare(double sampleRate) noexcept {sr=std::clamp(std::isfinite(sampleRate)?sampleRate:48000.,8000.,192000.);reset();}
    void reset() noexcept {
        dc.fill(1.e-30f);samples.fill({});gains.fill(1.f);audioPos=gainPos=0;
        follower=0.f;envelope=peakHold=limiter=previousGain=1.f;releaseNow=.5f;hold=0;speed=.01f;reduction=0.f;configured=false;
    }
    void set(const Raw& values) noexcept {
        Raw next{};for(std::size_t k=0;k<next.size();++k)next[k]=std::clamp(values[k],skell::state::compressorMin[k],skell::state::compressorMax[k]);
        if(configured&&next==controls)return;
        controls=next;configured=true;
        const auto [threshold,ratio,trim,attack,release,type]=controls;
        constexpr int knees[]{0,6,7,15};const int curve=type&3;vintage=curve==2;
        fastAttack=coefficient(.01f);fastRelease=coefficient(1.f);attackPole=coefficient(float(double(attack)/10.));
        slowRelease=coefficient(float(release));fastRecovery=type>=4?coefficient(float(double(release)*.1)):slowRelease;
        const float thresholdLinear=float(std::pow(10.,double(threshold)/200.));
        const float ratioLinear=float(double(ratio)/10.);
        makeup=float(std::pow(10.,double(trim)/200.));
        const float width=float(std::pow(10.,double(-knees[curve])/20.));
        slope=float(1./double(ratioLinear)-1.);center=float(std::log(double(thresholdLinear)));
        low=float(std::log(double(thresholdLinear*width)));high=float(std::log(double(thresholdLinear/width)));
        if(vintage){
            high=float(double(center)+std::pow(double(ratio)/10.,.25)*1.25);
            ceiling=float(std::exp(double((high-center)*slope)));
            high=float(std::log(std::exp(double(high))/double(width)));
            slope=float(std::log(double(ceiling))/double(high-center));
        }
        kneeScale=high>low?float(.5/double(high-low)):0.f;
        invWidth=high>low?float(1./double(high-low)):0.f;
        vintageTop=(high-center)*slope;vintageMix=std::min(center-low,1.f);
        const float t=float(std::tan(9.42477796076938/sr));dcPole=float((double(t)-1.)/(double(t)+1.));
        peakHold=limiter=1.f;hold=0;speed=.01f;
    }
    std::array<float,2> process(float left,float right) noexcept {
        if(!configured)set(controls);
        const float l=highpass(left,0),r=highpass(right,2);
        const float magnitude=float(double(std::max(std::abs(l),std::abs(r)))+1.e-30);
        follower=magnitude+(follower-magnitude)*(magnitude>follower?fastAttack:fastRelease);
        const float level=float(std::log(double(follower)));
        float target=1.f;
        if(level>=low){
            if(vintage){
                if(level>=high)target=ceiling;
                else {const float u=(level-low)*invWidth;const float t=float(double(u*u)*(3.-double(u)*2.));target=float(std::exp(double(vintageTop*(u+(t-u)*vintageMix))));}
            }else if(level>=high)target=float(std::exp(double((level-center)*slope)));
            else {const float d=level-low;target=float(std::exp(double(slope*d*d*kneeScale)));}
        }
        const float gain=target+(envelope-target)*(target>envelope?releaseNow:attackPole);envelope=gain;
        peakHold=std::max(gain,gain+(peakHold-gain)*slowRelease);
        const float recover=vintage?float((.707-double(gain))*1.414):peakHold-gain;
        releaseNow=std::clamp(slowRelease+(fastRecovery-slowRelease)*recover,0.f,1.f);
        reduction=-20.f*std::log10(std::max(1.e-20f,gain));
        const float totalGain=gain*makeup;const std::array<float,2> wet{l*totalGain,r*totalGain};
        const float p=std::max(std::abs(wet[0]),std::abs(wet[1]));
        if(double(p)>1.){
            const float limit=float(.9885531/double(p));
            if(limit<limiter){
                limiter=limit;const float from=previousGain;
                if(hold<1)gains.fill(from);
                hold=latency;speed=0.f;
                for(int j=0;j<2*latency;++j){const float u=std::min(1.f,float(double(j+1)/latency));const auto k=(gainPos+j)%(2*latency);previousGain=from+(limit-from)*u*u*(3.f-2.f*u);gains[std::size_t(k)]=std::min(gains[std::size_t(k)],previousGain);}
            }else if(hold<=0){accelerate();limiter=limiter+(limit-limiter)*speed;}
        }else if(hold<=0){accelerate();limiter=float(double(limiter)+(1.-double(limiter))*double(speed));}
        if(hold>0)--hold;
        previousGain=gains[std::size_t(gainPos)];gains[std::size_t(gainPos)]=limiter;
        const auto old=samples[std::size_t(audioPos)];samples[std::size_t(audioPos)]=wet;
        audioPos=(audioPos+1)%latency;gainPos=(gainPos+1)%(2*latency);
        return {old[0]*previousGain,old[1]*previousGain};
    }
    float gainReductionDb() const noexcept{return std::max(0.f,reduction);}
private:
    float highpass(float sample,int i) noexcept {
        const float x=float(double(std::isfinite(sample)?std::clamp(sample,-64.f,64.f):0.f)+1.e-30);
        const auto k=std::size_t(i);dc[k]=(x-dc[k])*dcPole+dc[k+1];dc[k+1]=x;return float(double(x-dc[k])*.5);
    }
    float coefficient(float ms) const noexcept {
        if(ms==0.f)return 0.f;
        const float time=ms*float(sr)/1000.f;return float(std::pow(.1,double(1.f/time)));
    }
    void accelerate() noexcept {speed=float(double(speed)+(.09-double(speed))*5.e-5);}
    Raw controls=defaults;double sr=48000.;bool configured=false,vintage=false;
    float fastAttack=0.f,fastRelease=0.f,attackPole=0.f,slowRelease=0.f,fastRecovery=0.f,makeup=1.f;
    float center=0.f,low=0.f,high=0.f,slope=0.f,kneeScale=0.f,invWidth=0.f,ceiling=1.f,vintageMix=0.f,vintageTop=0.f,dcPole=0.f;
    float follower=0.f,envelope=1.f,peakHold=1.f,releaseNow=.5f,limiter=1.f,previousGain=1.f,speed=.01f,reduction=0.f;
    int hold=0,audioPos=0,gainPos=0;std::array<float,4> dc{};
    std::array<std::array<float,2>,latency> samples{};std::array<float,2*latency> gains{};
};
}

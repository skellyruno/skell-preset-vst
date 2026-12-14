#pragma once
#include "PreparedBuffer.h"
// Portable, allocation-free-in-process DSP primitives. Shared by realtime chain and MATCH tests.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstdint>
#include <cstring>
#include <limits>

namespace skellpreset::dsp {
constexpr double pi = 3.14159265358979323846;
inline float clamp(float v, float lo, float hi) noexcept { return std::max(lo, std::min(hi, std::isfinite(v)?v:0.f)); }
inline float dbToGain(float dB) noexcept { return std::pow(10.f, dB/20.f); }
inline float gainToDb(float x) noexcept { return 20.f*std::log10(std::max(x,1.e-9f)); }

struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    std::array<double,2> z1{},z2{};
    void reset() noexcept { z1.fill(0);z2.fill(0); }
    void setPeak(double sampleRate, double frequency, double gainDb, double q) noexcept {
        const auto f=std::clamp(frequency, 15., sampleRate*.46);
        const auto w=2*pi*f/sampleRate, a=std::sin(w)/(2*std::clamp(q,.2,18.));
        const auto A=std::pow(10.,std::clamp(gainDb,-24.,24.)/40.);
        const auto den=1+a/A;
        b0=(1+a*A)/den; b1=(-2*std::cos(w))/den; b2=(1-a*A)/den;
        a1=b1; a2=(1-a/A)/den;
    }
    void setHighPass(double sampleRate, double frequency, double q=.7071068) noexcept {
        const auto w=2*pi*std::clamp(frequency,15.,sampleRate*.46)/sampleRate;
        const auto a=std::sin(w)/(2*q), c=std::cos(w), norm=1/(1+a);
        b0=(1+c)*.5*norm;b1=-(1+c)*norm;b2=b0;a1=-2*c*norm;a2=(1-a)*norm;
    }
    void setLowPass(double sampleRate, double frequency, double q=.7071068) noexcept {
        const auto w=2*pi*std::clamp(frequency,15.,sampleRate*.46)/sampleRate;
        const auto a=std::sin(w)/(2*q), c=std::cos(w), norm=1/(1+a);
        b0=(1-c)*.5*norm;b1=(1-c)*norm;b2=b0;a1=-2*c*norm;a2=(1-a)*norm;
    }
    // Exact magnitude response of the coefficients used in realtime processing.
    double magnitudeDb(double frequency,double sampleRate) const noexcept {
        if(!(sampleRate>0) || !std::isfinite(frequency))return 0.;
        const double w=2*pi*std::clamp(frequency,0.,sampleRate*.5)/sampleRate;
        const double c=std::cos(w),s=std::sin(w),c2=std::cos(2*w),s2=std::sin(2*w);
        const double nr=b0+b1*c+b2*c2,ni=-b1*s-b2*s2;
        const double dr=1+a1*c+a2*c2,di=-a1*s-a2*s2;
        const double num=nr*nr+ni*ni,den=dr*dr+di*di;
        return 10.*std::log10(std::max(1.e-24,num)/std::max(1.e-24,den));
    }
    float process(float s,int channel) noexcept {
        auto x=std::isfinite(s)?static_cast<double>(s):0.;
        const auto y=b0*x+z1[(size_t)channel];
        z1[(size_t)channel]=b1*x-a1*y+z2[(size_t)channel];
        z2[(size_t)channel]=b2*x-a2*y;
        if(std::abs(z1[(size_t)channel])<1e-25) z1[(size_t)channel]=0;
        if(std::abs(z2[(size_t)channel])<1e-25) z2[(size_t)channel]=0;
        return std::isfinite(y)?static_cast<float>(y):0.f;
    }
};

// Slews biquad coefficients without reallocating or interpolating audio buffers.
// The Schur-stable denominator region of a second-order biquad is convex,
// so a linear transition between stable filters remains stable.
// Coefficients advance ONCE PER STEREO FRAME, not once per channel.
struct SmoothedBiquad {
    Biquad current, target;
    int remaining = 0, rampSamples = 480;
    int cachedKind = 0;
    std::array<double,4> cachedParameters{};
    bool matches(int kind,double sr,double f,double db=0.,double q=0.) const noexcept {
        return cachedKind==kind && cachedParameters[0]==sr && cachedParameters[1]==f
            && cachedParameters[2]==db && cachedParameters[3]==q;
    }
    void remember(int kind,double sr,double f,double db=0.,double q=0.) noexcept {
        cachedKind=kind;cachedParameters={sr,f,db,q};
    }
    void prepare(double sr) noexcept {
        rampSamples = std::max(1, (int)(std::max(8000.,sr) * .012));
        current = Biquad{}; target = Biquad{}; remaining = 0; cachedKind = 0;
    }
    void reset() noexcept {current.reset();}
    void aim(const Biquad& next) noexcept {
        // Direct callers may replace the target independently of the setters.
        cachedKind=0;
        const double diff = std::abs(next.b0-target.b0)+std::abs(next.b1-target.b1)
            +std::abs(next.b2-target.b2)+std::abs(next.a1-target.a1)+std::abs(next.a2-target.a2);
        if(diff < 1e-11) return;
        target.b0=next.b0; target.b1=next.b1; target.b2=next.b2;
        target.a1=next.a1; target.a2=next.a2;
        remaining=rampSamples;
    }
    void setPeak(double sr,double f,double db,double q) noexcept {
        if(matches(1,sr,f,db,q))return;
        Biquad next;next.setPeak(sr,f,db,q);aim(next);
        remember(1,sr,f,db,q);
    }
    void setHighPass(double sr,double f) noexcept {
        if(matches(2,sr,f))return;
        Biquad next;next.setHighPass(sr,f);aim(next);
        remember(2,sr,f);
    }
    void setLowPass(double sr,double f) noexcept {
        if(matches(3,sr,f))return;
        Biquad next;next.setLowPass(sr,f);aim(next);
        remember(3,sr,f);
    }
    void tick() noexcept {
        if(remaining<=0)return;
        const double a=1. / remaining;
        current.b0+=(target.b0-current.b0)*a;
        current.b1+=(target.b1-current.b1)*a;
        current.b2+=(target.b2-current.b2)*a;
        current.a1+=(target.a1-current.a1)*a;
        current.a2+=(target.a2-current.a2)*a;
        --remaining;
    }
    std::array<float,2> process(float left,float right) noexcept {
        // A settled unity transfer with empty history needs no biquad work.
        // Retain every sample of automation and residual filter state; exact
        // coefficient comparisons deliberately avoid a near-unity tolerance.
        if(remaining<=0 && current.b0==1. && current.b1==current.a1 &&
           current.b2==current.a2 && current.z1[0]==0. && current.z1[1]==0. &&
           current.z2[0]==0. && current.z2[1]==0.)
            return {std::isfinite(left)?left+0.f:0.f,std::isfinite(right)?right+0.f:0.f};
        tick();return {current.process(left,0),current.process(right,1)};
    }
};

struct Compressor {
    double sampleRate=48000, envelope=0;
    float threshold=-18,ratio=3,attackMs=12,releaseMs=90,makeupDb=0,lastReductionDb=0;
    // Parameter smoothing guards against clicks when the host writes automation
    // at block boundaries. Envelope smoothing remains independent.
    double smoothedThreshold=-18,smoothedRatio=3,smoothedMakeup=0,paramPole=.998;
    void prepare(double sr) noexcept {
        sampleRate=std::max(8000.,sr);
        paramPole=std::exp(-1. / (sampleRate*.012));
        smoothedThreshold=threshold;smoothedRatio=ratio;smoothedMakeup=makeupDb;reset();
    }
    double timingRate=0.,attackPole=0.,releasePole=0.;
    float timingAttack=0.f,timingRelease=0.f;
    // Cache only the exact rounded makeup gain, and a conservative lower
    // boundary of the static threshold. Keep the original log/pow path
    // whenever compression might be active or the threshold is still rising.
    float cachedMakeupDb=std::numeric_limits<float>::quiet_NaN(),cachedMakeupGain=1.f;
    float cachedThreshold=std::numeric_limits<float>::quiet_NaN(),quietBoundary=0.f;
    void reset() noexcept {envelope=0;}
    void set(float thr,float r,float attack,float release,float makeup) noexcept {
        threshold=clamp(thr,-60,0); ratio=clamp(r,1,20);attackMs=clamp(attack,.2f,200);releaseMs=clamp(release,5,2000);makeupDb=clamp(makeup,-24,24);
    }
    float gain(float detector) noexcept {
        smoothedThreshold=paramPole*smoothedThreshold+(1.-paramPole)*threshold;
        smoothedRatio=paramPole*smoothedRatio+(1.-paramPole)*ratio;
        smoothedMakeup=paramPole*smoothedMakeup+(1.-paramPole)*makeupDb;
        const auto val=std::isfinite(detector)?std::min(10000.f,std::abs(detector)):0.f;
        if(timingRate!=sampleRate || timingAttack!=attackMs || timingRelease!=releaseMs) {
            timingRate=sampleRate;timingAttack=attackMs;timingRelease=releaseMs;
            attackPole=std::exp(-1./(sampleRate*.001*attackMs));
            releasePole=std::exp(-1./(sampleRate*.001*releaseMs));
        }
        const auto a=val>envelope?attackPole:releasePole;
        envelope=a*envelope+(1-a)*val;
        if(envelope<1.e-20)envelope=0.; // no persistent denormal detector state
        if(cachedThreshold!=threshold){
            cachedThreshold=threshold;
            quietBoundary=.5f*dbToGain(threshold);
        }
        const float level=static_cast<float>(envelope);
        // 6 dB below the target with at most 0.5 dB threshold drift is
        // necessarily below the rounded log threshold. No approximation
        // of gain reduction is made in or near the compression region.
        if((std::isfinite(threshold) && threshold>=-60.f && threshold<=0.f &&
            smoothedThreshold>=static_cast<double>(threshold)-.5 && level<=quietBoundary) ||
           smoothedRatio==1.){
            lastReductionDb=0.f;
            const float makeup=(float)smoothedMakeup;
            if(cachedMakeupDb!=makeup){cachedMakeupDb=makeup;cachedMakeupGain=dbToGain(makeup);}
            return cachedMakeupGain;
        }
        const auto lvl=gainToDb(level);
        const auto gr=lvl>smoothedThreshold?(lvl-smoothedThreshold)*(1.-1./smoothedRatio):0.;
        lastReductionDb=(float)gr;
        const float gainDb=(float)(smoothedMakeup-gr);
        if(cachedMakeupDb!=gainDb){cachedMakeupDb=gainDb;cachedMakeupGain=dbToGain(gainDb);}
        return cachedMakeupGain;
    }
};

struct Gate {
    double sr=48000,envelope=0,gain=0;
    float threshold=-45.f,release=90.f,holdMs=55.f,hysteresisDb=3.f;
    float attackMs=4.f; // historical gate attack default
    int holdRemaining=0;
    bool open=false;
    double timingRate=0.,detectPole=0.,attackPole=0.,releasePole=0.;
    float timingAttack=0.f,timingRelease=0.f;
    float cachedOpenDb=std::numeric_limits<float>::quiet_NaN(),cachedCloseDb=std::numeric_limits<float>::quiet_NaN();
    float openAmp=0.f,closeAmp=0.f;
    // Find the binary32 detector value at the actual rounded dB comparison
    // boundary. Use the original libm law, not an approximate inverse.
    static float gateBoundary(float db) noexcept {
        std::uint32_t lo=0,hi=0x7f7fffffu;
        while(lo<hi){
            const std::uint32_t mid=lo+(hi-lo)/2;
            float x=0.f;std::memcpy(&x,&mid,sizeof(x));
            if(gainToDb(x)>=db)hi=mid;else lo=mid+1;
        }
        float x=0.f;std::memcpy(&x,&lo,sizeof(x));return x;
    }
    void prepare(double rate) noexcept {sr=std::max(8000.,rate);envelope=0;gain=0;holdRemaining=0;open=false;}
    float processGain(float detector) noexcept {
        // Schmitt thresholds and a hold timer prevent quiet-consonant chatter.
        if(timingRate!=sr || timingAttack!=attackMs || timingRelease!=release) {
            timingRate=sr;timingAttack=attackMs;timingRelease=release;
            detectPole=std::exp(-1./(sr*.004));
            attackPole=std::exp(-1./(sr*.001*(double)clamp(attackMs,.5f,25.f)));
            releasePole=std::exp(-1./(sr*.001*(double)std::max(20.f,release)));
        }
        const auto a=detectPole;
        const double input=std::isfinite(detector)?std::abs((double)detector):0.;
        envelope=a*envelope+(1-a)*input;
        if(envelope<1.e-20)envelope=0.;
        const float detectorLevel=(float)envelope;
        const float closeDb=threshold-clamp(hysteresisDb,0.f,12.f);
        bool above=false,below=false;
        if constexpr(sizeof(float)==sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559){
            if(std::isfinite(threshold)&&threshold>=-180.f&&threshold<=60.f&&closeDb>=-180.f){
                if(cachedOpenDb!=threshold){cachedOpenDb=threshold;openAmp=gateBoundary(threshold);}
                if(cachedCloseDb!=closeDb){cachedCloseDb=closeDb;closeAmp=gateBoundary(closeDb);}
                above=detectorLevel>=openAmp;below=detectorLevel<closeAmp;
                // Retain direct evaluation in a conservative neighborhood of
                // either rounding boundary, including non-monotone libm edge
                // rounding on a different supported compiler/platform.
                if(std::abs(detectorLevel-openAmp)<=openAmp*1.e-5f ||
                   std::abs(detectorLevel-closeAmp)<=closeAmp*1.e-5f){
                    const float level=gainToDb(detectorLevel);above=level>=threshold;below=level<closeDb;
                }
            } else {const float level=gainToDb(detectorLevel);above=level>=threshold;below=level<closeDb;}
        }else {const float level=gainToDb(detectorLevel);above=level>=threshold;below=level<closeDb;}
        if(above){open=true;holdRemaining=(int)(sr*.001*clamp(holdMs,0.f,250.f));}
        else {
            // Count real elapsed hold samples even inside the hysteresis band.
            // Otherwise an intermediate-level signal pauses the hold timer.
            if(holdRemaining>0)--holdRemaining;
            if(open && holdRemaining==0 && below)open=false;
        }
        const float goal=open?1.f:0.f;
        const auto smooth=goal>gain?attackPole:releasePole;
        gain=smooth*gain+(1-smooth)*goal;
        if(gain<1.e-20)gain=0.;
        return clamp((float)gain,0.f,1.f);
    }
};

// VoxRack DSP port, licensed by its original owner for Skell-Preset.
// The low-pass/high-pass feedback topology comes from VoxRack's
// apo/fx.h::FxDelay. Skell-Preset keeps its existing stereo ring buffer and
// 20ms read-head crossfade to preserve all existing automation IDs and PDC.
struct Delay {
    std::array<std::vector<float>,2> memory;
    size_t pos=0;
    int samples=4000;
    int previousSamples=4000;
    int requestedSamples=4000; // latest automation target; queued during an active fade
    float feedback=.25f;
    float transition=1.f,transitionStep=.001f;
    // VoxRack's tone-filtered feedback, extended to true stereo.
    double sampleRate=48000.;
    float lowpassCoefficient=.4f,lowpassTarget=.4f,highpassCoefficient=.019f;
    float toneSmoothStep=.001f;
    std::array<float,2> lowpass{},highpass{};
    void prepare(double sr,float maxSeconds=2.0f) {
        sampleRate=std::clamp(sr,8000.,192000.);
        const auto capacity=std::max<size_t>(32,(size_t)(sampleRate*maxSeconds)+2);
        for(auto& line:memory)prepareZeroed(line,capacity);
        pos=0;
        samples=previousSamples=requestedSamples=std::clamp(samples,1,(int)capacity-1);
        transition=1.f;
        transitionStep=1.f/std::max(1.f,(float)(sampleRate*.020));
        toneSmoothStep=1.f-(float)std::exp(-1./(.01*sampleRate));
        highpassCoefficient=1.f-(float)std::exp(-2.*pi*150./sampleRate);
        lowpassTarget=lowpassCoefficient=1.f-(float)std::exp(-2.*pi*8000./sampleRate);
        lowpass.fill(0.f);highpass.fill(0.f);
    }
    void reset() noexcept {
        for(auto& line:memory)std::fill(line.begin(),line.end(),0.f);
        pos=0;transition=1.f;previousSamples=requestedSamples=samples;
        lowpass.fill(0.f);highpass.fill(0.f);
    }
    // The third parameter is the VoxRack tone frequency. Old callers
    // without a tone argument retain an 8 kHz default.
    void configure(int delaySamples,float fb,float toneHz=8000.f) noexcept {
        if(memory[0].empty())return;
        requestedSamples=std::clamp(delaySamples,1,(int)memory[0].size()-1);
        if(transition>=1.f && requestedSamples!=samples) {
            previousSamples=samples;samples=requestedSamples;transition=0.f;
        }
        feedback=clamp(fb,0.f,.9f);
        const float nyquistLimit=std::max(500.f,(float)sampleRate*.45f);
        const float cutoff=clamp(toneHz,500.f,std::min(18000.f,nyquistLimit));
        lowpassTarget=1.f-(float)std::exp(-2.*pi*cutoff/sampleRate);
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(memory[0].empty())return {l,r};
        const size_t cap=memory[0].size();
        const size_t tap=(size_t)samples,oldTap=(size_t)previousSamples;
        const size_t read=pos>=tap?pos-tap:pos+cap-tap;
        const size_t oldRead=pos>=oldTap?pos-oldTap:pos+cap-oldTap;
        const float blend=std::clamp(transition,0.f,1.f);
        const float wetL=memory[0][oldRead]*(1.f-blend)+memory[0][read]*blend;
        const float wetR=memory[1][oldRead]*(1.f-blend)+memory[1][read]*blend;
        // Smooth the tone itself rather than jumping LP coefficients during
        // automation; this remains allocation-free and low latency.
        lowpassCoefficient+=toneSmoothStep*(lowpassTarget-lowpassCoefficient);
        const float wet[2]{wetL,wetR};
        const float input[2]{l,r};
        for(int ch=0;ch<2;++ch) {
            auto& lp=lowpass[(size_t)ch];
            auto& hp=highpass[(size_t)ch];
            lp+=(wet[ch]-lp)*lowpassCoefficient;
            hp+=(lp-hp)*highpassCoefficient;
            if(std::abs(lp)<1.e-20f)lp=0.f;
            if(std::abs(hp)<1.e-20f)hp=0.f;
            const float filtered=lp-hp; // VoxRack: band-limited feedback loop
            const float next=clamp(clamp(input[ch],-8.f,8.f)+filtered*feedback,
                                   -8.f,8.f);
            memory[(size_t)ch][pos]=std::abs(next)>1.e-20f?next:0.f;
        }
        if(++pos==cap)pos=0;
        transition=std::min(1.f,transition+transitionStep);
        if(transition>=1.f && requestedSamples!=samples) {
            previousSamples=samples;samples=requestedSamples;transition=0.f;
        }
        return {wetL,wetR};
    }
};

inline float softLimit(float x,float ceiling=0.96f) noexcept {
    // Zero-lookahead saturation limiter, NOT a true-peak limiter.
    return ceiling*std::tanh(x/ceiling);
}


// Shared stereo history: append the entire current chunk once and read
// arbitrary earlier taps for serial sidechain alignment, even when FX are off.
// The capacity includes a complete maximum chunk so earlier samples survive.
struct DetectorHistory {
    std::array<std::vector<float>,2> data;
    size_t head=0;
    void prepare(int maxDelay,int maxChunk) {
        const size_t capacity=static_cast<size_t>(std::max(0,maxDelay))+
            static_cast<size_t>(std::max(1,maxChunk))+1;
        for(auto& d:data)prepareZeroed(d,capacity);
        head=0;
    }
    void push(float l,float r) noexcept {
        if(data[0].empty())return;
        data[0][head]=std::isfinite(l)?l:0.f;data[1][head]=std::isfinite(r)?r:0.f;
        if(++head==data[0].size())head=0;
    }
    // Same sanitization and write order as push(), with contiguous spans
    // and a fill for an absent key bus. No allocs and no audio-state reset.
    void pushBlock(const float* l,const float* r,int frames) noexcept {
        if(data[0].empty()||frames<=0)return;
        const auto cap=data[0].size();
        size_t remaining=static_cast<size_t>(frames),offset=0;
        while(remaining>0){
            const auto span=std::min(remaining,cap-head);
            for(int ch=0;ch<2;++ch){
                const float* src=ch==0?l:r;
                float* dst=data[(size_t)ch].data()+head;
                if(src){
                    src+=offset;
                    for(size_t i=0;i<span;++i)dst[i]=std::isfinite(src[i])?src[i]:0.f;
                }else std::fill_n(dst,span,0.f);
            }
            head+=span;if(head==cap)head=0;
            remaining-=span;offset+=span;
        }
    }
    std::array<float,2> at(int frames,int n,int delay) const noexcept {
        if(data[0].empty() || n<0 || n>=frames)return {0.f,0.f};
        const auto size=data[0].size();
        const size_t age=static_cast<size_t>(frames-n)+static_cast<size_t>(std::max(0,delay));
        if(age>=size)return {0.f,0.f};
        const size_t ix=head>=age?head-age:size-(age-head);
        return {data[0][ix],data[1][ix]};
    }
};

// Preallocated PDC line: all dry/wet alignment runs without reallocations or locks.
struct StereoSampleDelay {
    std::array<std::vector<float>,2> channel;
    size_t head=0;
    void prepare(int maxDelay) {
        const size_t capacity=(size_t)std::max(1,maxDelay)+2;
        for(auto& line:channel)prepareZeroed(line,capacity);
        head=0;
    }
    void reset() noexcept {for(auto& line:channel)std::fill(line.begin(),line.end(),0.f);head=0;}
    // Caller must prove the entire history is still zero. Advancing the
    // cursor preserves phase for later routing activation/latency changes.
    void advanceKnownZero(int frames) noexcept {
        if(!channel[0].empty() && frames>0)head=(head+static_cast<size_t>(frames))%channel[0].size();
    }
    std::array<float,2> process(float l,float r,int delay) noexcept {
        if(channel[0].empty())return {l,r};
        const auto capacity=channel[0].size();
        const auto d=(size_t)std::clamp(delay,0,(int)capacity-2);
        channel[0][head]=std::isfinite(l)?l:0.f;
        channel[1][head]=std::isfinite(r)?r:0.f;
        // Both head and d are below capacity: one conditional wrap is exact.
        const size_t read=head>=d?head-d:capacity-(d-head);
        const std::array<float,2> output{channel[0][read],channel[1][read]};
        if(++head==capacity)head=0;
        return output;
    }
};


// Zero-lookahead stereo-linked split-band de-esser. The dry sample is
// reconstructed from low + high, so a 0 dB reduction is sample-exact unity.
// A first-order crossover costs little CPU, and attack/release smoothing
// prevents hard switching. Not a neural or phrase-aware detector.
struct SplitDeEsser {
    double sampleRate=48000.0;
    double lowPole=.5, attackPole=.9, releasePole=.999;
    double envelope=0.0, reductionGain=1.0;
    double lowL=0.0,lowR=0.0;
    double threshold=0.018,minimumGain=.25;
    void prepare(double sr) noexcept {
        sampleRate=std::clamp(sr,8000.,192000.);
        lowL=lowR=envelope=0.0;reductionGain=1.0;
        set(6500.f,-33.f,12.f,80.f);
    }
    void reset() noexcept {lowL=lowR=envelope=0.0;reductionGain=1.0;}
    void set(float frequency,float thresholdDb,float maxReductionDb,float releaseMs) noexcept {
        const double cutoff=std::clamp((double)frequency,1500.,sampleRate*.45);
        lowPole=std::exp(-2.*pi*cutoff/sampleRate);
        threshold=dbToGain(clamp(thresholdDb,-60.f,-6.f));
        minimumGain=dbToGain(-clamp(maxReductionDb,0.f,24.f));
        attackPole=std::exp(-1./(sampleRate*.0015));
        releasePole=std::exp(-1./(sampleRate*.001*clamp(releaseMs,10.f,600.f)));
    }
    std::array<float,2> process(float left,float right) noexcept {
        const double l=clamp(left,-8.f,8.f),r=clamp(right,-8.f,8.f);
        lowL=lowPole*lowL+(1.-lowPole)*l;
        lowR=lowPole*lowR+(1.-lowPole)*r;
        const double highL=l-lowL,highR=r-lowR;
        const double detector=std::max(std::abs(highL),std::abs(highR));
        const double detectorPole=detector>envelope?attackPole:releasePole;
        envelope=detectorPole*envelope+(1.-detectorPole)*detector;
        const double target=envelope>threshold
            ?std::max(minimumGain,threshold/std::max(envelope,1.e-12)):1.0;
        const double pole=target<reductionGain?attackPole:releasePole;
        reductionGain=pole*reductionGain+(1.-pole)*target;
        if(std::abs(lowL)<1.e-25)lowL=0.;
        if(std::abs(lowR)<1.e-25)lowR=0.;
        if(envelope<1.e-25)envelope=0.;
        const double outL=l-highL*(1.-reductionGain);
        const double outR=r-highR*(1.-reductionGain);
        return {std::isfinite(outL)?(float)outL:0.f,
                std::isfinite(outR)?(float)outR:0.f};
    }
};

// A modest decorrelated stereo double for isolated adlibs. It is NOT a true pitch shifter.
struct AdlibDoubler {
    std::array<std::vector<float>,2> memory;
    size_t head=0;
    double rate=48000,phase=0;
    float widthSmooth=.5f,depthSmooth=.5f,motionSmooth=.5f,intensitySmooth=.5f;
    float smoothingStep=.001f;
    // Block controls and exact float fixed-point cache. Keep the old public
    // sample-control entry point for Match and standalone callers.
    std::array<float,4> targets{{.5f,.5f,.5f,.5f}};
    bool settled=false;
    float baseMs=24.f,modMs=3.f;
    double phaseStep=0.;
    void setControls(float width,float depth,float motion,float intensity) noexcept {
        const std::array<float,4> next{{clamp(width,0.f,1.f),clamp(depth,0.f,1.f),
                                       clamp(motion,0.f,1.f),clamp(intensity,0.f,1.f)}};
        if(next!=targets){targets=next;settled=false;}
    }
    void prepare(double sr) {
        rate=std::max(8000.,sr);head=0;phase=0;
        smoothingStep=1.f-(float)std::exp(-1./(rate*.012));
        widthSmooth=depthSmooth=motionSmooth=intensitySmooth=.5f;settled=false;
        for(auto& v:memory)prepareZeroed(v,(size_t)(rate*.09)+4);
    }
    void reset() noexcept {for(auto& v:memory)std::fill(v.begin(),v.end(),0.f);head=0;phase=0;}
    std::array<float,2> process(float l,float r,float width,float depth,float rateControl,float intensity) noexcept {
        setControls(width,depth,rateControl,intensity);
        return processPrepared(l,r);
    }
    std::array<float,2> processPrepared(float l,float r) noexcept {
        if(memory[0].empty())return {l,r};
        // Only stop at an exact recurrence fixed point; no snapping to the
        // target, phase reset, interpolation or smoothing-law changes.
        if(!settled){
            const std::array<float,4> before{{widthSmooth,depthSmooth,motionSmooth,intensitySmooth}};
            widthSmooth+=smoothingStep*(targets[0]-widthSmooth);
            depthSmooth+=smoothingStep*(targets[1]-depthSmooth);
            motionSmooth+=smoothingStep*(targets[2]-motionSmooth);
            intensitySmooth+=smoothingStep*(targets[3]-intensitySmooth);
            for(auto* v:{&widthSmooth,&depthSmooth,&motionSmooth,&intensitySmooth})
                if(std::abs(*v)<1.e-20f)*v=0.f;
            baseMs=12.f+24.f*depthSmooth;
            modMs=(1.f+4.f*widthSmooth)*(.3f+1.4f*intensitySmooth);
            phaseStep=2.*pi*(.13+2.*motionSmooth)/rate;
            settled=before==std::array<float,4>{{widthSmooth,depthSmooth,motionSmooth,intensitySmooth}};
        }
        phase+=phaseStep;
        if(phase>=2*pi)phase-=2*pi;
        const float safeL=clamp(l,-8.f,8.f),safeR=clamp(r,-8.f,8.f);
        memory[0][head]=std::abs(safeL)>1.e-20f?safeL:0.f;
        memory[1][head]=std::abs(safeR)>1.e-20f?safeR:0.f;
        std::array<float,2> out{};
        for(int c=0;c<2;++c) {
            const double delay=rate*.001*(baseMs+modMs*std::sin(phase+(c==0?0.:pi*.78)));
            const auto whole=(size_t)delay;
            const float alpha=(float)(delay-whole);
            const auto cap=memory[c].size();
            const size_t read=head>=whole?head-whole:head+cap-whole;
            const size_t prior=read==0?cap-1:read-1;
            const float a=memory[c][read];
            const float b=memory[c][prior];
            out[(size_t)c]=a+(b-a)*alpha;
        }
        if(++head==memory[0].size())head=0;
        return out;
    }
};

// PDC policy for this version: limiter types reserve lookahead even when bypassed.
// This makes each slot's bypass phase-aligned with its active processing path.
inline int seriesLatencySamples(const int* slotTypes,int count,int limiterType,int limiterLatency) noexcept {
    int total=0;
    for(int i=0;i<count;++i)if(slotTypes[i]==limiterType)total+=std::max(0,limiterLatency);
    return total;
}
}

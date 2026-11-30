#pragma once
// Skelldizer original three-band coloration. No third-party code/presets.
// All DSP runs in constant memory, no allocations, locks or lookahead.
#include <algorithm>
#include <array>
#include <cmath>
#if (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)) && !defined(__FMA__) && !defined(__AVX2__)
#include <emmintrin.h>
#define SKELL_DIZER_SSE2 1
#endif
namespace skellpreset::dsp {
class Skelldizer final {
public:
    static int characterIndex(float v) noexcept {
        const float x=std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;
        return std::clamp((int)std::lround(x*3.f),0,3);
    }
    static const char* characterName(int i) noexcept {
        constexpr const char* names[]={"Punch","Warm","Air","Grit"};
        return names[std::clamp(i,0,3)];
    }
    void prepare(double sampleRate) noexcept {
        const float sr=(float)std::clamp(std::isfinite(sampleRate)?sampleRate:48000.,8000.,192000.);
        constexpr float skelldizerPi=3.14159265358979323846f;
        lowPole=std::exp(-2.f*skelldizerPi*220.f/sr);
        highPole=std::exp(-2.f*skelldizerPi*3400.f/sr);
        attack=std::exp(-1.f/(sr*.012f));
        release=std::exp(-1.f/(sr*.150f));
        levelPole=std::exp(-1.f/(sr*.220f));
        controlPole=std::exp(-1.f/(sr*.012f));
        reset();
    }
    void reset() noexcept {
        lowState.fill(0.f); highState.fill(0.f); bandPower.fill(0.f);
        inputPower=outputPower=0.f;
        amount=0.f;trim=1.f;match=0.f;
        weights={1.f,1.f,1.f};drive=.25f;compression=.28f;
        controlsSettled=false;
    }
    void set(float strength,float character,float output,float levelMatch) noexcept {
        const float nextAmount=unit(strength),nextMatch=unit(levelMatch)>=.5f?1.f:0.f;
        const int nextMode=characterIndex(character);
        if(nextAmount!=desiredAmount||nextMode!=mode||nextMatch!=desiredMatch)controlsSettled=false;
        desiredAmount=nextAmount;
        mode=nextMode;
        const float nextOutput=unit(output);
        if(nextOutput!=lastOutput) {
            // Output automation is block-rate: avoid pow() on unchanged
            // settings without altering the existing trim law or sound.
            desiredTrim=std::pow(10.f,12.f*(nextOutput-.5f)/20.f);
            lastOutput=nextOutput;controlsSettled=false;
        }
        desiredMatch=nextMatch;
    }
    std::array<float,2> process(float left,float right) noexcept {
        return processImpl<true>(left,right);
    }
    // Scalar reference also supports platforms without SSE2. This separate
    // entry point makes the actual vector recurrence directly regression-testable.
    std::array<float,2> processScalar(float left,float right) noexcept {
        return processImpl<false>(left,right);
    }
private:
    template<bool useVector>
    std::array<float,2> processImpl(float left,float right) noexcept {
        // A finite-but-extreme sample (e.g. FLT_MAX from a corrupt upstream
        // effect) otherwise overflows squared band/RMS envelopes and can
        // poison the processor state long after the bad sample has passed.
        // 32x full-scale is far outside normal audio; audible-range samples
        // and existing mode/trim curves are left completely unchanged.
        left=std::isfinite(left)?std::clamp(left,-32.f,32.f):0.f;
        right=std::isfinite(right)?std::clamp(right,-32.f,32.f):0.f;
        if(desiredAmount==0.f && amount<1.e-6f)return {{left,right}};
        constexpr float colors[4][5]={
            {1.06f,1.02f,.96f,.25f,.34f},
            {1.19f,1.03f,.77f,.29f,.28f},
            {.82f,1.02f,1.23f,.23f,.25f},
            {1.03f,1.09f,1.03f,.51f,.45f}
        };
        // Stop iterating the control recurrences only at an exact float
        // fixed point. Do not snap controls to targets or change smoothing.
        if(!controlsSettled){
            const std::array<float,8> before{{amount,trim,match,weights[0],weights[1],weights[2],drive,compression}};
            amount=advance(amount,desiredAmount,controlPole);
            trim=advance(trim,desiredTrim,controlPole);
            match=advance(match,desiredMatch,controlPole);
            for(int b=0;b<3;++b)weights[(size_t)b]=advance(weights[(size_t)b],colors[mode][b],controlPole);
            drive=advance(drive,colors[mode][3],controlPole);
            compression=advance(compression,colors[mode][4],controlPole);
            controlsSettled=before==std::array<float,8>{{amount,trim,match,weights[0],weights[1],weights[2],drive,compression}};
        }
        const std::array<float,2> input{{left,right}};
        float bands[2][3]{};
        for(int ch=0;ch<2;++ch) {
            const float x=input[(size_t)ch];
            lowState[(size_t)ch]=advance(lowState[(size_t)ch],x,lowPole);
            highState[(size_t)ch]=advance(highState[(size_t)ch],x,highPole);
            bands[ch][0]=lowState[(size_t)ch];
            bands[ch][1]=highState[(size_t)ch]-lowState[(size_t)ch];
            bands[ch][2]=x-highState[(size_t)ch];
        }
        std::array<float,2> wet{};
#if defined(SKELL_DIZER_SSE2)
        if constexpr(useVector){
        // The three bands are independent until their sequential sum. Use
        // identical binary32 operations in parallel, without reciprocal
        // approximations, FMA or reassociated output accumulation.
        const __m128 l=_mm_setr_ps(bands[0][0],bands[0][1],bands[0][2],0.f);
        const __m128 r=_mm_setr_ps(bands[1][0],bands[1][1],bands[1][2],0.f);
        const __m128 one=_mm_set1_ps(1.f),zero=_mm_setzero_ps(),sign=_mm_set1_ps(-0.f);
        const __m128 thr=_mm_setr_ps(.035f,.025f,.017f,1.f);
        const __m128 prior=_mm_setr_ps(bandPower[0],bandPower[1],bandPower[2],0.f);
        const __m128 power=_mm_mul_ps(_mm_set1_ps(.5f),_mm_add_ps(_mm_mul_ps(l,l),_mm_mul_ps(r,r)));
        const __m128 rising=_mm_cmpgt_ps(power,prior);
        const __m128 pole=_mm_or_ps(_mm_and_ps(rising,_mm_set1_ps(attack)),_mm_andnot_ps(rising,_mm_set1_ps(release)));
        __m128 next=_mm_add_ps(_mm_mul_ps(prior,pole),_mm_mul_ps(_mm_sub_ps(one,pole),power));
        next=_mm_andnot_ps(_mm_cmplt_ps(_mm_andnot_ps(sign,next),_mm_set1_ps(1.e-20f)),next);
        alignas(16) float powerValues[4];_mm_store_ps(powerValues,next);
        bandPower={powerValues[0],powerValues[1],powerValues[2]};
        const __m128 envelope=_mm_max_ps(zero,next);
        const __m128 above=_mm_cmpgt_ps(envelope,_mm_mul_ps(thr,thr));
        __m128 bandGain=one;
        if(_mm_movemask_ps(above)!=0){
            const __m128 excess=_mm_max_ps(zero,_mm_sub_ps(_mm_div_ps(_mm_sqrt_ps(envelope),thr),one));
            const __m128 compressed=_mm_div_ps(one,_mm_add_ps(one,_mm_div_ps(
                _mm_mul_ps(_mm_set1_ps(compression),excess),_mm_add_ps(one,_mm_mul_ps(_mm_set1_ps(.6f),excess)))));
            bandGain=_mm_or_ps(_mm_and_ps(above,compressed),_mm_andnot_ps(above,one));
        }
        const __m128 d=_mm_mul_ps(_mm_set1_ps(drive),_mm_setr_ps(.5f,1.f,1.3f,0.f));
        const __m128 numerator=_mm_add_ps(one,_mm_mul_ps(_mm_set1_ps(.16f),d));
        const __m128 weight=_mm_setr_ps(weights[0],weights[1],weights[2],0.f);
        for(int ch=0;ch<2;++ch){
            const __m128 x=ch==0?l:r;
            const __m128 shaped=_mm_mul_ps(_mm_mul_ps(_mm_div_ps(_mm_mul_ps(x,numerator),
                _mm_add_ps(one,_mm_mul_ps(d,_mm_andnot_ps(sign,x)))),weight),bandGain);
            alignas(16) float values[4];_mm_store_ps(values,shaped);
            wet[(size_t)ch]=((0.f+values[0])+values[1])+values[2];
        }
#else
        (void)useVector;
#endif
#if defined(SKELL_DIZER_SSE2)
        }else
#endif
        {
        constexpr float thresholds[3]={.035f,.025f,.017f};
        float bandGain[3]{};
        for(int b=0;b<3;++b) {
            const float power=.5f*(bands[0][b]*bands[0][b]+bands[1][b]*bands[1][b]);
            bandPower[(size_t)b]=advance(bandPower[(size_t)b],power,
                                         power>bandPower[(size_t)b]?attack:release);
            // At/below threshold gain is exactly unity. Avoid three sqrt()
            // calls per sample on quiet material; do not change the
            // over-threshold compression law or character tuning.
            const float powerEnvelope=std::max(0.f,bandPower[(size_t)b]);
            if(powerEnvelope<=thresholds[b]*thresholds[b]) {
                bandGain[b]=1.f;
            } else {
                const float excess=std::max(0.f,
                    std::sqrt(powerEnvelope)/thresholds[b]-1.f);
                bandGain[b]=1.f/(1.f+compression*excess/(1.f+.6f*excess));
            }
        }
        for(int ch=0;ch<2;++ch) {
            for(int b=0;b<3;++b) {
                const float x=bands[ch][b];
                const float d=drive*(b==0?.5f:b==1?1.f:1.3f);
                wet[(size_t)ch]+=x*(1.f+.16f*d)/(1.f+d*std::abs(x))
                                  *weights[(size_t)b]*bandGain[b];
            }
        }
        }
        inputPower=advance(inputPower,.5f*(left*left+right*right),levelPole);
        outputPower=advance(outputPower,.5f*(wet[0]*wet[0]+wet[1]*wet[1]),levelPole);
        // Keep both level histories when matching is off so later enabling
        // it is identical. Its gain is exactly unity while match is zero.
        const float level=match==0.f?trim:trim*(1.f+match*(std::clamp(
            std::sqrt((inputPower+1.e-8f)/(outputPower+1.e-8f)),.72f,1.25f)-1.f));
        std::array<float,2> result{};
        for(int ch=0;ch<2;++ch) {
            const float dry=input[(size_t)ch];
            const float x=dry+(wet[(size_t)ch]*level-dry)*amount;
            // Sample peak safety; not a true-peak or LUFS certification.
            const float magnitude=std::abs(x);
            const float ceiling=magnitude<=.945f?magnitude:
                .945f+.04f*std::tanh((magnitude-.945f)/.04f);
            result[(size_t)ch]=std::isfinite(x)?std::copysign(ceiling,x):0.f;
        }
        return result;
    }
    static float unit(float v) noexcept {return std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;}
    static float advance(float prior,float desired,float pole) noexcept {
        const float result=prior*pole+(1.f-pole)*desired;
        return std::abs(result)<1.e-20f?0.f:result;
    }
    float lowPole=0.f,highPole=0.f,attack=0.f,release=0.f,levelPole=0.f,controlPole=0.f;
    std::array<float,2> lowState{},highState{};
    std::array<float,3> bandPower{},weights{{1.f,1.f,1.f}};
    float inputPower=0.f,outputPower=0.f,amount=0.f,trim=1.f,match=0.f;
    float desiredAmount=0.f,desiredTrim=1.f,desiredMatch=0.f;
    bool controlsSettled=false;
    float lastOutput=.5f;
    float drive=.25f,compression=.28f;
    int mode=0;
};
}

#ifdef SKELL_DIZER_SSE2
#undef SKELL_DIZER_SSE2
#endif

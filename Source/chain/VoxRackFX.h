#pragma once
#include "PreparedBuffer.h"
// Authorized VoxRack DSP adaptations, from user-owned
// voxrack-main/apo/fx.h::FxReverb and apo/dsp.h::Engine::stComp.
// Independent stereo state per rack slot; memory is reserved in prepare(),
// never in the audio callback. No Windows APO or interprocess dependencies.
#include "BasicDSP.h"
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>
#if (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)) && !defined(__FMA__) && !defined(__AVX2__)
#include <emmintrin.h>
#define SKELL_ROOM_SSE2 1
#endif

namespace skellpreset::dsp {

// VoxRack's eight damped combs followed by four allpasses, adapted into two
// independent stereo channels with right-channel decorrelation and click-safe
// 20 ms predelay crossfades. Pure wet output (slot wet mixes with original).
struct VoxRackRoom {
    struct Comb {
        std::vector<float> data;
        size_t pos=0;
        float filter=0.f;
        void prepare(int count) {prepareZeroed(data,(size_t)std::max(16,count));pos=0;filter=0.f;}
        void reset() noexcept {std::fill(data.begin(),data.end(),0.f);pos=0;filter=0.f;}
        float tick(float input,float damping,float feedback) noexcept {
            if(data.empty())return 0.f;
            const float output=data[pos];
            filter=output*(1.f-damping)+filter*damping;
            if(std::abs(filter)<1.e-20f)filter=0.f;
            data[pos]=clamp(input+filter*feedback,-8.f,8.f);
            if(++pos==data.size())pos=0;
            return output;
        }
        // Prepared room owns these histories. Its sanitized input, bounded
        // damping and feedback guarantee finite states by construction.
        // Avoid repeating a nonfinite check and empty-vector test per tap.
        float tickPrepared(float input,float damping,float feedback) noexcept {
            const float output=data[pos];
            filter=output*(1.f-damping)+filter*damping;
            if(std::abs(filter)<1.e-20f)filter=0.f;
            data[pos]=std::max(-8.f,std::min(8.f,input+filter*feedback));
            if(++pos==data.size())pos=0;
            return output;
        }
    };
    static float combBank(std::array<Comb,8>& bank,float input,float damping,float feedback) noexcept {
#if defined(SKELL_ROOM_SSE2)
        // Eight independent combs: compute four recurrences in parallel,
        // preserve the original sequential reduction (no reassociation).
        const __m128 d=_mm_set1_ps(damping), inv=_mm_set1_ps(1.f-damping);
        const __m128 f=_mm_set1_ps(feedback), x=_mm_set1_ps(input);
        const __m128 hi=_mm_set1_ps(8.f),lo=_mm_set1_ps(-8.f);
        const __m128 sign=_mm_set1_ps(-0.f), tiny=_mm_set1_ps(1.e-20f);
        float sum=0.f;
        for(size_t k=0;k<8;k+=4){
            auto& a=bank[k];auto& b=bank[k+1];auto& c=bank[k+2];auto& e=bank[k+3];
            float& pa=a.data[a.pos];float& pb=b.data[b.pos];float& pc=c.data[c.pos];float& pe=e.data[e.pos];
            const float oa=pa,ob=pb,oc=pc,oe=pe;
            const __m128 out=_mm_setr_ps(oa,ob,oc,oe);
            const __m128 prior=_mm_setr_ps(a.filter,b.filter,c.filter,e.filter);
            __m128 next=_mm_add_ps(_mm_mul_ps(out,inv),_mm_mul_ps(prior,d));
            next=_mm_andnot_ps(_mm_cmplt_ps(_mm_andnot_ps(sign,next),tiny),next);
            const __m128 wr=_mm_max_ps(lo,_mm_min_ps(hi,_mm_add_ps(x,_mm_mul_ps(next,f))));
            alignas(16) float state[4],value[4];_mm_store_ps(state,next);_mm_store_ps(value,wr);
            a.filter=state[0];b.filter=state[1];c.filter=state[2];e.filter=state[3];
            pa=value[0];pb=value[1];pc=value[2];pe=value[3];
            if(++a.pos==a.data.size())a.pos=0;
            if(++b.pos==b.data.size())b.pos=0;
            if(++c.pos==c.data.size())c.pos=0;
            if(++e.pos==e.data.size())e.pos=0;
            sum+=oa;sum+=ob;sum+=oc;sum+=oe;
        }
        return sum;
#else
        float sum=0.f;for(auto& c:bank)sum+=c.tickPrepared(input,damping,feedback);return sum;
#endif
    }
    // Store each independent comb in one contiguous allocation, with packed
    // filter states and read/write cursors. All tap lengths, per-lane state
    // recurrences and sequential output summation are identical to Comb.
    struct PackedCombBank {
        std::vector<float> history;
        std::array<int,8> starts{},ends{},cursors{};
        std::array<float,8> filters{};
        void prepare(const std::array<int,8>& lengths) {
            int count=0;
            for(size_t k=0;k<8;++k){starts[k]=count;count+=std::max(16,lengths[k]);ends[k]=count;}
            prepareZeroed(history,static_cast<size_t>(count));
            cursors=starts;filters.fill(0.f);
        }
        void reset() noexcept {std::fill(history.begin(),history.end(),0.f);cursors=starts;filters.fill(0.f);}
        float tick(float input,float damping,float feedback) noexcept {
            float sum=0.f;
#if defined(SKELL_ROOM_SSE2)
            const __m128 d=_mm_set1_ps(damping),inv=_mm_set1_ps(1.f-damping);
            const __m128 f=_mm_set1_ps(feedback),x=_mm_set1_ps(input);
            const __m128 hi=_mm_set1_ps(8.f),lo=_mm_set1_ps(-8.f);
            const __m128 sign=_mm_set1_ps(-0.f),tiny=_mm_set1_ps(1.e-20f);
            const __m128i one=_mm_set1_epi32(1);
            auto* data=history.data();
            for(size_t k=0;k<8;k+=4){
                const int a=cursors[k],b=cursors[k+1],c=cursors[k+2],e=cursors[k+3];
                const float oa=data[a],ob=data[b],oc=data[c],oe=data[e];
                const __m128 out=_mm_setr_ps(oa,ob,oc,oe);
                const __m128 prior=_mm_loadu_ps(filters.data()+k);
                __m128 next=_mm_add_ps(_mm_mul_ps(out,inv),_mm_mul_ps(prior,d));
                next=_mm_andnot_ps(_mm_cmplt_ps(_mm_andnot_ps(sign,next),tiny),next);
                _mm_storeu_ps(filters.data()+k,next);
                const __m128 wr=_mm_max_ps(lo,_mm_min_ps(hi,_mm_add_ps(x,_mm_mul_ps(next,f))));
                alignas(16) float value[4];_mm_store_ps(value,wr);
                data[a]=value[0];data[b]=value[1];data[c]=value[2];data[e]=value[3];
                const __m128i advanced=_mm_add_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(cursors.data()+k)),one);
                const __m128i wrap=_mm_cmpeq_epi32(advanced,_mm_loadu_si128(reinterpret_cast<const __m128i*>(ends.data()+k)));
                const __m128i selected=_mm_or_si128(_mm_and_si128(wrap,_mm_loadu_si128(reinterpret_cast<const __m128i*>(starts.data()+k))),_mm_andnot_si128(wrap,advanced));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cursors.data()+k),selected);
                sum+=oa;sum+=ob;sum+=oc;sum+=oe;
            }
#else
            for(size_t k=0;k<8;++k){
                auto& tap=history[static_cast<size_t>(cursors[k])];
                const float out=tap;
                auto& state=filters[k];state=out*(1.f-damping)+state*damping;
                if(std::abs(state)<1.e-20f)state=0.f;
                tap=std::max(-8.f,std::min(8.f,input+state*feedback));
                if(++cursors[k]==ends[k])cursors[k]=starts[k];
                sum+=out;
            }
#endif
            return sum;
        }
    };
    struct Allpass {
        std::vector<float> data;
        size_t pos=0;
        void prepare(int count){prepareZeroed(data,(size_t)std::max(8,count));pos=0;}
        void reset() noexcept {std::fill(data.begin(),data.end(),0.f);pos=0;}
        float tick(float x) noexcept {
            if(data.empty())return 0.f;
            const float tap=data[pos];
            data[pos]=clamp(x+tap*.5f,-8.f,8.f);
            if(++pos==data.size())pos=0;
            return tap-x;
        }
        float tickPrepared(float x) noexcept {
            const float tap=data[pos];
            data[pos]=std::max(-8.f,std::min(8.f,x+tap*.5f));
            if(++pos==data.size())pos=0;
            return tap-x;
        }
    };
    static constexpr std::array<int,8> combLengths{
        1116,1188,1277,1356,1422,1491,1557,1617};
    static constexpr std::array<int,4> allpassLengths{556,441,341,225};
    std::array<PackedCombBank,2> combs;
    std::array<std::array<Allpass,4>,2> allpasses;
    std::array<std::vector<float>,2> predelay;
    std::array<float,2> highpass{};
    size_t head=0;
    double sr=48000.;
    int delaySamples=0,oldDelaySamples=0,targetDelaySamples=0;
    float fade=1.f,fadeStep=.001f;
    float damping=.2f,requestedDamping=.2f;
    float feedback=.83f,requestedFeedback=.83f;
    float hpCoeff=.02f,targetHpCoeff=.02f,slew=.001f;
    void prepare(double sampleRate) {
        sr=std::clamp(std::isfinite(sampleRate)?sampleRate:48000.,8000.,192000.);
        const float multiplier=(float)(sr/44100.);
        for(int ch=0;ch<2;++ch) {
            std::array<int,8> lengths{};
            for(int i=0;i<8;++i)lengths[(size_t)i]=std::max(16,(int)std::round(combLengths[(size_t)i]*multiplier)+(ch==1?23:0));
            combs[(size_t)ch].prepare(lengths);
            for(int i=0;i<4;++i)allpasses[(size_t)ch][(size_t)i].prepare(
                std::max(8,(int)std::round(allpassLengths[(size_t)i]*multiplier)
                +(ch==1?23:0)));
            prepareZeroed(predelay[(size_t)ch],(size_t)(sr*.205)+4);
        }
        fadeStep=1.f/std::max(1.f,(float)(sr*.020));
        slew=1.f-(float)std::exp(-1./(sr*.05));
        set(.55f,.5f,0.f,120.f);
        feedback=requestedFeedback;
        damping=requestedDamping;
        hpCoeff=targetHpCoeff;
        reset();
    }
    void reset() noexcept {
        for(int ch=0;ch<2;++ch) {
            combs[(size_t)ch].reset();
            for(auto& a:allpasses[(size_t)ch])a.reset();
            std::fill(predelay[(size_t)ch].begin(),predelay[(size_t)ch].end(),0.f);
        }
        highpass={};head=0;fade=1.f;
        delaySamples=oldDelaySamples=targetDelaySamples;
    }
    // Room size 0..1, damping 0..1, predelay milliseconds, HP frequency Hz.
    void set(float size,float damp,float predelayMs,float lowCutHz) noexcept {
        requestedFeedback=.7f+.28f*clamp(size,0.f,1.f);
        requestedDamping=.4f*clamp(damp,0.f,1.f);
        targetHpCoeff=1.f-(float)std::exp(-2.*pi*
            clamp(lowCutHz,20.f,std::min(2000.f,(float)sr*.44f))/sr);
        if(!predelay[0].empty()) {
            targetDelaySamples=std::clamp(
                (int)std::round((double)clamp(predelayMs,0.f,200.f)*sr*.001),
                0,(int)predelay[0].size()-2);
            if(fade>=1.f && targetDelaySamples!=delaySamples) {
                oldDelaySamples=delaySamples;
                delaySamples=targetDelaySamples;
                fade=0.f;
            }
        }
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(predelay[0].empty())return {0.f,0.f};
        feedback+=(requestedFeedback-feedback)*slew;
        damping+=(requestedDamping-damping)*slew;
        hpCoeff+=(targetHpCoeff-hpCoeff)*slew;
        const float a=clamp(l,-8.f,8.f),b=clamp(r,-8.f,8.f);
        const float input[2]{a,b};
        float output[2]{};
        const size_t capacity=predelay[0].size();
        const float alpha=std::clamp(fade,0.f,1.f);
        const size_t now=(size_t)delaySamples,old=(size_t)oldDelaySamples;
        const size_t tapNow=head>=now?head-now:head+capacity-now;
        const size_t tapOld=head>=old?head-old:head+capacity-old;
        for(int ch=0;ch<2;++ch) {
            highpass[(size_t)ch]+=(input[ch]-highpass[(size_t)ch])*hpCoeff;
            if(std::abs(highpass[(size_t)ch])<1.e-20f)highpass[(size_t)ch]=0.f;
            auto& pre=predelay[(size_t)ch];
            pre[head]=input[ch]-highpass[(size_t)ch];
            const float after=(pre[tapOld]*(1.f-alpha)+pre[tapNow]*alpha)*.015f;
            float y=combs[(size_t)ch].tick(after,damping,feedback);
            for(auto& diffusionStage:allpasses[(size_t)ch])
                y=diffusionStage.tickPrepared(y);
            output[ch]=clamp(y*3.f,-8.f,8.f);
        }
        if(++head==capacity)head=0;
        fade=std::min(1.f,fade+fadeStep);
        if(fade>=1.f && targetDelaySamples!=delaySamples) {
            oldDelaySamples=delaySamples;
            delaySamples=targetDelaySamples;
            fade=0.f;
        }
        return {output[0],output[1]};
    }
};

// Direct adaptation of VoxRack's linked, soft-knee compressor transfer and
// gain-reduction attack/release, with 20 ms parameter interpolation.
// All values are bounded; no lookahead or stereo timing offset.
struct VoxRackSmoothCompressor {
    double sr=48000.;
    float threshold=-24.f,ratio=3.f,knee=6.f,releaseMs=120.f;
    double smoothedThreshold=-24.,smoothedRatio=3.,smoothedKnee=6.,gainReduction=0.;
    double paramPole=.998,attackPole=.99,releasePole=.999;
    void prepare(double sampleRate) noexcept {
        sr=std::clamp(sampleRate,8000.,192000.);
        paramPole=std::exp(-1./(sr*.020));
        attackPole=std::exp(-1./(sr*.003));
        set(-24.f,3.f,6.f,120.f);
        smoothedThreshold=threshold;smoothedRatio=ratio;smoothedKnee=knee;
        gainReduction=0.;
    }
    void reset() noexcept {gainReduction=0.;}
    void set(float thr,float r,float kneeDb,float release) noexcept {
        threshold=clamp(thr,-60.f,0.f);
        ratio=clamp(r,1.f,16.f);
        knee=clamp(kneeDb,0.f,24.f);
        releaseMs=clamp(release,10.f,900.f);
        releasePole=std::exp(-1./(sr*.001*releaseMs));
    }
    std::array<float,2> process(float l,float r) noexcept {
        smoothedThreshold=paramPole*smoothedThreshold+(1.-paramPole)*threshold;
        smoothedRatio=paramPole*smoothedRatio+(1.-paramPole)*ratio;
        smoothedKnee=paramPole*smoothedKnee+(1.-paramPole)*knee;
        const float x=clamp(l,-8.f,8.f),y=clamp(r,-8.f,8.f);
        const float det=std::max(std::abs(x),std::abs(y));
        const double over=gainToDb(det)-(float)smoothedThreshold;
        const double slope=1.-1./std::max(1.,smoothedRatio);
        double target=0.;
        if(smoothedKnee>.0001 && 2.*std::abs(over)<=smoothedKnee) {
            const double t=over+smoothedKnee*.5;
            target=slope*t*t/(2.*smoothedKnee);
        } else if(over>0.)target=slope*over;
        // A ratio of exactly 1:1 is a unity transfer. Do not leave a
        // previously strong reduction hanging for the full release time
        // after the user turns compression off; use the 20 ms click-safe
        // parameter pole for a fast but continuous return to unity.
        const double gainPole=ratio<=1.0001f?paramPole:
            (target>gainReduction?attackPole:releasePole);
        gainReduction=target+(gainReduction-target)*gainPole;
        if(gainReduction<1.e-18)gainReduction=0.;
        const float gain=dbToGain((float)-gainReduction);
        return {x*gain,y*gain};
    }
};
} // namespace skellpreset::dsp
#ifdef SKELL_ROOM_SSE2
#undef SKELL_ROOM_SSE2
#endif

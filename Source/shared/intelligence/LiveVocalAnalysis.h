#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace skellcore::intelligence {
// Single audio producer, one or more non-audio readers. Opt-in, no audio writes,
// allocation or blocking. Band energies are approximate one-pole filter proxies.
struct VocalMetrics {
    std::uint32_t sequence=0;
    float rmsDb=-120.f,peakDb=-120.f,crestDb=0.f,dynamicDb=0.f;
    float sideFraction=0.f,correlation=0.f,sibilanceDb=-120.f;
    std::array<float,5> bands{};
    bool valid=false;
};
class LiveVocalAnalysis {
public:
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    void prepare(double sampleRate) noexcept {
        rate=std::isfinite(sampleRate)&&sampleRate>=16000.&&sampleRate<=192000.?sampleRate:0.;
        frameSize=rate>0.?static_cast<unsigned>(rate*.02):1u;
        constexpr double hz[]{250.,800.,2000.,5000.};
        for(unsigned i=0;i<4;++i)coeff[i]=rate>0.?static_cast<float>(1.-std::exp(-6.283185307179586*hz[i]/rate)):0.f;
        clear();seen=0;invalidate();
    }
    // Call from UI; each new request discards the earlier analysis on the audio thread.
    void request() noexcept {requestId.fetch_add(1,std::memory_order_release);enabled.store(true,std::memory_order_release);}
    void stop() noexcept {enabled.store(false,std::memory_order_release);}
    void push(const float* l,const float* r,int n) noexcept {
        if(!enabled.load(std::memory_order_acquire)||!l||n<=0||rate==0.)return;
        const auto id=requestId.load(std::memory_order_acquire);
        if(id!=seen){clear();seen=id;invalidate();}
        for(int i=0;i<n;++i){
            const float a=l[i],b=r?r[i]:a;
            if(!std::isfinite(a)||!std::isfinite(b)||std::abs(a)>32.f||std::abs(b)>32.f){clear();invalidate();continue;}
            const float mid=.5f*(a+b),side=.5f*(a-b);
            frameEnergy+=.5*(double(a)*a+double(b)*b);
            framePeak=std::max(framePeak,std::max(std::abs(a),std::abs(b)));
            frameSide+=double(side)*side;frameL+=double(a)*a;frameR+=double(b)*b;frameCross+=double(a)*b;
            // Filter each channel independently: anti-phase input cannot vanish from the spectrum.
            for(unsigned ch=0;ch<2;++ch){
                const float x=ch?b:a;float previous=0.f;
                for(unsigned k=0;k<4;++k){
                    auto& f=filters[ch][k];f+=coeff[k]*(x-f);
                    const float band=f-previous;previous=f;frameBands[k]+=double(band)*band;
                }
                const float high=x-previous;frameBands[4]+=double(high)*high;
            }
            (void)mid;
            if(++frameCount==frameSize)finishFrame();
        }
    }
    VocalMetrics snapshot() const noexcept {
        VocalMetrics m;
        if(!enabled.load(std::memory_order_acquire))return m;
        for(int tries=0;tries<3;++tries){
            const auto start=version.load(std::memory_order_acquire);
            if(start&1u)continue;
            if(publishedRequest.load(std::memory_order_relaxed)!=requestId.load(std::memory_order_acquire))return {};
            m.sequence=start;m.valid=valid.load(std::memory_order_relaxed)!=0;
            m.rmsDb=values[0].load(std::memory_order_relaxed);m.peakDb=values[1].load(std::memory_order_relaxed);
            m.crestDb=values[2].load(std::memory_order_relaxed);m.dynamicDb=values[3].load(std::memory_order_relaxed);
            m.sideFraction=values[4].load(std::memory_order_relaxed);m.correlation=values[5].load(std::memory_order_relaxed);
            m.sibilanceDb=values[6].load(std::memory_order_relaxed);
            for(unsigned i=0;i<5;++i)m.bands[i]=values[7+i].load(std::memory_order_relaxed);
            if(start==version.load(std::memory_order_acquire)&&publishedRequest.load(std::memory_order_relaxed)==requestId.load(std::memory_order_acquire))return m;
        }
        return {};
    }
private:
    static float db(double power) noexcept {return static_cast<float>(10.*std::log10(std::max(power,1.e-12)));}
    void resetFrame() noexcept {frameCount=0;frameEnergy=frameSide=frameL=frameR=frameCross=0.;framePeak=0;frameBands.fill(0.);}
    void resetWindow() noexcept {windows=active=0;energy=sideEnergy=leftEnergy=rightEnergy=cross=0.;peak=0;minDb=120;maxDb=-120;bands.fill(0.);}
    void clear() noexcept {resetFrame();resetWindow();filters={};}
    void invalidate() noexcept {
        version.fetch_add(1,std::memory_order_acq_rel);valid.store(0,std::memory_order_relaxed);
        publishedRequest.store(seen,std::memory_order_relaxed);version.fetch_add(1,std::memory_order_release);
    }
    void finishFrame() noexcept {
        const double mean=frameEnergy/frameSize;
        if(mean>=1.e-6){
            ++active;energy+=frameEnergy;sideEnergy+=frameSide;leftEnergy+=frameL;rightEnergy+=frameR;cross+=frameCross;
            peak=std::max(peak,framePeak);const float level=db(mean);minDb=std::min(minDb,level);maxDb=std::max(maxDb,level);
            for(unsigned i=0;i<5;++i)bands[i]+=frameBands[i];
        }
        resetFrame();
        if(++windows<25)return; // 500 ms; report invalid for silence rather than reuse stale values.
        if(active<5){invalidate();resetWindow();return;}
        const float rms=db(energy/(active*frameSize)),pk=db(double(peak)*peak);
        const float corr=static_cast<float>(std::clamp(cross/std::max(std::sqrt(leftEnergy*rightEnergy),1.e-20),-1.,1.));
        const float side=static_cast<float>(std::clamp(sideEnergy/std::max(energy,1.e-20),0.,1.));
        const float sib=db(bands[4]/std::max(bands[2]+bands[3],1.e-20));
        double sum=0.;for(auto b:bands)sum+=b;
        const float m[]{rms,pk,pk-rms,maxDb-minDb,side,corr,sib};
        version.fetch_add(1,std::memory_order_acq_rel);
        for(unsigned i=0;i<7;++i)values[i].store(m[i],std::memory_order_relaxed);
        for(unsigned i=0;i<5;++i)values[7+i].store(static_cast<float>(bands[i]/std::max(sum,1.e-20)),std::memory_order_relaxed);
        publishedRequest.store(seen,std::memory_order_relaxed);valid.store(1,std::memory_order_relaxed);version.fetch_add(1,std::memory_order_release);
        resetWindow();
    }
    double rate=0.;unsigned frameSize=1,frameCount=0,windows=0,active=0;std::uint32_t seen=0;
    std::array<float,4> coeff{};std::array<std::array<float,4>,2> filters{};
    double frameEnergy=0,frameSide=0,frameL=0,frameR=0,frameCross=0,energy=0,sideEnergy=0,leftEnergy=0,rightEnergy=0,cross=0;
    float framePeak=0,peak=0,minDb=120,maxDb=-120;
    std::array<double,5> frameBands{},bands{};
    std::atomic<bool> enabled{false};std::atomic<std::uint32_t> requestId{0},publishedRequest{0},version{0},valid{0};
    std::array<std::atomic<float>,12> values{};
};
} // namespace skellcore::intelligence

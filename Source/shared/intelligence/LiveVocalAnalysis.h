#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace skellcore::intelligence {
struct VocalMetrics {
    std::uint32_t sequence=0, request=0, endFrame=0;
    float rmsDb=-120.f,peakDb=-120.f,crestDb=0.f,dynamicDb=0.f;
    float sideFraction=0.f,correlation=0.f,sibilanceDb=-120.f;
    std::array<float,5> bands{};
    bool valid=false;
};
// Single audio producer. prepare requires stopped processing. All published
// fields are sequentially consistent atomics, so readers cannot accept a torn
// snapshot. Publication happens only twice per second, not per sample.
class LiveVocalAnalysis {
public:
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    void prepare(double sr) noexcept {
        enabled.store(false);
        rate=std::isfinite(sr)&&sr>=16000.&&sr<=192000.?sr:0.;
        frameSize=rate>0.?static_cast<unsigned>(rate*.02):1u;
        constexpr double hz[]{250.,800.,2000.,5000.};
        for(unsigned i=0;i<4;++i)coeff[i]=rate>0.?static_cast<float>(1.-std::exp(-6.283185307179586*hz[i]/rate)):0.f;
        clear();cursor=0;seen=requestId.fetch_add(1)+1;publish(false);
    }
    void request() noexcept {requestId.fetch_add(1);enabled.store(true);}
    void stop() noexcept {enabled.store(false);requestId.fetch_add(1);}
    void push(const float* l,const float* r,int n) noexcept {
        if(!enabled.load(std::memory_order_acquire)||!l||n<=0||rate==0.)return;
        const auto id=requestId.load();
        if(id!=seen){clear();cursor=0;seen=id;publish(false);}
        for(int i=0;i<n;++i){
            const float a=l[i],b=r?r[i]:a;
            ++cursor;
            if(!std::isfinite(a)||!std::isfinite(b)||std::abs(a)>32.f||std::abs(b)>32.f){clear();publish(false);continue;}
            const float side=.5f*(a-b);
            frameEnergy+=.5*(double(a)*a+double(b)*b);
            peak=std::max(peak,std::max(std::abs(a),std::abs(b)));
            frameSide+=double(side)*side;frameL+=double(a)*a;frameR+=double(b)*b;frameCross+=double(a)*b;
            for(unsigned ch=0;ch<2;++ch){
                const float x=ch?b:a;float previous=0.f;
                for(unsigned k=0;k<4;++k){
                    auto& f=filters[ch][k];f+=coeff[k]*(x-f);
                    if(std::abs(f)<1.e-20f)f=0.f;
                    const float band=f-previous;previous=f;frameBands[k]+=double(band)*band;
                }
                const float high=x-previous;frameBands[4]+=double(high)*high;
            }
            if(++frameCount==frameSize)finishFrame();
        }
    }
    VocalMetrics snapshot() const noexcept {
        if(!enabled.load())return {};
        for(int tries=0;tries<3;++tries){
            const auto start=version.load();if(start&1u)continue;
            VocalMetrics m;
            m.sequence=start;m.request=publishedRequest.load();m.endFrame=publishedFrame.load();m.valid=valid.load()!=0;
            m.rmsDb=values[0].load();m.peakDb=values[1].load();m.crestDb=values[2].load();m.dynamicDb=values[3].load();
            m.sideFraction=values[4].load();m.correlation=values[5].load();m.sibilanceDb=values[6].load();
            for(unsigned i=0;i<5;++i)m.bands[i]=values[7+i].load();
            if(start==version.load()&&m.request==requestId.load()&&enabled.load())return m.valid?m:VocalMetrics{};
        }
        return {};
    }
private:
    static float db(double p) noexcept {return static_cast<float>(10.*std::log10(std::max(p,1.e-12)));}
    void resetFrame() noexcept {frameCount=0;frameEnergy=frameSide=frameL=frameR=frameCross=0.;frameBands.fill(0.);}
    void resetWindow() noexcept {windows=active=0;energy=sideEnergy=leftEnergy=rightEnergy=cross=0.;peak=0;histogram.fill(0);bands.fill(0.);}
    void clear() noexcept {resetFrame();resetWindow();filters={};}
    float percentile(float fraction) const noexcept {
        const unsigned target=static_cast<unsigned>(std::ceil(fraction*active));unsigned count=0;
        for(unsigned i=0;i<histogram.size();++i){count+=histogram[i];if(count>=target)return float(i)-60.f;}
        return 30.f;
    }
    void publish(bool good) noexcept {
        version.fetch_add(1);
        if(good){
            const float rms=db(energy/(active*frameSize)),pk=db(double(peak)*peak);
            const float m[]{rms,pk,pk-rms,percentile(.95f)-percentile(.10f),
                static_cast<float>(std::clamp(sideEnergy/std::max(energy,1.e-20),0.,1.)),
                static_cast<float>(std::clamp(cross/std::max(std::sqrt(leftEnergy*rightEnergy),1.e-20),-1.,1.)),
                db(bands[4]/std::max(bands[2]+bands[3],1.e-20))};
            double sum=0.;for(auto b:bands)sum+=b;
            for(unsigned i=0;i<7;++i)values[i].store(m[i]);
            for(unsigned i=0;i<5;++i)values[7+i].store(static_cast<float>(bands[i]/std::max(sum,1.e-20)));
        }
        publishedRequest.store(seen);publishedFrame.store(cursor);valid.store(good?1u:0u);version.fetch_add(1);
    }
    void finishFrame() noexcept {
        const double mean=frameEnergy/frameSize;
        if(mean>=1.e-6){
            ++active;energy+=frameEnergy;sideEnergy+=frameSide;leftEnergy+=frameL;rightEnergy+=frameR;cross+=frameCross;
            ++histogram[static_cast<unsigned>(std::clamp(static_cast<int>(std::floor(db(mean)))+60,0,90))];
            for(unsigned i=0;i<5;++i)bands[i]+=frameBands[i];
        }
        resetFrame();if(++windows<25)return;
        publish(active>=5);resetWindow();
    }
    double rate=0.;unsigned frameSize=1,frameCount=0,windows=0,active=0;std::uint32_t seen=0,cursor=0;
    std::array<float,4> coeff{};std::array<std::array<float,4>,2> filters{};
    double frameEnergy=0,frameSide=0,frameL=0,frameR=0,frameCross=0,energy=0,sideEnergy=0,leftEnergy=0,rightEnergy=0,cross=0;
    float peak=0;std::array<unsigned,91> histogram{};std::array<double,5> frameBands{},bands{};
    std::atomic<bool> enabled{false};std::atomic<std::uint32_t> requestId{0},publishedRequest{0},publishedFrame{0},version{0},valid{0};
    std::array<std::atomic<float>,12> values{};
};
} // namespace skellcore::intelligence

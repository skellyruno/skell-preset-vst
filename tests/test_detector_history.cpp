#include "../Source/chain/BasicDSP.h"
#include "../Source/chain/AuxLaneTiming.h"
#include "../Source/chain/WetDuckerDSP.h"
#include <random>
#include <cstdlib>
#include <cstdio>
#include <limits>
#include <vector>
#include <cstring>
using skellpreset::dsp::DetectorHistory;
using skellpreset::dsp::RackKeyHistory;
using skellpreset::dsp::VoiceWetDucker;
// Reference: the uncached R22 gain calculation. Keep it independent of
// the production coefficient cache and mono history optimization.
struct LegacyDucker {
    double sr=48000.,detectAttack=.99,detectRelease=.999,gainAttack=.998,gainRelease=.999;
    float envelope=0.f,gain=1.f,threshold=.025f,depth=.65f;
    bool enabled=false,configured=false;
    void prepare(double sampleRate){
        sr=std::isfinite(sampleRate)?std::clamp(sampleRate,8000.,384000.):48000.;
        envelope=0.f;gain=1.f;configured=false;
        detectAttack=std::exp(-1.0/(sr*.004));detectRelease=std::exp(-1.0/(sr*.065));gainAttack=std::exp(-1.0/(sr*.012));
    }
    void set(bool on,float amount,float db,float ms,float attack){
        enabled=on;depth=VoiceWetDucker::finiteClamp(amount,0.f,1.f);
        db=VoiceWetDucker::finiteClamp(db,-60.f,-12.f);threshold=std::pow(10.f,db/20.f);
        ms=VoiceWetDucker::finiteClamp(ms,50.f,1500.f);gainRelease=std::exp(-1.0/(sr*.001*(double)ms));
        gainAttack=std::exp(-1.0/(sr*.001*(double)VoiceWetDucker::finiteClamp(attack,2.f,80.f)));
        configured=true;
    }
    float processGain(float l,float r){
        if(!configured)return 1.f;
        if(!enabled&&gain>=.9995f){gain=1.f;envelope=0.f;return 1.f;}
        const float a=std::isfinite(l)?std::min(8.f,std::abs(l)):0.f;
        const float b=std::isfinite(r)?std::min(8.f,std::abs(r)):0.f;
        const float level=std::max(a,b);
        const double detector=level>envelope?detectAttack:detectRelease;
        envelope=(float)(detector*envelope+(1.-detector)*level);
        if(envelope<1.e-18f)envelope=0.f;
        const float activity=enabled?std::clamp((envelope-threshold)/(threshold*2.f),0.f,1.f):0.f;
        const float target=1.f-depth*activity;
        const double pole=target<gain?gainAttack:gainRelease;
        gain=(float)(pole*gain+(1.-pole)*target);
        if(target>=.999999f&&gain>=.9995f)gain=1.f;
        return std::clamp(gain,0.f,1.f);
    }
};
int main(){
    DetectorHistory h;h.prepare(100,31);
    int cursor=0;
    for(int frames:{1,31,7,30,2,17,31,5,31,31,31,31}){
        for(int n=0;n<frames;++n){float x=static_cast<float>(cursor+n+1);h.push(x,-x);}
        for(int delay:{0,1,17,100})for(int n=0;n<frames;++n){
            float expected=static_cast<float>(std::max(0,cursor+n+1-delay));
            auto got=h.at(frames,n,delay);
            if(got[0]!=expected || got[1]!=-expected)return EXIT_FAILURE;
        }
        cursor+=frames;
    }
    // Compare the exact storage (not just recent taps) after wrapped and
    // oversized chunks, absent sidechains and nonfinite samples.
    DetectorHistory scalar,batch;
    for(const int delay:{0,17,100,4096}){
        scalar.prepare(delay,31);batch.prepare(delay,31);
        for(const int frames:{1,31,2,128,512,8193,17,0,35}){
            std::vector<float> l((size_t)frames),r((size_t)frames);
            for(int i=0;i<frames;++i){
                l[(size_t)i]=i%13==0?std::numeric_limits<float>::quiet_NaN():(i%2?-.25f:.125f);
                r[(size_t)i]=i%17==0?std::numeric_limits<float>::infinity():(i%3?-.5f:.0625f);
            }
            for(int buses=0;buses<4;++buses){
                const float* left=(buses&1)?l.data():nullptr;
                const float* right=(buses&2)?r.data():nullptr;
                for(int i=0;i<frames;++i)scalar.push(left?left[i]:0.f,right?right[i]:0.f);
                batch.pushBlock(left,right,frames);
                if(scalar.head!=batch.head)return EXIT_FAILURE;
                for(int ch=0;ch<2;++ch){
                    const auto& a=scalar.data[(size_t)ch];const auto& b=batch.data[(size_t)ch];
                    if(a.size()!=b.size()||std::memcmp(a.data(),b.data(),a.size()*sizeof(float))!=0)return EXIT_FAILURE;
                }
                for(int n=0;n<frames;++n)if(scalar.at(frames,n,delay)!=batch.at(frames,n,delay))return EXIT_FAILURE;
            }
        }
    }
    unsigned long long gainSamples=0,peakSamples=0;
    for(int sr:{44100,48000,96000,192000})for(int maxDelay:{0,17,100,4096,88000}){
        DetectorHistory old;RackKeyHistory next;old.prepare(maxDelay,512);next.prepare(maxDelay,512);
        if(next.storageBytes()*2!=old.data[0].size()*sizeof(float)*2)return 2;
        LegacyDucker a;VoiceWetDucker b;a.prepare(sr);b.prepare(sr);
        std::mt19937 rng(719);std::uniform_real_distribution<float> d(-12.f,12.f);
        for(int block=0;block<1200;++block){
            const int frames=block%7==0?777:64+(block%449);
            std::vector<float> l((size_t)frames),r((size_t)frames);
            for(int n=0;n<frames;++n){l[(size_t)n]=n%73==0?std::numeric_limits<float>::quiet_NaN():d(rng);r[(size_t)n]=n%97==0?std::numeric_limits<float>::infinity():d(rng);}
            const float* lp=(block%4&1)?l.data():nullptr;const float* rp=(block%4&2)?r.data():nullptr;
            old.pushBlock(lp,rp,frames);next.pushBlock(lp,rp,frames);
            const bool on=block%57<50;const float threshold=-40.f+(block/9%20),depth=(block/11%10)*.1f,rel=120.f+(block/31%10)*50.f,atk=2.f+(block/37%20);
            a.set(on,depth,threshold,rel,atk);b.set(on,depth,threshold,rel,atk);
            const int delay=maxDelay==0?0:block%(maxDelay+1);
            for(int n=0;n<frames;++n){
                auto x=old.at(frames,n,delay),y=next.stereoKeyAt(frames,n,delay);
                if(a.processGain(x[0],x[1])!=b.processGain(y[0],y[1])||std::max(std::abs(x[0]),std::abs(x[1]))!=y[0])return 3;
                ++gainSamples;
            }
        }
    }
    DetectorHistory oldPre,oldPost,oldExt;RackKeyHistory pre,post,ext;
    constexpr int capacity=87040;
    for(auto* h:{&oldPre,&oldPost,&oldExt})h->prepare(capacity,512);
    for(auto* h:{&pre,&post,&ext})h->prepare(capacity,512);
    for(int b=0;b<2000;++b){
        const int count=b%17==0?88000:1+b%777;
        std::vector<float> l((size_t)count),r((size_t)count),p((size_t)count),q((size_t)count);
        for(int n=0;n<count;++n){
            l[(size_t)n]=n%31==0?std::numeric_limits<float>::quiet_NaN():.3f*std::sin(n*.021f);
            r[(size_t)n]=n%97==0?std::numeric_limits<float>::infinity():.4f*std::cos(n*.03f);
            p[(size_t)n]=l[(size_t)n]*.7f;q[(size_t)n]=r[(size_t)n]*1.2f;
        }
        const bool idle=b%19<13;
        oldPre.pushBlock(l.data(),r.data(),count);pre.pushBlock(l.data(),r.data(),count);
        oldPost.pushBlock(idle?l.data():p.data(),idle?r.data():q.data(),count);
        if(idle){if(!post.copyLatestFrom(pre,count))return 4;}else post.pushBlock(p.data(),q.data(),count);
        oldExt.pushBlock(b%23==0?l.data():nullptr,b%33==0?r.data():nullptr,count);
        ext.pushBlock(b%23==0?l.data():nullptr,b%33==0?r.data():nullptr,count);
        for(int delay:{0,17,1024,capacity})for(int n:{0,count/2,count-1}){
            const auto eq=[&](const DetectorHistory& a,const RackKeyHistory& c){
                const auto x=a.at(count,n,delay);return std::max(std::abs(x[0]),std::abs(x[1]))==c.at(count,n,delay);
            };
            if(!eq(oldPre,pre)||!eq(oldPost,post)||!eq(oldExt,ext))return 5;
            peakSamples+=3;
        }
    }
    std::printf("PASS stereo/mono detector histories, %llu exact ducker gain samples, %llu pre/post/external key comparisons\n",gainSamples,peakSamples);
}

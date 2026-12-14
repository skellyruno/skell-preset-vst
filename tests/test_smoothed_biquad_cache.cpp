#include "../Source/chain/BasicDSP.h"
#include <chrono>
#include <cstdio>
#include <cstring>
using namespace skellpreset::dsp;
static void configure(SmoothedBiquad& filter,bool reference,int kind,double sr,double f,double db,double q) {
    if(reference) {
        Biquad next;
        if(kind==0)next.setPeak(sr,f,db,q);
        else if(kind==1)next.setHighPass(sr,f);
        else next.setLowPass(sr,f);
        filter.aim(next);
    } else if(kind==0)filter.setPeak(sr,f,db,q);
    else if(kind==1)filter.setHighPass(sr,f);
    else filter.setLowPass(sr,f);
}
int main(int argc,char**) {
    if(argc>1){
        volatile double frequency=2300.;
        for(bool reference:{true,false,true,false,true,false}){
            SmoothedBiquad filter;filter.prepare(96000.);
            double checksum=0.;
            const auto start=std::chrono::steady_clock::now();
            for(int i=0;i<1000000;++i){configure(filter,reference,0,96000.,frequency,3.,.7);const auto out=filter.process(.1f,-.07f);checksum+=out[0]+out[1];}
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::printf("filter reference=%d milliseconds=%.6f checksum=%.12g\n",reference,ms,checksum);
        }
        return 0;
    }
    unsigned long long frames=0;
    for(double sr:{8000.,32000.,44100.,48000.,96000.,192000.})for(int size:{32,64,128,256,512,1024}){
        SmoothedBiquad reference,candidate;
        reference.prepare(sr);candidate.prepare(sr);
        for(int block=0;block<160;++block){
            const int kind=(block/17)%3;
            const double f=(block/11)%2?1234.:2300.;
            const double db=(block/13)%2?3.:-6.;
            const double q=(block/19)%2?.7:2.5;
            if(block==53){reference.reset();candidate.reset();}
            if(block==87){Biquad manual;manual.setHighPass(sr,321.);reference.aim(manual);candidate.aim(manual);}
            if(block==113){reference.prepare(sr);candidate.prepare(sr);}
            configure(reference,true,kind,sr,f,db,q);configure(candidate,false,kind,sr,f,db,q);
            for(int n=0;n<size;++n){
                const float x=.2f*std::sin(float(block*size+n)*.137f);
                const auto a=reference.process(x,-.8f*x),b=candidate.process(x,-.8f*x);
                if(std::memcmp(a.data(),b.data(),sizeof(a))!=0 || reference.remaining!=candidate.remaining){
                    std::fprintf(stderr,"Filter cache parity failed sr=%.0f size=%d block=%d n=%d\n",sr,size,block,n);return 1;
                }
                ++frames;
            }
        }
    }
    std::printf("PASS: %llu bit-identical stereo frames, six rates, six block sizes, automation, reset, direct target and prepare\n",frames);
}

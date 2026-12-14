#include "../Source/analysis/AsyncVocalAnalysis.h"
#include <cmath>
#include <cstdio>
int main(){
    skellpreset::analysis::AsyncVocalAnalysis analysis;
    std::array<float,256> l{},r{};
    for(const int rate:{32000,44100,48000,88200,96000,192000}){
        analysis.prepare(rate);analysis.request();
        if(analysis.snapshot().valid)return 1;
        for(int frame=0;frame<rate;++frame){
            const int k=frame%256;l[(size_t)k]=r[(size_t)k]=.1f*std::sin(float(frame)*.081f);
            if(k==255){analysis.push(l.data(),r.data(),256);juce::Thread::sleep(1);}
        }
        auto m=analysis.snapshot();
        for(int i=0;i<100&&!m.valid;++i){juce::Thread::sleep(5);m=analysis.snapshot();}
        if(!m.valid||std::abs(m.rmsDb+23.01f)>1.f||std::abs(m.peakDb+20.f)>1.f||m.correlation<.99f)return 2;
        analysis.request();if(analysis.snapshot().valid)return 3;
        std::vector<float> overload(40000,.1f);analysis.push(overload.data(),overload.data(),40000);
        if(analysis.snapshot().valid)return 4;
        juce::Thread::sleep(20);if(analysis.snapshot().valid)return 5;
        analysis.stop();if(analysis.snapshot().valid)return 6;
        std::printf("PASS async vocal analysis rate=%d bounded pressure, fresh requests, stop and restart\n",rate);
    }
    return 0;
}

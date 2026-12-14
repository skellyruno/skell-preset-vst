#include "../Source/host/IsolatedAudioTransport.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <limits>
using namespace skellpreset::isolated;
static float sample(unsigned n){return .001f*float(n%101+1);}
int main(){
    for(unsigned block:{1u,63u,127u,256u,511u,512u,777u,2048u,8192u}){
        constexpr unsigned native=37,total=quantum*24;
        auto shared=std::make_unique<Shared>();shared->status.store(online);shared->latency.store(native);
        auto endpoint=std::make_unique<AudioEndpoint>();endpoint->reset(native);
        std::array<float,native*2> history{};unsigned head=0,waits=0,signals=0;
        const auto work=[&]{while(auto* w=nextWork(*shared)){
            for(unsigned n=0;n<quantum;++n){for(unsigned ch=0;ch<2;++ch){const auto k=head*2+ch;w->output[n*2+ch]=history[k]*2.f;history[k]=w->input[n*2+ch];}if(++head==native)head=0;}
            finishWork(*w);
        }};
        const auto await=[&](std::uint32_t seq){++waits;work();return hasCompleted(*shared,seq);};
        for(unsigned at=0;at<total;){const auto count=std::min(block,total-at);std::vector<float> l(count),r(count);
            for(unsigned n=0;n<count;++n){l[n]=sample(at+n);r[n]=-l[n];}
            if(!endpoint->processOffline(*shared,l.data(),r.data(),count,await,[&]{++signals;}))return 1;
            for(unsigned n=0;n<count;++n){const auto frame=at+n;const float expected=frame<delayFrames+native?0.f:sample(frame-delayFrames-native)*2.f;
                if(l[n]!=expected||r[n]!=-expected){std::fprintf(stderr,"Wrong offline sample block=%u frame=%u got=%g expected=%g\n",block,frame,l[n],expected);return 2;}}
            at+=count;
        }
        if(waits==0||signals!=total/quantum||endpoint->missingPackets()!=0||endpoint->totalLatency()!=delayFrames+native)return 3;
        // Mode switches retain the same timeline and wet history.
        for(unsigned b=0;b<8;++b){std::array<float,quantum> l{},r{};l.fill(.25f);r.fill(-.25f);work();
            if(b%2==0)endpoint->process(*shared,l.data(),r.data(),quantum);
            else if(!endpoint->processOffline(*shared,l.data(),r.data(),quantum,await,[&]{++signals;}))return 4;
            if(b>=3)for(unsigned n=0;n<quantum;++n)if(l[n]!=.5f||r[n]!=-.5f)return 5;
        }
    }
    // A stalled worker gets a single bounded wait request, never dry success.
    auto shared=std::make_unique<Shared>();shared->status.store(online);auto endpoint=std::make_unique<AudioEndpoint>();endpoint->reset(0);
    std::array<float,quantum*3> l{},r{};l.fill(.2f);r.fill(-.2f);unsigned waits=0;
    if(endpoint->processOffline(*shared,l.data(),r.data(),static_cast<std::uint32_t>(l.size()),[&](std::uint32_t){++waits;return false;},[]{} )||waits!=1)return 6;
    // Invalid wet output fails the export instead of substituting dry.
    auto poisoned=std::make_unique<Shared>();poisoned->status.store(online);auto safe=std::make_unique<AudioEndpoint>();safe->reset(0);
    if(safe->processOffline(*poisoned,l.data(),r.data(),static_cast<std::uint32_t>(l.size()),[&](std::uint32_t){while(auto* w=nextWork(*poisoned)){w->output.fill(std::numeric_limits<float>::quiet_NaN());finishWork(*w);}return true;},[]{}))return 7;
    shared->status.store(failed);if(endpoint->processOffline(*shared,l.data(),r.data(),1,[](std::uint32_t){return true;},[]{}))return 8;
    std::puts("PASS offline packets: arbitrary blocks, exact stereo/PDC, mode switches, bounded stall and invalid-output failure");
}

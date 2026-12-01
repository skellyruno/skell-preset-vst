#include "../Source/host/IsolatedAudioTransport.h"
#include <iostream>
#include <memory>
#include <limits>
using namespace skellpreset::isolated;
int main(){
    auto s=std::make_unique<Shared>();auto e=std::make_unique<AudioEndpoint>();
    // Mix arbitrary buffer fragments, exact fixed delay, stereo identity.
    s->status.store(online);e->reset(0);
    for(unsigned block=0;block<80;++block){
        std::array<float,quantum> l{},r{};
        for(unsigned i=0;i<quantum;++i){l[i]=float(block*quantum+i+1);r[i]=-l[i];}
        for(unsigned at=0;at<quantum;){const auto n=std::min(quantum-at,at%17+1);e->process(*s,l.data()+at,r.data()+at,n);at+=n;}
        for(unsigned i=0;i<quantum;++i){const float expected=block<2?0.f:float((block-2)*quantum+i+1)*2.f;if(l[i]!=expected||r[i]!=-expected)return 1;}
        while(auto* w=nextWork(*s)){for(unsigned i=0;i<quantum*2;++i)w->output[i]=w->input[i]*2.f;finishWork(*w);}
    }
    // Stop the worker forever. The audio callback never waits, never
    // overwrites worker-owned buffers and keeps exact delayed dry.
    auto blocked=std::make_unique<Shared>();blocked->status.store(online);auto dry=std::make_unique<AudioEndpoint>();dry->reset(73);blocked->latency.store(73);
    for(unsigned n=0;n<20000;++n){
        float l=float(n+1),r=-l;dry->process(*blocked,&l,&r,1);
        const float expected=n<delayFrames+73?0.f:float(n+1-delayFrames-73);
        if(l!=expected||r!=-expected)return 2;
    }
    unsigned count=0;
    while(auto* w=nextWork(*blocked)){++count;w->output=w->input;finishWork(*w);}
    if(count!=slots||dry->missingPackets()==0)return 3;
    if(!older(0xffffffffu,0u)||older(0u,0xffffffffu))return 4;
    // Malformed wet data must not reach the DAW.
    auto poisoned=std::make_unique<Shared>();poisoned->status.store(online);auto safe=std::make_unique<AudioEndpoint>();safe->reset(0);
    for(unsigned b=0;b<8;++b){std::array<float,quantum> l,r;l.fill(.25f);r.fill(-.25f);
        safe->process(*poisoned,l.data(),r.data(),quantum);
        for(unsigned i=0;i<quantum;++i)if(l[i]!=(b>=2?.25f:0.f)||r[i]!=(b>=2?-.25f:0.f))return 5;
        while(auto* w=nextWork(*poisoned)){w->output.fill(std::numeric_limits<float>::quiet_NaN());finishWork(*w);}
    }
    WorkerWatchdog watchdog;
    if(watchdog.stalled(10,0xfffffff0u)||watchdog.stalled(10,0xfffffff0u+2999u)||!watchdog.stalled(10,0xfffffff0u+3000u))return 6;
    if(watchdog.stalled(11,4000u)||watchdog.stalled(11,6999u)||!watchdog.stalled(11,7000u))return 7;
    if(tempoMilliBpm(123.456)!=123456||tempoMilliBpm(-1.)!=120000||tempoMilliBpm(std::numeric_limits<double>::quiet_NaN())!=120000)return 8;
    std::cout<<"PASS isolated stereo packets, arbitrary blocks, exact PDC, worker stall, nonfinite output and sequence wrap\n";
}

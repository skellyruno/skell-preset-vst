#include "../Source/chain/LiveVocalMatch.h"
#include <atomic>
#include <array>
#include <thread>
#include <cstdio>
#include <cmath>
using namespace skellpreset::liveMatch;
int main(){
    Capture capture;
    if(capture.reservedBytes()!=0||!capture.start()||capture.reservedBytes()!=30720000u)return 1;
    std::array<float,257> input{};int sample=0;
    for(double rate:{8000.,44100.,48000.,96000.,192000.}){
        capture.cancel();if(capture.reservedBytes()!=0||!capture.start())return 2;
        for(int n=0;n<(int)(rate*7/257)+1;++n){
            for(auto& x:input)x=.12f*std::sin(6.283185307179586*220.*sample++/rate);
            capture.push(input.data(),nullptr,257,rate);
        }
        Audio take;Profile profile;bool done=false;
        if(!capture.read(profile,done)||!done||!profile.valid()||!capture.copyCompleted(take)||take.frames()<rate*5.99||take.rate!=rate)return 3;
        const auto expected=take.stereo;
        capture.cancel();if(capture.reservedBytes()!=0||capture.copyCompleted(take)||take.stereo!=expected)return 4;
    }
    // Message-thread start/cancel/reclaim against one audio producer. No
    // blocking/reclamation is performed by push(). Exercise stale generations.
    std::atomic<bool> run{true};std::atomic<unsigned> calls{0};
    std::thread producer([&]{
        const std::array<float,512> block=[] {std::array<float,512> x{};x.fill(.14f);return x;}();
        while(run.load(std::memory_order_acquire)){
            capture.push(block.data(),nullptr,(int)block.size(),48000.);
            calls.fetch_add(1,std::memory_order_release);
        }
    });
    bool ok=true;
    for(int i=0;i<1000;++i){
        if(!capture.start()){ok=false;break;}
        const unsigned before=calls.load(std::memory_order_acquire);
        while(calls.load(std::memory_order_acquire)==before)std::this_thread::yield();
        capture.cancel();capture.reclaimIdle();
    }
    run.store(false,std::memory_order_release);producer.join();
    capture.cancel();capture.reclaimIdle();
    if(!ok||capture.reservedBytes()!=0||calls.load()==0)return 5;
    std::printf("PASS five-rate completed-copy/cancel, 1000 concurrent start/cancel cycles, %u producer calls; reserved PCM 30720000 -> 0 bytes\n",calls.load());
}

#include "../Source/host/IsolatedAudioTransport.h"
#include <chrono>
#include <thread>
#include <memory>
#include <iostream>
#include <new>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
using namespace skellpreset::isolated;
int main(){
    auto* map=mmap(nullptr,sizeof(Shared),PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if(map==MAP_FAILED)return 1;
    auto* s=new(map) Shared{};s->status.store(online);
    const auto pid=fork();if(pid<0)return 2;
    if(pid==0){
        while(!s->quit.load(std::memory_order_acquire)){
            if(auto* w=nextWork(*s)){for(unsigned i=0;i<quantum*2;++i)w->output[i]=w->input[i]*2.f;finishWork(*w);}
            else std::this_thread::sleep_for(std::chrono::microseconds(50));
        }_exit(0);
    }
    struct Cleanup{pid_t child;Shared* shared;~Cleanup(){kill(child,SIGKILL);waitpid(child,nullptr,0);munmap(shared,sizeof(Shared));}} cleanup{pid,s};
    auto endpoint=std::make_unique<AudioEndpoint>();endpoint->reset(0);
    for(unsigned b=0;b<40;++b){
        std::array<float,quantum> l,r;l.fill(.25f);r.fill(-.25f);
        endpoint->process(*s,l.data(),r.data(),quantum);
        for(unsigned i=0;i<quantum;++i)if(l[i]!=(b>=2?.5f:0.f)||r[i]!=(b>=2?-.5f:0.f))return 3;
        // The harness, not the audio callback, waits for the simulated worker.
        bool found=false;
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(!found&&std::chrono::steady_clock::now()<end){
            for(auto& slot:s->audio)if(slot.state.load(std::memory_order_acquire)==completed&&slot.sequence==b)found=true;
            if(!found)std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
        if(!found)return 4;
    }
    if(kill(pid,SIGSTOP)!=0)return 5;
    int status=0;if(waitpid(pid,&status,WUNTRACED)!=pid||!WIFSTOPPED(status))return 6;
    for(unsigned b=0;b<32;++b){
        std::array<float,quantum> l,r;l.fill(.25f);r.fill(-.25f);
        endpoint->process(*s,l.data(),r.data(),quantum);
        if(b>=2)for(unsigned i=0;i<quantum;++i)if(l[i]!=.25f||r[i]!=-.25f)return 7;
    }
    if(endpoint->missingPackets()==0)return 8;
    std::cout<<"PASS real shared-memory child IPC and nonblocking dry fallback after SIGSTOP\n";
}

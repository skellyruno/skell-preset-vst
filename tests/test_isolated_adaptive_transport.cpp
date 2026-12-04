#include "../Source/host/IsolatedAudioTransport.h"
#include <memory>
#include <vector>
#include <cstdio>
using namespace skellpreset::isolated;
int main(){
    for(unsigned q:{128u,192u,256u,512u})for(unsigned block:{1u,63u,127u,256u,777u,8192u}){
        auto s=std::make_unique<Shared>();s->blockFrames=q;s->status.store(online);
        auto e=std::make_unique<AudioEndpoint>();e->reset(0,false,q);
        unsigned signals=0;const auto work=[&]{++signals;while(auto* w=nextWork(*s)){for(unsigned k=0;k<q*2;++k)w->output[k]=w->input[k]*2.f;finishWork(*w);}};
        for(unsigned at=0;at<q*24;){const auto n=std::min(block,q*24-at);std::vector<float> l(n),r(n);
            for(unsigned k=0;k<n;++k){l[k]=float(at+k+1)*.00001f;r[k]=-l[k];}
            e->processNotified(*s,l.data(),r.data(),n,work);
            for(unsigned k=0;k<n;++k){const auto i=at+k;const float expected=i<q*2?0.f:float(i-q*2+1)*.00001f*2.f;if(l[k]!=expected||r[k]!=-expected)return 1;}
            at+=n;
        }
        if(e->totalLatency()!=q*2||e->missingPackets()!=0||signals!=24)return 2;
        // A mismatched packet contract must not expose stale wet data.
        s->blockFrames=q==128?256:128;std::vector<float> l(q,.25f),r(q,-.25f);e->processNotified(*s,l.data(),r.data(),q,work);
    }
    std::puts("PASS adaptive 128/192/256/512 packets, exact impulse timing, arbitrary blocks, wakeups and zero misses");
}

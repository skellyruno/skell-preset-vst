#include "../Source/chain/SharedDelayImport.h"
#include <cstdio>
#include <fstream>
#include <iterator>
namespace F=skellpreset::flimport;
static bool render(const F::Record& record) {
    const auto cfg=F::sharedDelayConfiguration(record);if(!cfg)return false;
    for(const int rate:{44100,48000,96000,192000}) {
        constexpr int block=256;
        auto a=skellay::prepare(*cfg,rate,120.,block,60.);
        auto b=skellay::prepare({cfg->model,record.payload},rate,120.,block,60.);
        if(!a||!b)return false;
        std::array<float,block> l{},r{},ll{},rr{};
        double energy=0.;
        for(int t=0;t<rate*2;t+=block){
            for(int i=0;i<block;++i){l[i]=ll[i]=t+i<rate/4?.1f*std::sin((t+i)*.037f):0.f;r[i]=rr[i]=t+i<rate/4?.08f*std::cos((t+i)*.053f):0.f;}
            if(t>=rate){a->updateTempo(100.);b->updateTempo(100.);}
            if(!a->process(l.data(),r.data(),block)||!b->process(ll.data(),rr.data(),block)||l!=ll||r!=rr)return false;
            for(int i=0;i<block;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;energy+=std::abs(l[i])+std::abs(r[i]);}
        }
        if(energy<=0.)return false;
        std::printf("PASS %s %d Hz, storage %zu bytes, exact shared engine parity\n",record.name.c_str(),rate,a->delayStorageBytes());
    }
    return true;
}
int main(int argc,char** argv){
    for(const auto model:{skellay::Model::classic,skellay::Model::modern,skellay::Model::bank}){
        const auto c=skellay::defaults(model);
        F::Record r{model==skellay::Model::classic?"Fruity Delay 2":model==skellay::Model::modern?"Fruity Delay 3":"Fruity Delay Bank",c.bytes};
        if(!render(r))return 1;
        r.payload.pop_back();if(F::sharedDelayConfiguration(r))return 2;
        r.payload=c.bytes;r.name="Unknown";if(F::sharedDelayConfiguration(r))return 3;
    }
    if(argc>1){std::ifstream file(argv[1],std::ios::binary);if(!file)return 4;
        const F::Bytes data((std::istreambuf_iterator<char>(file)),{});
        const auto inv=F::inspect(data);if(!inv.error.empty())return 5;int found=0;
        for(const auto& r:inv.records)if(F::sharedDelayConfiguration(r)){if(!render(r))return 6;++found;}
        if(!found)return 7;
    }
    return 0;
}

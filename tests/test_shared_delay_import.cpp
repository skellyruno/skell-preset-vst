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
    namespace D=skellpreset::nativeDelay;
    const auto type=D::type(cfg->model);
    for(int rate:{44100,48000,96000,192000}){
        D::Rack rack;
        if(!rack.replaceOne(0,{type,cfg->bytes},rate)||!rack.ready(0))return false;
        auto reference=skellay::prepare(*cfg,rate,120.,512,40.);if(!reference)return false;
        constexpr int block=777;std::array<float,block> l{},r{},ll{},rr{};
        for(int t=0;t<rate*2;t+=block){
            const double bpm=t<rate?120.:80.;
            for(int i=0;i<block;++i){l[i]=ll[i]=t+i<rate/4?.1f*std::sin((t+i)*.037f):0.f;r[i]=rr[i]=t+i<rate/4?.08f*std::cos((t+i)*.053f):0.f;}
            D::Rack::ReadScope lease(rack);
            if(!lease.process(0,type,l.data(),r.data(),block,bpm))return false;
            reference->updateTempo(bpm);
            for(int off=0;off<block;off+=512)if(!reference->process(ll.data()+off,rr.data()+off,std::min(512,block-off)))return false;
            if(l!=ll||r!=rr)return false;
        }
        // Exercise every exposed editable word at both endpoints, preserving
        // history and comparing directly with the pinned running engine.
        auto edited=cfg->bytes;
        auto control=skellay::liveControls(*cfg);
        for(int index=0;index<skellay::liveControlCount(cfg->model);++index){
        if(!D::editableControl(type,index))continue;
        const int lo=skellay::liveControlMin(cfg->model,index),hi=skellay::liveControlMax(cfg->model,index);
        for(int value:{lo,hi}){
        const auto priorBytes=edited;
        if(!D::editRawControl(type,edited,index,value)||!D::validState(type,edited)||
           D::editRawControl(type,edited,index,hi+1)||!rack.editControl(0,type,index,value))return false;
        const std::size_t word=(type==50?0u:4u)+4u*static_cast<std::size_t>(index);
        for(std::size_t i=0;i<edited.size();++i)if((i<word||i>=word+4)&&edited[i]!=priorBytes[i])return false;
        control.values[static_cast<std::size_t>(index)]=value;if(!reference->updateRealtimeControls(control))return false;
        for(int t=0;t<8;++t){
            for(int i=0;i<block;++i){l[i]=ll[i]=.1f*std::sin(i*.031f);r[i]=rr[i]=.09f*std::cos(i*.027f);}
            D::Rack::ReadScope lease(rack);
            if(!lease.process(0,type,l.data(),r.data(),block,80.))return false;
            for(int off=0;off<block;off+=512)if(!reference->process(ll.data()+off,rr.data()+off,std::min(512,block-off)))return false;
            if(l!=ll||r!=rr)return false;
        }
        if(rack.editControl(0,type,index,hi+1)||!rack.ready(0))return false;
        }}
        auto bad=cfg->bytes;bad.pop_back();if(rack.replaceOne(0,{type,bad},rate)||!rack.ready(0))return false;
        {D::Rack::ReadScope prior(rack);rack.invalidate(0);rack.reclaim();
            if(rack.ready(0)||!prior.process(0,type,l.data(),r.data(),block,80.))return false;}
        rack.reclaim();
        std::printf("PASS production rack %s %d Hz, exact engine output, invalid state and reader lifetime\n",record.name.c_str(),rate);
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
    {auto c=skellay::defaults(skellay::Model::bank);c.bytes[0]=15;c.bytes[52]=0xff;c.bytes[53]=0xff;c.bytes[54]=0xff;c.bytes[55]=0x7f;
        if(skellpreset::nativeDelay::validState(52,c.bytes))return 8;}
    if(argc>1){std::ifstream file(argv[1],std::ios::binary);if(!file)return 4;
        const F::Bytes data((std::istreambuf_iterator<char>(file)),{});
        const auto inv=F::inspect(data);if(!inv.error.empty())return 5;int found=0;
        for(const auto& r:inv.records)if(F::sharedDelayConfiguration(r)){if(!render(r))return 6;++found;}
        if(!found)return 7;
    }
    return 0;
}

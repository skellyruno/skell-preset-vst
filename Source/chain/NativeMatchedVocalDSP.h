#pragma once
#include <SkellCore/backends/vocal/NativeVocalStyleChain.h>
#include <memory>
#include <SkellCore/backends/vocal/MatchedHistoricalModel.h>
#include <SkellCore/backends/vocal/HistoricalCascade.h>
#include <string>
namespace skellpreset::nativeMatch {
enum class Kind { vocal };
struct State {Kind kind=Kind::vocal;skellcore::matched::VocalStyleSettings settings;std::shared_ptr<const skellcore::matched::HistoricalModelSettings> historical;std::shared_ptr<const skellcore::matched::HistoricalCascadeSettings> cascade;std::string json;};
class Engine {
public:
    virtual ~Engine()=default;
    virtual int latency()const noexcept=0;
    virtual void reset()noexcept=0;
    virtual void process(float*,float*,int,double,const float*)noexcept=0;
};
bool validate(const State&,std::string& error);
std::unique_ptr<Engine> prepare(const State&,double rate,int block,std::string& error);
}

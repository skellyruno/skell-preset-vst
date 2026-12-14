#pragma once
// Worker-side, fixed-size seed competition. No DSP, allocations or state IO.
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
namespace skellcore::soundmatch {
struct SeedRank {
    double rank=std::numeric_limits<double>::infinity();
    unsigned lineage=0;
    unsigned id=0;
};
struct SeedSurvivors { int champion=-1, runner=-1; };
template<std::size_t N>
inline SeedSurvivors selectSeedSurvivors(const std::array<SeedRank,N>& entries) noexcept {
    SeedSurvivors out;
    const auto valid=[](const SeedRank& v){return std::isfinite(v.rank)&&v.rank>=0.&&v.rank<1.e5;};
    const auto less=[&](int a,int b){return b<0||entries[std::size_t(a)].rank<entries[std::size_t(b)].rank||
        (entries[std::size_t(a)].rank==entries[std::size_t(b)].rank&&entries[std::size_t(a)].id<entries[std::size_t(b)].id);};
    for(std::size_t i=0;i<N;++i)if(valid(entries[i])&&less(int(i),out.champion))out.champion=int(i);
    if(out.champion<0)return out;
    int fallback=-1;
    for(std::size_t i=0;i<N;++i){
        if(int(i)==out.champion||!valid(entries[i])||entries[i].id==entries[std::size_t(out.champion)].id)continue;
        if(less(int(i),fallback))fallback=int(i);
        if(entries[i].lineage!=entries[std::size_t(out.champion)].lineage&&less(int(i),out.runner))out.runner=int(i);
    }
    if(out.runner<0)out.runner=fallback;
    return out;
}
}

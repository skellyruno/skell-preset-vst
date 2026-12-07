#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace skellcore::soundmatch {
// Feed-forward stereo echo identification renderer. No reference audio,
// fitting, allocations or locks in process(). Prepare/reset off callback.
class MatchSparseEcho final {
public:
    using Frame = std::array<float,2>;
    using Basis = std::array<float,4>;
    struct Recipe {
        int rate=44100;
        std::size_t count=0;
        std::array<int,6> lags{};
        std::array<std::array<double,2>,24> matrix{};
    };
    bool prepare(int rate,const Recipe& r) {
        if(rate<32000||rate>192000||r.rate<32000||r.rate>192000||r.count<1||r.count>6||r.lags[0]!=0)return false;
        std::array<std::size_t,6> next{};
        std::size_t maximum=0;
        for(std::size_t i=0;i<r.count;++i){
            if(r.lags[i]<0||r.lags[i]>2.2*r.rate)return false;
            for(std::size_t j=0;j<i;++j)if(r.lags[i]==r.lags[j])return false;
            // Round ties to even, as in the Python reference.
            const double exact=double(r.lags[i])*rate/r.rate;
            const auto whole=static_cast<std::size_t>(exact);
            const double frac=exact-whole;
            next[i]=whole+(frac>.5||(frac==.5&&(whole&1u)));
            maximum=std::max(maximum,next[i]);
            for(std::size_t k=0;k<4;++k)for(double v:r.matrix[4*i+k])if(!std::isfinite(v)||std::abs(v)>8.)return false;
        }
        std::vector<Basis> replacement(maximum+1);
        const double k=std::tan(3.14159265358979323846*3500./rate);
        b=k/(1.+k);a=(k-1.)/(k+1.);
        history.swap(replacement);recipe=r;lags=next;reset();return true;
    }
    void reset() noexcept {
        std::fill(history.begin(),history.end(),Basis{});previous.fill(0.);low.fill(0.);write=0;
    }
    Frame process(float l,float r) noexcept {
        if(history.empty())return {l,r};
        // Invalid host samples cannot poison stored delay/filter history.
        const Frame in{{std::isfinite(l)?l:0.f,std::isfinite(r)?r:0.f}};
        Basis x{{in[0],in[1],0.f,0.f}};
        for(std::size_t i=0;i<2;++i){
            low[i]=b*(double(in[i])+previous[i])-a*low[i];previous[i]=in[i];
            if(std::abs(low[i])<1.e-30)low[i]=0.;
            x[i+2]=static_cast<float>(low[i]);
        }
        history[write]=x;
        std::array<double,2> y{};
        for(std::size_t i=0;i<recipe.count;++i){
            const auto lag=lags[i];const auto read=write>=lag?write-lag:write+history.size()-lag;
            const auto& v=history[read];
            for(std::size_t k=0;k<4;++k)for(std::size_t ch=0;ch<2;++ch)y[ch]+=double(v[k])*recipe.matrix[i*4+k][ch];
        }
        if(++write==history.size())write=0;
        return {static_cast<float>(y[0]),static_cast<float>(y[1])};
    }
    std::size_t historyFrames() const noexcept {return history.size();}
    static constexpr int latencySamples() noexcept{return 0;}
private:
    Recipe recipe{};
    std::array<std::size_t,6> lags{};
    std::vector<Basis> history;
    std::array<double,2> previous{},low{};
    double a=0.,b=0.;std::size_t write=0;
};
}

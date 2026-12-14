#pragma once
#include <JuceHeader.h>
#include "../shared/intelligence/LiveVocalAnalysis.h"
#include <array>
#include <atomic>
#include <vector>

namespace skellpreset::analysis {
// Product adapter around the pinned SkellCore analyzer. The audio producer
// copies samples into bounded SPSC storage; filtering, statistics and log/exp
// calculations run exclusively on a lazy, low-priority background thread.
class AsyncVocalAnalysis final:private juce::Thread {
public:
    AsyncVocalAnalysis():juce::Thread("Skell vocal analysis"){}
    ~AsyncVocalAnalysis() override {stop();stopThread(2000);}
    void prepare(double sampleRate){
        stop();stopThread(2000);rate=sampleRate;
        frames.resize(capacity);read.store(0);write.store(0);overflow.store(false);
        processed.store(0);analyzer.prepare(rate);
    }
    void request() noexcept {
        if(frames.empty())return;
        requested.fetch_add(1);enabled.store(true);
        if(!isThreadRunning()&&!startThread(juce::Thread::Priority::low)){enabled.store(false);return;}
        notify();
    }
    void stop() noexcept {enabled.store(false);requested.fetch_add(1);analyzer.stop();notify();}
    void push(const float* l,const float* r,int n) noexcept {
        if(!enabled.load(std::memory_order_acquire)||!l||n<=0)return;
        const auto generation=requested.load(std::memory_order_acquire);
        const auto w=write.load(std::memory_order_relaxed),used=w-read.load(std::memory_order_acquire);
        if(static_cast<unsigned>(n)>capacity-used){overflow.store(true,std::memory_order_release);return;}
        for(int i=0;i<n;++i)frames[(w+static_cast<unsigned>(i))%capacity]={l[i],r?r[i]:l[i],generation};
        write.store(w+static_cast<unsigned>(n),std::memory_order_release);
    }
    skellcore::intelligence::VocalMetrics snapshot() const noexcept {
        const auto generation=requested.load();
        if(!enabled.load()||overflow.load()||processed.load()!=generation)return {};
        auto m=analyzer.snapshot();
        if(requested.load()!=generation||!enabled.load()||overflow.load())return {};
        return m;
    }
private:
    void run() override {
        std::array<float,512> l{},r{};std::uint32_t seen=0;
        while(!threadShouldExit()){
            if(!enabled.load()){
                read.store(write.load(std::memory_order_acquire),std::memory_order_release);wait(50);continue;
            }
            const auto generation=requested.load();
            if(generation!=seen){analyzer.request();seen=generation;processed.store(generation);}
            if(overflow.load()){
                processed.store(0);analyzer.request();
                read.store(write.load(std::memory_order_acquire),std::memory_order_release);
                overflow.store(false);processed.store(generation);continue;
            }
            const auto begin=read.load(std::memory_order_relaxed),end=write.load(std::memory_order_acquire);
            const auto count=std::min<unsigned>(end-begin,static_cast<unsigned>(l.size()));
            if(count==0){wait(5);continue;}
            int copied=0;
            for(unsigned i=0;i<count;++i){const auto& frame=frames[(begin+i)%capacity];
                if(frame.generation==generation){l[(size_t)copied]=frame.l;r[(size_t)copied]=frame.r;++copied;}
            }
            read.store(begin+count,std::memory_order_release);
            if(copied)analyzer.push(l.data(),r.data(),copied);
        }
    }
    static constexpr unsigned capacity=32768;
    struct Frame{float l=0,r=0;std::uint32_t generation=0;};
    std::vector<Frame> frames;
    double rate=0;
    std::atomic<bool> enabled{false},overflow{false};
    std::atomic<std::uint32_t> requested{0},processed{0},read{0},write{0};
    skellcore::intelligence::LiveVocalAnalysis analyzer;
};
}

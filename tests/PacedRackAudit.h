#pragma once
#include "../Source/PluginProcessor.h"
#include "../Source/chain/AlchemistNativePreset.h"
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <avrt.h>
#pragma comment(lib,"psapi.lib")
#pragma comment(lib,"avrt.lib")
#elif JUCE_LINUX
#include <time.h>
#endif

// Test-only paced execution of the shipping processor. This measures a serial
// audio callback without a physical device, VST3 wrapper or FL Studio scheduler.
namespace skellpreset::qa {
using AuditClock=std::chrono::steady_clock;
inline double auditThreadSeconds(){
#if JUCE_WINDOWS
    FILETIME creation{},exit{},kernel{},user{};
    if(!GetThreadTimes(GetCurrentThread(),&creation,&exit,&kernel,&user))return -1.;
    ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;
    u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
    return double(k.QuadPart+u.QuadPart)*1.e-7;
#elif JUCE_LINUX
    timespec value{};if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&value)==0)return double(value.tv_sec)+value.tv_nsec*1.e-9;
#endif
    return -1.;
}
inline double auditThreadCycles(){
#if JUCE_WINDOWS
    ULONG64 cycles=0;if(QueryThreadCycleTime(GetCurrentThread(),&cycles))return static_cast<double>(cycles);
#endif
    return -1.;
}
struct AuditAudioPriority {
#if JUCE_WINDOWS
    DWORD index=0;
    HANDLE task=AvSetMmThreadCharacteristicsW(L"Pro Audio",&index);
    bool registered=task&&AvSetMmThreadPriority(task,AVRT_PRIORITY_HIGH);
    ~AuditAudioPriority(){if(task)AvRevertMmThreadCharacteristics(task);}
#else
    bool registered=false;
#endif
};
struct AuditMemory {juce::int64 resident=0,privateBytes=0;};
inline AuditMemory auditMemory(){
    AuditMemory result;
#if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),sizeof(counters))){
        result.resident=static_cast<juce::int64>(counters.WorkingSetSize);
        result.privateBytes=static_cast<juce::int64>(counters.PrivateUsage);
    }
#endif
    return result;
}
class AuditPacer {
#if JUCE_WINDOWS
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS);
#endif
public:
    ~AuditPacer(){
#if JUCE_WINDOWS
        if(timer)CloseHandle(timer);
#endif
    }
    bool wait(AuditClock::time_point deadline){
#if JUCE_WINDOWS
        if(!timer)return false; // Do not silently substitute a coarse Windows timer.
        const auto ticks=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-AuditClock::now()).count()/100;
        if(ticks<=0)return true;
        LARGE_INTEGER due{};due.QuadPart=-ticks;
        return SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)&&WaitForSingleObject(timer,1000)==WAIT_OBJECT_0;
#else
        std::this_thread::sleep_until(deadline);return true;
#endif
    }
};
inline int pacedRackAudit(const juce::File& output,int rate,int block,int seconds,int instances,int profile){
    using P=SkellPresetAudioProcessor;
    if(output.exists()||!output.getParentDirectory().isDirectory()||
       (rate!=32000&&rate!=44100&&rate!=48000&&rate!=88200&&rate!=96000&&rate!=192000)||
       block<32||block>8192||seconds<3||seconds>300||instances<1||instances>32||profile<0||profile>2)return 2;
    std::vector<std::unique_ptr<P>> processors;
    std::vector<juce::AudioBuffer<float>> audio;
    audio.reserve(static_cast<size_t>(instances));
    constexpr int heavy[]{P::Gate,P::EQ,P::Compressor,P::DeEsser,P::SkelldizerFX,P::StudioEQFX,
        P::StudioCompressorFX,P::StudioFastDistFX,P::VocalChorusFX,P::VocalFlangerFX,P::StudioDelayFX,
        P::VoxRackRoom,P::AdlibDoubler,P::PhaseRotationFX,P::StereoWidth,P::Limiter};
    const auto prepareStart=AuditClock::now();
    for(int i=0;i<instances;++i){
        auto processor=std::make_unique<P>();processor->clearRackToEmpty();
        if(profile==1)processor->loadFactoryPreset(skellpreset::alchemist::factoryIndex);
        if(profile==2){
            while(processor->activeSlotCount()<P::slotCount)if(processor->appendRackSlot()<0)return 3;
            for(int n=0;n<P::slotCount;++n){processor->setSlotType(n,heavy[n]);processor->setSlotOn(n,true);}
        }
        processor->prepareToPlay(rate,block);processors.push_back(std::move(processor));audio.emplace_back(2,block);
    }
    const double prepareMs=std::chrono::duration<double,std::milli>(AuditClock::now()-prepareStart).count();
    const int planned=(seconds*rate+block-1)/block,warm=(rate+block-1)/block;
    const double budget=double(block)/rate;
    std::vector<double> wall,cpu,cycles;wall.reserve(static_cast<size_t>(planned));cpu.reserve(static_cast<size_t>(planned));cycles.reserve(static_cast<size_t>(planned));
    struct Miss {int index;double wallUs,cpuUs,cycles;};std::vector<Miss> details;details.reserve(static_cast<size_t>(planned));
    std::atomic<bool> done{false};int misses=0,late=0,reanchors=0,completed=0;juce::int64 bad=0,clipped=0;
    bool workerOk=true;double peak=0,energy=0,cpuTotal=0,elapsedSeconds=0;
    bool audioPriority=false;
    AuditMemory memoryStart{},memoryEnd{},memoryPeak{};
    const int latency=processors.front()->getLatencySamples();
    std::thread worker([&]{
        try{
            AuditAudioPriority priority;audioPriority=priority.registered;
#if JUCE_WINDOWS
            if(!audioPriority)throw std::runtime_error("Could not register MMCSS Pro Audio thread");
#endif
            AuditPacer pacer;juce::MidiBuffer midi;midi.ensureSize(4096);
            auto next=AuditClock::now();const auto period=std::chrono::duration_cast<AuditClock::duration>(std::chrono::duration<double>(budget));
            auto measuredStart=next;
            for(int b=-warm;b<planned;++b){
                for(auto& buffer:audio)for(int n=0;n<block;++n){
                    const double time=double(static_cast<juce::int64>(b+warm)*block+n)/rate;
                    const auto sample=float(.065*std::sin(juce::MathConstants<double>::twoPi*223*time)+.018*std::sin(juce::MathConstants<double>::twoPi*1431*time));
                    buffer.setSample(0,n,sample);buffer.setSample(1,n,.8f*sample);
                }
                if(b==0){memoryStart=memoryPeak=auditMemory();measuredStart=AuditClock::now();}
                if(AuditClock::now()>next+period)++late;
                const double cpuStart=auditThreadSeconds(),cyclesStart=auditThreadCycles();const auto start=AuditClock::now();
                for(int i=0;i<instances;++i)processors[static_cast<size_t>(i)]->processBlock(audio[static_cast<size_t>(i)],midi);
                const auto elapsed=std::chrono::duration<double>(AuditClock::now()-start).count();
                const double cyclesEnd=auditThreadCycles(),cpuEnd=auditThreadSeconds();
                if(cpuStart<0||cpuEnd<cpuStart){workerOk=false;break;}
                if(b>=0){
                    const double cpuElapsed=cpuEnd-cpuStart;cpuTotal+=cpuElapsed;
                    wall.push_back(elapsed);cpu.push_back(cpuElapsed);++completed;
                    const double cycleElapsed=cyclesStart>=0&&cyclesEnd>=cyclesStart?cyclesEnd-cyclesStart:-1.;
                    if(cycleElapsed>=0)cycles.push_back(cycleElapsed);
                    if(elapsed>budget){++misses;details.push_back({b,elapsed*1.e6,cpuElapsed*1.e6,cycleElapsed});}
                    for(const auto& buffer:audio)for(int ch=0;ch<2;++ch)for(int n=0;n<block;++n){
                        const float sample=buffer.getSample(ch,n);
                        if(!std::isfinite(sample)){++bad;continue;}
                        peak=std::max(peak,double(std::abs(sample)));energy+=double(sample)*sample;if(std::abs(sample)>1.f)++clipped;
                    }
                    if(b%100==0){const auto memory=auditMemory();memoryPeak.resident=std::max(memoryPeak.resident,memory.resident);memoryPeak.privateBytes=std::max(memoryPeak.privateBytes,memory.privateBytes);}
                }
                next+=period;
                if(AuditClock::now()>next+period){next=AuditClock::now();++reanchors;}
                if(!pacer.wait(next)){workerOk=false;break;}
            }
            elapsedSeconds=std::chrono::duration<double>(AuditClock::now()-measuredStart).count();memoryEnd=auditMemory();
        }catch(...){workerOk=false;}
        done.store(true,std::memory_order_release);
    });
    struct Pump final:juce::Timer {
        std::atomic<bool>& done;explicit Pump(std::atomic<bool>& value):done(value){}
        void timerCallback()override{if(done.load(std::memory_order_acquire))juce::MessageManager::getInstance()->stopDispatchLoop();}
    } pump(done);
    pump.startTimer(20);juce::MessageManager::getInstance()->runDispatchLoop();pump.stopTimer();worker.join();
    std::sort(wall.begin(),wall.end());std::sort(cpu.begin(),cpu.end());std::sort(cycles.begin(),cycles.end());
    auto percentile=[](const std::vector<double>& values,double q){return values.empty()?0.:values[static_cast<size_t>(std::ceil(q*values.size()))-1]*1.e6;};
    juce::var report(new juce::DynamicObject());auto& r=*report.getDynamicObject();
    r.setProperty("schema",1);r.setProperty("workload","shipping processor, paced synthetic stereo; no physical audio device or VST3 wrapper");
    r.setProperty("sampleRate",rate);r.setProperty("blockSize",block);r.setProperty("instances",instances);r.setProperty("profile",profile);
    r.setProperty("profileNames","0 empty, 1 Alchemist factory, 2 sixteen-effect stress rack");r.setProperty("secondsRequested",seconds);
    r.setProperty("wallSeconds",elapsedSeconds);r.setProperty("plannedBlocks",planned);r.setProperty("completedBlocks",completed);
    r.setProperty("warmupSeconds",1);r.setProperty("prepareMs",prepareMs);r.setProperty("latencySamples",latency);
    r.setProperty("windowsMmcssProAudioHigh",audioPriority);
    r.setProperty("callbackBudgetUs",budget*1.e6);r.setProperty("p95Us",percentile(wall,.95));r.setProperty("p99Us",percentile(wall,.99));r.setProperty("maxUs",percentile(wall,1.));
    r.setProperty("threadCpuSeconds",cpuTotal);r.setProperty("threadCpuP95Us",percentile(cpu,.95));r.setProperty("threadCpuP99Us",percentile(cpu,.99));
    r.setProperty("threadCpuClock","Windows GetThreadTimes (OS accounting may be quantized), Linux CLOCK_THREAD_CPUTIME_ID");
    r.setProperty("threadCyclesAvailable",cycles.size()==wall.size()&&!cycles.empty());
    r.setProperty("threadCyclesP50",percentile(cycles,.5)*1.e-6);r.setProperty("threadCyclesP99",percentile(cycles,.99)*1.e-6);r.setProperty("threadCyclesMax",percentile(cycles,1.)*1.e-6);
    r.setProperty("deadlineMisses",misses);r.setProperty("lateWakeupsIncludingWarmup",late);r.setProperty("scheduleReanchorsIncludingWarmup",reanchors);
    r.setProperty("nonfiniteSamples",bad);r.setProperty("samplesAboveFullScale",clipped);r.setProperty("peak",peak);
    r.setProperty("rssStart",memoryStart.resident);r.setProperty("rssEnd",memoryEnd.resident);r.setProperty("rssPeakSampled",memoryPeak.resident);
    r.setProperty("privateStart",memoryStart.privateBytes);r.setProperty("privateEnd",memoryEnd.privateBytes);r.setProperty("privatePeakSampled",memoryPeak.privateBytes);
    juce::Array<juce::var> events;for(const auto& miss:details){juce::var row(new juce::DynamicObject());row.getDynamicObject()->setProperty("block",miss.index);row.getDynamicObject()->setProperty("wallUs",miss.wallUs);row.getDynamicObject()->setProperty("threadCpuUs",miss.cpuUs);row.getDynamicObject()->setProperty("threadCycles",miss.cycles>=0?juce::var(miss.cycles):juce::var());events.add(row);}r.setProperty("missDetails",events);
    const bool passed=workerOk&&completed==planned&&misses==0&&bad==0&&clipped==0&&energy>0;
    r.setProperty("passed",passed);r.setProperty("workerCompleted",workerOk);
    if(!output.replaceWithText(juce::JSON::toString(report,true)))return 4;
    std::printf("PACED rate=%d block=%d instances=%d profile=%d p99_us=%.3f max_us=%.3f misses=%d/%d private_delta=%lld pass=%d\n",rate,block,instances,profile,percentile(wall,.99),percentile(wall,1.),misses,completed,static_cast<long long>(memoryEnd.privateBytes-memoryStart.privateBytes),passed?1:0);
    return passed?0:1;
}
}

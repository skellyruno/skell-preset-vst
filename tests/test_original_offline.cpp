#include "../Source/PluginProcessor.h"
#include "../Source/host/IsolatedProcess.h"
#include <chrono>
#include <cstdio>
#include <thread>
#include <tlhelp32.h>
using namespace skellpreset;
using Clock=std::chrono::steady_clock;
static bool waitOnline(host::HostedNativeFL& rack){
    const auto end=Clock::now()+std::chrono::seconds(16);
    while(Clock::now()<end){rack.poll();const int event=rack.consumeLoadEvent(0);if(event)return event>0;juce::Thread::sleep(2);}return false;
}
static float source(unsigned frame,double rate,int ch){
    const double t=frame/rate;
    if(t>=4.)return 0.f;
    return float((.06*std::sin(2.*juce::MathConstants<double>::pi*223.*t)+.018*std::sin(2.*juce::MathConstants<double>::pi*1431.*t))*(ch==0?1.:.73));
}
struct Render {std::vector<float> samples;double seconds=0,energy=0;};
static Render render(host::HostedNativeFL& rack,bool offline){
    constexpr unsigned frames=48000*4+4096;
    Render result;result.samples.resize(frames*2);
    const std::array<unsigned,7> sizes={1,63,127,511,1024,2048,8192};unsigned turn=0;
    const auto start=Clock::now();
    for(unsigned at=0;at<frames;){const auto count=std::min(frames-at,offline?sizes[turn++%sizes.size()]:256u);
        std::vector<float> l(count),r(count);for(unsigned i=0;i<count;++i){l[i]=source(at+i,48000.,0);r[i]=source(at+i,48000.,1);}
        {host::HostedNativeFL::ReadScope audio(rack);if(!audio.process(0,l.data(),r.data(),static_cast<int>(count),120.,true,offline))return {};}
        for(unsigned i=0;i<count;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))return {};result.samples[(at+i)*2]=l[i];result.samples[(at+i)*2+1]=r[i];result.energy+=l[i]*l[i]+r[i]*r[i];}
        at+=count;
        // This is an audio-parity reference, not an OS scheduling benchmark.
        // Synchronize outside the nonblocking live callback so OS scheduling
        // cannot turn a missing reference packet into an offline parity error.
        if(!offline){if(!rack.waitForAudioForTest(0))return {};rack.poll();std::this_thread::sleep_for(std::chrono::milliseconds(6));}
    }
    result.seconds=std::chrono::duration<double>(Clock::now()-start).count();return result;
}
static bool signalTimeout(){
    isolated::Mapping mapping;isolated::AudioSignals signals;isolated::WorkerProcess process;
    const auto key="Local\\SkellTrial-"+juce::Uuid().toString();
    if(!mapping.create(key,48000)||!signals.create(key)||!process.start(juce::File::getSpecialLocation(juce::File::currentExecutableFile),key,juce::File("--stall")))return false;
    auto& s=*mapping.shared;s.status.store(isolated::online);s.audio[0].sequence=12;s.audio[0].state.store(isolated::working);
    const auto start=Clock::now();const bool ready=signals.await(s,12,process,30);
    const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();process.kill();
    std::printf("Offline stalled-worker timeout: %.2f ms, no dry-success=%s\n",ms,ready?"FAIL":"PASS");
    return !ready&&ms<1000.;
}
static DWORD workerPid(){
    const auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);DWORD result=0;
    if(Process32FirstW(snapshot,&entry))do{if(entry.th32ParentProcessID==GetCurrentProcessId()&&std::wstring(entry.szExeFile)==L"skell-preset-native-worker.exe"){result=entry.th32ProcessID;break;}}while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);return result;
}
static bool processorExport(const nativecatalog::Effect& effect){
    auto processor=std::make_unique<SkellPresetAudioProcessor>();processor->prepareToPlay(48000.,256);processor->clearRackToEmpty();
    if(processor->loadOriginalFL(0,effect).failed())return false;
    const auto end=Clock::now()+std::chrono::seconds(16);
    while(processor->slotType(0)!=SkellPresetAudioProcessor::OriginalFLFX&&Clock::now()<end){processor->refreshHostedLatency();juce::Thread::sleep(2);}
    if(processor->slotType(0)!=SkellPresetAudioProcessor::OriginalFLFX)return false;
    const int liveLatency=processor->getLatencySamples();
    processor->setNonRealtime(true);processor->prepareToPlay(48000.,8192);
    if(processor->getLatencySamples()!=liveLatency)return false;
    juce::MemoryBlock state;processor->getStateInformation(state);
    // Cold project restore and a different export sample rate must work
    // without dispatching AsyncUpdater or pumping a GUI/message loop.
    auto restored=std::make_unique<SkellPresetAudioProcessor>();restored->setStateInformation(state.getData(),static_cast<int>(state.getSize()));restored->setNonRealtime(true);restored->prepareToPlay(96000.,8192);
    for(auto* p:{processor.get(),restored.get()}){
        const double rate=p==processor.get()?48000.:96000.;juce::MidiBuffer midi;juce::AudioBuffer<float> audio(2,8192);double energy=0;
        const int expectedLatency=p->getLatencySamples();if(expectedLatency<static_cast<int>(isolated::delayFrames))return false;
        const auto start=Clock::now();
        for(unsigned at=0;at<static_cast<unsigned>(rate*2);at+=8192){for(int ch=0;ch<2;++ch)for(int n=0;n<8192;++n)audio.setSample(ch,n,source(at+static_cast<unsigned>(n),rate,ch));p->processBlock(audio,midi);
            for(int ch=0;ch<2;++ch)for(int n=0;n<8192;++n){const auto x=audio.getSample(ch,n);if(!std::isfinite(x))return false;energy+=x*x;}}
        p->refreshHostedLatency();
        if(energy<=1.e-5||p->originalFLStatus(0).containsIgnoreCase("failed")||p->getLatencySamples()!=expectedLatency)return false;
        std::printf("MAIN offline %.0f Hz block=8192 energy=%.9g PDC=%d %.3f s; restore-without-message-pump=PASS\n",rate,energy,p->getLatencySamples(),std::chrono::duration<double>(Clock::now()-start).count());
    }
    return true;
}
int main(int argc,char** argv){
    if(argc==3&&juce::String::fromUTF8(argv[2]).endsWith("--stall")){Sleep(60000);return 0;}
    juce::ScopedJuceInitialiser_GUI gui;
    if(!signalTimeout())return 1;
    if(argc==2&&juce::String(argv[1])=="--signals-only")return 0;
    const juce::String wanted=argc>1?juce::String::fromUTF8(argv[1]):juce::String("Fruity Limiter");
    const auto catalog=nativecatalog::installedEffects();const nativecatalog::Effect* effect=nullptr;
    for(const auto& e:catalog)if(nativecatalog::displayPath(e.name)==wanted)effect=&e;
    if(!effect)return 2;
    host::OriginalFLState saved;Render live,offline;int latency=0;
    {host::HostedNativeFL rack;if(rack.load(0,*effect,48000.).failed()||!waitOnline(rack))return 3;saved=rack.saved(0);latency=rack.latency(0);
        if(argc>2&&juce::String(argv[2])=="--canonical-reference")if(rack.restore(0,saved,48000.).failed()||!waitOnline(rack))return 3;
        live=render(rack,false);
        std::printf("LIVE parity reference energy=%.9g wet=%u missed=%u\n",live.energy,rack.receivedForTest(0),rack.missedForTest(0));
        if(live.energy<=0||rack.missedForTest(0)!=0)return 4;}
    {host::HostedNativeFL rack;if(rack.restore(0,saved,48000.).failed()||!waitOnline(rack))return 5;offline=render(rack,true);rack.poll();
        if(offline.energy<=0||rack.missedForTest(0)!=0||rack.latency(0)!=latency||rack.status(0).containsIgnoreCase("failed"))return 6;
        std::printf("OFFLINE name=%s audio=%.3f s wall=%.4f s speed=%.2fx wet=%u missed=%u PDC=%d energy=%.9g\n",wanted.toRawUTF8(),(48000.*4+4096)/48000.,offline.seconds,(48000.*4+4096)/48000./offline.seconds,rack.receivedForTest(0),rack.missedForTest(0),latency,offline.energy);
        // A real child death must be bounded and latch an explicit error.
        const DWORD pid=workerPid();const auto process=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,pid);if(!process)return 7;
        TerminateProcess(process,3);WaitForSingleObject(process,1000);CloseHandle(process);
        std::array<float,8192> l{},r{};l.fill(.2f);r.fill(-.2f);const auto start=Clock::now();
        {host::HostedNativeFL::ReadScope audio(rack);audio.process(0,l.data(),r.data(),8192,120.,true,true);}rack.poll();
        if(std::chrono::duration<double>(Clock::now()-start).count()>1.||!rack.status(0).contains("Offline export failed"))return 8;
        for(unsigned i=0;i<l.size();++i)if(l[i]!=0.f||r[i]!=0.f)return 9;
    }
    if(live.samples.size()!=offline.samples.size())return 10;
    double maxError=0,rms=0;for(size_t i=0;i<live.samples.size();++i){const double d=live.samples[i]-offline.samples[i];maxError=std::max(maxError,std::abs(d));rms+=d*d;}
    std::printf("PARITY offline vs paced-live: max=%.9g RMS=%.9g\n",maxError,std::sqrt(rms/live.samples.size()));
    if(maxError>1.e-5){for(size_t begin=0;begin<live.samples.size();begin+=48000){double difference=0,liveEnergy=0,offlineEnergy=0;const auto end=std::min(begin+48000,live.samples.size());for(size_t i=begin;i<end;++i){const double d=live.samples[i]-offline.samples[i];difference+=d*d;liveEnergy+=live.samples[i]*live.samples[i];offlineEnergy+=offline.samples[i]*offline.samples[i];}std::printf("PARITY segment %.1f s RMS=%.9g live_energy=%.9g offline_energy=%.9g\n",begin/96000.,std::sqrt(difference/(end-begin)),liveEnergy,offlineEnergy);}return 11;}
    if(!processorExport(*effect))return 12;
    std::puts("PASS original offline export, live audio parity, fixed PDC, arbitrary blocks, cold project restore, sample-rate transition and worker failure");return 0;
}

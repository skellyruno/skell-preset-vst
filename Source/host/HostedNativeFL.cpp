#include "HostedNativeFL.h"
#if JUCE_WINDOWS
#include "IsolatedProcess.h"
#include "WindowDpiScope.h"
#endif
#include <mutex>
#include <new>
namespace skellpreset::host {
struct HostedNativeFL::Impl {
    std::atomic<unsigned> preferredFrames{isolated::quantum};
    static constexpr const char* offlineError="Offline export failed: original worker stopped, stalled, or returned invalid audio. Output silenced; reload the effect.";
    struct Entry {
        OriginalFLState saved;
        std::uint64_t generation=0,saveRevision=0,captureTarget=0;
        bool captureFailed=false;
        std::atomic<int> latency{static_cast<int>(isolated::delayFrames)};
        std::atomic<bool> offline{false};
        std::atomic<bool> offlineFailed{false};
        std::atomic<unsigned> received{0},missed{0};
        juce::String message="Starting original FL effect...";
       #if JUCE_WINDOWS
        isolated::Mapping mapping;
        isolated::WorkerProcess process;
        isolated::AudioSignals signals;
        isolated::AudioEndpoint endpoint;
        isolated::WorkerWatchdog watchdog;
        unsigned audioLatency=~0u;
        HWND editorWindow=nullptr;
        juce::uint32 launched=0,lastSave=0;
        ~Entry(){if(mapping.shared)mapping.shared->quit.store(1,std::memory_order_release);process.kill();}
       #endif
    };
    std::array<std::atomic<Entry*>,16> active{};
    std::array<std::array<std::unique_ptr<Entry>,3>,16> owned{};
    std::array<std::unique_ptr<Entry>,16> pending{};
    std::array<int,16> loadEvents{};
    std::array<juce::String,16> loadErrors{};
    std::atomic<unsigned> readers{0};
    std::mutex lifecycle;
    std::uint64_t nextGeneration=0;
    static juce::String workerError(const isolated::Shared& s,const char* fallback){
        if(s.stateCommand.load(std::memory_order_acquire)==isolated::stateError&&s.stateSize>=4&&s.stateSize<=512&&std::memcmp(s.stateData.data(),"ERR!",4)==0)
            return "Original FL worker: "+juce::String::fromUTF8(reinterpret_cast<const char*>(s.stateData.data()+4),static_cast<int>(s.stateSize-4));
        return fallback;
    }
    void reclaimLocked(){
        if(readers.load(std::memory_order_seq_cst))return;
        for(std::size_t i=0;i<owned.size();++i){auto* keep=active[i].load(std::memory_order_seq_cst);for(auto& e:owned[i])if(e.get()!=keep)e.reset();}
    }
public:
    Impl(){for(auto& e:active)e.store(nullptr,std::memory_order_relaxed);}
    static std::optional<juce::MemoryBlock> decodePayload(const juce::String& text){
        const auto utf8=text.toStdString();
        if(!skellpreset::stateEncoding::declaredSize(utf8,1,isolated::maxStateBytes))return {};
        juce::MemoryBlock bytes;
        if(!bytes.fromBase64Encoding(text)||bytes.toBase64Encoding()!=text)return {};
        return bytes;
    }
    static bool validIdentity(const juce::String& id){return id.isNotEmpty()&&id.length()<=128&&!id.containsAnyOf("/\\:\r\n\t")&&id!="."&&id!="..";}
    static bool valid(const OriginalFLState& s){
        return validIdentity(s.identity)&&s.installation.length()<=256&&
            (s.payload.isEmpty()||decodePayload(s.payload).has_value());
    }
    juce::Result load(int slot,const nativecatalog::Effect& effect,double rate,const juce::String& payload={}){
        if(slot<0||slot>=16||!std::isfinite(rate)||rate<8000.||rate>192000.)return juce::Result::fail("Invalid original FL preparation request.");
        OriginalFLState saved{nativecatalog::displayPath(effect.name),nativecatalog::displayPath(effect.root.filename()),payload};
        if(!valid(saved)||nativecatalog::validateEffect(effect.root,effect.dll).empty())return juce::Result::fail("Original FL identity or installed path is invalid.");
       #if JUCE_WINDOWS
        auto next=std::make_unique<Entry>();next->saved=saved;
        const auto key="Local\\SkellTrial-"+juce::Uuid().toString();
        if(!next->mapping.create(key,static_cast<std::uint32_t>(rate)))return juce::Result::fail("Could not create isolated audio mapping.");
        next->mapping.shared->blockFrames=preferredFrames.load(std::memory_order_relaxed);
        if(!next->signals.create(key))return juce::Result::fail("Could not create isolated audio signals.");
        if(payload.isNotEmpty()){
            auto bytes=decodePayload(payload);
            auto& shared=*next->mapping.shared;shared.stateSize=static_cast<std::uint32_t>(bytes->getSize());
            std::memcpy(shared.stateData.data(),bytes->getData(),bytes->getSize());shared.stateCommand.store(isolated::stateRestore,std::memory_order_release);
        }
        const auto exe=workerExecutable();
        if(!exe.existsAsFile())return juce::Result::fail("Original FL worker is missing. Install the complete matching Skell Preset bundle.");
        if(!next->process.start(exe,key,juce::File(nativecatalog::displayPath(effect.dll))))return juce::Result::fail("Could not launch isolated original FL worker.");
        next->launched=juce::Time::getMillisecondCounter();
        std::lock_guard<std::mutex> lock(lifecycle);reclaimLocked();
        next->generation=++nextGeneration;
        const auto k=static_cast<std::size_t>(slot);pending[k]=std::move(next);loadEvents[k]=0;loadErrors[k].clear();
        return juce::Result::ok();
       #else
        juce::ignoreUnused(effect,payload);return juce::Result::fail("Original FL hosting requires Windows x64.");
       #endif
    }
    juce::Result restore(int slot,const OriginalFLState& saved,double rate){
        if(!valid(saved))return juce::Result::fail("Invalid saved original FL identity/state.");
        auto entries=nativecatalog::installedEffects();
        const nativecatalog::Effect* candidate=nullptr;int matches=0;
        for(const auto& e:entries)if(nativecatalog::displayPath(e.name)==saved.identity){
            if(nativecatalog::displayPath(e.root.filename())==saved.installation)return load(slot,e,rate,saved.payload);
            candidate=&e;++matches;
        }
        if(matches==1)return load(slot,*candidate,rate,saved.payload);
        return juce::Result::fail(matches>1?"Multiple FL installations match. Relink the original effect.":"Original FL effect is missing. Install or relink it; its saved state is retained.");
    }
    void detach(int slot){if(slot>=0&&slot<16){const auto k=static_cast<std::size_t>(slot);std::lock_guard<std::mutex> lock(lifecycle);pending[k].reset();loadEvents[k]=0;active[k].store(nullptr,std::memory_order_seq_cst);}}
    void detachAll(){for(int s=0;s<16;++s)detach(s);}
    bool prepareOffline(const std::array<OriginalFLState,16>& requested,double rate,int budget){
       #if JUCE_WINDOWS
        auto wanted=requested;std::array<bool,16> blocked{},started{};
        // Preparation is outside realtime processing. Serialize control-mailbox
        // ownership with the normal message-thread state poll, and request a
        // fresh save before tearing down a live editor/worker for export.
        {
            std::lock_guard<std::mutex> lock(lifecycle);
            for(std::size_t i=0;i<wanted.size();++i){
                auto* e=active[i].load(std::memory_order_seq_cst);
                if(wanted[i].identity.isEmpty()||!e||e->saved.identity!=wanted[i].identity||e->saved.installation!=wanted[i].installation)continue;
                auto& shared=*e->mapping.shared;const auto deadline=GetTickCount64()+5000;
                bool fresh=false,issued=false;
                while(GetTickCount64()<deadline&&e->process.isRunning()&&shared.status.load(std::memory_order_acquire)==isolated::online){
                    const auto command=shared.stateCommand.load(std::memory_order_acquire);
                    if(command==isolated::stateSaved){
                        if(issued){
                            if(shared.stateSize>0&&shared.stateSize<=isolated::maxStateBytes){
                                wanted[i]=e->saved;wanted[i].payload=juce::MemoryBlock(shared.stateData.data(),shared.stateSize).toBase64Encoding();fresh=true;
                            }
                            shared.stateCommand.store(isolated::stateIdle,std::memory_order_release);break;
                        }
                        shared.stateCommand.store(isolated::stateIdle,std::memory_order_release);
                    }else if(command==isolated::stateRestored)shared.stateCommand.store(isolated::stateIdle,std::memory_order_release);
                    else if(command==isolated::stateIdle){shared.stateCommand.store(isolated::stateSave,std::memory_order_release);e->signals.notify();issued=true;}
                    else if(command==isolated::stateError)break;
                    juce::Thread::sleep(1);
                }
                if(!fresh){blocked[i]=true;loadErrors[i]="Offline preparation could not capture fresh original FL settings. Reload the effect; its export output is silenced.";e->process.kill();}
            }
        }
        detachAll();
        for(int i=0;i<16;++i)if(!blocked[static_cast<std::size_t>(i)]&&wanted[static_cast<std::size_t>(i)].identity.isNotEmpty()){
            const auto result=restore(i,wanted[static_cast<std::size_t>(i)],rate);
            if(result.wasOk())started[static_cast<std::size_t>(i)]=true;
            else {std::lock_guard<std::mutex> lock(lifecycle);loadErrors[static_cast<std::size_t>(i)]=result.getErrorMessage();blocked[static_cast<std::size_t>(i)]=true;}
        }
        const auto deadline=GetTickCount64()+15000;
        for(;;){
            poll(budget);
            bool waiting=false;
            {std::lock_guard<std::mutex> lock(lifecycle);for(std::size_t i=0;i<started.size();++i)waiting|=started[i]&&pending[i]!=nullptr;}
            if(!waiting||GetTickCount64()>=deadline)break;
            juce::Thread::sleep(1);
        }
        bool ready=true;
        {std::lock_guard<std::mutex> lock(lifecycle);
            for(std::size_t i=0;i<started.size();++i){
                if(pending[i]){pending[i].reset();loadErrors[i]="Original FL worker timed out while preparing offline export. Reload the effect.";}
                if(blocked[i]||(wanted[i].identity.isNotEmpty()&&!active[i].load(std::memory_order_seq_cst)))ready=false;
            }
        }
        return ready;
       #else
        juce::ignoreUnused(requested,rate,budget);return false;
       #endif
    }
    int consumeLoadEvent(int slot){std::lock_guard<std::mutex> lock(lifecycle);auto& event=loadEvents[static_cast<std::size_t>(slot)];const int result=event;event=0;return result;}
    juce::Result beginStateCapture(const std::array<OriginalFLState,16>& wanted,CaptureTicket& ticket){
        std::lock_guard<std::mutex> lock(lifecycle);ticket={};
       #if JUCE_WINDOWS
        for(std::size_t i=0;i<wanted.size();++i){
            if(wanted[i].identity.isEmpty())continue;
            if(pending[i])return juce::Result::fail("An original FL effect is still loading. Save again when it is ready.");
            auto* e=active[i].load(std::memory_order_seq_cst);
            // A missing installation remains an inert, lossless placeholder.
            if(!e)continue;
            if(e->saved.identity!=wanted[i].identity||e->saved.installation!=wanted[i].installation)
                return juce::Result::fail("The original FL selection changed. Save again.");
            auto& shared=*e->mapping.shared;
            const auto command=shared.stateCommand.load(std::memory_order_acquire);
            if(!e->process.isRunning()||shared.status.load(std::memory_order_acquire)!=isolated::online||command==isolated::stateError)
                return juce::Result::fail("Original FL settings could not be captured. Existing preset was preserved.");
            ticket.generation[i]=e->generation;
            ticket.revision[i]=e->saveRevision+((command==isolated::stateSave||command==isolated::stateSaved)?2u:1u);
            e->captureTarget=std::max(e->captureTarget,ticket.revision[i]);e->captureFailed=false;
        }
       #else
        juce::ignoreUnused(wanted);
       #endif
        return juce::Result::ok();
    }
    juce::Result pollStateCapture(const CaptureTicket& ticket,std::array<OriginalFLState,16>& result,bool& ready){
        std::lock_guard<std::mutex> lock(lifecycle);ready=true;
        for(std::size_t i=0;i<ticket.generation.size();++i){
            if(!ticket.generation[i])continue;
            auto* e=active[i].load(std::memory_order_seq_cst);
            if(!e||e->generation!=ticket.generation[i]||pending[i]||e->captureFailed)
                return juce::Result::fail("Original FL effect changed during save. Existing preset was preserved.");
           #if JUCE_WINDOWS
            if(!e->process.isRunning()||e->mapping.shared->status.load(std::memory_order_acquire)!=isolated::online||e->mapping.shared->stateCommand.load(std::memory_order_acquire)==isolated::stateError)
                return juce::Result::fail("Original FL worker could not save its settings. Existing preset was preserved.");
           #endif
            if(e->saveRevision<ticket.revision[i])ready=false;
            else result[i]=e->saved;
        }
        return juce::Result::ok();
    }
    int totalLatency(){ReadScope read(*this);int total=0;for(int s=0;s<16;++s)if(active[static_cast<std::size_t>(s)].load())total+=read.latency(s);return total;}
    void poll(int budget=65536){
        std::lock_guard<std::mutex> lock(lifecycle);reclaimLocked();
       #if JUCE_WINDOWS
        const auto now=juce::Time::getMillisecondCounter();
        int remaining=budget;
        for(auto& ptr:active)if(auto* e=ptr.load())remaining-=e->latency.load();
        for(std::size_t slot=0;slot<active.size();++slot){
            auto* previous=active[slot].load(std::memory_order_seq_cst);
            auto* e=pending[slot]?pending[slot].get():previous;if(!e)continue;
            auto failPending=[&]{if(pending[slot]){loadErrors[slot]=e->message;loadEvents[slot]=-1;pending[slot].reset();}};
            auto& s=*e->mapping.shared;const auto status=s.status.load(std::memory_order_acquire);
            if(!e->process.isRunning()||(status==isolated::starting&&now-e->launched>15000u)||
               (status==isolated::online&&e->watchdog.stalled(s.heartbeat.load(std::memory_order_acquire),now))){
                s.status.store(isolated::failed,std::memory_order_release);e->process.kill();e->message=e->offlineFailed.load()?offlineError:workerError(s,"Original FL worker stopped or timed out. Stop playback and reload.");failPending();continue;
            }
            if(status==isolated::failed||status==isolated::stopped){e->message=e->offlineFailed.load()?offlineError:workerError(s,"Original effect failed in its isolated worker. Saved state retained; stop playback and reload.");failPending();continue;}
            if(status!=isolated::online)continue;
            // A new selection is not published until its initial native state
            // has also been captured. Undo and immediate preset save must not
            // record a new effect with an empty/default placeholder state.
            if(pending[slot]&&e->saved.payload.isEmpty()){
                const auto request=s.stateCommand.load(std::memory_order_acquire);
                if(request==isolated::stateSaved&&s.stateSize>0&&s.stateSize<=isolated::maxStateBytes){
                    e->saved.payload=juce::MemoryBlock(s.stateData.data(),s.stateSize).toBase64Encoding();s.stateCommand.store(isolated::stateIdle,std::memory_order_release);
                }else if(request==isolated::stateError){e->message="Original effect could not capture a bounded native state.";e->process.kill();failPending();continue;}
                else{if(request==isolated::stateIdle)s.stateCommand.store(isolated::stateSave,std::memory_order_release);continue;}
            }
            const auto latency=s.latency.load(std::memory_order_acquire);
                        const int allowance=remaining+(previous?previous->latency.load():0);
            if(latency>isolated::maxPluginLatency||static_cast<int>(s.blockFrames*2+latency)>allowance){s.status.store(isolated::failed);e->process.kill();e->message="Original effect exceeds the combined rack latency budget.";failPending();continue;}
            const int wanted=static_cast<int>(s.blockFrames*2+latency);
            if(pending[slot]){
                bool installed=false;
                for(auto& ownedEntry:owned[slot])if(!ownedEntry){
                    e->latency.store(wanted,std::memory_order_release);ownedEntry=std::move(pending[slot]);active[slot].store(e,std::memory_order_seq_cst);loadEvents[slot]=1;installed=true;remaining=allowance-wanted;break;
                }
                if(!installed){e->message="Previous original instance is still in use; waiting for audio reader.";continue;}
            }else if(wanted!=e->latency.load()){
                s.status.store(isolated::failed);e->process.kill();e->message="Dynamic native latency changed. Dry fallback; stop playback and reload.";continue;
            }
            const auto command=s.stateCommand.load(std::memory_order_acquire);
            if(command==isolated::stateSaved){
                if(s.stateSize>0&&s.stateSize<=isolated::maxStateBytes){e->saved.payload=juce::MemoryBlock(s.stateData.data(),s.stateSize).toBase64Encoding();++e->saveRevision;}
                else e->captureFailed=true;
                s.stateCommand.store(isolated::stateIdle,std::memory_order_release);
            }else if(command==isolated::stateRestored)s.stateCommand.store(isolated::stateIdle,std::memory_order_release);
            if(s.stateCommand.load()==isolated::stateIdle&&(e->saveRevision<e->captureTarget||now-e->lastSave>=250u)){s.stateCommand.store(isolated::stateSave,std::memory_order_release);e->lastSave=now;e->signals.notify();}
            e->message=e->offline.load()?"Original FL effect online / offline export / "+juce::String(e->latency.load())+" samples":
                command==isolated::stateError?"Original editor/audio online; plugin state capture failed.":"Original FL effect online / isolated worker / "+juce::String(e->latency.load())+" samples";
        }
       #endif
    }
    OriginalFLState saved(int slot){std::lock_guard<std::mutex> lock(lifecycle);auto* e=slot>=0&&slot<16?active[static_cast<std::size_t>(slot)].load():nullptr;return e?e->saved:OriginalFLState{};}
    juce::String status(int slot){std::lock_guard<std::mutex> lock(lifecycle);auto* e=slot>=0&&slot<16?active[static_cast<std::size_t>(slot)].load():nullptr;return slot>=0&&slot<16&&loadErrors[static_cast<std::size_t>(slot)].isNotEmpty()?loadErrors[static_cast<std::size_t>(slot)]:e?e->message:juce::String("Original effect is unavailable. Relink it; saved settings are retained.");}
    void openEditor(int slot){
       #if JUCE_WINDOWS
        std::lock_guard<std::mutex> lock(lifecycle);auto* e=slot>=0&&slot<16?active[static_cast<std::size_t>(slot)].load():nullptr;
        if(e&&e->mapping.shared->status.load()==isolated::online){
            if(e->editorWindow&&IsWindow(e->editorWindow))PostMessageW(e->editorWindow,WM_APP+1,0,1);
            else e->mapping.shared->editor.store(1,std::memory_order_release);
        }
       #else
        juce::ignoreUnused(slot);
       #endif
    }
    void* editorWindowForUI(int slot){
       #if JUCE_WINDOWS
        std::lock_guard<std::mutex> lock(lifecycle);auto* e=slot>=0&&slot<16?active[static_cast<std::size_t>(slot)].load():nullptr;
        if(!e||!e->process.isRunning()||e->mapping.shared->status.load()!=isolated::online)return nullptr;
        if(e->editorWindow&&IsWindow(e->editorWindow))return e->editorWindow;
        struct Search{DWORD pid;HWND window=nullptr;} search{e->process.processId()};
        EnumWindows([](HWND window,LPARAM data)->BOOL{
            auto& s=*reinterpret_cast<Search*>(data);DWORD pid=0;GetWindowThreadProcessId(window,&pid);
            wchar_t name[64]{};GetClassNameW(window,name,64);
            if(pid==s.pid&&std::wcscmp(name,L"SkellOriginalEffectTrial")==0){s.window=window;return FALSE;}return TRUE;
        },reinterpret_cast<LPARAM>(&search));
        e->editorWindow=search.window;
        if(!search.window){std::uint32_t idle=0;e->mapping.shared->editor.compare_exchange_strong(idle,2,std::memory_order_release);}
        return search.window;
       #else
        juce::ignoreUnused(slot);return nullptr;
       #endif
    }
    class ReadScope {
        Impl& host;std::array<Entry*,16> entries{};
        std::array<int,16> latencies{};
    public:
        explicit ReadScope(Impl& h):host(h){host.readers.fetch_add(1,std::memory_order_seq_cst);for(std::size_t i=0;i<entries.size();++i){entries[i]=h.active[i].load(std::memory_order_seq_cst);latencies[i]=entries[i]?entries[i]->latency.load(std::memory_order_acquire):static_cast<int>(isolated::delayFrames);}}
        ~ReadScope(){host.readers.fetch_sub(1,std::memory_order_seq_cst);}
        ReadScope(const ReadScope&)=delete;ReadScope& operator=(const ReadScope&)=delete;
        int latency(int slot)const noexcept {return latencies[static_cast<std::size_t>(slot)];}
        bool process(int slot,float* l,float* r,int n,double bpm,bool playing,bool offline)noexcept {
           #if JUCE_WINDOWS
            auto* e=entries[static_cast<std::size_t>(slot)];
            if(!e){if(offline){std::fill_n(l,n,0.f);std::fill_n(r,n,0.f);return true;}return false;}
            auto& s=*e->mapping.shared;e->offline.store(offline,std::memory_order_relaxed);
            s.tempoMilli.store(isolated::tempoMilliBpm(bpm),std::memory_order_relaxed);s.playing.store((playing?isolated::playingFlag:0u)|(offline?isolated::offlineFlag:0u),std::memory_order_relaxed);
            const auto native=static_cast<unsigned>(latency(slot))-s.blockFrames*2;
            if(e->audioLatency!=native){e->endpoint.reset(native,true,s.blockFrames);e->audioLatency=native;}
            if(offline){
                const bool ok=!e->offlineFailed.load(std::memory_order_relaxed)&&e->endpoint.processOffline(s,l,r,static_cast<unsigned>(n),
                    [&](std::uint32_t sequence){return e->signals.await(s,sequence,e->process);},[&]{e->signals.notify();});
                if(!ok){std::fill_n(l,n,0.f);std::fill_n(r,n,0.f);if(!e->offlineFailed.exchange(true,std::memory_order_relaxed)){s.quit.store(1,std::memory_order_release);s.status.store(isolated::failed,std::memory_order_release);e->process.kill();}}
            }else e->endpoint.processNotified(s,l,r,static_cast<unsigned>(n),[&]{e->signals.notify();});
            e->received.store(e->endpoint.receivedPackets(),std::memory_order_relaxed);e->missed.store(e->endpoint.missingPackets(),std::memory_order_relaxed);return true;
           #else
            juce::ignoreUnused(slot,l,r,n,bpm,playing,offline);return false;
           #endif
        }
    };
    int latency(int slot){ReadScope read(*this);return read.latency(slot);}
    unsigned receivedForTest(int slot){auto* e=active[static_cast<std::size_t>(slot)].load();return e?e->received.load():0;}
    unsigned missedForTest(int slot){auto* e=active[static_cast<std::size_t>(slot)].load();return e?e->missed.load():0;}
    bool waitForAudioForTest(int slot){
       #if JUCE_WINDOWS
        std::lock_guard<std::mutex> lock(lifecycle);auto* e=active[static_cast<std::size_t>(slot)].load();if(!e)return false;
        auto& s=*e->mapping.shared;
        for(const auto& packet:s.audio){const auto state=packet.state.load(std::memory_order_acquire);
            if((state==isolated::submitted||state==isolated::working)&&!e->signals.await(s,packet.sequence,e->process))return false;}
        return s.status.load(std::memory_order_acquire)==isolated::online;
       #else
        juce::ignoreUnused(slot);return false;
       #endif
    }
    static juce::File workerExecutable(){
       #if JUCE_WINDOWS
        static const int anchor=0;HMODULE module=nullptr;
        if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&anchor),&module)){
            std::array<wchar_t,32768> path{};const auto size=GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size()));
            if(size>0&&size<path.size()){
                const auto exe=juce::File(juce::String(path.data())).getSiblingFile("SkellNativeWorkers/skell-preset-native-worker.exe");
                if(exe.existsAsFile())return exe;
            }
        }
        return isolated::helperFolder().getChildFile("skell-preset-native-worker.exe");
       #else
        return {};
       #endif
    }
};
HostedNativeFL::HostedNativeFL():impl(std::make_unique<Impl>()){}
HostedNativeFL::~HostedNativeFL()=default;
void HostedNativeFL::setBlockSize(int frames)noexcept{impl->preferredFrames.store(static_cast<unsigned>(juce::jlimit(128,static_cast<int>(isolated::quantum),frames)),std::memory_order_relaxed);}
juce::Result HostedNativeFL::load(int s,const nativecatalog::Effect& e,double r,const juce::String& data){return impl->load(s,e,r,data);}
juce::Result HostedNativeFL::restore(int s,const OriginalFLState& data,double r){return impl->restore(s,data,r);}
void HostedNativeFL::detach(int s){impl->detach(s);}
void HostedNativeFL::detachAll(){impl->detachAll();}
bool HostedNativeFL::prepareOffline(const std::array<OriginalFLState,16>& wanted,double rate,int budget){return impl->prepareOffline(wanted,rate,budget);}
juce::Result HostedNativeFL::beginStateCapture(const std::array<OriginalFLState,16>& wanted,CaptureTicket& ticket){return impl->beginStateCapture(wanted,ticket);}
juce::Result HostedNativeFL::pollStateCapture(const CaptureTicket& ticket,std::array<OriginalFLState,16>& states,bool& ready){return impl->pollStateCapture(ticket,states,ready);}
void HostedNativeFL::poll(int budget){impl->poll(budget);}
int HostedNativeFL::consumeLoadEvent(int s){return impl->consumeLoadEvent(s);}
int HostedNativeFL::totalLatency(){return impl->totalLatency();}
OriginalFLState HostedNativeFL::saved(int s){return impl->saved(s);}
juce::String HostedNativeFL::status(int s){return impl->status(s);}
void HostedNativeFL::openEditor(int s){impl->openEditor(s);}
int HostedNativeFL::latency(int s){return impl->latency(s);}
unsigned HostedNativeFL::receivedForTest(int s){return impl->receivedForTest(s);}
unsigned HostedNativeFL::missedForTest(int s){return impl->missedForTest(s);}
bool HostedNativeFL::waitForAudioForTest(int s){return impl->waitForAudioForTest(s);}
void* HostedNativeFL::editorWindowForUI(int s){return impl->editorWindowForUI(s);}
namespace {
#if JUCE_WINDOWS
// Own only a local clipping pane. All vendor parenting and positioning runs
// through posted messages on the worker's GUI thread, never the audio thread.
class OriginalEditorView final:public juce::Component,private juce::Timer,private juce::ScrollBar::Listener {
    HostedNativeFL& host;int slot;
    juce::HWNDComponent pane;
    juce::ScrollBar horizontal{false},vertical{true};
    HWND child=nullptr;int contentWidth=0,contentHeight=0,lastX=1,lastY=1;
    juce::Rectangle<int> lastPaneArea;double lastPaneScale=0.;
    void detach(){
        if(child&&IsWindow(child)&&GetParent(child)==pane.getHWND()){
            DWORD_PTR result=0;SendMessageTimeoutW(child,WM_APP+1,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,50,&result);
        }
        child=nullptr;getProperties().set("originalEditorAttached",false);
        pane.setVisible(false);horizontal.setVisible(false);vertical.setVisible(false);
    }
    void scrollBarMoved(juce::ScrollBar*,double)override{positionChild();}
    void positionChild(){
        if(!child||!IsWindow(child))return;
        const int x=-juce::roundToInt(horizontal.getCurrentRangeStart()),y=-juce::roundToInt(vertical.getCurrentRangeStart());
        if(x==lastX&&y==lastY)return;lastX=x;lastY=y;
        PostMessageW(child,WM_APP+2,static_cast<WPARAM>(static_cast<std::uint16_t>(x))|
            (static_cast<WPARAM>(static_cast<std::uint16_t>(y))<<16),0);
    }
    void timerCallback()override{
        if(!isShowing()||!getPeer())return;
        const auto root=static_cast<HWND>(getPeer()->getNativeHandle());WindowDpiScope dpi(root);
        if(!pane.getHWND()){
            WNDCLASSW clipping{};clipping.lpfnWndProc=DefWindowProcW;clipping.hInstance=GetModuleHandleW(nullptr);
            clipping.lpszClassName=L"SkellNativeEditorClipper";clipping.hbrBackground=reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            RegisterClassW(&clipping); // Reused across slots; only system-owned code/brushes.
            pane.setHWND(CreateWindowExW(0,clipping.lpszClassName,L"",WS_POPUP|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
                0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr));
            if(!pane.getHWND())return;pane.setVisible(true);pane.updateHWNDBounds();resized();
        }
        const auto area=getPeer()->getAreaCoveredBy(pane);const auto scale=getPeer()->getPlatformScaleFactor();
        if(area!=lastPaneArea||scale!=lastPaneScale){lastPaneArea=area;lastPaneScale=scale;pane.updateHWNDBounds();resized();}
        auto window=static_cast<HWND>(host.editorWindowForUI(slot));
        if(window!=child){
            detach();child=window;if(!child)return;
            RECT rect{};auto vendor=GetWindow(child,GW_CHILD);GetWindowRect(vendor?vendor:child,&rect);
            contentWidth=juce::jlimit(100,4096,static_cast<int>(rect.right-rect.left));
            contentHeight=juce::jlimit(100,4096,static_cast<int>(rect.bottom-rect.top));
            pane.setVisible(true);pane.updateHWNDBounds();
            lastX=lastY=1;PostMessageW(child,WM_APP+1,reinterpret_cast<WPARAM>(pane.getHWND()),0);resized();
        }
        const bool attached=child&&IsWindow(child)&&GetParent(child)==pane.getHWND();
        pane.setVisible(attached);horizontal.setVisible(attached);vertical.setVisible(attached);
        if(attached){
            // Reparenting is asynchronous. Measure again after it completes,
            // rather than retaining the initial hidden/one-pixel pane bounds.
            pane.updateHWNDBounds();
            RECT rect{};const auto vendor=GetWindow(child,GW_CHILD);
            if(vendor&&GetWindowRect(vendor,&rect)){
                const int w=juce::jlimit(100,4096,static_cast<int>(rect.right-rect.left));
                const int h=juce::jlimit(100,4096,static_cast<int>(rect.bottom-rect.top));
                if(w!=contentWidth||h!=contentHeight){contentWidth=w;contentHeight=h;PostMessageW(child,WM_APP+3,0,0);}
            }
            resized();
        }
        getProperties().set("originalEditorAttached",attached&&IsChild(root,child)&&IsWindowVisible(child));
    }
public:
    OriginalEditorView(HostedNativeFL& h,int s):host(h),slot(s){
        // Create the pane only after the JUCE peer exists, in its DPI context.
        // HWNDComponent owns that local pane, never the vendor HWND.
        addChildComponent(pane);addChildComponent(horizontal);addChildComponent(vertical);
        for(auto* bar:{&horizontal,&vertical})bar->setColour(juce::ScrollBar::thumbColourId,juce::Colour(0xff5a6262));
        horizontal.addListener(this);vertical.addListener(this);startTimerHz(20);
    }
    ~OriginalEditorView()override{stopTimer();detach();}
    void resized()override{
        auto area=getLocalBounds();horizontal.setBounds(area.removeFromBottom(14).withTrimmedRight(14));vertical.setBounds(area.removeFromRight(14));pane.setBounds(area);
        if(!pane.getHWND())return;WindowDpiScope dpi(static_cast<HWND>(pane.getHWND()));
        RECT client{};GetClientRect(static_cast<HWND>(pane.getHWND()),&client);
        const int width=juce::jmax(1,static_cast<int>(client.right)),height=juce::jmax(1,static_cast<int>(client.bottom));
        horizontal.setRangeLimits(0.,static_cast<double>(juce::jmax(width,contentWidth)));
        vertical.setRangeLimits(0.,static_cast<double>(juce::jmax(height,contentHeight)));
        horizontal.setCurrentRange(horizontal.getCurrentRangeStart(),static_cast<double>(width));
        vertical.setCurrentRange(vertical.getCurrentRangeStart(),static_cast<double>(height));positionChild();
    }
};
#endif
}
std::unique_ptr<juce::Component> HostedNativeFL::createEditorView(int slot){
   #if JUCE_WINDOWS
    return std::make_unique<OriginalEditorView>(*this,slot);
   #else
    juce::ignoreUnused(slot);return {};
   #endif
}
juce::File HostedNativeFL::workerExecutable(){return Impl::workerExecutable();}
HostedNativeFL::ReadScope::ReadScope(HostedNativeFL& h)noexcept{
    static_assert(sizeof(Impl::ReadScope)<=256&&alignof(Impl::ReadScope)<=alignof(std::max_align_t));
    new(storage.data()) Impl::ReadScope(*h.impl);
}
HostedNativeFL::ReadScope::~ReadScope(){std::launder(reinterpret_cast<Impl::ReadScope*>(storage.data()))->~ReadScope();}
int HostedNativeFL::ReadScope::latency(int s)const noexcept{return std::launder(reinterpret_cast<const Impl::ReadScope*>(storage.data()))->latency(s);}
bool HostedNativeFL::ReadScope::process(int s,float* l,float* r,int n,double bpm,bool playing,bool offline)noexcept{
    return std::launder(reinterpret_cast<Impl::ReadScope*>(storage.data()))->process(s,l,r,n,bpm,playing,offline);
}
}

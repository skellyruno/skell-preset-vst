#include "Mapping.h"
#include "../../Source/host/NativeEffectCatalog.h"
#include <memory>
namespace trial {
namespace catalog=skellpreset::nativecatalog;
static catalog::fs::path pathOf(const juce::File& f){return catalog::fs::path(f.getFullPathName().toWideCharPointer());}
static juce::String displayPath(const catalog::fs::path& path){return juce::String(path.wstring().c_str());}
class Processor final:public juce::AudioProcessor,private juce::Timer {
    Mapping mapping;
    Shared idle;
    AudioEndpoint endpoint;
    std::atomic<Shared*> published{nullptr};
    Shared* audioMapping=nullptr;
    WorkerProcess worker;
    WorkerWatchdog watchdog;
    std::atomic<std::uint32_t> rate{0},missed{0};
    std::atomic<bool> playing{false};
    bool launched=false;
    juce::uint32 launchTime=0;
    juce::String message="Stop transport, then choose an original installed effect.";
    void timerCallback() override {
        if(!launched||!mapping.shared)return;
        auto& s=*mapping.shared;
        if(!worker.isRunning()){
            s.status.store(failed,std::memory_order_release);
            message="Worker stopped; latency-aligned dry fallback. Reload trial to retry.";
            stopTimer();return;
        }
        if(rate.load(std::memory_order_acquire)!=s.sampleRate){s.status.store(failed);s.quit.store(1);worker.kill();message="Sample rate changed; reload trial.";stopTimer();return;}
        const auto status=s.status.load(std::memory_order_acquire);
        if(status==online&&watchdog.stalled(s.heartbeat.load(std::memory_order_acquire),juce::Time::getMillisecondCounter())){
            s.status.store(failed,std::memory_order_release);s.quit.store(1);worker.kill();
            message="Worker unresponsive; isolated process stopped. Reload trial to retry.";
            stopTimer();return;
        }
        if(status==online&&!published.load(std::memory_order_acquire)){
            const auto pdc=s.latency.load(std::memory_order_acquire);
            if(pdc>maxPluginLatency||playing.load()){
                s.quit.store(1);s.status.store(failed);message="Unsafe PDC change; stop playback and reload.";
            }else{
                setLatencySamples(static_cast<int>(delayFrames+pdc));
                published.store(&s,std::memory_order_release);
                message="Original effect online. Open its editor; transport delay + native PDC.";
            }
        }
        if(status==starting&&juce::Time::getMillisecondCounter()-launchTime>15000u){
            s.status.store(failed);s.quit.store(1);worker.kill();message="Load timed out; isolated worker stopped.";
            stopTimer();
        }else if(status==failed||status==stopped){
            message="Worker unavailable; latency-aligned dry fallback. Reload trial to retry.";
        }
    }
public:
    Processor():AudioProcessor(BusesProperties().withInput("In",juce::AudioChannelSet::stereo(),true).withOutput("Out",juce::AudioChannelSet::stereo(),true)){
        setLatencySamples(static_cast<int>(delayFrames));
    }
    ~Processor() override {
        stopTimer();
        if(mapping.shared)mapping.shared->quit.store(1,std::memory_order_release);
        if(launched&&worker.isRunning()&&!worker.waitForProcessToFinish(200))worker.kill();
    }
    const juce::String getName() const override{return "Skell Isolated Bridge Trial";}
    bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}
    bool isMidiEffect()const override{return false;}double getTailLengthSeconds()const override{return 0.;}
    int getNumPrograms()override{return 1;}int getCurrentProgram()override{return 0;}
    void setCurrentProgram(int)override{}const juce::String getProgramName(int)override{return {};}
    void changeProgramName(int,const juce::String&)override{}
    bool isBusesLayoutSupported(const BusesLayout& layout)const override{
        return layout.getMainInputChannelSet()==juce::AudioChannelSet::stereo()&&layout.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    void prepareToPlay(double sr,int)override{
        const auto newRate=static_cast<std::uint32_t>(std::clamp(std::isfinite(sr)?sr:48000.,8000.,192000.));
        const auto previous=rate.exchange(newRate);
        if(previous==0){endpoint.reset(0);audioMapping=nullptr;}
        if(previous!=0&&previous!=newRate){
            if(auto* s=published.load(std::memory_order_acquire)){s->status.store(failed);s->quit.store(1);}
        }
    }
    void releaseResources()override{playing.store(false);}
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{
        juce::ScopedNoDenormals nd;
        bool now=false;double bpm=120.;
        if(auto* ph=getPlayHead())if(auto pos=ph->getPosition()){
            now=pos->getIsPlaying();if(auto value=pos->getBpm())bpm=*value;
        }
        playing.store(now,std::memory_order_relaxed);
        if(b.getNumChannels()!=2)return;
        auto* s=published.load(std::memory_order_acquire);
        if(s){s->tempoMilli.store(tempoMilliBpm(bpm),std::memory_order_relaxed);s->playing.store(now?1u:0u,std::memory_order_relaxed);}
        if(s!=audioMapping){
            endpoint.reset(s?s->latency.load(std::memory_order_acquire):0);audioMapping=s;
        }
        endpoint.process(s?*s:idle,b.getWritePointer(0),b.getWritePointer(1),static_cast<std::uint32_t>(b.getNumSamples()));
        missed.store(endpoint.missingPackets(),std::memory_order_relaxed);
    }
    bool hasEditor()const override{return true;}
    juce::AudioProcessorEditor* createEditor()override;
    // Explicitly nonpersistent experiment. Project restore must not launch an
    // executable or a DLL from serialized input. Production state IPC is a gate.
    void getStateInformation(juce::MemoryBlock& out)override{out.reset();}
    void setStateInformation(const void*,int)override{}
    bool canLaunch() const{return !launched&&rate.load()!=0&&!playing.load();}
    void start(bool native,const juce::File& selected,const juce::File& root=juce::File{}){
        if(!canLaunch()){message="Stop playback before loading. One worker per trial instance.";return;}
        if(native&&(root==juce::File{}||catalog::validateEffect(pathOf(root),pathOf(selected)).empty())){
            message="Selected installed FL effect is missing or outside the effects catalog.";return;
        }
        if(!native&&(!selected.exists()||!selected.hasFileExtension(".vst3")||!selected.getFileNameWithoutExtension().removeCharacters(" -_.").containsIgnoreCase("floophole"))){
            message="Select the installed FloopHole VST3 bundle.";return;
        }
        const auto exe=helperFolder().getChildFile(native?"skell-preset-native-worker.exe":"SkellIsolatedVST3Worker.exe");
        if(!exe.existsAsFile()){message="Install the matching trial worker in "+helperFolder().getFullPathName();return;}
        const auto key="Local\\SkellTrial-"+juce::Uuid().toString();
        if(!mapping.create(key,rate.load())){message="Could not create private audio mapping; reload trial.";return;}
        launched=true;launchTime=juce::Time::getMillisecondCounter();
        if(!worker.start(exe,key,selected)){mapping.shared->status.store(failed);message="Could not start isolated worker.";return;}
        message="Starting worker. Keep playback stopped until online.";
        startTimer(50);
    }
    bool originalAvailable() const noexcept {auto* s=published.load(std::memory_order_acquire);return s&&s->status.load(std::memory_order_acquire)==online;}
    void openOriginal(){if(auto* s=published.load(std::memory_order_acquire))if(s->status.load()==online)s->editor.store(1,std::memory_order_release);}
    juce::String status()const{return message+"\nMissed packets: "+juce::String(static_cast<juce::int64>(missed.load()))+" | PDC: "+juce::String(getLatencySamples());}
};
class Editor final:public juce::AudioProcessorEditor,private juce::Timer {
    Processor& p;
    juce::ComboBox effects;
    juce::TextButton load{"Load selected FL effect"},rescan{"Rescan"},folder{"FL folder..."},floop{"Load FloopHole (isolated)"},original{"Open original editor"};
    juce::Label info;std::unique_ptr<juce::FileChooser> chooser;
    std::vector<catalog::Effect> entries;
    catalog::fs::path customRoot;
    bool scanning=false;
    void scanInstalled(){
        if(scanning||!p.canLaunch())return;
        scanning=true;effects.clear(juce::dontSendNotification);entries.clear();
        effects.setTextWhenNothingSelected("Finding installed FL effects...");
        auto preferred=customRoot;
        if(preferred.empty())preferred=catalog::fs::path(juce::SystemStats::getEnvironmentVariable("OPENSTUDIO_FACTORY",{}).toWideCharPointer());
        const auto programFiles=catalog::fs::path(juce::SystemStats::getEnvironmentVariable("ProgramFiles","C:\\Program Files").toWideCharPointer());
        juce::Component::SafePointer<Editor> safe(this);
        if(!juce::Thread::launch([safe,preferred,programFiles]{
            std::vector<catalog::Effect> found;
            for(const auto& root:catalog::installations(preferred,programFiles)){
                auto list=catalog::scan(root);found.insert(found.end(),list.begin(),list.end());
            }
            juce::MessageManager::callAsync([safe,found=std::move(found)]() mutable {
                if(!safe)return;
                safe->entries=std::move(found);
                for(size_t i=0;i<safe->entries.size();++i){
                    const auto& e=safe->entries[i];
                    safe->effects.addItem(displayPath(e.name)+"  /  "+displayPath(e.root.filename()),static_cast<int>(i+1));
                }
                safe->effects.setTextWhenNothingSelected(safe->entries.empty()?"No FL effects found - choose FL folder":"Choose an installed FL effect");
                safe->scanning=false;safe->timerCallback();
            });
        })){scanning=false;effects.setTextWhenNothingSelected("Scan could not start - Rescan");}
    }
    void choose(bool native){
        if(!p.canLaunch()||scanning)return;
        chooser=std::make_unique<juce::FileChooser>(native?"Choose FL Studio installation folder":"Choose FloopHole VST3",juce::File{},native?"*":"*.vst3");
        juce::Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories|(native?0:juce::FileBrowserComponent::canSelectFiles),
            [safe,native](const juce::FileChooser& c){if(safe&&c.getResult()!=juce::File{}){
                if(native){safe->customRoot=pathOf(c.getResult());safe->scanInstalled();}
                else safe->p.start(false,c.getResult());
            }});
    }
    void timerCallback()override{
        info.setText(p.status(),juce::dontSendNotification);const bool available=p.canLaunch()&&!scanning;
        effects.setEnabled(available);load.setEnabled(available&&effects.getSelectedId()>0);
        rescan.setEnabled(available);folder.setEnabled(available);floop.setEnabled(available);original.setEnabled(p.originalAvailable());
        if(p.canLaunch()&&!scanning&&effects.getTextWhenNothingSelected().isEmpty())scanInstalled();
    }
public:
    explicit Editor(Processor& processor):AudioProcessorEditor(processor),p(processor){
        for(auto* b:{&load,&rescan,&folder,&floop,&original})addAndMakeVisible(*b);
        addAndMakeVisible(effects);addAndMakeVisible(info);info.setJustificationType(juce::Justification::topLeft);
        effects.onChange=[this]{timerCallback();};
        load.onClick=[this]{const auto id=effects.getSelectedId();if(id>0&&static_cast<size_t>(id)<=entries.size()){
            const auto& e=entries[static_cast<size_t>(id-1)];p.start(true,juce::File(displayPath(e.dll)),juce::File(displayPath(e.root)));
        }};
        rescan.onClick=[this]{scanInstalled();};folder.onClick=[this]{choose(true);};
        floop.onClick=[this]{choose(false);};original.onClick=[this]{p.openOriginal();};
        setSize(560,300);startTimer(100);timerCallback();
    }
    void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff101510));g.setColour(juce::Colour(0xff28f23b));g.setFont(18.f);g.drawText("SKELL / ISOLATED HOST TRIAL",16,12,getWidth()-32,26,juce::Justification::centredLeft);}
    void resized()override{
        auto area=getLocalBounds().reduced(16);area.removeFromTop(32);
        auto row=area.removeFromTop(32);folder.setBounds(row.removeFromRight(100));row.removeFromRight(5);rescan.setBounds(row.removeFromRight(80));row.removeFromRight(5);effects.setBounds(row);
        area.removeFromTop(5);load.setBounds(area.removeFromTop(32));area.removeFromTop(5);floop.setBounds(area.removeFromTop(32));area.removeFromTop(5);original.setBounds(area.removeFromTop(32));info.setBounds(area.reduced(0,8));
    }
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new trial::Processor();}

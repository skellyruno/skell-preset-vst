#include "Mapping.h"
#include <cstdlib>
#include <memory>
#include <shellapi.h>
namespace trial {
class Window final:public juce::DocumentWindow {
public:
    Window():DocumentWindow("Original FloopHole editor",juce::Colours::black,DocumentWindow::closeButton){setUsingNativeTitleBar(true);setResizable(false,false);}
    void closeButtonPressed()override{setVisible(false);}
};
int run(const juce::String& key,const juce::File& file){
    Mapping map;if(!map.open(key))return 2;
    auto& s=*map.shared;
    auto fail=[&](){s.status.store(failed,std::memory_order_release);return 3;};
    const auto parent=OpenProcess(SYNCHRONIZE,FALSE,s.parentPid);if(!parent)return fail();
    struct Close{HANDLE h;~Close(){CloseHandle(h);}} close{parent};
    if(!file.exists()||!file.hasFileExtension(".vst3")||!file.getFileNameWithoutExtension().removeCharacters(" -_.").containsIgnoreCase("floophole"))return fail();
    juce::AudioPluginFormatManager formats;formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
    juce::VST3PluginFormat scan;juce::OwnedArray<juce::PluginDescription> descriptions;
    scan.findAllTypesForFile(descriptions,file.getFullPathName());
    const juce::PluginDescription* selected=nullptr;
    for(auto* d:descriptions)if(!d->isInstrument&&d->name.removeCharacters(" -_.").containsIgnoreCase("floophole")){
        if(selected)return fail();selected=d;
    }
    if(!selected)return fail();
    juce::String error;auto plugin=formats.createPluginInstance(*selected,s.sampleRate,quantum,error);if(!plugin)return fail();
    auto layout=plugin->getBusesLayout();
    if(layout.inputBuses.isEmpty()||layout.outputBuses.isEmpty())return fail();
    for(int i=0;i<layout.inputBuses.size();++i)layout.inputBuses.set(i,i==0?juce::AudioChannelSet::stereo():juce::AudioChannelSet::disabled());
    for(int i=0;i<layout.outputBuses.size();++i)layout.outputBuses.set(i,i==0?juce::AudioChannelSet::stereo():juce::AudioChannelSet::disabled());
    if(!plugin->setBusesLayout(layout))return fail();
    plugin->prepareToPlay(s.sampleRate,quantum);
    const int latency=plugin->getLatencySamples();if(latency<0||latency>static_cast<int>(maxPluginLatency))return fail();
    s.latency.store(static_cast<std::uint32_t>(latency));s.status.store(online,std::memory_order_release);
    juce::AudioBuffer<float> block(2,quantum);juce::MidiBuffer midi;
    std::unique_ptr<Window> window;
    while(!s.quit.load(std::memory_order_acquire)){
        if(WaitForSingleObject(parent,0)!=WAIT_TIMEOUT)std::_Exit(0);
        if(s.editor.exchange(0)&&plugin->hasEditor()){
            if(!window){if(auto* editor=plugin->createEditorIfNeeded()){
                window=std::make_unique<Window>();window->setContentOwned(editor,true);window->centreWithSize(editor->getWidth(),editor->getHeight());
            }}
            if(window){window->setVisible(true);window->toFront(true);}
        }
        for(unsigned pass=0;pass<slots;++pass){
            auto* job=nextWork(s);if(!job)break;
            for(unsigned n=0;n<quantum;++n){block.setSample(0,static_cast<int>(n),job->input[2*n]);block.setSample(1,static_cast<int>(n),job->input[2*n+1]);}
            midi.clear();plugin->processBlock(block,midi);
            if(plugin->getLatencySamples()!=latency)return fail();
            for(unsigned n=0;n<quantum;++n){job->output[2*n]=block.getSample(0,static_cast<int>(n));job->output[2*n+1]=block.getSample(1,static_cast<int>(n));}
            finishWork(*job);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
        s.heartbeat.fetch_add(1,std::memory_order_release);
    }
    window.reset();plugin->releaseResources();plugin.reset();s.status.store(stopped);return 0;
}
}
int main(){
    juce::ScopedJuceInitialiser_GUI gui;
    // JUCE console apps do not initialize JUCEApplicationBase's argc.
    // Parse the native Unicode command line directly.
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 2;
    if(argc!=3){LocalFree(argv);return 2;}
    const juce::String key(argv[1]),path(argv[2]);LocalFree(argv);
    if(!juce::File::isAbsolutePath(path))return 2;
    return trial::run(key,juce::File(path));
}

#include <JuceHeader.h>
#include "../Source/host/HostedVST3.h"
#include "../Source/host/InstalledVST3Index.h"
#include "../Source/PluginProcessor.h"
#include <cmath>
#include <cstdio>

// Must be given the .vst3 bundle directory of Skell Host Fixture.
int main(int argc,char** argv) {
    if(argc<2){std::fprintf(stderr,"Expected plugin bundle path\n");return 2;}
    juce::ScopedJuceInitialiser_GUI gui;
    {
        using Host=skellpreset::host::HostedVST3;
        const juce::String a="vst3-class:fuid:0123456789ABCDEF0123456789ABCDEF",b="vst3-class:fuid:FEDCBA9876543210FEDCBA9876543210";
        juce::OwnedArray<juce::PluginDescription> shell;
        for(const auto& key:{a,b}){auto* item=new juce::PluginDescription;item->fileOrIdentifier="Shared shell.vst3";item->name=key==a?"Shell A":"Shell B";item->uniqueId=static_cast<int>(*skellpreset::hostedPreset::classHash(key));shell.add(item);}
        if(Host::chooseEffect(shell,a)!=shell[0]||Host::chooseEffect(shell,b)!=shell[1])return 40;
        auto* collision=new juce::PluginDescription(*shell[0]);collision->name="Ambiguous hash";shell.add(collision);
        if(Host::chooseEffect(shell,a)!=nullptr)return 41;
        std::puts("PASS shared VST3 bundle selects distinct full-FUID classes and rejects ambiguous hashes");
    }
    // A hosted Skell-Preset would recursively host its own DSP/UI. Reject
    // product-name spelling variants before instantiating external code.
    for(const auto* name:{"Skell-Preset", "SKELLPRESET", "Skell Preset", "Skell_Preset"}) {
        if(!skellpreset::host::isSkellPresetProductName(name)) {
            std::fprintf(stderr,"Recursive host name was not recognized: %s\n",name);
            return 8;
        }
    }
    if(skellpreset::host::isSkellPresetProductName("SkellyTune") ||
       skellpreset::host::isSkellPresetProductName("Skell DeEsser")) {
        std::fprintf(stderr,"Unrelated Skell products must remain hostable\n");
        return 9;
    }
    // The nested effect must see accurate tempo, transport and chunk position.
    juce::AudioPlayHead::PositionInfo position;
    position.setBpm(96.);
    position.setPpqPosition(12.);
    position.setTimeInSamples(std::int64_t{48000});
    position.setTimeInSeconds(1.);
    position.setIsPlaying(true);
    skellpreset::host::HostedTransport transport;
    transport.update(position,240,48000.);
    const auto observed=transport.getPosition();
    if(!observed || !observed->getIsPlaying()
       || observed->getBpm()!=position.getBpm()
       || observed->getTimeInSamples()!=juce::Optional<std::int64_t>{48240}
       || !observed->getTimeInSeconds()
       || std::abs(*observed->getTimeInSeconds()-1.005)>1.e-9
       || !observed->getPpqPosition()
       || std::abs(*observed->getPpqPosition()-12.008)>1.e-9) {
        std::fprintf(stderr,"Hosted transport BPM, playing or chunk offset wrong\n");
        return 10;
    }
    transport.update({},0,48000.);
    if(transport.getPosition()) {
        std::fprintf(stderr,"Missing DAW transport must remain unavailable\n");
        return 11;
    }

    // Index only directory names. A nested .vst3 is an opaque bundle,
    // not a folder to recurse through, and duplicate roots are harmless.
    const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("skell-vst3-index-"+juce::Uuid().toString());
    const auto nested=root.getChildFile("FX").getChildFile("FabFilter Example.vst3");
    const auto other=root.getChildFile("Adlib Example.vst3");
    const auto hidden=nested.getChildFile("DoNotDiscover.vst3");
    const auto prepared=root.createDirectory().wasOk()
        && nested.createDirectory().wasOk()
        && other.createDirectory().wasOk()
        && hidden.createDirectory().wasOk();
    if(!prepared) {
        std::fprintf(stderr,"Could not create VST3 discovery fixture\n");return 12;
    }
    juce::Array<juce::File> roots;
    roots.add(root);roots.add(root);
    skellpreset::host::InstalledVST3Index index;
    index.start(roots);
    for(int pass=0;pass<100 && !index.finished();++pass)index.step(1);
    const auto found=index.entries();
    const bool valid=index.finished() && !index.truncated() && found.size()==2
        && found[0].name=="Adlib Example"
        && found[1].name=="FabFilter Example"
        && index.filter("fabfilter").size()==1
        && index.filter("ADLIB").size()==1
        && index.filter("not-present").empty()
        && index.filter("DoNotDiscover").empty();
    root.deleteRecursively();
    if(!valid){
        std::fprintf(stderr,"Installed VST3 bundle discovery/search regression\n");
        return 13;
    }

    skellpreset::host::HostedVST3 host;
    const juce::File fixture(juce::String::fromUTF8(argv[1]));
    using Host=skellpreset::host::HostedVST3;
    // The real public scan/load entry points must reject unsafe names before
    // attempting to open a DLL, even when the saved path no longer exists.
    // Normal effects must remain eligible for the actual fixture load below.
    for(const auto* name:{"FloopHole.vst3","Floop-Hole.vst3","FLOOP_HOLE.vst3","Skell Preset.vst3"}) {
        const auto path=fixture.getSiblingFile(name);
        const auto safety=skellpreset::host::nestedHostSafety(path.getFileNameWithoutExtension());
        std::vector<Host::EffectChoice> blocked;
        const auto scan=Host::inspectEffects(path,blocked);
        const auto load=host.load(0,path,48000.,512);
        if(safety.wasOk() || scan.getErrorMessage()!=safety.getErrorMessage()
           || load.getErrorMessage()!=safety.getErrorMessage() || !blocked.empty() || host.get(0)) {
            std::fprintf(stderr,"Unsafe nested bundle preflight failed: %s\n",name);
            return 21;
        }
    }
    if(skellpreset::host::nestedHostSafety("SkellyTune").failed() ||
       skellpreset::host::nestedHostSafety("Owned fixture").failed())return 22;
    juce::OwnedArray<juce::PluginDescription> catalog;
    for(int i=0;i<3;++i){
        auto* d=catalog.add(new juce::PluginDescription());
        d->name="Owned fixture "+juce::String(i);d->fileOrIdentifier=fixture.getFullPathName();
        d->pluginFormatName="VST3";d->uniqueId=100+i;d->isInstrument=i==0;
    }
    if(Host::chooseEffect(catalog,{})!=catalog[1] ||
       Host::chooseEffect(catalog,Host::classKey(*catalog[2]))!=catalog[2] ||
       Host::chooseEffect(catalog,Host::classKey(*catalog[0]))!=nullptr ||
       Host::chooseEffect(catalog,"unavailable")!=nullptr)return 18;
    if(Host::chooseEffect(catalog,Host::portableClassKey(*catalog[2]))!=catalog[2])return 36;
    std::vector<Host::EffectChoice> choices;
    if(Host::inspectEffects(fixture,choices).failed() || choices.size()!=1)return 19;
    // An unusable cached description must not suppress exact-class discovery.
    auto stale=choices[0].description;stale.fileOrIdentifier="invalid-cache-path";
    const auto loaded=host.load(0,fixture,48000.,512,choices[0].identifier,&stale);
    if(loaded.failed()) {
        std::fprintf(stderr,"Host instantiate failed: %s\n",
            loaded.getErrorMessage().toRawUTF8());
        return 3;
    }
    auto* plugin=host.get(0);
    if(!plugin || host.getLatency(0)!=0 || plugin->getTotalNumInputChannels()!=2 ||
       plugin->getTotalNumOutputChannels()!=2 || plugin->getBusCount(true)!=2 ||
       plugin->getBus(true,1)->isEnabled() || host.getIdentifier(0)!=choices[0].identifier) {
        std::fprintf(stderr,"Fixture not loaded or wrong latency\n");return 4;
    }
    juce::AudioBuffer<float> audio(2,512);
    for(int ch=0;ch<2;++ch)
        for(int n=0;n<512;++n)
            audio.setSample(ch,n,.25f*std::sin(.02f*(float)n));
    juce::MidiBuffer midi;
    host.updateTransport(position,240,48000.);
    plugin->processBlock(audio,midi);
    double maxError=0.;
    for(int ch=0;ch<2;++ch)
        for(int n=0;n<512;++n) {
            const double ideal=.0625*std::sin(.02*(double)n);
            const double value=audio.getSample(ch,n);
            if(!std::isfinite(value))return 5;
            maxError=std::max(maxError,std::abs(value-ideal));
        }
    if(maxError>1.e-5) {
        std::fprintf(stderr,"Hosted audio error %g\n",maxError);return 6;
    }
    if(host.getState(0).isEmpty()) {
        std::fprintf(stderr,"Hosted plug-in state was not captured\n");return 7;
    }
    // Project recall must publish a fresh, restored instance while an earlier
    // audio callback can still safely retain the original instance.
    const auto projectState=host.getState(0);
    {
        Host::AudioReadScope held(host);
        if(host.load(0,fixture,48000.,512,choices[0].identifier,nullptr,nullptr,&projectState).failed()
           ||host.get(0)==plugin||held.get(0)!=plugin)return 27;
    }
    plugin=host.get(0);
    // Exercise the exact JUCE SDK preset loader used by FL wrapper imports.
    struct ReadPreset final : juce::ExtensionsVisitor {
        juce::MemoryBlock preset;
        void visitVST3Client(const VST3Client& client) override { preset=client.getPreset(); }
    } saved;
    plugin->getExtensions(saved);
    if(saved.preset.getSize()<48)return 23;
    if(!skellpreset::hostedPreset::validBytes(saved.preset)||host.getPortableIdentifier(0)!=Host::portableClassKey(choices[0].description))return 37;
    auto mismatched=saved.preset;
    auto* id=static_cast<char*>(mismatched.getData())+8;
    *id=*id=='0'?'1':'0';
    if(host.load(0,fixture,48000.,512,choices[0].identifier,nullptr,&mismatched).wasOk() ||
       host.get(0)!=plugin)return 24;
    if(host.load(0,fixture,48000.,512,host.getPortableIdentifier(0),nullptr,&mismatched).wasOk()||host.get(0)!=plugin)return 38;
    if(host.load(0,fixture,48000.,512,choices[0].identifier,nullptr,&saved.preset).failed() ||
       host.get(0)==plugin)return 25;
    plugin=host.get(0);
    for(int ch=0;ch<2;++ch)for(int n=0;n<512;++n)audio.setSample(ch,n,.25f*std::sin(.02f*float(n)));
    plugin->processBlock(audio,midi);
    for(int ch=0;ch<2;++ch)for(int n=0;n<512;++n)
        if(std::abs(audio.getSample(ch,n)-.0625f*std::sin(.02f*float(n)))>1.e-5f)return 26;
    // A replacement must not invalidate an already-running audio callback.
    {
        skellpreset::host::HostedVST3::AudioReadScope held(host);
        if(held.get(0)!=plugin || host.load(0,fixture,48000.,512).failed() ||
           host.get(0)==plugin || held.get(0)!=plugin || host.retainedCountForTest(0)!=2)return 14;
        audio.clear();held.get(0)->processBlock(audio,midi);
    }
    host.pollLatencies();
    if(host.retainedCountForTest(0)!=1)return 15;
    // Exceed the former eight-replacements-per-session limit without leaks.
    for(int i=0;i<12;++i) {
        if(host.load(0,fixture,48000.,512).failed())return 16;
        host.pollLatencies();
        if(host.retainedCountForTest(0)!=1)return 17;
    }
    host.release();host.prepare(44100.,256);host.release();
    {
        skellpreset::host::HostedVST3 budgeted;
        if(budgeted.load(0,fixture,48000.,512).failed()||budgeted.load(1,fixture,48000.,512).failed())return 31;
        budgeted.get(0)->setLatencySamples(40000);budgeted.get(1)->setLatencySamples(40000);
        budgeted.pollLatencies();
        {
            skellpreset::host::HostedVST3::AudioReadScope read(budgeted);
            if(!read.get(0)||read.getLatency(0)!=40000||read.get(1)||read.getLatency(1)!=0||budgeted.latencySupported(1))return 32;
        }
        budgeted.get(1)->setLatencySamples(8000);budgeted.pollLatencies();
        {
            skellpreset::host::HostedVST3::AudioReadScope read(budgeted);
            if(!read.get(1)||read.getLatency(1)!=8000||!budgeted.latencySupported(1))return 33;
        }
        budgeted.pollLatencies(40000);
        if(budgeted.latencySupported(1)||budgeted.getLatency(1)!=0)return 34;
        budgeted.pollLatencies();
        if(!budgeted.latencySupported(1)||budgeted.latencyTotal()!=48000)return 35;
    }
    {
        auto rack=std::make_unique<SkellPresetAudioProcessor>();rack->prepareToPlay(48000.,512);
        auto gain=[](SkellPresetAudioProcessor& p,int slot)->juce::AudioProcessorParameter*{
            if(auto* insert=p.hostedVST3InstanceForUI(slot))for(auto* parameter:insert->getParameters())if(parameter->getName(32)=="Gain")return parameter;
            return nullptr;
        };
        if(rack->loadHostedVST3(0,fixture).failed()||rack->loadHostedVST3(1,fixture).failed())return 39;
        auto* a=gain(*rack,0);auto* b=gain(*rack,1);if(!a||!b)return 40;
        a->setValueNotifyingHost(.2f);b->setValueNotifyingHost(.8f);
        const auto file=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("hosted-rack-"+juce::Uuid().toString()+".skellpreset");
        if(rack->exportPreset(file).failed())return 41;
        auto restored=std::make_unique<SkellPresetAudioProcessor>();restored->prepareToPlay(48000.,512);
        const auto imported=restored->importPreset(file);file.deleteFile();
        if(imported.failed()||restored->hasHostedVST3(0)||restored->hasHostedVST3(1))return 42;
        // Fixture is deliberately outside installed roots: relink the local
        // trusted bundle, retaining two independently captured vendor states.
        if(restored->loadHostedVST3(0,fixture).failed()||restored->loadHostedVST3(1,fixture).failed())return 43;
        a=gain(*restored,0);b=gain(*restored,1);
        if(!a||!b||std::abs(a->getValue()-.2f)>1.e-6f||std::abs(b->getValue()-.8f)>1.e-6f)return 44;
        skellpreset::package::Document missing;
        if(restored->makePresetDocument(missing).failed())return 47;
        missing.slots[0].hostClass="vst3-class:deadbeef:Unavailable class";
        const auto replaceFile=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("replace-missing-"+juce::Uuid().toString()+".skellpreset");
        if(skellpreset::package::write(replaceFile,missing).failed()||restored->importPreset(replaceFile).failed())return 48;
        replaceFile.deleteFile();
        // Relink must never overwrite a missing class with an unrelated one.
        // Keep its opaque vendor state until the user explicitly clears it.
        if(restored->loadHostedVST3(0,fixture,choices[0].identifier,&choices[0].description).wasOk()
           ||restored->hasHostedVST3(0))return 49;
        skellpreset::package::Document retained;
        if(restored->makePresetDocument(retained).failed()
           ||retained.slots[0].hostClass!=missing.slots[0].hostClass
           ||retained.slots[0].hostState!=missing.slots[0].hostState
           ||retained.slots[0].hostBundle!=missing.slots[0].hostBundle
           ||retained.slots[0].wet!=missing.slots[0].wet
           ||retained.slots[0].enabled!=missing.slots[0].enabled)return 49;
        restored->setSlotType(0,SkellPresetAudioProcessor::Empty);
        if(restored->loadHostedVST3(0,fixture,choices[0].identifier,&choices[0].description).failed())return 49;
        a=gain(*restored,0);if(!a||std::abs(a->getValue()-.5f)>1.e-6f)return 50;
        skellpreset::package::Document blank;blank.slots[0].type=12;blank.slots[0].enabled=true;
        const auto emptyFile=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("blank-hosted-"+juce::Uuid().toString()+".skellpreset");
        if(skellpreset::package::write(emptyFile,blank).failed()||restored->importPreset(emptyFile).failed())return 45;
        emptyFile.deleteFile();
        if(restored->hasHostedVST3(0)||restored->hasHostedVST3(1))return 46;
        restored->releaseResources();rack->releaseResources();
        std::puts("PASS two distinct VST3 preset states, missing-plugin relink, and empty-placeholder isolation");
    }
    {
        // No editor and no editor-timer/manual refresh call. The processor
        // timer must pick up a nested instance's changed latency itself.
        auto rack=std::make_unique<SkellPresetAudioProcessor>();
        rack->prepareToPlay(48000.,512);
        if(rack->loadHostedVST3(0,fixture,choices[0].identifier).failed()||rack->getActiveEditor())return 27;
        auto* nestedInstance=rack->hostedVST3InstanceForUI(0);
        if(!nestedInstance)return 28;
        nestedInstance->setLatencySamples(137);
        for(int i=0;i<20&&rack->getLatencySamples()!=137;++i){
            juce::Thread::sleep(25);juce::Timer::callPendingTimersSynchronously();
        }
        if(rack->hostedVST3LatencySamples(0)!=137||rack->getLatencySamples()!=137)return 29;
        nestedInstance->setLatencySamples(0);
        for(int i=0;i<20&&rack->getLatencySamples()!=0;++i){
            juce::Thread::sleep(25);juce::Timer::callPendingTimersSynchronously();
        }
        if(rack->getLatencySamples()!=0)return 30;
        rack->releaseResources();
    }
    std::printf("PASS nested JUCE VST3 load, transport, stereo processing, PDC, state and deferred replacement\n");
    return 0;
}

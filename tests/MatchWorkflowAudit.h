#pragma once
#include "../Source/chain/MatchMixRefinement.h"
#include "../Source/host/InstalledVST3Index.h"
inline int hostedPresetWorkflowAudit(const juce::File& bundle,const juce::File& folder){
    const auto metadata=skellpreset::host::InstalledVST3Index::moduleMetadata("{\"Name\":\"literal ,} /* text */\",// comment\n\"Classes\":[{\"CID\":\"1234\",},],}");
    if(metadata.getProperty("Name",{}).toString()!="literal ,} /* text */")return 11;
    const auto classes=metadata.getProperty("Classes",{});if(!classes.isArray()||classes.getArray()->size()!=1||(*classes.getArray())[0].getProperty("CID",{}).toString()!="1234")return 12;
    if(folder.exists()||folder.createDirectory().failed())return 2;
    auto first=std::make_unique<SkellPresetAudioProcessor>();first->prepareToPlay(48000.,512);
    if(first->loadHostedVST3(0,bundle).failed())return 3;
    auto* instance=first->hostedVST3InstanceForUI(0);if(!instance||instance->getParameters().isEmpty())return 4;
    instance->getParameters()[0]->setValueNotifyingHost(.23f);
    skellpreset::package::Document document;if(first->makePresetDocument(document).failed())return 5;
    const auto bytes=skellpreset::hostedPreset::decode(document.slots[0].hostState);if(!bytes)return 6;
    const auto file=folder.getChildFile("fixture.vstpreset");if(!file.replaceWithData(bytes->getData(),bytes->getSize()))return 7;
    auto second=std::make_unique<SkellPresetAudioProcessor>();second->prepareToPlay(48000.,512);
    const auto imported=second->importPresetFile(file,4);if(imported.failed()){
        std::fprintf(stderr,"VST3 auto resolution: %s\n",imported.getErrorMessage().toRawUTF8());
        skellpreset::host::InstalledVST3Index index;const auto roots=skellpreset::host::InstalledVST3Index::defaultRoots();
        for(const auto& root:roots)std::fprintf(stderr,"Index root: %s exists=%d\n",root.getFullPathName().toRawUTF8(),(int)root.isDirectory());
        index.start(roots);while(!index.finished())index.step(16);std::fprintf(stderr,"Index bundles: %zu\n",index.entries().size());
        for(const auto& entry:index.entries())if(entry.file.getFileName()==bundle.getFileName()){
            const auto info=skellpreset::host::InstalledVST3Index::moduleMetadata(entry.file.getChildFile("Contents/Resources/moduleinfo.json").loadFileAsString());
            std::fprintf(stderr,"Index metadata: %s\n",juce::JSON::toString(info).toRawUTF8());}
        return 8;
    }
    auto* restored=second->hostedVST3InstanceForUI(4);if(!restored||restored->getParameters().isEmpty()||std::abs(restored->getParameters()[0]->getValue()-.23f)>.00001f)return 9;
    auto wrong=*bytes;auto* data=(char*)wrong.getData();data[8]=data[8]=='0'?'1':'0';
    if(second->importHostedPreset(4,wrong,true).wasOk()||!second->hasHostedVST3(4)||std::abs(second->hostedVST3InstanceForUI(4)->getParameters()[0]->getValue()-.23f)>.00001f)return 10;
    // Generic file import intentionally replaces the selected effect. If its
    // different class is unavailable, retain a missing insert and opaque state.
    if(second->importHostedPreset(4,wrong).failed()||second->hasHostedVST3(4)||!second->missingHostedVST3(4))return 11;
    skellpreset::package::Document missing;if(second->makePresetDocument(missing).failed()||missing.slots[4].hostState!=wrong.toBase64Encoding())return 12;
    std::puts("PASS installed VST3 resolution, parameter recall, class-preserving settings import and missing-class replacement");return 0;
}
inline int importedWorkflowAudit(const juce::File& source){
    using namespace skellpreset;
    auto processor=std::make_unique<SkellPresetAudioProcessor>();auto& p=*processor;p.prepareToPlay(48000.,512);
    const auto imported=p.importPresetFile(source,0);if(imported.failed()){std::fprintf(stderr,"Import failed: %s\n",imported.getErrorMessage().toRawUTF8());return 1;}
    package::Document initial;if(p.makePresetDocument(initial).failed())return 2;
    int verified=0;
    for(int type:{54,55,56,57}){
        int slot=-1;for(int i=0;i<16;++i)if(p.slotType(i)==type){slot=i;break;}if(slot<0)return 3;
        auto native=nativeFl::decode(type,p.state.state.getProperty("s"+juce::String(slot+1)+"_nativeFlState").toString());if(!native)return 4;
        const auto expected=nativeFl::controls(*native);p.setSlotOn(slot,false);
        const auto loaded=p.useImportedOriginalFL(slot);if(loaded.failed()){std::fprintf(stderr,"Original conversion: %s\n",loaded.getErrorMessage().toRawUTF8());return 5;}
        const auto deadline=juce::Time::getMillisecondCounterHiRes()+15000.;
        package::Document restored;bool ready=false;
        while(juce::Time::getMillisecondCounterHiRes()<deadline){
            p.refreshHostedLatency();
            if(p.slotType(slot)==58&&p.makePresetDocument(restored).wasOk()){ready=true;break;}
            juce::Thread::sleep(10);
        }
        if(!ready){std::fprintf(stderr,"Original conversion timeout: %s\n",p.originalFLStatus(slot).toRawUTF8());return 6;}
        const package::Slot* original=nullptr;for(const auto& s:restored.slots)if(s.slotId==slot)original=&s;
        if(!original||original->enabled)return 7;
        const auto raw=host::HostedNativeFL::decodePayload(original->originalFLState);if(!raw)return 8;
        const auto* begin=(const std::uint8_t*)raw->getData();native->original.assign(begin,begin+raw->getSize());
        const auto actual=nativeFl::controls(*native);
        for(const auto& control:expected){const auto found=std::find_if(actual.begin(),actual.end(),[&](const auto& c){return c.name==control.name;});
            if(found==actual.end()||found->value!=control.value){std::fprintf(stderr,"Original setting mismatch type=%d control=%s restored_bytes=%zu\n",type,control.name.c_str(),raw->getSize());return 9;}}
        ++verified;std::printf("PASS original conversion type=%d controls=%zu bypass retained\n",type,expected.size());std::fflush(stdout);
    }
    p.releaseResources();std::printf("PASS full mixer import and %d installed original conversions\n",verified);return verified==4?0:10;
}
inline int importedLatencyAudit(const juce::File& source){
    using namespace skellpreset;
    auto p=std::make_unique<SkellPresetAudioProcessor>();p->prepareToPlay(48000.,128);
    if(p->importPresetFile(source,0).failed())return 1;
    const int before=p->getLatencySamples();int changed=0;
    for(int slot=0;slot<16;++slot){const int type=p->slotType(slot);if(type<54||type>56)continue;
        const auto key="s"+juce::String(slot+1)+"_nativeFlState";
        const auto prior=nativeFl::decode(type,p->state.state.getProperty(key).toString());if(!prior)return 2;
        std::string error;const auto engine=nativeFl::prepare(*prior,48000.,512,error);if(!engine)return 3;
        std::printf("NATIVE slot=%d type=%d full_lookahead=%d samples\n",slot+1,type,engine->latency());
        if(p->setNativeFlRecording(slot,true).failed())return 4;
        const auto live=nativeFl::decode(type,p->state.state.getProperty(key).toString());
        if(!live||!live->recording||live->original!=prior->original||live->bank!=prior->bank)return 5;
        auto low=nativeFl::prepare(*live,48000.,512,error);if(!low||low->latency()!=0)return 6;
        ++changed;
    }
    const int after=p->getLatencySamples();package::Document saved;
    if(changed<1||after>=before||p->makePresetDocument(saved).failed())return 7;
    juce::TemporaryFile file(".skellpreset");if(package::write(file.getFile(),saved).failed())return 8;
    package::Document recalled;if(package::read(file.getFile(),recalled).failed())return 9;
    for(const auto& slot:recalled.slots)if(slot.type>=54&&slot.type<=56){const auto state=nativeFl::decode(slot.type,slot.nativeFlState);if(!state||!state->recording)return 10;}
    std::printf("PASS imported native recording mode: rack %d -> %d samples at 48000 Hz, %d effects; source and package recall retained\n",before,after,changed);
    return 0;
}
inline int currentOriginalWorkflowAudit(){
    using namespace skellpreset;
    auto p=std::make_unique<SkellPresetAudioProcessor>();p->prepareToPlay(48000.,128);
    for(int type:{20,49,47,53,34}){
        p->clearRackToEmpty();p->setSlotType(0,type);p->setSlotOn(0,true);
        p->setSlotParam(0,0,.23f);p->setSlotParam(0,1,.41f);p->setSlotParam(0,2,.3f);p->setSlotParam(0,3,.6f);
        package::Document before;if(p->makePresetDocument(before).failed())return 1;
        const auto result=p->useImportedOriginalFL(0);if(result.failed()){std::fprintf(stderr,"Current-settings conversion type=%d: %s\n",type,result.getErrorMessage().toRawUTF8());return 2;}
        const auto deadline=juce::Time::getMillisecondCounterHiRes()+15000.;package::Document after;bool ready=false;
        while(juce::Time::getMillisecondCounterHiRes()<deadline){p->refreshHostedLatency();if(p->slotType(0)==58&&p->makePresetDocument(after).wasOk()){ready=true;break;}juce::Thread::sleep(10);}
        if(!ready)return 3;
        const auto raw=host::HostedNativeFL::decodePayload(after.slots[0].originalFLState);if(!raw)return 4;
        const auto* first=(const std::uint8_t*)raw->getData();flimport::Record record{flimport::label(flimport::effectForModule(type)),{first,first+raw->getSize()},0};
        const auto translated=flimport::translate(record);if(!translated.error.empty())return 5;
        if(type==20){
            studio::Chorus c;c.set(.08f+3.9f*before.slots[0].params[0],1.f+10.f*before.slots[0].params[1],2.f+3.f*before.slots[0].params[2],before.slots[0].params[3]);
            for(int k=0;k<12;++k)if(skell::state::read32(record.payload,4+4*(size_t)k)!=c.raw()[(size_t)k])return 6;
        }else if(type!=34){const int controls=type==49?12:type==47?8:6;
            for(int k=0;k<controls;++k){const auto i=(size_t)k;const auto a=translated.params[i],b=before.slots[0].params[i];
                if(type==47){if(dsp::NativeFlangus::raw(k,a)!=dsp::NativeFlangus::raw(k,b))return 7;}
                else if(type==53){if(dsp::FlCompressor::raw(k,a)!=dsp::FlCompressor::raw(k,b))return 7;}
                else if(juce::roundToInt(a*studio::Chorus::maxima[i])!=juce::roundToInt(b*studio::Chorus::maxima[i]))return 7;
            }
        }
        std::printf("PASS current native settings -> installed original type=%d, no imported FST required\n",type);std::fflush(stdout);
    }
    return 0;
}
inline int matchWorkflowAudit(const juce::File& dryFile,const juce::File& referenceFile,const juce::File& report){
    using namespace skellpreset::liveMatch;
    if(report.exists())return 2;
    auto read=[](const juce::File& file,Audio& audio){
        if(file.getSize()<=0||file.getSize()>128*1024*1024)return false;
        juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if(!reader||reader->numChannels<1||reader->numChannels>2||reader->sampleRate<8000||reader->sampleRate>192000)return false;
        const int n=(int)std::min(reader->lengthInSamples,(juce::int64)(reader->sampleRate*20));juce::AudioBuffer<float> buffer(2,n);
        if(n<reader->sampleRate*6||!reader->read(&buffer,0,n,0,true,true))return false;
        audio.rate=reader->sampleRate;audio.stereo.resize((size_t)n*2);
        for(int i=0;i<n;++i){audio.stereo[(size_t)i*2]=buffer.getSample(0,i);audio.stereo[(size_t)i*2+1]=reader->numChannels==1?buffer.getSample(0,i):buffer.getSample(1,i);}return true;
    };
    Audio dry,reference;if(!read(dryFile,dry)||!read(referenceFile,reference))return 2;
    const auto a=measure(dry,{0,dry.frames()},nullptr,nullptr,true),b=measure(reference,{0,reference.frames()},nullptr,nullptr,true);
    std::fprintf(stderr,"Reference benchmark: uncached source analysis\n");std::fflush(stderr);
    const auto t0=juce::Time::getMillisecondCounterHiRes();const auto before=optimizeReferenceMix(dry,a,reference,b,nullptr,nullptr,false);
    const auto t1=juce::Time::getMillisecondCounterHiRes();
    std::fprintf(stderr,"Reference benchmark: cached source analysis\n");std::fflush(stderr);
    const auto after=optimizeReferenceMix(dry,a,reference,b,nullptr,nullptr,true);const auto t2=juce::Time::getMillisecondCounterHiRes();
    bool same=before.result.valid==after.result.valid&&before.paired==after.paired&&before.result.final==after.result.final&&before.result.holdoutFinal==after.result.holdoutFinal&&before.result.tested==after.result.tested;
    NativeCandidate left(dry.rate,before.result.recipe),right(dry.rate,after.result.recipe);
    for(size_t i=0;i<dry.frames()&&same;++i)same=left.process(dry.stereo[2*i],dry.stereo[2*i+1])==right.process(dry.stereo[2*i],dry.stereo[2*i+1]);
    auto* result=new juce::DynamicObject;result->setProperty("uncached_ms",t1-t0);result->setProperty("cached_ms",t2-t1);result->setProperty("exact_scores_and_audio",same);
    result->setProperty("valid",after.result.valid);result->setProperty("paired",after.paired);result->setProperty("candidates",after.result.tested);result->setProperty("rate",dry.rate);result->setProperty("frames",(juce::int64)dry.frames());
    if(!report.replaceWithText(juce::JSON::toString(juce::var(result))))return 2;
    return same?0:1;
}

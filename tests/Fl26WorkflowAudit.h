#pragma once
#include "NativeWindowCapture.h"
#include "../Source/chain/FlVst3PresetBridge.h"
#include <thread>
#include <cstdlib>
inline int fl26EditorInteractionAudit(const juce::File& file){
    std::atomic<bool> done{false};
    std::atomic<juce::uint32> heartbeat{juce::Time::getMillisecondCounter()};
    struct Watchdog {
        std::atomic<bool>& done;std::thread thread;
        ~Watchdog(){done=true;thread.join();}
    } watchdog{done,std::thread([&]{while(!done){
        if(juce::Time::getMillisecondCounter()-heartbeat.load()>30000){
            std::fprintf(stderr,"FAIL editor heartbeat blocked for 30 seconds\n");std::fflush(stderr);std::_Exit(91);
        }juce::Thread::sleep(20);
    }})};
    auto p=std::make_unique<SkellPresetAudioProcessor>();p->prepareToPlay(48000.,128);
    auto editor=std::make_unique<SkellPresetAudioProcessorEditor>(*p);
    editor->setSize(1168,688);editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    editor->setVisible(true);editor->configureForScreenshot(0,1,false);
    std::puts("EDITOR import begin");std::fflush(stdout);
    const auto imported=p->importPresetFile(file,0);
    if(imported.failed()){std::fprintf(stderr,"EDITOR import: %s\n",imported.getErrorMessage().toRawUTF8());return 1;}
    for(int pass=0;pass<2;++pass)for(int slot:{0,1,2,3,6,7,9,6,2}){
        heartbeat=juce::Time::getMillisecondCounter();
        std::printf("EDITOR select pass=%d slot=%d type=%d begin\n",pass,slot+1,p->slotType(slot));std::fflush(stdout);
        const auto start=juce::Time::getMillisecondCounter();editor->selectRackSlotForScreenshot(slot,0);
        std::printf("EDITOR select slot=%d returned in %u ms\n",slot+1,juce::Time::getMillisecondCounter()-start);std::fflush(stdout);
        int ticks=0;
        if(!pumpNativeAuditUntil([&]{heartbeat=juce::Time::getMillisecondCounter();p->refreshHostedLatency();return ++ticks>=80;},5000))return 2;
       #if JUCE_WINDOWS
        auto window=static_cast<HWND>(editor->getPeer()->getNativeHandle());
        if(!IsWindowEnabled(window)||juce::Component::getCurrentlyModalComponent()!=nullptr){std::fprintf(stderr,"FAIL editor input blocked at slot %d\n",slot+1);return 3;}
       #endif
        bool ping=false;juce::MessageManager::callAsync([&]{ping=true;});
        if(!pumpNativeAuditUntil([&]{return ping;},1000))return 4;
        if(pass==0&&slot==9&&p->slotType(slot)==SkellPresetAudioProcessor::OriginalFLFX){
            auto button=[&](const juce::String& text){juce::Button* found=nullptr;
                auto visit=[&](auto&& self,juce::Component& c)->void{if(auto* b=dynamic_cast<juce::Button*>(&c))if(b->isShowing()&&b->getButtonText()==text)found=b;for(auto* child:c.getChildren())self(self,*child);};visit(visit,*editor);return found;};
            auto* detach=button("DETACH UI");if(!detach)return 5;detach->onClick();
            if(!pumpNativeAuditUntil([&]{return button("REATTACH UI")!=nullptr;}))return 6;
            button("REATTACH UI")->onClick();
            auto attached=[&](auto&& self,juce::Component& c)->bool{if(c.getProperties().getWithDefault("originalEditorAttached",false))return true;for(auto* child:c.getChildren())if(self(self,*child))return true;return false;};
            if(!pumpNativeAuditUntil([&]{return attached(attached,*editor);}))return 7;
            std::puts("PASS original FL detach / reattach in actual rack header");
        }
        std::printf("EDITOR select slot=%d ready elapsed=%u ms\n",slot+1,juce::Time::getMillisecondCounter()-start);std::fflush(stdout);
    }
    editor.reset();std::puts("PASS imported rack editor selection and message/input responsiveness");return 0;
}
inline int fl26WorkflowAudit(const juce::File& file){
    using namespace skellpreset;
    juce::MemoryBlock bytes;if(file.getSize()<1||file.getSize()>32*1024*1024||!file.loadFileAsData(bytes))return 1;
    const auto* first=static_cast<const std::uint8_t*>(bytes.getData());const auto inventory=flimport::inspect({first,first+bytes.getSize()});
    if(!inventory.error.empty()||!inventory.mixerSettingsValid)return 2;
    auto p=std::make_unique<SkellPresetAudioProcessor>();p->prepareToPlay(48000.,128);
    const auto imported=p->importPresetFile(file,0);if(imported.failed()){std::fprintf(stderr,"FL26 import: %s\n",imported.getErrorMessage().toRawUTF8());return 3;}
    auto wait=[&](SkellPresetAudioProcessor& processor){
        const bool ok=pumpNativeAuditUntil([&]{processor.refreshHostedLatency();
            for(const auto& r:inventory.records){const int slot=r.mixerSlot;
                if(processor.slotType(slot)==SkellPresetAudioProcessor::OriginalFLFX&&!processor.originalFLStatus(slot).contains("online"))return false;
                if(processor.slotType(slot)==SkellPresetAudioProcessor::ExternalVST3&&!processor.hasHostedVST3(slot)){
                    const auto bundle=processor.state.state.getProperty("hostBundle"+juce::String(slot+1)).toString();
                    if(host::InstalledVST3Index::resolveInstalledBundle(bundle)!=juce::File{})return false;
                }
            }return true;
        },30000);
        if(!ok)for(const auto& r:inventory.records)std::fprintf(stderr,"FL26 slot %d: %s %s\n",r.mixerSlot+1,processor.originalFLStatus(r.mixerSlot).toRawUTF8(),processor.state.state.getProperty("uiHostError"+juce::String(r.mixerSlot+1)).toString().toRawUTF8());
        return ok;
    };
    if(!wait(*p))return 4;
    package::Document current;if(p->makePresetDocument(current).failed())return 5;
    int available=0,missing=0,original=0;
    std::array<std::vector<float>,16> parameters;
    for(const auto& record:inventory.records){const int slot=record.mixerSlot;const auto& actual=current.slots[(size_t)slot];
        if(p->slotIdAt(slot)!=slot||actual.slotId!=slot||actual.enabled!=inventory.mixerSlots[(size_t)slot].enabled||actual.wet!=inventory.mixerSlots[(size_t)slot].wet)return 6;
        if(record.name=="Fruity Wrapper"){
            const auto candidate=flimport::makeVst3PresetCandidate(record);if(!candidate.error.empty())return 7;
            const juce::MemoryBlock preset(candidate.bytes.data(),candidate.bytes.size());
            if(actual.hostClass!=hostedPreset::fullClassKey(preset))return 8;
            if(auto* instance=p->hostedVST3InstanceForUI(slot)){
                for(auto* parameter:instance->getParameters())parameters[(size_t)slot].push_back(parameter->getValue());++available;
            }else {if(!p->missingHostedVST3(slot)||actual.hostState!=preset.toBase64Encoding())return 9;++missing;}
        }else if(actual.type==SkellPresetAudioProcessor::OriginalFLFX){
            const auto restored=host::HostedNativeFL::decodePayload(actual.originalFLState);if(!restored)return 10;
            if(record.name=="Fruity Parametric EQ 2"){
                const auto* data=static_cast<const std::uint8_t*>(restored->getData());flimport::Bytes raw(data,data+restored->getSize());
                if(raw.size()<148||skell::state::read32(raw,144)!=skell::state::read32(record.payload,144))return 11;
            }
            if(record.name=="Fruity Convolver"&&restored->getSize()<1024*1024)return 12;
            ++original;
        }else if(nativeFl::isType(actual.type)){
            const auto restored=nativeFl::decode(actual.type,actual.nativeFlState);if(!restored||restored->original!=record.payload)return 13;
        }else if(record.name=="Fruity Parametric EQ 2"){
            if(actual.type!=SkellPresetAudioProcessor::StudioEQFX||std::abs(actual.eqOutputDb-float(skell::state::read32(record.payload,144))/100.f)>.0001f)return 25;
        }
        std::printf("FL26 slot=%d name=%s enabled=%d wet=%.8f type=%d\n",slot+1,record.name.c_str(),actual.enabled,actual.wet,actual.type);
    }
    // Save a fresh vendor response, not the mailbox's initial imported bytes.
    SkellPresetAudioProcessor::PresetCaptureTicket ticket;
    if(p->beginPresetStateCapture(current,ticket).failed())return 14;
    bool ready=false,failed=false;
    if(!pumpNativeAuditUntil([&]{p->refreshHostedLatency();const auto result=p->pollPresetStateCapture(ticket,current,ready);if(result.failed()){std::fprintf(stderr,"FL26 state capture: %s\n",result.getErrorMessage().toRawUTF8());failed=true;}return ready||failed;},30000)||failed||!ready)return 15;
    juce::TemporaryFile saved(".skellpreset");if(package::write(saved.getFile(),current).failed())return 16;
    auto clone=std::make_unique<SkellPresetAudioProcessor>();clone->prepareToPlay(48000.,128);
    if(clone->importPreset(saved.getFile()).failed()||!wait(*clone))return 17;
    package::Document recalled;if(clone->makePresetDocument(recalled).failed())return 18;
    for(const auto& record:inventory.records){const auto slot=(size_t)record.mixerSlot;const auto& a=current.slots[slot];const auto& b=recalled.slots[slot];
        if(a.type!=b.type||a.enabled!=b.enabled||a.wet!=b.wet||a.slotId!=b.slotId||a.hostClass!=b.hostClass||a.eqOutputDb!=b.eqOutputDb)return 19;
        if(a.type==SkellPresetAudioProcessor::OriginalFLFX&&a.originalFLState!=b.originalFLState)return 20;
        if(a.type==SkellPresetAudioProcessor::ExternalVST3){
            if(auto* instance=clone->hostedVST3InstanceForUI((int)slot)){
                if(instance->getParameters().size()!=(int)parameters[slot].size())return 21;
                for(int k=0;k<instance->getParameters().size();++k)if(std::abs(instance->getParameters()[k]->getValue()-parameters[slot][(size_t)k])>1.e-5f)return 22;
            }else if(a.hostState!=b.hostState)return 23;
        }
    }
    if(inventory.records.size()==10&&current.slots[4].hostBundle==current.slots[5].hostBundle&&current.slots[4].hostClass==current.slots[5].hostClass)return 24;
    std::printf("PASS FL26 complete import/recall: records=%zu available_VST3=%d missing_preserved=%d original_FL=%d; exact order, bypass, wet and vendor-state recall\n",inventory.records.size(),available,missing,original);
    return 0;
}
inline int fl26NativeReturnAudit(const juce::File& file){
    using namespace skellpreset;
    auto p=std::make_unique<SkellPresetAudioProcessor>();p->prepareToPlay(48000.,128);
    if(p->importPresetFile(file,0).failed())return 1;
    for(int slot:{1,3,6}){
        p->setSlotOn(slot,false);
        p->state.getParameter("s"+juce::String(slot+1)+"_wet")->setValueNotifyingHost(.37f);
        package::Document before;if(p->makePresetDocument(before).failed())return 2;
        const auto gain=before.slots[(size_t)slot].eqOutputDb;
        if(p->useImportedOriginalFL(slot).failed())return 3;
        if(!pumpNativeAuditUntil([&]{p->refreshHostedLatency();return p->slotType(slot)==SkellPresetAudioProcessor::OriginalFLFX;},15000))return 4;
        host::HostedNativeFL::CaptureTicket ticket;if(p->beginUseNativeFL(slot,ticket).failed())return 5;
        bool ready=false,failed=false;
        if(!pumpNativeAuditUntil([&]{p->refreshHostedLatency();const auto r=p->pollUseNativeFL(slot,ticket,ready);failed=r.failed();return ready||failed;},10000)||failed)return 6;
        package::Document after;if(p->makePresetDocument(after).failed())return 7;
        const auto& a=before.slots[(size_t)slot];const auto& b=after.slots[(size_t)slot];
        if(a.type!=b.type||a.enabled!=b.enabled||a.wet!=b.wet||std::abs(gain-b.eqOutputDb)>.0001f)return 8;
        if(nativeFl::isType(b.type)){
            const auto x=nativeFl::decode(a.type,a.nativeFlState),y=nativeFl::decode(b.type,b.nativeFlState);
            if(!x||!y||x->original!=y->original||x->bank!=y->bank)return 9;
        }
        std::printf("PASS native -> original -> native slot=%d type=%d fresh state, bypass, wet and EQ gain retained\n",slot+1,b.type);std::fflush(stdout);
    }
    // A single unsupported-native effect should fall back to its installed
    // original rather than being rejected by the native identity chooser.
    juce::MemoryBlock source;if(!file.loadFileAsData(source))return 10;
    const auto* data=(const std::uint8_t*)source.getData();const auto inventory=flimport::inspect({data,data+source.getSize()});
    for(const auto& record:inventory.records)if(record.name=="Fruity Convolver"){
        flimport::Bytes fst{'F','L','h','d',6,0,0,0,0x30,0,0,0,0,0,'F','L','d','t',0,0,0,0};
        const auto event=[&](int id,const flimport::Bytes& payload){fst.push_back((std::uint8_t)id);size_t count=payload.size();while(count>=128){fst.push_back((std::uint8_t)((count&127)|128));count>>=7;}fst.push_back((std::uint8_t)count);fst.insert(fst.end(),payload.begin(),payload.end());};
        flimport::Bytes name(record.name.begin(),record.name.end());name.push_back(0);event(201,name);event(213,record.payload);
        const auto length=(std::uint32_t)(fst.size()-22);for(int i=0;i<4;++i)fst[18+(size_t)i]=(std::uint8_t)(length>>(8*i));
        juce::TemporaryFile single(".fst");if(!single.getFile().replaceWithData(fst.data(),fst.size()))return 11;
        const auto loaded=p->importPresetFile(single.getFile(),4);
        if(loaded.failed()){std::fprintf(stderr,"Single Convolver import: %s\n",loaded.getErrorMessage().toRawUTF8());return 12;}
        if(!pumpNativeAuditUntil([&]{p->refreshHostedLatency();return p->slotType(4)==SkellPresetAudioProcessor::OriginalFLFX;},15000))return 13;
        std::puts("PASS single Convolver FST falls back to installed original");
    }
    if(auto* instance=p->hostedVST3InstanceForUI(0)){
        package::Document saved;if(p->makePresetDocument(saved).failed())return 14;
        const auto preset=hostedPreset::decode(saved.slots[0].hostState);if(!preset)return 15;
        juce::String indexedName;const bool metadataResolved=host::InstalledVST3Index::resolvePreset(*preset,indexedName)!=juce::File{};
        std::vector<float> parameters;for(auto* parameter:instance->getParameters())parameters.push_back(parameter->getValue());
        const auto imported=p->importHostedPreset(0,*preset);
        if(imported.failed()||!p->hasHostedVST3(0)){std::fprintf(stderr,"Loaded-class preset import: %s\n",imported.getErrorMessage().toRawUTF8());return 16;}
        auto* restored=p->hostedVST3InstanceForUI(0);if(restored->getParameters().size()!=(int)parameters.size())return 17;
        for(int i=0;i<(int)parameters.size();++i)if(std::abs(restored->getParameters()[i]->getValue()-parameters[(size_t)i])>1.e-5f)return 18;
        std::printf("PASS generic VST3 preset import retains matching loaded class/state; module_metadata_resolved=%d\n",metadataResolved);
    }
    return 0;
}

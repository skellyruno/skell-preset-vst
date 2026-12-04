#pragma once
#include "NativeWindowCapture.h"
#include "../Source/chain/FlVst3PresetBridge.h"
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
        if(a.type!=b.type||a.enabled!=b.enabled||a.wet!=b.wet||a.slotId!=b.slotId||a.hostClass!=b.hostClass)return 19;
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

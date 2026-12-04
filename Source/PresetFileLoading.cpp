#include "PluginProcessor.h"
#include "chain/FlVst3PresetBridge.h"
#include "host/InstalledVST3Index.h"
#include "host/InstalledFlBank.h"
#include "chain/NativeDelaySerialization.h"
#include "chain/FlMixerArchive.h"

namespace {
juce::String slotPrefix(int slot){return "s"+juce::String(slot+1)+"_";}
juce::Result presetClass(const juce::MemoryBlock& preset,juce::File& file,juce::String& identity,const juce::String& hint={}){
    if(!skellpreset::hostedPreset::validBytes(preset))return juce::Result::fail("Invalid VST3 preset envelope.");
    juce::String name;file=skellpreset::host::InstalledVST3Index::resolvePreset(preset,name);
    if(file==juce::File{}&&skellpreset::hostedPreset::validBundle(hint))file=skellpreset::host::InstalledVST3Index::resolveInstalledBundle(hint);
    if(file==juce::File{})return juce::Result::fail("The preset's exact VST3 class was not found in installed module metadata. Load its installed VST3 into this slot and import again.");
    std::vector<skellpreset::host::HostedVST3::EffectChoice> choices;
    const auto scanned=skellpreset::host::HostedVST3::inspectEffects(file,choices);if(scanned.failed())return scanned;
    const auto full=skellpreset::hostedPreset::fullClassKey(preset);
    for(const auto& choice:choices)if(skellpreset::host::HostedVST3::matchesClass(choice.description,full)){
        if(identity.isNotEmpty())return juce::Result::fail("Ambiguous installed VST3 class; choose the effect explicitly.");
        identity=full;
    }
    return identity.isEmpty()?juce::Result::fail("Installed VST3 class unavailable."):juce::Result::ok();
}
juce::String wrapperBundle(const skellpreset::flimport::Record& record){
    if(const auto info=skellpreset::flimport::wrapperInfo(record))return juce::String(info->path).replaceCharacter('\\','/').fromLastOccurrenceOf("/",false,false);
    return {};
}
juce::String wrapperLabel(const skellpreset::flimport::Record& record){
    if(const auto info=skellpreset::flimport::wrapperInfo(record)){
        auto label=juce::String(info->name);
        if(label.containsIgnoreCase("WaveShell")&&!info->identity.empty())label+=" / "+juce::String::toHexString(info->identity.data(),static_cast<int>(std::min<size_t>(4,info->identity.size())),0).toUpperCase();
        return label.substring(0,120);
    }
    return "VST3 effect";
}
void fillHostedSlot(skellpreset::package::Slot& slot,const juce::MemoryBlock& preset,const juce::String& hint,const juce::String& label){
    juce::File bundle;juce::String identity;(void)presetClass(preset,bundle,identity,hint);
    slot.type=SkellPresetAudioProcessor::ExternalVST3;
    slot.hostBundle=bundle!=juce::File{}?bundle.getFileName():skellpreset::hostedPreset::validBundle(hint)?hint:"Unresolved-"+skellpreset::hostedPreset::fullClassKey(preset).getLastCharacters(8)+".vst3";
    slot.hostClass=skellpreset::hostedPreset::fullClassKey(preset);slot.hostState=preset.toBase64Encoding();slot.hostLabel=label.substring(0,120);
}
}
juce::String SkellPresetAudioProcessor::originalSelectionStamp(int slot)const{
    const auto prefix=slotPrefix(slot);juce::MemoryOutputStream stream;
    for(auto* p:getParameters())if(auto* id=dynamic_cast<juce::AudioProcessorParameterWithID*>(p))if(id->paramID.startsWith(prefix))stream.writeFloat(p->getValue());
    for(int i=0;i<state.state.getNumProperties();++i){const auto key=state.state.getPropertyName(i);if(key.toString().startsWith(prefix)){stream.writeString(key.toString());stream.writeString(state.state.getProperty(key).toString());}}
    return juce::SHA256(stream.getData(),stream.getDataSize()).toHexString();
}
juce::Result SkellPresetAudioProcessor::importHostedPreset(int slot,const juce::MemoryBlock& preset,bool preserveClass,const juce::String& bundleHint,const juce::String& labelHint){
    if(slot<0||slot>=slotCount||!skellpreset::hostedPreset::validBytes(preset))return juce::Result::fail("Invalid VST3 preset.");
    auto path=hosted.getFile(slot);auto identity=hosted.getIdentifier(slot);
    juce::File resolved;juce::String resolvedIdentity;
    const auto found=preserveClass?juce::Result::fail("Load the matching VST3 first."):presetClass(preset,resolved,resolvedIdentity,bundleHint);
    if(found.wasOk()){path=resolved;identity=resolvedIdentity;}
    bool matchesLoaded=false;
    if(!preserveClass&&found.failed()&&slotType(slot)==ExternalVST3&&path!=juce::File{})if(auto* instance=hosted.get(slot)){
        // Some installed bundles have no moduleinfo.json. A matching instance
        // already loaded by the user supplies a trusted class/path hint.
        juce::PluginDescription description;instance->fillInPluginDescription(description);
        const auto full=skellpreset::hostedPreset::fullClassKey(preset);
        matchesLoaded=skellpreset::host::HostedVST3::matchesClass(description,full);
        if(matchesLoaded)identity=full; // restoration still checks the full FUID
    }
    const bool wasEmpty=slotType(slot)==Empty;
    if(found.failed()&&!matchesLoaded&&(!preserveClass||slotType(slot)!=ExternalVST3||path==juce::File{})){
        if(preserveClass)return found;
        skellpreset::package::Slot saved;fillHostedSlot(saved,preset,bundleHint,labelHint);
        hostedEditorWindows[(size_t)slot].reset();hosted.detach(slot);
        setSlotType(slot,ExternalVST3);if(wasEmpty)setSlotOn(slot,true);
        const auto key=juce::String(slot+1);state.state.setProperty("hostBundle"+key,saved.hostBundle,nullptr);
        state.state.setProperty("hostPortableClass"+key,saved.hostClass,nullptr);state.state.setProperty("hostPreset"+key,saved.hostState,nullptr);state.state.setProperty("hostLabel"+key,saved.hostLabel,nullptr);
        state.state.removeProperty("hostPath"+key,nullptr);state.state.removeProperty("hostClass"+key,nullptr);state.state.removeProperty("hostState"+key,nullptr);
        state.state.setProperty("uiHostError"+key,"The saved VST3 is unavailable. Its settings are retained for relinking.",nullptr);
        updateHostLatency();return juce::Result::ok();
    }
    const auto result=hosted.load(slot,path,rate,hostChunkCapacity,identity,nullptr,&preset,nullptr,hostingLatencyBudget());
    if(result.failed())return result;
    hostedEditorWindows[(size_t)slot].reset();setSlotType(slot,ExternalVST3);if(wasEmpty)setSlotOn(slot,true);
    const auto key=juce::String(slot+1);
    state.state.setProperty("hostPath"+key,path.getFullPathName(),nullptr);
    state.state.setProperty("hostClass"+key,hosted.getIdentifier(slot),nullptr);
    state.state.setProperty("hostLabel"+key,labelHint.substring(0,120),nullptr);
    for(const auto* field:{"hostState","hostBundle","hostPortableClass","hostPreset"})state.state.removeProperty(juce::String(field)+key,nullptr);
    updateHostLatency();return juce::Result::ok();
}
juce::Result SkellPresetAudioProcessor::importOriginalFlPreset(int slot,const juce::File& file){
    if(slot<0||slot>=slotCount||slotType(slot)!=OriginalFLFX)return juce::Result::fail("Load an original FL effect first.");
    if(!file.hasFileExtension("fst")||!file.existsAsFile()||file.getSize()<1||file.getSize()>32*1024*1024)return juce::Result::fail("Choose a valid effect FST.");
    juce::MemoryBlock data;if(!file.loadFileAsData(data))return juce::Result::fail("Could not read effect preset.");
    const auto* p=(const std::uint8_t*)data.getData();const auto inv=skellpreset::flimport::inspect({p,p+data.getSize()});
    if(!inv.error.empty()||inv.mixer||inv.records.size()!=1)return juce::Result::fail("Choose a single effect FST.");
    const auto& record=inv.records.front();const auto id=state.state.getProperty(slotPrefix(slot)+"originalFLId").toString();
    if(!record.name.empty()&&juce::String(record.name)!=id)return juce::Result::fail("This preset belongs to a different FL effect.");
    if(record.payload.empty()||record.payload.size()>skellpreset::isolated::maxStateBytes)return juce::Result::fail("Invalid original FL state.");
    for(const auto& effect:skellpreset::nativecatalog::installedEffects())if(skellpreset::nativecatalog::displayPath(effect.name)==id)
        return loadOriginalFL(slot,effect,juce::MemoryBlock(record.payload.data(),record.payload.size()).toBase64Encoding());
    return juce::Result::fail("This original effect is no longer installed.");
}
bool SkellPresetAudioProcessor::hasNativeFLEquivalent(int slot)const{
    if(slot<0||slot>=slotCount||slotType(slot)!=OriginalFLFX)return false;
    return skellpreset::flimport::namedEffect(state.state.getProperty(slotPrefix(slot)+"originalFLId").toString().toStdString())!=skellpreset::flimport::Effect::unknown;
}
juce::Result SkellPresetAudioProcessor::beginUseNativeFL(int slot,skellpreset::host::HostedNativeFL::CaptureTicket& ticket){
    if(!hasNativeFLEquivalent(slot))return juce::Result::fail("This original effect has no Skell equivalent.");
    std::array<skellpreset::host::OriginalFLState,slotCount> wanted{};wanted[(size_t)slot]=originalFL.saved(slot);
    if(wanted[(size_t)slot].identity.isEmpty())return juce::Result::fail("Wait for the original effect to finish loading.");
    return originalFL.beginStateCapture(wanted,ticket);
}
juce::Result SkellPresetAudioProcessor::pollUseNativeFL(int slot,const skellpreset::host::HostedNativeFL::CaptureTicket& ticket,bool& ready){
    ready=false;if(!hasNativeFLEquivalent(slot))return juce::Result::fail("The selected original effect changed.");
    std::array<skellpreset::host::OriginalFLState,slotCount> fresh{};
    const auto captured=originalFL.pollStateCapture(ticket,fresh,ready);if(captured.failed()||!ready)return captured;
    const auto& saved=fresh[(size_t)slot];
    if(saved.identity!=state.state.getProperty(slotPrefix(slot)+"originalFLId").toString())return juce::Result::fail("The original effect changed. Its state was retained.");
    const auto bytes=skellpreset::host::HostedNativeFL::decodePayload(saved.payload);if(!bytes)return juce::Result::fail("Invalid original effect state.");
    const auto* data=static_cast<const std::uint8_t*>(bytes->getData());skellpreset::flimport::Record record;
    record.name=saved.identity.toStdString();record.payload.assign(data,data+bytes->getSize());
    const auto settings=skellpreset::flimport::translate(record,skellpreset::flimport::namedEffect(record.name),skellpreset::flimport::installedSoundgoodizerBank);
    return importFlEffect(slot,settings,true);
}
juce::Result SkellPresetAudioProcessor::useImportedOriginalFL(int slot){
    if(slot<0||slot>=slotCount)return juce::Result::fail("Invalid effect slot.");
    const auto effect=skellpreset::flimport::effectForModule(slotType(slot));
    if(effect==skellpreset::flimport::Effect::unknown)return juce::Result::fail("This effect has no imported FL original.");
    std::vector<std::uint8_t> bytes;
    if(auto nativeState=skellpreset::nativeFl::decode(slotType(slot),state.state.getProperty(slotPrefix(slot)+"nativeFlState").toString()))bytes=nativeState->original;
    else if(auto delayState=skellpreset::nativeDelay::decode(slotType(slot),nativeDelayStateForUI(slot)))bytes=delayState->bytes;
    else if(effect==skellpreset::flimport::Effect::chorus){
        using C=skellpreset::studio::Chorus;C::Values values{};
        if(slotType(slot)==NativeChorusFX){for(int k=0;k<C::parameterCount;++k)values[(size_t)k]=juce::roundToInt(rawSlots[(size_t)slot].chorusRaw[(size_t)k]->load()*C::maxima[(size_t)k]);}
        else {C controls;controls.set(.08f+3.9f*getSlotParam(slot,0),1.f+10.f*getSlotParam(slot,1),2.f+3.f*getSlotParam(slot,2),getSlotParam(slot,3));values=controls.raw();}
        bytes.resize(52);skell::state::put32(bytes,0,1);for(int k=0;k<C::parameterCount;++k)skell::state::put32(bytes,4+4*(size_t)k,values[(size_t)k]);
    }else if(effect==skellpreset::flimport::Effect::flangus){
        skellpreset::dsp::NativeFlangus::State values{};
        for(int k=0;k<8;++k)values[(size_t)k]=skellpreset::dsp::NativeFlangus::raw(k,(usesPreciseFlangus(slot)?rawSlots[(size_t)slot].flangusRaw[(size_t)k]:rawSlots[(size_t)slot].p[(size_t)k])->load());
        const auto encoded=skell::private_research::FlangusAdapter::encodeState(values);bytes.assign(encoded.begin(),encoded.end());
    }else if(effect==skellpreset::flimport::Effect::compressor){
        bytes.resize(36);skell::state::put32(bytes,0,3);
        for(int k=0;k<6;++k)skell::state::put32(bytes,4+4*(size_t)k,skellpreset::dsp::FlCompressor::raw(k,rawSlots[(size_t)slot].nativeCompRaw[(size_t)k]->load()));
        skell::state::put32(bytes,28,1);skell::state::put32(bytes,32,0);
    }else if(effect==skellpreset::flimport::Effect::eq2){
        const auto& raw=rawSlots[(size_t)slot];
        if(raw.studioEqOn[7]->load()>.5f)return juce::Result::fail("The original FL EQ has seven bands. Disable band eight before transferring the current settings.");
        bytes.resize(354);skell::state::put32(bytes,0,8);int mask=0;
        constexpr int kinds[]{6,3,1,5,7,4,2};
        for(int k=0;k<7;++k){const auto i=(size_t)k;const int kind=juce::jlimit(0,6,juce::roundToInt(raw.studioEqKind[i]->load()));
            if(raw.studioEqDynamic[i]->load()>0.f)return juce::Result::fail("Disable dynamic EQ bands before transferring to the original static FL EQ.");
            const int flKind=kinds[kind];const float q=raw.q[i]->load();double width=q;
            if(flKind>=1&&flKind<=4){const double actual=.35*std::pow(12.,(double)q);width=1.-std::cbrt(std::max(0.,(actual*std::sqrt(2.)-.1)/9.9));}
            const auto put=[&](int group,int value){skell::state::put32(bytes,4+4*(i+7*(size_t)group),value);};
            put(0,juce::roundToInt((getSlotParam(slot,k*2+1)-.5f)*3600.f));put(1,juce::roundToInt(getSlotParam(slot,k*2)*65536.f));
            put(2,juce::roundToInt(std::clamp(width,0.,1.)*65536.));put(3,flKind);put(4,juce::jlimit(-3,3,juce::roundToInt(raw.studioEqSlope[i]->load())));
            if(raw.studioEqOn[i]->load()>.5f)mask|=1<<k;
        }
        skell::state::put32(bytes,0x13e,mask);
        skell::state::put32(bytes,144,juce::roundToInt(raw.eqOutputDb->load()*100.f));
    }else if(state.state.getProperty(slotPrefix(slot)+"importedFLName").toString()==skellpreset::flimport::label(effect)){
        juce::MemoryBlock raw;const auto text=state.state.getProperty(slotPrefix(slot)+"importedFLState").toString();
        if(skellpreset::stateEncoding::declaredSize(text.toRawUTF8(),1,4096)&&raw.fromBase64Encoding(text)&&raw.toBase64Encoding()==text){const auto* p=(const std::uint8_t*)raw.getData();bytes.assign(p,p+raw.getSize());}
    }else if(auto source=skellpreset::flimport::decodeMixerArchive(state.state.getProperty("originalFlMixer").toString())){
        const auto inventory=skellpreset::flimport::inspect(*source);
        for(const auto& record:inventory.records)if(record.mixerSlot==slot&&record.name==skellpreset::flimport::label(effect))bytes=record.payload;
    }
    const auto installed=skellpreset::nativecatalog::installedEffects();
    for(auto it=installed.rbegin();it!=installed.rend();++it)if(skellpreset::nativecatalog::displayPath(it->name)==skellpreset::flimport::label(effect))
        return loadOriginalFL(slot,*it,bytes.empty()?juce::String{}:juce::MemoryBlock(bytes.data(),bytes.size()).toBase64Encoding());
    return juce::Result::fail("The original FL plugin is not installed. Add your FL Studio folder in DAW Plugins.");
}
juce::Result SkellPresetAudioProcessor::importPresetFile(const juce::File& file,int target){
    if(target<0||target>=slotCount)return juce::Result::fail("Drop onto a visible effect slot.");
    if(file.hasFileExtension("skellpreset"))return importPreset(file);
    if(file.hasFileExtension("vst3"))return loadHostedVST3(target,file);
    if(!file.existsAsFile()||file.getSize()<=0||file.getSize()>32*1024*1024)return juce::Result::fail("Preset is missing or too large.");
    if(file.hasFileExtension("vstpreset")){
        if(file.getSize()>(juce::int64)skellpreset::hostedPreset::maxBytes)return juce::Result::fail("VST3 preset exceeds the state limit.");
        juce::MemoryBlock bytes;if(!file.loadFileAsData(bytes))return juce::Result::fail("Could not read VST3 preset.");return importHostedPreset(target,bytes);
    }
    if(!file.hasFileExtension("fst"))return juce::Result::fail("Use .skellpreset, .fst, .vstpreset or .vst3 files.");
    juce::MemoryBlock block;if(!file.loadFileAsData(block))return juce::Result::fail("Could not read FL preset.");
    const auto* data=(const std::uint8_t*)block.getData();const auto inv=skellpreset::flimport::inspect({data,data+block.getSize()});
    if(!inv.error.empty())return juce::Result::fail(inv.error);
    if(inv.mixer&&!inv.mixerSettingsValid)return juce::Result::fail("Invalid mixer order, bypass or wet metadata. The rack is unchanged.");
    if(!inv.mixer){
        if(inv.records.size()!=1)return juce::Result::fail("Select one unambiguous effect preset.");
        const auto& record=inv.records.front();
        if(record.name=="Fruity Wrapper"){
            const auto candidate=skellpreset::flimport::makeVst3PresetCandidate(record);
            if(!candidate.error.empty())return juce::Result::fail(candidate.error);
            return importHostedPreset(target,juce::MemoryBlock(candidate.bytes.data(),candidate.bytes.size()),false,wrapperBundle(record),wrapperLabel(record));
        }
        const auto wanted=record.name.empty()?skellpreset::flimport::effectForModule(slotType(target)):skellpreset::flimport::namedEffect(record.name);
        auto settings=skellpreset::flimport::translate(record,wanted,skellpreset::flimport::installedSoundgoodizerBank);
        if(!settings.error.empty()){
            for(const auto& effect:skellpreset::nativecatalog::installedEffects())if(skellpreset::nativecatalog::displayPath(effect.name)==juce::String(record.name))
                return loadOriginalFL(target,effect,juce::MemoryBlock(record.payload.data(),record.payload.size()).toBase64Encoding());
            return juce::Result::fail(settings.error);
        }
        const bool empty=slotType(target)==Empty;auto result=importFlEffect(target,settings,true);if(result.wasOk()&&empty)setSlotOn(target,true);return result;
    }
    // Construct a complete native package before replacing the rack. Wrapped
    // VST3s retain full component/controller state and installed-only identities.
    skellpreset::package::Document doc;doc.name=file.getFileNameWithoutExtension().substring(0,80);
    doc.originalFlMixer=skellpreset::flimport::encodeMixerArchive(inv.sourceMixer);
    if(inv.stereoSeparation)doc.stereoSeparation=*inv.stereoSeparation;
    for(const auto& record:inv.records){
        if(record.mixerSlot<0||record.mixerSlot>=10)return juce::Result::fail("Invalid mixer slot.");
        auto& dst=doc.slots[(size_t)record.mixerSlot];dst.slotId=record.mixerSlot;
        dst.enabled=inv.mixerSettingsValid?inv.mixerSlots[(size_t)record.mixerSlot].enabled:true;
        dst.wet=inv.mixerSettingsValid?inv.mixerSlots[(size_t)record.mixerSlot].wet:1.f;
        if(record.name=="Fruity Wrapper"){
            const auto candidate=skellpreset::flimport::makeVst3PresetCandidate(record);if(!candidate.error.empty())return juce::Result::fail(candidate.error);
            const juce::MemoryBlock preset(candidate.bytes.data(),candidate.bytes.size());fillHostedSlot(dst,preset,wrapperBundle(record),wrapperLabel(record));
        }else{
            const auto settings=skellpreset::flimport::translate(record,skellpreset::flimport::namedEffect(record.name),skellpreset::flimport::installedSoundgoodizerBank);
            if(!settings.error.empty()){
                bool found=false;for(const auto& effect:skellpreset::nativecatalog::installedEffects())if(skellpreset::nativecatalog::displayPath(effect.name)==juce::String(record.name)){
                    dst.type=OriginalFLFX;dst.originalFLId=record.name;dst.originalFLInstall=skellpreset::nativecatalog::displayPath(effect.root.filename());dst.originalFLState=juce::MemoryBlock(record.payload.data(),record.payload.size()).toBase64Encoding();found=true;break;}
                if(!found)return juce::Result::fail(juce::String(record.name)+": "+settings.error);
            }else{
                dst.type=skellpreset::flimport::module(settings.effect);dst.params=settings.params;dst.flangusPrecise=settings.effect==skellpreset::flimport::Effect::flangus;
                if((dst.type==34||dst.type==47||dst.type==49||dst.type==53)&&!settings.importedOriginal.empty()){dst.importedFLName=record.name;dst.importedFLState=juce::MemoryBlock(settings.importedOriginal.data(),settings.importedOriginal.size()).toBase64Encoding();}
                if(skellpreset::nativeFl::isType(dst.type))dst.nativeFlState=skellpreset::nativeFl::encode({skellpreset::nativeFl::kind(dst.type),settings.nativeState,settings.nativeBank});
                if(skellpreset::nativeDelay::isType(dst.type))dst.nativeDelayState=skellpreset::nativeDelay::encode(settings.nativeState);
                if(settings.effect==skellpreset::flimport::Effect::eq2){dst.eqOutputDb=settings.mainDb;dst.eqQ=settings.q;dst.studioEqKind=settings.kind;dst.studioEqOn=settings.on;dst.studioEqExtraShape=settings.shape;}
            }
        }
    }
    return applyValidatedPresetDocument(doc);
}

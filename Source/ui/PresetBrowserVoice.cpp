#include "PresetBrowser.h"
#include "../shared/intelligence/AssistantAdvice.h"
#include "VoicePresetCommand.h"
#include "../chain/AlchemistNativePreset.h"
#include "../chain/NativeSoundMatchTrials.h"
namespace {
// Snapshot only existing parameters, in visual rack order, on the message thread.
using VoiceSlots=std::vector<skellpreset::voice::MixSlot>;
using P=SkellPresetAudioProcessor;
static_assert(P::EQ==1 && P::Compressor==2 && P::Reverb==6 && P::Delay==7
              && P::DeEsser==11 && P::StereoWidth==16 && P::VoxRackRoom==18
              && P::VoxRackSmoothComp==19 && P::DuckingPingPongFX==24);
struct VoiceRackSnapshot {
    VoiceSlots slots;
    std::array<float,12> globals{};
    std::vector<float> parameterValues;
    juce::String name;
    int program=-1;
    bool valid=false;
};
VoiceRackSnapshot snapshotVoiceRack(P& processor) {
    VoiceRackSnapshot result;
    const int count=processor.activeSlotCount();
    if(count<1||count>16)return result;
    auto read=[&](const juce::String& id,float& value){
        const auto* raw=processor.state.getRawParameterValue(id);
        if(!raw)return false;
        value=raw->load();return std::isfinite(value);
    };
    const char* globals[]{"mode","input","output","mix","macro1","macro2","macro3","macro4","macro5","macro6","macro7","macro8"};
    for(size_t i=0;i<result.globals.size();++i)if(!read(globals[i],result.globals[i]))return result;
    for(int position=0;position<count;++position){
        skellpreset::voice::MixSlot slot;
        slot.id=processor.slotIdAt(position);
        if(slot.id<0||slot.id>=16)return result;
        slot.type=processor.slotType(slot.id);
        if(processor.auxLane(slot.id)!=0)return result;
        const auto prefix="s"+juce::String(slot.id+1)+"_";
        float enabled=0.f;
        if(!read(prefix+"on",enabled)||!read(prefix+"wet",slot.wet))return result;
        slot.enabled=enabled>.5f;
        float parallel=0;if(!read(prefix+"parallelReturn",parallel)||parallel>.5f)return result;
        for(int k=0;k<16;++k)if(!read(prefix+"p"+juce::String(k+1),slot.p[(size_t)k]))return result;
        result.slots.push_back(slot);
    }
    for(auto* parameter:processor.getParameters()){
        if(!parameter)return result;
        const float normalized=parameter->getValue();
        if(!std::isfinite(normalized))return result;
        result.parameterValues.push_back(normalized);
    }
    result.name=processor.presetName();
    result.program=processor.getCurrentProgram();
    result.valid=true;
    return result;
}
bool sameVoiceRack(const VoiceRackSnapshot& a,const VoiceRackSnapshot& b) {
    if(!a.valid||!b.valid||a.name!=b.name||a.program!=b.program
       ||a.globals!=b.globals||a.parameterValues!=b.parameterValues||a.slots.size()!=b.slots.size())return false;
    for(size_t i=0;i<a.slots.size();++i){
        const auto& x=a.slots[i];const auto& y=b.slots[i];
        if(x.id!=y.id||x.type!=y.type||x.enabled!=y.enabled||x.wet!=y.wet||x.p!=y.p)return false;
    }
    return true;
}


bool applyVoiceChanges(P& processor,const skellpreset::voice::MixBatch& batch,bool reverse,const std::function<void()>& before) {
    using namespace skellpreset::voice;
    // Preflight all writes, including inactive physical slot controls.
    const auto current=snapshotVoiceRack(processor);
    if(!current.valid||batch.status!=MixStatus::ready||batch.changes.empty())return false;
    for(const auto& change:batch.changes){
        const auto& from=reverse?change.after:change.before;
        const auto& to=reverse?change.before:change.after;
        const auto found=std::find_if(current.slots.begin(),current.slots.end(),[&](const auto& s){return s.id==from.id;});
        if(found==current.slots.end()||!sameSlot(*found,from)||from.id!=to.id)return false;
        const auto prefix="s"+juce::String(from.id+1)+"_";
        if(!processor.state.getParameter(prefix+"wet")||!processor.state.getParameter(prefix+"on"))return false;
        for(int k=0;k<16;++k)if(!processor.state.getParameter(prefix+"p"+juce::String(k+1)))return false;
    }
    if(before)before();
    auto write=[&](const juce::String& id,float value){
        if(auto* param=processor.state.getParameter(id)){
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(value));
            param->endChangeGesture();
        }
    };
    for(const auto& change:batch.changes){
        const auto& from=reverse?change.after:change.before;
        const auto& to=reverse?change.before:change.after;
        const auto prefix="s"+juce::String(from.id+1)+"_";
        if(from.type!=to.type){
            processor.setSlotOn(from.id,false);
            processor.setSlotType(from.id,to.type);
        }
        for(int k=0;k<16;++k)if(from.type!=to.type||from.p[(size_t)k]!=to.p[(size_t)k])
            write(prefix+"p"+juce::String(k+1),to.p[(size_t)k]);
        if(from.type!=to.type||from.wet!=to.wet)write(prefix+"wet",to.wet);
        if(from.type!=to.type||from.enabled!=to.enabled)processor.setSlotOn(from.id,to.enabled);
    }
    return true;
}

}
PresetBrowser::~PresetBrowser(){voiceTimer.stopTimer();voiceCapture.cancel();processor.stopVoiceAnalysis();}
void PresetBrowser::toggleVoiceMode(){
    if(chooserActive||saveInFlight||loadInFlight||coverWriteInFlight||!isShowing())return;
    if(voiceMode){stopVoiceMode();return;}
    showDetails(false);
    voiceMode=true;
    detailsButton.setButtonText("EXIT ASSISTANT");
    voiceScopeStart=processor.liveScopeSampleCount();
    processor.requestVoiceAnalysis();
    observedTailSequence=0;tailObservedAt=0.0;
    voiceTimer.startTimer(100);
    voiceButton.setButtonText("EXIT VOICE");
    search.setText({},juce::dontSendNotification);
    search.grabKeyboardFocus();
    search.setTextToShowWhenEmpty("Listening... say make me sound like Yeat",Theme::muted);
    juce::Component::SafePointer<PresetBrowser> safe(this);
    const auto words=skellpreset::voice::vocabulary(voiceCatalog());
    const bool started=voiceCapture.start(words,[safe](juce::String transcript,double confidence){
        if(!safe || !safe->isShowing() || !safe->voiceMode)return;
        safe->search.setTextToShowWhenEmpty("Type: make me sound like Yeat",Theme::muted);
        if(transcript.isEmpty()){
            safe->search.setTextToShowWhenEmpty("No speech recognized. Type a command + Enter",Theme::muted);
            return;
        }
        safe->search.setText(transcript,juce::dontSendNotification);
        safe->search.setTooltip("Review or edit the recognized command, then press Enter to load.");
        // A high-confidence one-shot command may load a unique existing
        // preset. Low-confidence speech stays editable until Enter.
        if(skellpreset::voice::canAutoLoad({transcript.toStdString(),confidence,true}))safe->executeVoiceCommand();
    });
    if(!started)search.setTextToShowWhenEmpty("Type: make me sound like Yeat",Theme::muted);
    repaint();
}
void PresetBrowser::stopVoiceMode(){
    voiceTimer.stopTimer();observedTailSequence=0;tailObservedAt=0.0;
    processor.stopVoiceAnalysis();
    ++voiceGeneration;
    voiceCapture.cancel();
    if(!voiceMode)return;
    voiceMode=false;
    detailsButton.setButtonText(detailsOpen?"BACK":"MANAGE LIBRARY");
    voiceButton.setButtonText("VOICE COMMAND");
    search.setText({},juce::dontSendNotification);
    search.setTextToShowWhenEmpty("Search presets or banks",Theme::muted);
    search.setTooltip({});
    scroll=0;hoveredCard=-1;repaint();
}
std::vector<skellpreset::voice::Entry> PresetBrowser::voiceCatalog() const {
    using namespace skellpreset::voice;
    std::vector<Entry> entries{{skellpreset::alchemist::factoryIndex,"Alchemist"},{skellpreset::deuce_v25::factoryIndex,"Deuce"}};
    for(int i=0;i<(int)userPresets.size();++i)
        if(entries.size()<202&&userPresets[(size_t)i].existsAsFile())
            entries.push_back({-i-1,userPresets[(size_t)i].getFileNameWithoutExtension().toStdString()});
    // Optional local alias map: exact artist alias -> unique installed preset name.
    // Never map an alias to an arbitrary path or resolve ambiguous names.
    const auto aliasFile=libraryDirectory().getParentDirectory().getChildFile("voice-aliases.json");
    if(aliasFile.existsAsFile()&&aliasFile.getSize()>0&&aliasFile.getSize()<=32768){
        const auto aliases=juce::JSON::parse(aliasFile.loadFileAsString());
        if(auto* object=aliases.getDynamicObject()){
            const auto& aliasProperties=object->getProperties();
            if(aliasProperties.size()<=64){
                const auto catalog=entries;
                for(int i=0;i<aliasProperties.size();++i){
                    const auto key=aliasProperties.getName(i).toString().toStdString();
                    const auto value=aliasProperties.getValueAt(i);
                    if(!value.isString()||normalize(key).empty())continue;
                    const auto destination=resolve("load "+value.toString().toStdString(),catalog);
                    if(destination.status==Status::matched&&entries.size()<202)
                        entries.push_back({destination.browserId,key});
                }
            }
        }
    }
    return entries;
}
void PresetBrowser::clearVoiceHistory(){
    conversation.clear();
    voiceHistoryGuard={};
}
void PresetBrowser::updateVoiceHistoryGuard(){
    auto expected=snapshotVoiceRack(processor);
    juce::Component::SafePointer<PresetBrowser> safe(this);
    voiceHistoryGuard=[safe,expected]{
        return safe&&sameVoiceRack(expected,snapshotVoiceRack(safe->processor));
    };
}
void PresetBrowser::navigateVoiceHistory(bool redo){
    if(!voiceHistoryGuard||!voiceHistoryGuard()){
        clearVoiceHistory();
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Voice history",
            "No matching history, or the rack changed outside voice mode.");
        return;
    }
    const auto* batch=conversation.next(redo);
    if(!batch||!applyVoiceChanges(processor,*batch,!redo,onBeforeLoad)){
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Voice history",
            "No matching voice transaction. Nothing restored.");
        return;
    }
    conversation.committed(redo);
    updateVoiceHistoryGuard();
    stopVoiceMode();
    if(onLoaded)onLoaded();
    repaint();
}
void PresetBrowser::executeVoiceCommand(){
    if(!voiceMode||chooserActive||saveInFlight||loadInFlight||coverWriteInFlight||!isShowing())return;
    using namespace skellpreset::voice;
    // Shared read-only assistant, off the audio thread. The existing guarded
    // voice rack planner remains the only path for confirmed effect changes.
    const auto assistantQuery=skellcore::intelligence::normalizeAssistant(search.getText().toStdString());
    if(skellcore::intelligence::isVocalAdvice(assistantQuery)){
        const auto measured=processor.voiceTailMetrics();
        const auto advice=skellcore::intelligence::adviseVocal(measured,freshVoiceTail(measured));
        juce::String message;
        if(!advice.valid)message="Play a vocal while voice mode is active, then repeat the request.";
        else {
            if(advice.headroom)message+="Check headroom before adding boosts.\n";
            if(advice.compression)message+="Audition gentle compression. Experimental threshold: "+juce::String(advice.compressorThresholdDb,1)+" dB.\n";
            if(advice.deess)message+="Inspect sibilant consonants before increasing brightness.\n";
            if(advice.monoCheck)message+="Check mono compatibility before widening.\n";
            if(message.isEmpty())message="No strong problem identified by the current coarse measurements.\n";
            message+="\nReview-only advice. Say a specific mixing command to preview an adjustment.";
        }
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Skell Intelligence",message);
        return;
    }
    if(skellcore::intelligence::isDiscovery(assistantQuery)){
        const auto products=skellcore::intelligence::discoverProducts(assistantQuery);
        juce::String message;
        for(const auto& product:products){
            message+=juce::String::fromUTF8(product.name.data(),static_cast<int>(product.name.size()));
            message+="\n";
        }
        if(products.empty())message="No catalog match. Describe the audio problem.";
        else message+="\nRelated development products, not a check of installation or release status.";
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Skell Intelligence / Discover",message);
        return;
    }

    const auto command=normalize(search.getText().trimCharactersAtEnd(".! ").toStdString());
    if(command=="analyze my vocals"||command=="analyse my vocals"){showVoiceAnalysis();return;}
    if(command=="undo"||command=="undo voice change"||command=="redo"||command=="redo voice change"){
        navigateVoiceHistory(command.rfind("redo",0)==0);
        return;
    }
    if(voiceHistoryGuard&&!voiceHistoryGuard())clearVoiceHistory();
    const auto actions=conversation.resolveFollowup(search.getText().toStdString());
    if(!actions.empty()){previewVoiceMix(actions);return;}
    const auto entries=voiceCatalog();
    const auto result=resolve(search.getText().toStdString(),entries);
    if(result.status==Status::matched){
        // Only the existing browser audition path can mutate the rack.
        // It preserves Simple/bypass and validates user preset packages.
        auditionEntry(result.browserId);
        return;
    }
    const juce::String message=result.status==Status::ambiguous
        ?"More than one saved preset matches. Say its full unique name."
        :result.status==Status::missing
            ?"No installed preset matches. Import that artist's preset first."
            :"Try: load Deuce, more reverb, or make my vocals brighter.";
    juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,
        "Voice command",message);
}
void PresetBrowser::pollVoiceTail(){
    if(!voiceMode||!isShowing()){stopVoiceMode();return;}
    const auto m=processor.voiceTailMetrics();
    if(!m.valid){observedTailSequence=0;tailObservedAt=0.0;return;}
    if(m.sequence!=observedTailSequence){
        observedTailSequence=m.sequence;
        tailObservedAt=juce::Time::getMillisecondCounterHiRes();
    }
}
bool PresetBrowser::freshVoiceTail(const skellcore::intelligence::VocalMetrics& m) const noexcept {
    const double elapsed=juce::Time::getMillisecondCounterHiRes()-tailObservedAt;
    return m.valid&&tailObservedAt>0.0&&elapsed>=0.0&&elapsed<=1000.0
        &&(m.sequence==observedTailSequence||m.sequence==observedTailSequence+2u);
}
void PresetBrowser::showVoiceAnalysis(){
    const auto input=processor.voiceInputMetrics();
    const auto tail=processor.voiceTailMetrics();
    if(!input.valid||!freshVoiceTail(tail)||input.endFrame!=tail.endFrame||processor.liveScopeSampleCount()<=voiceScopeStart){
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Vocal analysis",
            "Play or record a vocal for at least half a second while voice mode is active, then repeat the command.");
        return;
    }
    juce::String message="Input active RMS: "+juce::String(input.rmsDb,1)+" dBFS\n"
        +"Input sample peak: "+juce::String(input.peakDb,1)+" dBFS\n"
        +"Rack tail active RMS: "+juce::String(tail.rmsDb,1)+" dBFS\n"
        +"Rack tail sample peak: "+juce::String(tail.peakDb,1)+" dBFS\n"
        +"Active 10th–95th percentile range: "+juce::String(tail.dynamicDb,1)+" dB\n"
        +"Stereo correlation: "+juce::String(tail.correlation,2)+"\n"
        +"High-band energy proxy: "+juce::String(tail.sibilanceDb,1)+" dB\n";
    if(input.peakDb>=-1.f)message+="\nCheck input headroom.";
    if(tail.dynamicDb>14.f)message+="\nAudition gentle compression.";
    if(tail.sibilanceDb>-4.f)message+="\nInspect bright consonants before adding EQ.";
    if(tail.correlation<0.f)message+="\nCheck mono compatibility before widening.";
    message+="\n500 ms active-window measurement, not true peak or a calibrated spectrum.";
    juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Vocal analysis",message);
}
void PresetBrowser::previewVoiceMix(const std::vector<skellpreset::voice::BatchIntent>& actions){
    using namespace skellpreset::voice;
    const auto original=snapshotVoiceRack(processor);
    auto batch=original.valid?planBatch(actions,original.slots):MixBatch{};
    const bool insertion=std::any_of(batch.changes.begin(),batch.changes.end(),[](const auto& c){return c.before.type!=c.after.type;});
    if(insertion&&std::any_of(original.slots.begin(),original.slots.end(),[](const auto& s){return s.type==12||s.type>=34;}))batch.status=MixStatus::unsupported;
    if(batch.status!=MixStatus::ready||original.globals[0]==3.f){
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Mix command",
            "Cannot safely complete every requested adjustment. Check bypass, compatible effects, control limits and empty trailing rows.");
        return;
    }
    const auto token=++voiceGeneration;
    const auto phrase=search.getText();
    const auto scopeAtPreview=processor.liveScopeSampleCount();
    const bool measured=scopeAtPreview>voiceScopeStart;
    const float peak=processor.getOutputPeak();
    if(measured && (!std::isfinite(peak)||peak>=.89f)){
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,"Mix command",
            "Recent output sample peak is near clipping. Reduce level and repeat the command.");
        return;
    }
    // A new trailing effect receives the rack tail, not the original mic level.
    // Only one insertion per measured plan, so prior edits cannot invalidate its input.
    const auto tail=processor.voiceTailMetrics();
    const bool eligible=measured&&freshVoiceTail(tail)&&actions.size()==1&&batch.changes.size()==1
        &&batch.changes.front().before.type==0
        &&(batch.changes.front().after.type==2||batch.changes.front().after.type==5);
    auto calibrate=[eligible,tail](MixBatch candidate){
        if(!eligible||candidate.changes.empty())return candidate;
        auto& slot=candidate.changes.front().after;
        const auto quant=[](float x){return std::round(std::clamp(x,0.f,1.f)*1000.f)/1000.f;};
        if(slot.type==2)
            slot.p[0]=quant((std::clamp(tail.rmsDb+3.f,-42.f,-10.f)+48.f)/42.f);
        if(slot.type==5)
            slot.p[0]=quant(std::clamp((-12.f-tail.peakDb)/24.f,.025f,.2f));
        return candidate;
    };
    const auto uncalibrated=batch;
    batch=calibrate(batch);
    juce::String message;
    if(!sameBatch(uncalibrated,batch))
        message+="Measured rack-tail dynamics seed: "+juce::String(tail.rmsDb,1)+" dBFS active RMS.\n";
    for(const auto& change:batch.changes){
        int row=0;
        for(size_t i=0;i<original.slots.size();++i)if(original.slots[i].id==change.before.id)row=(int)i+1;
        message+=juce::String(change.label)+" (row "+juce::String(row)+")\n";
        if(change.before.type==change.after.type){
            if(change.before.wet!=change.after.wet)
                message+="  Wet: "+juce::String(change.before.wet*100.f,1)+"% to "+juce::String(change.after.wet*100.f,1)+"%\n";
            for(int k=0;k<16;++k)if(change.before.p[(size_t)k]!=change.after.p[(size_t)k])
                message+="  Control "+juce::String(k+1)+": "+juce::String(change.before.p[(size_t)k]*100.f,1)+"% to "+juce::String(change.after.p[(size_t)k]*100.f,1)+"%\n";
        }
    }
    if(measured)message+="\nRecent output sample peak: "+juce::String(20.f*std::log10(std::max(peak,1.e-6f)),1)+" dBFS.";
    else message+="\nNo recent audio measurement; audition carefully.";
    message+="\nApply all proposed controls? No automatic gain matching.";
    juce::Component::SafePointer<PresetBrowser> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::AlertWindow::QuestionIcon,"Preview mix adjustments",message,
        "APPLY","CANCEL",this,juce::ModalCallbackFunction::create([safe,original,batch,actions,token,phrase,scopeAtPreview,calibrate,eligible,tail](int answer){
            if(answer!=1||!safe||!safe->isShowing()||!safe->voiceMode||safe->chooserActive
                ||safe->voiceGeneration!=token||safe->search.getText()!=phrase)return;
            ++safe->voiceGeneration;
            const auto current=snapshotVoiceRack(safe->processor);
            const auto fresh=calibrate(planBatch(actions,current.slots));
            const float peakNow=safe->processor.getOutputPeak();
            const bool newPeak=safe->processor.liveScopeSampleCount()>scopeAtPreview;
            const auto currentTail=safe->processor.voiceTailMetrics();
            const bool staleCalibration=eligible&&(!safe->freshVoiceTail(currentTail)
                ||currentTail.request!=tail.request||std::abs(currentTail.rmsDb-tail.rmsDb)>3.f
                ||std::abs(currentTail.peakDb-tail.peakDb)>3.f);
            if(staleCalibration||!sameVoiceRack(original,current)||!sameBatch(batch,fresh)
               ||(newPeak&&(!std::isfinite(peakNow)||peakNow>=.89f))
                ||!applyVoiceChanges(safe->processor,batch,false,safe->onBeforeLoad)){
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,"Mix adjustment cancelled",
                    "Rack, measurement freshness or level changed during preview. Repeat the command.");
                return;
            }
            safe->conversation.record(batch,actions);
            safe->updateVoiceHistoryGuard();
            safe->stopVoiceMode();
            if(safe->onLoaded)safe->onLoaded();
            safe->repaint();
        }));
}

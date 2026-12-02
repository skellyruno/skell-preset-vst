#include "PresetBrowser.h"
#include "../shared/intelligence/AssistantAdvice.h"
#include "VoicePresetCommand.h"
#include "Theme.h"
#include "../chain/AlchemistNativePreset.h"
#include "../chain/NativeSoundMatchTrials.h"
#include <algorithm>
#include <cmath>
#include <array>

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
        const auto prefix="s"+juce::String(slot.id+1)+"_";
        float enabled=0.f;
        if(!read(prefix+"on",enabled)||!read(prefix+"wet",slot.wet))return result;
        slot.enabled=enabled>.5f;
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


bool applyVoiceChanges(P& processor,const skellpreset::voice::MixBatch& batch,bool reverse) {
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

const juce::StringArray banks{"Main Vocals","My Presets"};
constexpr int alchemistIndex=skellpreset::alchemist::factoryIndex;
constexpr int deuceIndex=skellpreset::deuce_v25::factoryIndex;
// Each factory sound has deterministic original cover art; no bitmap decoding
// or file I/O during a repaint. User-selected images override this motif.
void paintCover(juce::Graphics& g,juce::Rectangle<float> r,int seed,
                juce::Colour accent) {
    g.setGradientFill(juce::ColourGradient(Theme::plot,r.getX(),r.getY(),
                     accent.darker(.65f),r.getRight(),r.getBottom(),false));
    g.fillRoundedRectangle(r,5.f);
    juce::Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(r.toNearestInt());
    const int variation=(seed<0?-seed:seed)%4;
    const float cx=r.getCentreX(),cy=r.getCentreY();
    g.setColour(accent.withAlpha(.13f));
    for(int i=1;i<=4;++i)
        g.drawEllipse(cx-9.f*i,cy-9.f*i,18.f*i,18.f*i,1.f);
    g.setColour(accent.withAlpha(.85f));
    if(variation==0) {
        for(int i=0;i<7;++i){
            const float h=11.f+(float)((seed*17+i*29)%31);
            g.fillRoundedRectangle(r.getX()+6.f+i*8.6f,cy-h*.5f,4.f,h,1.3f);
        }
    } else if(variation==1) {
        juce::Path wave;
        for(int i=0;i<=42;++i){
            const float x=r.getX()+3.f+i*(r.getWidth()-6.f)/42.f;
            const float y=cy+std::sin((float)i*.5f+seed*.21f)*
                (11.f+5.f*std::cos((float)i*.13f));
            if(i==0)wave.startNewSubPath(x,y);else wave.lineTo(x,y);
        }
        g.strokePath(wave,juce::PathStrokeType(2.5f));
    } else if(variation==2) {
        const float twist=(float)((seed*7)%13)-6.f;
        const float step=2.6f+(float)(seed%4)*.22f;
        for(int i=0;i<5;++i) {
            const float margin=5.f+i*step;
            g.drawRoundedRectangle(r.getX()+margin+twist*.23f,r.getY()+margin,
                                   r.getWidth()-2.f*margin,r.getHeight()-2.f*margin,
                                   2.5f+(float)(seed%3),1.4f);
        }
    } else {
        const float span=16.f+(float)((seed*3)%11);
        const float h=12.f+(float)((seed*5)%13);
        juce::Path poly;
        poly.startNewSubPath(cx,cy-h);
        poly.lineTo(cx+span,cy-3.f);
        poly.lineTo(cx+3.f,cy+h);
        poly.lineTo(cx-span,cy+3.f);
        poly.closeSubPath();
        g.strokePath(poly,juce::PathStrokeType(2.4f));
        const float core=3.f+(float)(seed%7);
        g.fillEllipse(cx-core,cy-core,core*2.f,core*2.f);
    }
}
}
PresetBrowser::PresetBrowser(SkellPresetAudioProcessor& p):processor(p) {
    search.setMultiLine(false);
    search.setTextToShowWhenEmpty("Search presets or banks",Theme::muted);
    applyTheme();
    search.onTextChange=[this]{
        ++voiceGeneration;
        // Typing is an explicit override; never replace it with a late transcript.
        if(voiceMode && voiceCapture.listening()){
            voiceCapture.cancel();
            search.setTextToShowWhenEmpty("Type a command, then press Enter",Theme::muted);
        }
        scroll=0;hoveredCard=-1;repaint();
    };
    search.onEscapeKey=[this]{setVisible(false);if(onClose)onClose();};
    // Enter auditions the first filtered result without dismissing the browser.
    search.onReturnKey=[this]{
        if(voiceMode){voiceCapture.cancel();executeVoiceCommand();return;}
        const auto entries=filtered();
        if(!entries.empty())auditionEntry(entries[(size_t)std::min(scroll,(int)entries.size()-1)]);
    };
    addAndMakeVisible(search);
    for (auto* button : {&importButton,&exportButton,&artworkButton,&voiceButton}) {
        addAndMakeVisible(*button);
    }
    voiceButton.setTooltip("Optional voice preset or mix command. Click to listen, or type. Mixing changes always require confirmation.");
    voiceButton.onClick=[this]{toggleVoiceMode();};
    importButton.setTooltip("Open a validated native .skellpreset ZIP archive");
    exportButton.setTooltip("Save the active chain, slot order, macros and global controls");
    artworkButton.setTooltip("Choose a cover for Alchemist or any selected saved preset");
    artworkButton.setEnabled(false);
    reloadAlchemistArtwork();
    scanLibrary();
    loadFavorites();
    refreshArtwork();
    importButton.onClick=[this] {chooseImport();};
    exportButton.onClick=[this] {chooseExport();};
    artworkButton.onClick=[this] {chooseArtwork();};
    setWantsKeyboardFocus(true);
}
PresetBrowser::~PresetBrowser(){stopTimer();voiceCapture.cancel();processor.stopVoiceAnalysis();}
void PresetBrowser::applyTheme() {
    Theme::selectFor(processor.state);
    search.setColour(juce::TextEditor::backgroundColourId,Theme::plot);
    search.setColour(juce::TextEditor::textColourId,Theme::white);
    search.setColour(juce::TextEditor::outlineColourId,Theme::stroke);
    search.setTextToShowWhenEmpty(voiceMode?"Type: make me sound like Yeat":"Search presets or banks",Theme::muted);
    for(auto* button:{&importButton,&exportButton,&artworkButton,&voiceButton}) {
        button->setColour(juce::TextButton::buttonColourId,Theme::panel);
        button->setColour(juce::TextButton::textColourOffId,Theme::white);
    }
    repaint();
}
juce::File PresetBrowser::libraryDirectory() const {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Skell Audio").getChildFile("Skell-Preset")
        .getChildFile("Presets");
}
void PresetBrowser::scanLibrary() {
    userPresets.clear();
    const auto folder=libraryDirectory();
    if(folder.createDirectory().failed())return;
    juce::Array<juce::File> files;
    folder.findChildFiles(files,juce::File::findFiles,false,"*.skellpreset");
    for(const auto& item:files)
        if(item.getSize()>0 && item.getSize()<=4*1024*1024)
            userPresets.push_back(item);
    std::sort(userPresets.begin(),userPresets.end(),
        [](const juce::File& a,const juce::File& b) {
            return a.getFileName().compareIgnoreCase(b.getFileName())<0;
        });
    if(userPresets.size()>200)userPresets.resize(200);
    userArtwork.clear();userArtwork.resize(userPresets.size());
    reloadAlchemistArtwork();
    for(size_t i=0;i<userPresets.size();++i) {
        const auto base=userPresets[i];
        auto cover=base.withFileExtension(".png");
        if(!cover.existsAsFile())cover=base.withFileExtension(".jpg");
        if(cover.existsAsFile() && cover.getSize()>0 && cover.getSize()<=8*1024*1024) {
            auto image=juce::ImageFileFormat::loadFrom(cover);
            if(image.isValid() && image.getWidth()<=4096 && image.getHeight()<=4096)
                userArtwork[i]=image.rescaled(128,96,juce::Graphics::mediumResamplingQuality);
        }
    }
}

juce::File PresetBrowser::activeArtworkDestination() const {
    if(activeUserPreset.existsAsFile())
        return activeUserPreset.withFileExtension(".png");
    if(processor.loadedFactoryPresetIndex()==alchemistIndex)
        return libraryDirectory().getChildFile("Covers").getChildFile("Alchemist.png");
    return {};
}
bool PresetBrowser::canEditCover() const {
    return activeUserPreset.existsAsFile() ||
        processor.loadedFactoryPresetIndex()==alchemistIndex;
}
void PresetBrowser::reloadAlchemistArtwork() {
    alchemistArtwork={};
    const auto path=libraryDirectory().getChildFile("Covers").getChildFile("Alchemist.png");
    if(!path.existsAsFile()||path.getSize()<=0||path.getSize()>8*1024*1024)return;
    auto img=juce::ImageFileFormat::loadFrom(path);
    if(img.isValid() && img.getWidth()<=4096 && img.getHeight()<=4096)
        alchemistArtwork=img.rescaled(1200,900,juce::Graphics::highResamplingQuality);
}
juce::Image PresetBrowser::selectedCover() const {
    if(activeUserPreset.existsAsFile()) {
        for(size_t i=0;i<userPresets.size();++i)
            if(userPresets[i]==activeUserPreset && i<userArtwork.size())
                return selectedUserBackdrop.isValid()?selectedUserBackdrop:userArtwork[i];
    }
    if(processor.loadedFactoryPresetIndex()==alchemistIndex)
        return alchemistArtwork;
    return {};
}

void PresetBrowser::copyToLibrary(const juce::File& source) {
    const auto folder=libraryDirectory();
    if(folder.createDirectory().failed())return;
    if(source.getParentDirectory()==folder) {
        activeUserPreset=source;scanLibrary();refreshArtwork();return;
    }
    const auto dest=folder.getNonexistentChildFile(
        juce::File::createLegalFileName(source.getFileNameWithoutExtension()),
        ".skellpreset",true);
    if(source.copyFileTo(dest)) {
        activeUserPreset=dest;
        // Keep a validated sidecar cover when importing from another
        // library. This is data only, never executable preset content.
        auto originalCover=source.withFileExtension(".png");
        if(!originalCover.existsAsFile())originalCover=source.withFileExtension(".jpg");
        if(originalCover.existsAsFile() && originalCover.getSize()>0 &&
           originalCover.getSize()<=8*1024*1024)
            originalCover.copyFileTo(dest.withFileExtension(originalCover.getFileExtension()));
    }
    scanLibrary();
    refreshArtwork();
}
void PresetBrowser::open(){scanLibrary();loadFavorites();refreshArtwork();bank=0;scroll=0;hoveredCard=-1;search.setText({},juce::dontSendNotification);setVisible(true);toFront(true);search.grabKeyboardFocus();repaint();}
void PresetBrowser::visibilityChanged(){
    if(!isShowing())stopVoiceMode();
}
void PresetBrowser::toggleVoiceMode(){
    if(chooserActive || !isShowing())return;
    if(voiceMode){stopVoiceMode();return;}
    voiceMode=true;
    voiceScopeStart=processor.liveScopeSampleCount();
    processor.requestVoiceAnalysis();
    observedTailSequence=0;tailObservedAt=0.0;
    startTimer(100);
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
    stopTimer();observedTailSequence=0;tailObservedAt=0.0;
    processor.stopVoiceAnalysis();
    ++voiceGeneration;
    voiceCapture.cancel();
    if(!voiceMode)return;
    voiceMode=false;
    voiceButton.setButtonText("VOICE COMMAND");
    search.setText({},juce::dontSendNotification);
    search.setTextToShowWhenEmpty("Search presets or banks",Theme::muted);
    search.setTooltip({});
    scroll=0;hoveredCard=-1;repaint();
}
std::vector<skellpreset::voice::Entry> PresetBrowser::voiceCatalog() const {
    using namespace skellpreset::voice;
    std::vector<Entry> entries{{alchemistIndex,"Alchemist"},{deuceIndex,"Deuce"}};
    for(int i=0;i<(int)userPresets.size();++i)
        if(userPresets[(size_t)i].existsAsFile())
            entries.push_back({-i-1,userPresets[(size_t)i].getFileNameWithoutExtension().toStdString()});
    // Optional local alias map: exact artist alias -> unique installed preset name.
    // Never map an alias to an arbitrary path or resolve ambiguous names.
    const auto aliasFile=libraryDirectory().getParentDirectory().getChildFile("voice-aliases.json");
    if(aliasFile.existsAsFile()&&aliasFile.getSize()>0&&aliasFile.getSize()<=32768){
        const auto aliases=juce::JSON::parse(aliasFile.loadFileAsString());
        if(auto* object=aliases.getDynamicObject()){
            const auto& properties=object->getProperties();
            if(properties.size()<=64){
                const auto catalog=entries;
                for(int i=0;i<properties.size();++i){
                    const auto key=properties.getName(i).toString().toStdString();
                    const auto value=properties.getValueAt(i);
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
    if(!batch||!applyVoiceChanges(processor,*batch,!redo)){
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
    if(!voiceMode || chooserActive || !isShowing())return;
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
void PresetBrowser::timerCallback(){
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
               ||!applyVoiceChanges(safe->processor,batch,false)){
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
void PresetBrowser::resized(){
    search.setBounds(19,17,getWidth()-38,42);
    // Smaller, compact actions with breathing room below the bank list.
    voiceButton.setBounds(18,242,150,26);
    importButton.setBounds(18,427,128,26);
    exportButton.setBounds(18,462,128,26);
    artworkButton.setBounds(18,497,128,26);
}
void PresetBrowser::setChooserActive(bool active) {
    if(active)stopVoiceMode();
    chooserActive=active;
    voiceButton.setEnabled(!active);
    importButton.setEnabled(!active);
    exportButton.setEnabled(!active);
    artworkButton.setEnabled(!active && canEditCover());
}
void PresetBrowser::chooseImport() {
    if(chooserActive)return;
    setChooserActive(true);
    fileChooser=std::make_unique<juce::FileChooser>("Import native Skell-Preset", juce::File{}, "*.skellpreset");
    juce::Component::SafePointer<PresetBrowser> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser) {
            if(!safe)return; // editor/plugin may have closed while native dialog was open
            safe->setChooserActive(false);
            const auto file=chooser.getResult();
            if(file==juce::File{})return;
            const auto result=safe->processor.importPreset(file);
            if(result.failed()) {
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,"Cannot import preset",result.getErrorMessage());
                return;
            }
            safe->clearVoiceHistory();
            safe->copyToLibrary(file);
            if(safe->onLoaded)safe->onLoaded();
            safe->repaint();
        });
}
void PresetBrowser::chooseExport() {
    if(chooserActive)return;
    setChooserActive(true);
    const auto base=juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    const auto initial=base.getChildFile(juce::File::createLegalFileName(processor.presetName())+".skellpreset");
    fileChooser=std::make_unique<juce::FileChooser>("Save native Skell-Preset",initial,"*.skellpreset");
    juce::Component::SafePointer<PresetBrowser> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser) {
            if(!safe)return;
            safe->setChooserActive(false);
            auto file=chooser.getResult();
            if(file==juce::File{})return;
            if(!file.hasFileExtension(".skellpreset"))file=file.withFileExtension(".skellpreset");
            auto oldCover=safe->activeArtworkDestination();
            if(!oldCover.existsAsFile() && safe->activeUserPreset.existsAsFile())
                oldCover=safe->activeUserPreset.withFileExtension(".jpg");
            const auto result=safe->processor.exportPreset(file);
            if(result.failed()) {
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,"Cannot save preset",result.getErrorMessage());
                return;
            }
            safe->copyToLibrary(file);
            // Saving a tweaked Alchemist or personal preset should preserve
            // its current cover even if the destination preset name changes.
            if(oldCover.existsAsFile() && safe->activeUserPreset.existsAsFile()) {
                const auto newCover=safe->activeUserPreset.withFileExtension(".png");
                if(oldCover!=newCover)
                    oldCover.copyFileTo(newCover);
            }
            safe->scanLibrary();
            safe->refreshArtwork();
            if(safe->onCoverChanged)safe->onCoverChanged();
            safe->repaint();
            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,"Preset saved",file.getFullPathName());
        });
}
int PresetBrowser::visibleFactoryPresetsForTest() const {
    int count=0;
    for(const int entry:filtered())if(entry>=0)++count;
    return count;
}
juce::File PresetBrowser::favoritesFile() const {
    // Kept outside the user's .skellpreset ZIP and VST3 APVTS; factory and
    // saved-preset identifiers remain intact across sessions and host reloads.
    return libraryDirectory().getParentDirectory().getChildFile("Favorites.txt");
}
juce::String PresetBrowser::favoriteKey(int entry) const {
    if(entry>=0)return "factory:"+juce::String(entry);
    const auto index=-entry-1;
    if(index<0 || index>=(int)userPresets.size())return {};
    return "user:"+userPresets[(size_t)index].getFileName().toLowerCase();
}
bool PresetBrowser::isFavorite(int entry) const {
    const auto key=favoriteKey(entry);
    return key.isNotEmpty() && favoriteKeys.contains(key,true);
}
void PresetBrowser::loadFavorites() {
    favoriteKeys.clear();
    const auto file=favoritesFile();
    if(!file.existsAsFile() || file.getSize()<=0 || file.getSize()>65536)return;
    for(auto key:juce::StringArray::fromLines(file.loadFileAsString())) {
        key=key.trim().toLowerCase();
        if(key.length()>0 && key.length()<260 &&
           (key.startsWith("user:") || key=="factory:43" || key=="factory:46") &&
           !key.containsChar('\r') && !favoriteKeys.contains(key,true))
            favoriteKeys.add(key);
        if(favoriteKeys.size()>=512)break;
    }
}
bool PresetBrowser::saveFavorites() const {
    const auto file=favoritesFile();
    if(file.getParentDirectory().createDirectory().failed())return false;
    // Atomic replace: never damage a user's previous Favorites.txt on error.
    juce::TemporaryFile pending(file);
    if(!pending.getFile().replaceWithText(favoriteKeys.joinIntoString("\n")+"\n"))
        return false;
    return pending.overwriteTargetFileWithTemporary();
}
void PresetBrowser::toggleFavorite(int entry) {
    const auto key=favoriteKey(entry);
    if(key.isEmpty())return;
    auto next=favoriteKeys;
    if(favoriteKeys.contains(key,true))favoriteKeys.removeString(key,true);
    else favoriteKeys.add(key);
    if(!saveFavorites()) {
        favoriteKeys=std::move(next);
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            "Favorites not saved","Check the Skell Preset library folder permissions.");
        return;
    }
    scroll=juce::jlimit(0,std::max(0,(int)filtered().size()-6),scroll);
    repaint();
}
bool PresetBrowser::testMainVocalsPresetFilterForTest() {
    const int previousBank=bank, previousScroll=scroll;
    const auto query=search.getText();
    search.setText({},juce::dontSendNotification);

    bank=0; // Main Vocals
    const auto mainVocals=filtered();
    const bool exactMainVocals=mainVocals.size()==2
        && mainVocals[0]==alchemistIndex
        && mainVocals[1]==deuceIndex;

    bank=1; // My Presets remains a separate user-owned library.
    const auto personal=filtered();
    const bool onlyUserPresets=std::all_of(personal.begin(),personal.end(),
        [](int entry){return entry<0;});

    bank=previousBank;
    scroll=previousScroll;
    search.setText(query,juce::dontSendNotification);
    return banks.size()==2 && exactMainVocals && onlyUserPresets;
}
std::vector<int> PresetBrowser::filtered() const {
    std::vector<int> list;
    const auto q=voiceMode?juce::String{}:search.getText().toLowerCase().trim();

    if(bank==0) { // Main Vocals: only the two requested factory presets.
        for(const int i:{alchemistIndex,deuceIndex}) {
            if(i<0 || i>=(int)skellpreset::factoryPresets.size())continue;
            const auto& item=skellpreset::factoryPresets[(size_t)i];
            const juce::String name(item.name),b(item.bank),desc(item.description);
            if(b!="Main Vocals")continue;
            bool found=q.isEmpty() || name.containsIgnoreCase(q) ||
                       b.containsIgnoreCase(q) || desc.containsIgnoreCase(q);
            if(q.startsWith("bank:"))
                found=b.containsIgnoreCase(q.fromFirstOccurrenceOf(":",false,false).trim());
            if(q.startsWith("tag:"))
                found=desc.containsIgnoreCase(q.fromFirstOccurrenceOf(":",false,false).trim());
            if(q.startsWith("author:"))
                found=juce::String("skell audio").containsIgnoreCase(
                    q.fromFirstOccurrenceOf(":",false,false).trim());
            if(q.startsWith("fav:")) {
                const auto term=q.fromFirstOccurrenceOf(":",false,false).trim();
                found=isFavorite(i) && (term.isEmpty() || name.containsIgnoreCase(term));
            }
            if(q.startsWith("match:"))found=false;
            if(found)list.push_back(i);
        }
    }

    if(bank==1) { // Personal files are kept separate from the two factory sounds.
        for(int i=0;i<(int)userPresets.size();++i) {
            const auto label=userPresets[(size_t)i].getFileNameWithoutExtension();
            bool found=q.isEmpty() || label.containsIgnoreCase(q) ||
                       juce::String("My Presets").containsIgnoreCase(q);
            if(q.startsWith("bank:"))
                found=juce::String("My Presets").containsIgnoreCase(
                    q.fromFirstOccurrenceOf(":",false,false).trim());
            if(q.startsWith("author:")||q.startsWith("match:")||q.startsWith("tag:"))
                found=false;
            if(found)list.push_back(-i-1);
        }
    }
    return list;
}
void PresetBrowser::refreshArtwork() {
    artworkButton.setEnabled(!chooserActive && canEditCover());
    // 128x96 thumbnails are only for cards; never scale them to wallpaper.
    selectedUserBackdrop={};
    if(activeUserPreset.existsAsFile()) {
        auto candidate=activeUserPreset.withFileExtension(".png");
        if(!candidate.existsAsFile())candidate=activeUserPreset.withFileExtension(".jpg");
        if(candidate.existsAsFile() && candidate.getSize()>0 &&
            candidate.getSize()<=8*1024*1024) {
            auto img=juce::ImageFileFormat::loadFrom(candidate);
            if(img.isValid() && img.getWidth()<=4096 && img.getHeight()<=4096) {
                const float scale=std::min({1.f,1600.f/(float)img.getWidth(),
                                                1000.f/(float)img.getHeight()});
                selectedUserBackdrop=img.rescaled(
                    juce::jmax(1,juce::roundToInt(img.getWidth()*scale)),
                    juce::jmax(1,juce::roundToInt(img.getHeight()*scale)),
                    juce::Graphics::highResamplingQuality);
            }
        }
    }
    repaint();
}
void PresetBrowser::chooseArtwork() {
    if(chooserActive || !canEditCover())return;
    setChooserActive(true);
    fileChooser=std::make_unique<juce::FileChooser>(
        "Choose artwork for "+(activeUserPreset.existsAsFile()?activeUserPreset.getFileNameWithoutExtension():juce::String("Alchemist")),
        juce::File{}, "*.png;*.jpg;*.jpeg");
    juce::Component::SafePointer<PresetBrowser> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser) {
            if(!safe)return;
            safe->setChooserActive(false);
            const auto file=chooser.getResult();
            if(!file.existsAsFile())return;
            if(file.getSize()<=0 || file.getSize()>8*1024*1024){
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                    "Artwork too large","Use a PNG/JPG image smaller than 8 MB.");return;
            }
            auto image=juce::ImageFileFormat::loadFrom(file);
            if(!image.isValid() || image.getWidth()>4096 || image.getHeight()>4096){
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                    "Invalid artwork","Choose a valid image up to 4096 x 4096.");return;
            }
            const auto destination=safe->activeArtworkDestination();
            if(destination==juce::File{} || destination.getParentDirectory().createDirectory().failed())return;
            // Write-then-replace: a failed save must not destroy the previous cover.
            juce::TemporaryFile staging(destination);
            juce::PNGImageFormat png;
            // Preserve the source image's aspect ratio in its saved cover.
            // The browser builds its own lightweight 128x96 thumbnail.
            // Never save only a 240x180 thumbnail as full-plugin wallpaper.
            const float scale=std::min({1.f,1600.f/(float)image.getWidth(),
                                            1000.f/(float)image.getHeight()});
            auto coverImage=image.rescaled(
                juce::jmax(1,juce::roundToInt(image.getWidth()*scale)),
                juce::jmax(1,juce::roundToInt(image.getHeight()*scale)),
                juce::Graphics::highResamplingQuality);
            bool written=false;
            {
                juce::FileOutputStream output(staging.getFile());
                if(output.openedOk()) {
                    written=png.writeImageToStream(coverImage,output);
                    output.flush();
                }
            }
            if(!written || !staging.overwriteTargetFileWithTemporary()) {
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                    "Cannot save artwork","Your previous cover is unchanged. Check library permissions.");return;
            }
            safe->scanLibrary();
            safe->refreshArtwork();
            if(safe->onCoverChanged)safe->onCoverChanged();
        });
}
void PresetBrowser::paint(juce::Graphics&g) {
    Theme::selectFor(processor.state);
    g.setColour(Theme::panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),10.f);
    g.setColour(Theme::stroke);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),10.f,1.2f);
    g.setColour(Theme::green.withAlpha(.82f));g.fillRoundedRectangle(juce::Rectangle<float>(18.f,67.f,3.f,23.f),1.5f);
    Theme::text(g,"LIBRARY",{30,73,154,20},12,Theme::white,true);
    const auto entries=filtered();
    Theme::text(g,juce::String((int)entries.size())+
        (entries.size()==1?" SOUND":" SOUNDS"),{207,73,246,20},12,Theme::white,true);
    Theme::text(g,"ESC TO CLOSE",{getWidth()-121,75,100,20},10,Theme::muted,false,juce::Justification::centredRight);
    for(int i=0;i<banks.size();i++){
        auto b=juce::Rectangle<float>(17.f,111.f+i*60.f,168.f,52.f);
        g.setColour(i==bank?Theme::green.withAlpha(.11f):Theme::panel);g.fillRoundedRectangle(b,6);
        g.setColour(i==bank?Theme::green.withAlpha(.7f):Theme::stroke);g.drawRoundedRectangle(b,6,1);
        Theme::text(g,banks[i],{29,(int)b.getY()+14,145,22},14,Theme::white,i==bank);
    }
    Theme::text(g,juce::String((int)userPresets.size())+" PERSONAL PRESETS",
        {18,368,175,22},11,Theme::green,true);
    Theme::text(g,"Select a sound to audition.",{18,390,175,20},11,Theme::muted);
    for(int i=0;i<6;i++){
        const int itemIndex=i+scroll;
        if(itemIndex>=(int)entries.size())break;
        const int entry=entries[(size_t)itemIndex];
        const bool custom=entry<0;
        const juce::String itemName=custom
            ?userPresets[(size_t)(-entry-1)].getFileNameWithoutExtension()
            :(entry==alchemistIndex?juce::String("Alchemist")
              :(entry==deuceIndex?juce::String("Deuce")
                :juce::String(skellpreset::factoryPresets[(size_t)entry].name)));
        const juce::String itemBank=custom?"My Presets":
            juce::String(skellpreset::factoryPresets[(size_t)entry].bank);
        const int y=110+i*61;
        auto rect=juce::Rectangle<float>(207.f,(float)y,(float)getWidth()-224.f,56.f);
        g.setColour(Theme::panelAlt);g.fillRoundedRectangle(rect,7.f);
        const juce::Image& tileArt=custom
            ?userArtwork[(size_t)(-entry-1)]:alchemistArtwork;
        if(tileArt.isValid()) {
            juce::Graphics::ScopedSaveState cardArtwork(g);
            g.reduceClipRegion(rect.toNearestInt());
            g.setOpacity(.13f);
            g.drawImageWithin(tileArt,(int)rect.getX(),(int)rect.getY(),
                (int)rect.getWidth(),(int)rect.getHeight(),
                juce::RectanglePlacement::fillDestination);
        }
        const std::array<juce::Colour,5> accents{{Theme::green,Theme::blue,Theme::amber,Theme::pink,Theme::white}};
        const int seed=custom?-entry:entry+1;
        const auto accent=accents[(size_t)(seed%5)];
        const auto cover=juce::Rectangle<float>(215.f,(float)y+5.f,67.f,46.f);
        const juce::Image& coverArt=custom
            ?userArtwork[(size_t)(-entry-1)]:alchemistArtwork;
        if(coverArt.isValid()) {
            // Full-bleed card artwork; graphics clipping keeps rounded card edges.
            juce::Graphics::ScopedSaveState artworkSave(g);
            g.reduceClipRegion(cover.toNearestInt());
            g.drawImageWithin(coverArt,(int)cover.getX(),(int)cover.getY(),
                              (int)cover.getWidth(),(int)cover.getHeight(),
                              juce::RectanglePlacement::centred);
        } else paintCover(g,cover,seed,accent);
        g.setColour(Theme::stroke.withAlpha(.8f));g.drawRoundedRectangle(cover,5.f,1.f);
        const bool loaded=custom
            ?activeUserPreset==userPresets[(size_t)(-entry-1)]
            :entry==processor.loadedFactoryPresetIndex();
        const bool hovered=itemIndex==hoveredCard;
        g.setColour(loaded?Theme::green:hovered?Theme::blue:Theme::stroke);
        g.drawRoundedRectangle(rect,7,hovered?1.6f:1.f);
        Theme::text(g,itemName,{294,y+7,260,24},15,Theme::white,true);
        const auto bankColour=custom?Theme::green:Theme::blue;
        Theme::text(g,itemBank,{294,y+33,210,16},11,bankColour,true);
        // Independent star target: selecting a favorite must not audition the
        // preset or alter any audio/host automation IDs.
        const bool favorite=isFavorite(entry);
        const float starX=(float)getWidth()-57.f,starY=(float)y+28.f;
        juce::Path star;
        for(int point=0;point<10;++point) {
            const float angle=-juce::MathConstants<float>::halfPi
                +point*juce::MathConstants<float>::pi/5.f;
            const float radius=(point%2==0)?9.2f:4.1f;
            const float x=starX+std::cos(angle)*radius;
            const float yy=starY+std::sin(angle)*radius;
            if(point==0)star.startNewSubPath(x,yy);
            else star.lineTo(x,yy);
        }
        star.closeSubPath();
        g.setColour(favorite?Theme::green:Theme::muted.withAlpha(.8f));
        if(favorite)g.fillPath(star);
        else g.strokePath(star,juce::PathStrokeType(1.3f));
        if(loaded){g.setColour(Theme::green);g.fillEllipse((float)getWidth()-29.f,(float)y+25.f,6.f,6.f);}
    }
    if(entries.size()==1 && search.getText().trim().isEmpty()) {
        // A single active factory sound shouldn't produce an unexplained
        // empty browser. Preview the editable cover instead; no fake
        // content, duplicate presets or heavy image loads in paint().
        const int entry=entries[0];
        const bool custom=entry<0;
        const auto art=custom?userArtwork[(size_t)(-entry-1)]:alchemistArtwork;
        const auto frame=juce::Rectangle<float>(229.f,277.f,177.f,167.f);
        g.setColour(Theme::bg);g.fillRoundedRectangle(frame,8.f);
        if(art.isValid()) {
            juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(frame.toNearestInt());
            g.drawImageWithin(art,(int)frame.getX(),(int)frame.getY(),
                (int)frame.getWidth(),(int)frame.getHeight(),
                juce::RectanglePlacement::centred);
        } else paintCover(g,frame,43,Theme::green);
        g.setColour(Theme::green.withAlpha(.40f));
        g.drawRoundedRectangle(frame.reduced(.7f),7.6f,1.15f);
        Theme::text(g,"COVER PREVIEW",{424,282,191,20},10,Theme::green,true);
        Theme::text(g,custom?"YOUR PRESET":"ALCHEMIST",
                    {424,308,193,25},16,Theme::white,true);
        Theme::text(g,"Use SET COVER to", {424,347,190,18},12,Theme::muted);
        Theme::text(g,"personalize this sound.",{424,367,190,18},12,Theme::muted);
        Theme::text(g,"Artwork also becomes",{424,407,196,18},11,Theme::muted);
        Theme::text(g,"your plugin backdrop.",{424,424,196,18},11,Theme::muted);
    }
    if(entries.empty()) {
        Theme::text(g,bank==3?"NO FAVORITES YET":bank==2?"NO SAVED PRESETS":"NO MATCHING PRESETS",
                    {246,222,350,40},15,Theme::muted,true);
        if(bank==3)
            Theme::text(g,"Click the star beside a preset to add it here.",
                {246,255,370,23},11,Theme::muted);
        if(bank==2)
            Theme::text(g,"Save your current rack to build a personal library.",
                {246,255,370,23},11,Theme::muted);
    }
    if((int)entries.size()>6){
        const float railTop=110.f,railHeight=361.f;
        const float thumbHeight=juce::jmax(30.f,railHeight*6.f/(float)entries.size());
        const float travel=railHeight-thumbHeight;
        const float thumbY=railTop+travel*(float)scroll/(float)(entries.size()-6);
        g.setColour(Theme::stroke.withAlpha(.6f));
        g.fillRoundedRectangle(juce::Rectangle<float>((float)getWidth()-12.f,railTop,3.f,railHeight),1.5f);
        g.setColour(Theme::green.withAlpha(.85f));
        g.fillRoundedRectangle(juce::Rectangle<float>((float)getWidth()-12.f,thumbY,3.f,thumbHeight),1.5f);
        Theme::text(g,"SCROLL TO SEE MORE",{260,getHeight()-20,300,16},10,Theme::muted);
    }
}
void PresetBrowser::loadFactoryFromBrowser(int index) {
    if(index<0 || index>=(int)skellpreset::factoryPresets.size())return;
    activeUserPreset=juce::File{};
    const int previousMode=(int)processor.state.getRawParameterValue("mode")->load();
    processor.loadFactoryPreset(index);
    refreshArtwork(); // Cover follows the selected factory sound.
    // Preserve Simple workspace and bypass while A/B auditioning.
    if(previousMode==0 || previousMode==3) {
        if(auto* mode=processor.state.getParameter("mode"))
            mode->setValueNotifyingHost(mode->convertTo0to1((float)previousMode));
    }
    if(onLoaded)onLoaded();
    repaint();
}
void PresetBrowser::loadUserFromBrowser(int index) {
    if(index<0 || index>=(int)userPresets.size())return;
    const int previousMode=(int)processor.state.getRawParameterValue("mode")->load();
    const auto file=userPresets[(size_t)index];
    const auto result=processor.importPreset(file);
    if(result.failed()) {
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            "Cannot load saved preset",result.getErrorMessage());
        return;
    }
    if(previousMode==0 || previousMode==3)
        if(auto* mode=processor.state.getParameter("mode"))
            mode->setValueNotifyingHost(mode->convertTo0to1((float)previousMode));
    activeUserPreset=file;
    refreshArtwork();
    if(onLoaded)onLoaded();
    repaint();
}
void PresetBrowser::auditionEntry(int entry) {
    clearVoiceHistory();
    stopVoiceMode();
    if(entry>=0)loadFactoryFromBrowser(entry);
    else loadUserFromBrowser(-entry-1);
}
void PresetBrowser::mouseDown(const juce::MouseEvent&e) {
    if(e.y>=111 && e.x>=17 && e.x<=185){
        const int idx=(e.y-111)/60;
        if(idx>=0&&idx<banks.size()){bank=idx;scroll=0;repaint();}return;
    }
    if(e.y>=110&&e.x>=207&&e.y<476){
        const auto entries=filtered();const int row=(e.y-110)/61;
        if(row>=0&&row<6 && scroll+row<(int)entries.size()){
            const int entry=entries[(size_t)(scroll+row)];
            if(e.x>=getWidth()-77 && e.x<=getWidth()-38)
                toggleFavorite(entry);
            else
                auditionEntry(entry);
            // Star clicks never change the loaded preset or DSP settings.
        }
    }
}
void PresetBrowser::mouseMove(const juce::MouseEvent& e){
    const int candidate=e.x>=207&&e.y>=110&&e.y<476 ? (e.y-110)/61+scroll : -1;
    const int next=candidate>=0&&candidate<(int)filtered().size()?candidate:-1;
    if(next!=hoveredCard){hoveredCard=next;repaint();}
    setMouseCursor(next>=0?juce::MouseCursor::PointingHandCursor
                          :juce::MouseCursor::NormalCursor);
}
void PresetBrowser::mouseExit(const juce::MouseEvent&){hoveredCard=-1;repaint();}
void PresetBrowser::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& wheel){
    if(e.x<197 || e.y<102 || e.y>486)return;
    const int maxScroll=std::max(0,(int)filtered().size()-6);
    const int next=juce::jlimit(0,maxScroll,scroll+(wheel.deltaY<0?2:-2));
    if(scroll!=next){scroll=next;hoveredCard=-1;repaint();}
}
bool PresetBrowser::keyPressed(const juce::KeyPress& key){
    if(key==juce::KeyPress::escapeKey){setVisible(false);if(onClose)onClose();return true;}
    return false;
}

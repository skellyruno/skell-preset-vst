#pragma once
#include <JuceHeader.h>
#include "../chain/FlPresetImport.h"
#include "Theme.h"
namespace skellpreset::flimport {
// Read data only from known local FL installations, never execute a DLL or
// follow a path embedded in an imported preset. This runs before publication.
inline Bytes installedSoundgoodizerBank(int index){
    if(index<0||index>3)return {};
   #if JUCE_WINDOWS
    const auto imageLine=juce::File::getSpecialLocation(juce::File::globalApplicationsDirectory).getChildFile("Image-Line");
    auto roots=imageLine.findChildFiles(juce::File::findDirectories,false,"FL Studio*");
    roots.sort();
    // Studio's explicit factory root supports non-default FL installations.
    // This is a local environment choice, never a path from a preset.
    const auto custom=juce::SystemStats::getEnvironmentVariable("OPENSTUDIO_FACTORY",{});
    if(custom.isNotEmpty()&&juce::File::isAbsolutePath(custom)){
        const juce::File root(custom);
        if(root.getChildFile("Plugins/Fruity").isDirectory())roots.addIfNotAlreadyThere(root);
    }
    for(int i=roots.size();--i>=0;){
        const auto file=roots[i].getChildFile("Plugins/Fruity/Effects/Soundgoodizer/Data/Presets/"+juce::String::charToString(static_cast<juce::juce_wchar>('a'+index))+".dat");
        juce::FileInputStream stream(file);const auto length=stream.getTotalLength();
        if(!stream.openedOk()||length<1||length>65536)continue;
        Bytes bank(static_cast<std::size_t>(length));
        if(stream.read(bank.data(),static_cast<int>(length))==length&&stream.isExhausted())return bank;
    }
   #endif
    return {};
}
inline Inventory readFile(const juce::File& file) {
    if(file.getSize()<22||file.getSize()>static_cast<juce::int64>(maxFileBytes)){Inventory bad;bad.error="Invalid or oversized FL preset.";return bad;}
    juce::FileInputStream stream(file);const auto size=stream.getTotalLength();
    if(!stream.openedOk()||size<22||size>static_cast<juce::int64>(maxFileBytes)){Inventory bad;bad.error="Cannot read FL preset.";return bad;}
    Bytes bytes(static_cast<std::size_t>(size));
    if(stream.read(bytes.data(),static_cast<int>(size))!=size||!stream.isExhausted()){Inventory bad;bad.error="FL preset changed while reading.";return bad;}
    return inspect(bytes);
}
inline void warning(const juce::String& message) {juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,"FL Studio preset import",message);}
inline void confirm(const juce::String& message,std::function<void()> accepted,std::function<void()> cancelled={}) {
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("Import FL Studio preset").withMessage(message).withButton("Import").withButton("Cancel"),
        [accepted=std::move(accepted),cancelled=std::move(cancelled)](int button){if(button==1){if(accepted)accepted();}else if(cancelled)cancelled();});
}
// A mixer track can contain native and wrapped third-party states. Present the
// real inventory; extraction is a deliberate selection, never a silent partial rack.
inline void chooseRecord(Inventory inv,Effect target,juce::Component& anchor,std::function<void(Settings,bool)> selected,std::function<void()> cancelled={},std::function<void(RackPlan)> selectedRack={}) {
    if(!inv.error.empty()){warning(inv.error);if(cancelled)cancelled();return;}
    struct Choice {Settings settings;juce::String title;};
    std::vector<Choice> choices;juce::PopupMenu menu;
    auto plan=planRack(inv,installedSoundgoodizerBank);const bool canRack=inv.mixer&&selectedRack&&plan.error.empty();
    if(inv.mixer&&selectedRack){
        menu.addSectionHeader("Mixer preset");
        menu.addItem(1000,canRack&&plan.stereoOnly?"Import mixer stereo separation only":canRack?"Import mapped rack ("+juce::String(static_cast<int>(plan.entries.size()))+"/"+juce::String(static_cast<int>(inv.records.size()))+" effects)":"Mapped rack unavailable",canRack);
        menu.addSeparator();
    }
    menu.addSectionHeader(inv.mixer?"Extract ONE effect":"Select FL effect");
    for(std::size_t i=0;i<inv.records.size();++i){
        const auto& record=inv.records[i];const auto prefix=record.mixerSlot>=0?"Slot "+juce::String(record.mixerSlot+1)+": ":"Record "+juce::String(static_cast<int>(i+1))+": ";
        const auto add=[&](Effect wanted,juce::String title){auto s=translate(record,wanted,installedSoundgoodizerBank);const bool supported=s.error.empty();
            choices.push_back({std::move(s),std::move(title)});menu.addItem(static_cast<int>(choices.size()),choices.back().title,supported);};
        if(record.name.empty()&&target==Effect::unknown&&!inv.mixer){
            add(Effect::eq2,prefix+"Fruity Parametric EQ 2 (explicit identity)");
            add(Effect::flangus,prefix+"Fruity Flangus (explicit identity)");
            add(Effect::chorus,prefix+"Fruity Chorus (explicit identity)");
            add(Effect::delay2,prefix+"Fruity Delay 2 (explicit identity)");
            add(Effect::delay3,prefix+"Fruity Delay 3 (explicit identity)");
            add(Effect::delayBank,prefix+"Fruity Delay Bank (explicit identity)");
            add(Effect::compressor,prefix+"Fruity Compressor (explicit identity)");
            add(Effect::limiter,prefix+"Fruity Limiter (explicit identity)");
            add(Effect::maximus,prefix+"Maximus (explicit identity)");
            add(Effect::soundgoodizer,prefix+"Soundgoodizer (explicit identity)");
            add(Effect::reeverb2,prefix+"Fruity Reeverb 2 (explicit identity)");
        }else if(record.name.empty()&&inv.mixer){choices.push_back({translate(record),prefix+"Unnamed mixer effect (unsupported)"});menu.addItem(static_cast<int>(choices.size()),choices.back().title,false);}
        else add(target,prefix+(record.name.empty()?juce::String(label(target))+" (explicit identity)":juce::String(recordDisplayName(record))));
    }
    if(!canRack&&std::none_of(choices.begin(),choices.end(),[](const Choice& c){return c.settings.error.empty();})){
        juce::String message="No supported matching effect.\n\n";
        for(const auto& c:choices)message+=c.title+": "+juce::String(c.settings.error)+"\n";
        warning(message);if(cancelled)cancelled();return;
    }
    // A known target with one matching record needs no chooser or second click.
    if(!canRack&&target!=Effect::unknown){
        const Choice* only=nullptr;int count=0;
        for(const auto& c:choices)if(c.settings.error.empty()){only=&c;++count;}
        if(count==1&&only){selected(only->settings,inv.mixer);return;}
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&anchor),[choices=std::move(choices),mixer=inv.mixer,plan=std::move(plan),canRack,selectedRack=std::move(selectedRack),selected=std::move(selected),cancelled=std::move(cancelled)](int id){
        if(id==1000&&canRack){selectedRack(std::move(plan));return;}
        if(id>0&&static_cast<std::size_t>(id)<=choices.size()&&choices[static_cast<std::size_t>(id-1)].settings.error.empty())selected(choices[static_cast<std::size_t>(id-1)].settings,mixer);
        else if(cancelled)cancelled();
    });
}
class ImportIcon final:public juce::Button {
public:
    ImportIcon():juce::Button("Import FL Studio preset") {setTooltip("Import FL Studio preset (.fst) into this effect");setWantsKeyboardFocus(true);}
    void paintButton(juce::Graphics& g,bool hover,bool down) override {
        const auto r=getLocalBounds().toFloat().reduced(1.f);
        Theme::panelBox(g,r,5.f);
        if(hover||down||hasKeyboardFocus(true)){g.setColour(Theme::amber.withAlpha(.12f));g.fillRoundedRectangle(r,5.f);}
        const auto colour=Theme::amber.withAlpha(isEnabled()?(hover?1.f:.88f):.35f);
        Theme::fittedText(g,"FL",getLocalBounds().withTrimmedRight(17).reduced(3,1),11.f,colour,true,juce::Justification::centred);
        const float x=r.getRight()-10.f,y=r.getCentreY();g.setColour(colour);
        juce::Path arrow;arrow.startNewSubPath(x,y-7.f);arrow.lineTo(x,y+1.f);arrow.startNewSubPath(x-3.f,y-2.f);arrow.lineTo(x,y+1.f);arrow.lineTo(x+3.f,y-2.f);
        arrow.startNewSubPath(x-5.f,y+3.f);arrow.lineTo(x-5.f,y+6.f);arrow.lineTo(x+5.f,y+6.f);arrow.lineTo(x+5.f,y+3.f);g.strokePath(arrow,juce::PathStrokeType(1.3f));
    }
};
} // namespace skellpreset::flimport

#pragma once
#include "fixtures/NativeFlStates.h"
#include "../Source/ui/ChainPanel.h"
inline bool auditImportedControls(SkellPresetAudioProcessor& p,SkellPresetAudioProcessorEditor& editor,const juce::File& folder){
    bool ok=true;
    for(int type:{54,55,56,57}){
        const auto native=nativeFlFixture::make(type);
        skellpreset::flimport::Settings settings;
        settings.effect=static_cast<skellpreset::flimport::Effect>(8+type-54);settings.nativeState=native.original;settings.nativeBank=native.bank;
        const auto result=p.importFlEffect(0,settings,true);if(result.failed()){std::fprintf(stderr,"Native controls import: %s\n",result.getErrorMessage().toRawUTF8());return false;}
        p.setSlotOn(0,true);editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
        auto find=[&](auto&& self,juce::Component& c,const juce::String& id)->juce::Component*{if(c.getComponentID()==id)return &c;for(auto* child:c.getChildren())if(auto* match=self(self,*child,id))return match;return nullptr;};
        const auto initial=p.nativeFlControls(0);auto* slider=dynamic_cast<juce::Slider*>(find(find,editor,"native-fl-control-0"));
        if(initial.empty()||!slider||!slider->isVisible())return false;
        const int value=initial[0].value==initial[0].maximum?initial[0].minimum:initial[0].value+1;
        slider->setValue(value,juce::sendNotificationSync);
        const auto changed=p.nativeFlControls(0);if(changed.empty()||changed[0].value!=value)return false;
        for(int scale:{70,100}){
            const auto shot=skellcore::ui::headless::capture(editor,scale==70?818:1168,scale==70?482:688);
            ok&=shot.image.isValid()&&skellcore::ui::headless::writePng(shot.image,folder.getChildFile("imported-controls-"+juce::String(type)+"-"+juce::String(scale)+".png"));
        }
        if(type==55){
            juce::TextButton* lastPage=nullptr;
            auto findPage=[&](auto&& self,juce::Component& c)->void{if(auto* button=dynamic_cast<juce::TextButton*>(&c))if(button->isVisible()&&button->getButtonText()=="PAGE 6")lastPage=button;for(auto* child:c.getChildren())self(self,*child);};findPage(findPage,editor);
            if(!lastPage)return false;lastPage->onClick();
            auto* finalControl=dynamic_cast<juce::Slider*>(find(find,editor,"native-fl-control-58"));if(!finalControl||!finalControl->isVisible())return false;
            const auto shot=skellcore::ui::headless::capture(editor,1168,688);
            ok&=shot.image.isValid()&&skellcore::ui::headless::writePng(shot.image,folder.getChildFile("imported-maximus-page6-100.png"));
        }
        if(type<=56){
            auto* live=dynamic_cast<juce::TextButton*>(find(find,editor,"native-recording"));if(!live||!live->isVisible())return false;
            const int before=p.getLatencySamples();live->onClick();if(!p.nativeFlRecording(0)||p.getLatencySamples()>before)return false;
            const auto shot=skellcore::ui::headless::capture(editor,1168,688);
            ok&=shot.image.isValid()&&skellcore::ui::headless::writePng(shot.image,folder.getChildFile("native-recording-"+juce::String(type)+"-100.png"));
            live->onClick();if(p.nativeFlRecording(0)||p.getLatencySamples()!=before)return false;
        }
        const auto package=folder.getChildFile("control-recall-"+juce::String(type)+".skellpreset");
        if(p.exportPreset(package).failed()||p.importPreset(package).failed()||p.nativeFlControls(0)[0].value!=value)return false;
        if(!package.deleteFile())return false;
    }
    {
        juce::MemoryOutputStream preset;preset.write("VST3",4);preset.writeInt(1);preset.write("A7E9D53C2B4D4A7ABF134A81E27C6D18",32);preset.writeInt64(48);preset.write("List",4);preset.writeInt(1);preset.write("Comp",4);preset.writeInt64(48);preset.writeInt64(0);
        p.clearRackToEmpty();
        const auto imported=p.importHostedPreset(0,preset.getMemoryBlock(),false,"Skell Missing Fixture - Must Not Exist.vst3","Unavailable VST3 test effect");
        if(imported.failed()||!p.missingHostedVST3(0))return false;
        editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
        const auto shot=skellcore::ui::headless::capture(editor,1168,688);
        ok&=shot.image.isValid()&&skellcore::ui::headless::writePng(shot.image,folder.getChildFile("missing-vst3-100.png"));
        const auto file=folder.getChildFile("missing-vst3.skellpreset");
        if(p.exportPreset(file).failed()||p.importPreset(file).failed()||!p.missingHostedVST3(0))return false;
        if(!file.deleteFile())return false;
    }
    ChainPanel* rack=nullptr;
    auto findRack=[&](auto&& self,juce::Component& c)->void{if(auto* r=dynamic_cast<ChainPanel*>(&c))rack=r;for(auto* child:c.getChildren())self(self,*child);};findRack(findRack,editor);
    if(!rack)return false;
    const juce::StringArray files{folder.getChildFile("single-effect.fst").getFullPathName()};
    if(!rack->isInterestedInFileDrag(files)||rack->isInterestedInFileDrag({"test.exe"})||rack->isInterestedInFileDrag({"a.fst","b.fst"}))return false;
    editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
    const auto target=rack->matchFeedbackBounds(0).getCentre();rack->fileDragEnter(files,target.x,target.y);
    const auto drop=skellcore::ui::headless::capture(editor,1168,688);
    ok&=drop.image.isValid()&&skellcore::ui::headless::writePng(drop.image,folder.getChildFile("rack-preset-drop-100.png"));
    auto original=rack->onFileDrop;int received=-1;rack->onFileDrop=[&](const auto&,int slot){received=slot;};
    rack->filesDropped(files,target.x,target.y);rack->onFileDrop=std::move(original);
    return ok&&received==0;
}

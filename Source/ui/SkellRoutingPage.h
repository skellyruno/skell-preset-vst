#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include "SkellActionButton.h"
#include "SkellAuxRacksPage.h"
#include "../PluginProcessor.h"
#include "../chain/EffectRegistry.h"
#include <array>
#include <functional>
#include <cmath>
class SkellRoutingPage final:public juce::Component {
    using P=SkellPresetAudioProcessor;
public:
    explicit SkellRoutingPage(P& p):processor(p),auxRacks(p){
        source.addItem("Your vocal (default)",1);source.addItem("Raw microphone",2);
        source.addItem("Effect input",3);source.addItem("External DAW input",4);
        for(int lane=1;lane<=P::auxRackCount;++lane)source.addItem("Rack "+juce::String(lane)+" (pre-return)",4+lane);
        source.setSelectedId(1,juce::dontSendNotification);
        source.setTooltip("Rack keys use the earlier completed pre-return signal, even when muted. Source latency must not exceed the target timeline. Invalid rack keys are silent. Link or update to apply.");
        addAndMakeVisible(source);source.onChange=[this]{refresh();};
        connect.setButtonText("CONNECT");disconnect.setButtonText("DISCONNECT");
        edit.setButtonText("EDIT EFFECT");back.setButtonText("CLOSE");add.setButtonText("+ ADD EFFECT");add.setTooltip("Link an existing effect or insert a new sidechained effect");add.onClick=[this]{showAddMenu();};
        for(auto* b:{&connect,&disconnect,&edit,&back,&add})addAndMakeVisible(*b);
        connect.onClick=[this]{
            const bool same=valid(target) && isConnected(target) && source.getSelectedId()==committedSource(target);
            apply(!same);
        };disconnect.onClick=[this]{apply(false);};
        disconnect.setVisible(false);
        edit.onClick=[this]{if(valid(target) && onEdit)onEdit(target);};
        back.onClick=[this]{if(onClose)onClose();};
        for(int i=0;i<P::slotCount;++i){
            auto& b=targets[(size_t)i];addAndMakeVisible(b);b.setComponentID("header-control");
            b.onClick=[this,i]{selectTarget(i);};
        }
        addChildComponent(auxRacks);addAndMakeVisible(viewSwitch);viewSwitch.onClick=[this]{showRackView(!rackView);};
        auxRacks.onBeforeChange=[this]{if(onBeforeChange)onBeforeChange();};auxRacks.onAfterChange=[this]{if(onAfterChange)onAfterChange();};auxRacks.onEdit=[this](int s){if(onEdit)onEdit(s);};
        applyTheme();setVisible(false);
    }
    std::function<void()> onClose,onBeforeChange,onAfterChange;
    std::function<void(int)> onEdit;
    void applyTheme(){
        source.setColour(juce::ComboBox::backgroundColourId,Theme::panelAlt);
        source.setColour(juce::ComboBox::textColourId,Theme::white);
        source.setColour(juce::ComboBox::outlineColourId,Theme::stroke);
        source.setColour(juce::ComboBox::arrowColourId,Theme::green);
        for(auto& b:targets){
            b.setColour(juce::TextButton::buttonColourId,Theme::panelAlt);
            b.setColour(juce::TextButton::buttonOnColourId,Theme::green.withAlpha(.22f));
            b.setColour(juce::TextButton::textColourOffId,Theme::white);
            b.setColour(juce::TextButton::textColourOnId,Theme::green);
        }
        repaint();
    }
    void open(int physical){
        target=-1;lastCommittedSource=0;source.setSelectedId(1,juce::dontSendNotification);
        setVisible(true);
        if(!valid(physical)){
            for(int i=0;i<processor.activeSlotCount();++i){
                const int id=processor.slotIdAt(i);
                if(isConnected(id)){physical=id;break;}
            }
        }
        selectTarget(physical);showRackView(true);refresh();
    }
    void selectTarget(int physical){
        target=valid(physical)?physical:-1;
        lastCommittedSource=target>=0?committedSource(target):0;
        if(target>=0)source.setSelectedId(lastCommittedSource,juce::dontSendNotification);
        refresh();
    }
    bool isConnected(int id) const{
        return valid(id) && read(slotPrefix(id)+P::sidechainEnableSuffix(processor.slotType(id)))>.5f;
    }
    bool valid(int id) const{
        if(id<0 || id>=P::slotCount || !P::supportsEffectSidechain(processor.slotType(id)))return false;
        for(int i=0;i<processor.activeSlotCount();++i)if(processor.slotIdAt(i)==id)return true;
        return false;
    }
    bool refresh(){
        if(rackView)return auxRacks.refresh();
        bool changed=false;
        if(target>=0 && !valid(target)){target=-1;changed=true;}
        for(int id=0;id<P::slotCount;++id){
            auto& b=targets[(size_t)id];int position=-1;
            for(int n=0;n<processor.activeSlotCount();++n)if(processor.slotIdAt(n)==id){position=n;break;}
            const int type=processor.slotType(id);
            const bool show=position>=0 && visibleTarget(id);
            if(b.isVisible()!=show){b.setVisible(show);changed=true;}
            if(!show)continue;
            const auto name=processor.moduleDisplayName(type);
            const juce::String label=juce::String(position+1).paddedLeft('0',2)+"  "+name+(isConnected(id)?"  /  LINKED":"  /  PREVIEW");
            if(b.getButtonText()!=label){b.setButtonText(label);changed=true;}
            const bool eligible=valid(id);
            if(b.isEnabled()!=eligible){b.setEnabled(eligible);changed=true;}
            if(b.getToggleState()!=(id==target)){b.setToggleState(id==target,juce::dontSendNotification);changed=true;}
            const auto bounds=targetBounds(position);
            if(b.getBounds()!=bounds){b.setBounds(bounds);changed=true;}
        }
        const bool available=valid(target);
        const int committed=available?committedSource(target):0;
        // Follow host automation unless the user is intentionally previewing another source.
        if(available && lastCommittedSource!=0 && committed!=lastCommittedSource &&
           source.getSelectedId()==lastCommittedSource)
            source.setSelectedId(committed,juce::dontSendNotification);
        lastCommittedSource=committed;
        const bool linked=available && isConnected(target);
        const bool pending=available && (!linked || source.getSelectedId()!=committed);
        connect.setEnabled(available);disconnect.setVisible(false);edit.setEnabled(available);
        const unsigned count=processor.liveScopeSampleCount();
        const unsigned now=juce::Time::getMillisecondCounter();
        if(count!=lastAudioCount){lastAudioCount=count;lastAudioTick=now;}
        const bool audioFresh=lastAudioTick!=0u && (unsigned)(now-lastAudioTick)<400u;
        const float raw=linked && audioFresh?processor.getSlotDuckReductionDb(target):0.f;
        const float nextReduction=std::isfinite(raw)?std::round(10.f*juce::jlimit(0.f,96.f,raw))*.1f:0.f;
        const bool meterChanged=displayedReduction!=nextReduction;
        displayedReduction=nextReduction;
        const int preview=source.getSelectedId();
        changed|=paintTarget!=target || paintPreview!=preview || paintCommitted!=committed || paintLinked!=linked;
        paintTarget=target;paintPreview=preview;paintCommitted=committed;paintLinked=linked;
        const auto label=linked?(pending?"UPDATE SOURCE":"REMOVE SIDECHAIN"):"ADD SIDECHAIN";
        if(connect.getButtonText()!=label){connect.setButtonText(label);changed=true;}
        source.setEnabled(available);
        // A stable page needs no repaint; live metering invalidates only its own region.
        if(changed)repaint();else if(meterChanged)repaint(30,347,244,76);
        return changed || meterChanged;
    }
    void resized() override{
        viewSwitch.setBounds(getWidth()-243,18,112,32);auxRacks.setBounds(12,94,getWidth()-24,getHeight()-106);
        back.setBounds(getWidth()-122,18,102,32);add.setBounds(318,106,getWidth()-342,32);source.setBounds(30,139,244,42);
        connect.setBounds(30,235,244,44);disconnect.setBounds({});edit.setBounds(30,288,244,34);
        refresh();
    }
    void paint(juce::Graphics& g) override{
        Theme::selectFor(processor.state);
        Theme::panelBox(g,getLocalBounds().toFloat(),9.f);
        Theme::fittedText(g,"SIDECHAIN",{24,18,530,36},26.f,Theme::white,true);
        Theme::fittedText(g,rackView?"Independent parallel sends / up to 16 effects shared with the main rack":"Add the effects you want to duck. Existing rack order is preserved.",{24,57,getWidth()-48,23},13.f,Theme::muted);
        g.setColour(Theme::stroke);g.drawHorizontalLine(88,24.f,(float)getWidth()-24.f);
        if(rackView)return;
        Theme::panelBox(g,{18.f,103.f,268.f,408.f},8.f);
        Theme::text(g,"SOURCE",{30,111,244,25},14.f,Theme::white,true);
        Theme::panelBox(g,{306.f,98.f,(float)getWidth()-324.f,411.f},8.f);
        if(valid(target)){
            const bool linked=isConnected(target);
            const bool same=linked && source.getSelectedId()==committedSource(target);
            Theme::fittedText(g,processor.moduleDisplayName(processor.slotType(target)),
                {30,187,244,23},15.f,Theme::white,true);
            Theme::text(g,same?"LINKED":linked?"SOURCE CHANGED":"NOT LINKED",{30,211,244,19},11.5f,same?Theme::green:Theme::muted,true);
            Theme::text(g,"DUCKING",{30,347,244,20},11.f,Theme::muted,true);
            const float reduction=linked?displayedReduction:0.f;
            Theme::text(g,juce::String(reduction,1)+" dB",{30,369,244,30},22.f,Theme::white,true);
            const juce::Rectangle<float> meter(30.f,405.f,244.f,8.f);
            g.setColour(Theme::stroke);g.fillRoundedRectangle(meter,4.f);
            const float fill=meter.getWidth()*juce::jlimit(0.f,1.f,std::abs(reduction)/24.f);
            if(fill>0.f){g.setColour(Theme::green);g.fillRoundedRectangle(meter.withWidth(fill),4.f);}
            Theme::fittedText(g,"Linked effects reduce their wet signal.",{30,430,244,24},12.f,Theme::muted);
        }else{
            Theme::fittedText(g,"Add an effect to start.",{30,190,244,35},13.f,Theme::muted);
        }
        int linkedCount=0;
        for(int i=0;i<processor.activeSlotCount();++i)if(isConnected(processor.slotIdAt(i)))++linkedCount;
        if(linkedCount==0&&!valid(target)){
            Theme::fittedText(g,"Your sidechain rack is empty",{318,191,getWidth()-342,32},19.f,Theme::white,true,juce::Justification::centred);
            Theme::fittedText(g,"Add an existing effect or create a new one.",{318,230,getWidth()-342,24},13.f,Theme::muted,false,juce::Justification::centred);
        }
        Theme::fittedText(g,juce::String(linkedCount)+" linked effects",{318,482,getWidth()-342,19},12.f,Theme::muted);
        Theme::fittedText(g,"External needs a DAW input. Rack keys need an earlier, latency-compatible source.",
            {24,getHeight()-37,getWidth()-48,22},11.f,Theme::muted);
    }
    bool testAddRackForTest(){
        const auto count=processor.activeSlotCount();
        int existing=-1;for(int i=0;i<count;++i){const auto id=processor.slotIdAt(i);if(valid(id)&&!isConnected(id)){existing=id;break;}}
        if(existing<0||!addChoice(existing+1)||!isConnected(existing))return false;
        const auto type=processor.slotType(existing);const auto wet=read(slotPrefix(existing)+"wet");
        selectTarget(existing);apply(false,false);
        if(isConnected(existing)||processor.slotType(existing)!=type||read(slotPrefix(existing)+"wet")!=wet)return false;
        if(!addChoice(100+P::StudioDelayFX)||!valid(target)||!isConnected(target)||processor.slotType(target)!=P::StudioDelayFX)return false;
        return processor.activeSlotCount()>=count;
    }
    bool testConnectionForTest(int id){
        showRackView(false);if(!valid(id))return false;
        const auto prefix=slotPrefix(id);
        const auto suffix=prefix+P::sidechainEnableSuffix(processor.slotType(id));
        const float oldOn=read(suffix),oldExternal=read(prefix+"duckExternal"),oldSource=read(prefix+"duckSource"),oldRack=read(prefix+"duckRack");
        selectTarget(id);source.setSelectedId(4,juce::dontSendNotification);
        const bool unchanged=read(suffix)==oldOn && read(prefix+"duckExternal")==oldExternal;
        apply(true,false);const bool linked=isConnected(id) && read(prefix+"duckExternal")>.5f;
        const bool unlinkLabel=connect.getButtonText()=="REMOVE SIDECHAIN";
        source.setSelectedId(2,juce::dontSendNotification);refresh();
        const bool previewSafe=isConnected(id) && read(prefix+"duckExternal")>.5f &&
            connect.getButtonText()=="UPDATE SOURCE";
        apply(true,false);
        const bool updated=isConnected(id) && read(prefix+"duckExternal")<.5f && read(prefix+"duckSource")==1.f;
        // A host change must follow the committed source when no preview is pending.
        set(prefix+"duckSource",2.f);refresh();
        const bool hostFollow=source.getSelectedId()==3;
        source.setSelectedId(1,juce::dontSendNotification);refresh();
        set(prefix+"duckSource",0.f);set(prefix+"duckExternal",1.f);refresh();
        const bool previewPreserved=source.getSelectedId()==1 && committedSource(id)==4 &&
            connect.getButtonText()=="UPDATE SOURCE";
        apply(false,false);const bool removed=!isConnected(id);
        set(suffix,oldOn);set(prefix+"duckExternal",oldExternal);set(prefix+"duckSource",oldSource);set(prefix+"duckRack",oldRack);
        refresh();const bool stable=!refresh();
        return unchanged&&linked&&unlinkLabel&&previewSafe&&updated&&hostFollow&&previewPreserved&&removed&&stable;
    }
private:
    P& processor;int target=-1,lastCommittedSource=0;
    SkellAuxRacksPage auxRacks;SkellActionButton viewSwitch{"LINKS"};bool rackView=false;
    void showRackView(bool enabled){rackView=enabled;auxRacks.setVisible(enabled);viewSwitch.setButtonText(enabled?"LINKS":"RACKS");
        for(juce::Component* b:std::array<juce::Component*,4>{&source,&connect,&edit,&add})b->setVisible(!enabled);
        if(enabled)for(auto& b:targets)b.setVisible(false);
        refresh();auxRacks.resized();repaint();}
    unsigned lastAudioCount=0,lastAudioTick=0;
    float displayedReduction=0.f;
    int paintTarget=-2,paintPreview=-1,paintCommitted=-1;
    bool paintLinked=false;
    juce::ComboBox source;
    SkellActionButton connect,disconnect,edit,back,add;
    std::array<SkellActionButton,P::slotCount> targets;
    static juce::String slotPrefix(int id){return "s"+juce::String(id+1)+"_";}
    float read(const juce::String& id) const{if(auto* p=processor.state.getRawParameterValue(id))return p->load();return 0.f;}
    void set(const juce::String& id,float v){
        if(auto* p=processor.state.getParameter(id)){
            const auto n=p->convertTo0to1(v);
            if(std::abs(p->getValue()-n)<1.e-6f)return;
            p->beginChangeGesture();p->setValueNotifyingHost(n);p->endChangeGesture();
        }
    }
    juce::Rectangle<int> targetBounds(int position) const{
        int count=0,displayIndex=0;
        for(int i=0;i<processor.activeSlotCount();++i){
            if(!visibleTarget(processor.slotIdAt(i)))continue;
            if(i<position)++displayIndex;
            ++count;
        }
        const int rows=juce::jlimit(1,8,(count+1)/2);
        const int col=displayIndex/rows,row=displayIndex%rows;
        const int columnWidth=juce::jmax(1,(getWidth()-342-12)/2);
        return {318+col*(columnWidth+12),148+row*40,columnWidth,35};
    }
    bool visibleTarget(int id) const {return valid(id)&&(id==target||isConnected(id));}
    bool canInsert() const {
        for(int i=0;i<processor.activeSlotCount();++i)if(processor.slotType(processor.slotIdAt(i))==P::ExternalVST3)return false;
        if(processor.activeSlotCount()<P::slotCount)return true;
        for(int i=0;i<processor.activeSlotCount();++i)if(processor.slotType(processor.slotIdAt(i))==P::Empty)return true;
        return false;
    }
    void showAddMenu(){
        juce::PopupMenu menu,existing,fresh;int existingCount=0;
        for(int i=0;i<processor.activeSlotCount();++i){const int id=processor.slotIdAt(i);
            if(valid(id)&&!isConnected(id)){existing.addItem(1+id,juce::String(i+1)+"  "+processor.moduleDisplayName(processor.slotType(id)));++existingCount;}}
        if(existingCount)menu.addSubMenu("Link existing effect",existing);
        for(const auto* category:{"Space","Dynamics","Tone","Motion","Pitch","Vocal"}){
            juce::PopupMenu group;int n=0;
            for(const auto& effect:skellpreset::registry::effects)
                if(juce::String(effect.category)==category&&P::supportsEffectSidechain(effect.id)&&skellpreset::registry::recommended(effect.id)){group.addItem(100+effect.id,processor.moduleDisplayName(effect.id));++n;}
            if(n)fresh.addSubMenu(category,group);
        }
        menu.addSubMenu("Insert new effect",fresh,canInsert());
        juce::Component::SafePointer<SkellRoutingPage> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&add),[safe](int choice){if(safe&&safe->isVisible()&&choice>0)safe->addChoice(choice);});
    }
    bool addChoice(int choice){
        // The sidechain rack references real physical slots, never a second
        // copy of their DSP. New effects occupy an empty slot or append one.
        int id=choice-1;
        if(choice>=100){
            const int type=choice-100;
            if(!P::supportsEffectSidechain(type)||!canInsert())return false;
            id=-1;
            for(int i=0;i<processor.activeSlotCount();++i){const int s=processor.slotIdAt(i);if(processor.slotType(s)==P::Empty){id=s;break;}}
            if(onBeforeChange)onBeforeChange();
            if(id<0)id=processor.appendRackSlot();
            if(id<0)return false;
            processor.setSlotOn(id,false);processor.setSlotType(id,type);set(slotPrefix(id)+"wet",1.f);
            selectTarget(id);source.setSelectedId(1,juce::dontSendNotification);apply(true,false);processor.setSlotOn(id,true);
            if(onAfterChange)onAfterChange();
        }else{
            if(!valid(id)||isConnected(id))return false;
            selectTarget(id);source.setSelectedId(1,juce::dontSendNotification);apply(true);
        }
        refresh();return isConnected(id);
    }
    int committedSource(int id) const {
        const auto prefix=slotPrefix(id);
        const int rack=juce::jlimit(0,P::auxRackCount,(int)read(prefix+"duckRack"));
        return read(prefix+"duckExternal")>.5f?4:rack>0?4+rack:juce::jlimit(1,3,1+(int)read(prefix+"duckSource"));
    }
    void apply(bool on,bool journal=true){
        if(!valid(target))return;
        const bool changed=on!=isConnected(target) || (on && source.getSelectedId()!=committedSource(target));
        if(!changed)return;
        if(journal && onBeforeChange)onBeforeChange();
        const auto prefix=slotPrefix(target);
        if(on){
            const int chosen=source.getSelectedId();
            set(prefix+"duckSource",(float)juce::jlimit(0,2,chosen-1));
            set(prefix+"duckExternal",chosen==4?1.f:0.f);
            set(prefix+"duckRack",(float)juce::jlimit(0,P::auxRackCount,chosen-4));
        }
        set(prefix+P::sidechainEnableSuffix(processor.slotType(target)),on?1.f:0.f);
        if(journal && onAfterChange)onAfterChange();
        refresh();
    }
};

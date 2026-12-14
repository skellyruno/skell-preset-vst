#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include "SkellActionButton.h"
#include "../PluginProcessor.h"
#include "../chain/EffectRegistry.h"

// Each column owns a real serial send path. The rack uses the existing
// sixteen physical effect engines, not three more preallocated engine banks.
class SkellAuxRacksPage final : public juce::Component {
    using P=SkellPresetAudioProcessor;
    struct Column : juce::Component {
        juce::Component content;
        juce::Viewport viewport;
        SkellActionButton add{"+ ADD EFFECT"}, power{"ON"},tap{"TAP: MIC"},join{"RETURN: END"},place{"INSERT AT..."};
        P* processor=nullptr;int lane=0;
        juce::Slider send,returnGain;
        std::array<SkellActionButton,P::slotCount> rows,move;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sendAttachment,returnAttachment;
        Column(){
            addAndMakeVisible(add);addAndMakeVisible(power);addAndMakeVisible(tap);addAndMakeVisible(join);addAndMakeVisible(place);place.setTooltip("Place this rack before a chosen main effect, with a latency-aligned inline return. Stop playback before topology changes.");tap.setTooltip("Tap post-MIC or the main chain before the first assigned effect. Stop playback before topology changes.");join.setTooltip("End: sum at output. Inline: sum immediately after the last assigned effect, before later main effects. Stop playback before topology changes.");addAndMakeVisible(send);addAndMakeVisible(returnGain);
            viewport.setViewedComponent(&content,false);viewport.setScrollBarsShown(true,false);addAndMakeVisible(viewport);
            for(auto* s:{&send,&returnGain}){s->setSliderStyle(juce::Slider::LinearHorizontal);s->setTextBoxStyle(juce::Slider::TextBoxRight,false,45,20);}
            for(int i=0;i<P::slotCount;++i){content.addChildComponent(rows[(size_t)i]);content.addChildComponent(move[(size_t)i]);move[(size_t)i].setButtonText("X");move[(size_t)i].setTooltip("Move effect back to main rack");}
        }
        void resized() override {const int w=getWidth(),h=getHeight();power.setBounds(w-67,9,57,26);const int half=juce::jmax(1,(w-24)/2);tap.setBounds(10,38,half,25);join.setBounds(14+half,38,juce::jmax(1,w-24-half),25);place.setBounds(10,67,w-20,25);send.setBounds(10,113,w-20,25);returnGain.setBounds(10,160,w-20,25);viewport.setBounds(10,196,w-20,juce::jmax(1,h-243));add.setBounds(10,h-40,w-20,30);}
        void paint(juce::Graphics& g) override {
            if(processor)Theme::selectFor(processor->state);
            const auto w=getWidth();
            Theme::panelBox(g,getLocalBounds().toFloat(),8.f);
            Theme::fittedText(g,"SIDECHAIN "+juce::String(lane),{10,8,w-81,27},15.f,Theme::green,true);
            Theme::text(g,"SEND LEVEL",{10,93,w-20,18},10.f,Theme::muted,true);
            Theme::text(g,"RETURN LEVEL",{10,140,w-20,18},10.f,Theme::muted,true);
        }
    };
public:
    explicit SkellAuxRacksPage(P& p):processor(p){
        rackViewport.setViewedComponent(&columnStrip,false);rackViewport.setScrollBarsShown(false,true);addAndMakeVisible(rackViewport);
        addAndMakeVisible(addRack);addRack.onClick=[this]{
            for(int lane=1;lane<=P::auxRackCount;++lane)if(!exists(lane)){
                before();processor.setAuxRackEnabled(lane,true);after();refresh();rackViewport.setViewPosition(columns[(size_t)(lane-1)].getX(),0);return;
            }
        };
        for(int i=0;i<P::auxRackCount;++i){const auto k=(size_t)i;auto& c=columns[k];const int lane=i+1;
            c.processor=&processor;c.lane=lane;columnStrip.addChildComponent(c);c.add.onClick=[this,lane]{showAdd(lane);};c.place.onClick=[this,lane]{showPlace(lane);};
            c.power.onClick=[this,lane]{before();processor.setAuxRackEnabled(lane,!processor.auxRackEnabled(lane));after();refresh();};
            c.tap.onClick=[this,lane]{before();processor.setAuxRackTapMain(lane,!processor.auxRackTapMain(lane));after();refresh();};
            c.join.onClick=[this,lane]{before();processor.setAuxRackInlineReturn(lane,!processor.auxRackInlineReturn(lane));after();refresh();};
            const auto prefix="auxRack"+juce::String(lane);
            c.sendAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,prefix+"Send",c.send);
            c.returnAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,prefix+"Return",c.returnGain);
            for(int s=0;s<P::slotCount;++s){c.rows[(size_t)s].onClick=[this,s]{if(onEdit)onEdit(s);};c.move[(size_t)s].onClick=[this,s]{before();processor.assignAuxLane(s,0);after();refresh();};}
        }
    }
    std::function<void()> onBeforeChange,onAfterChange;
    std::function<void(int)> onEdit;
    bool focusLaneForTest(int lane){
        if(lane<1||lane>P::auxRackCount||!exists(lane))return false;
        refresh();auto& c=columns[(size_t)(lane-1)];rackViewport.setViewPosition(c.getX(),0);
        return rackViewport.getViewArea().contains(c.getBounds());
    }
    bool refresh(){
        Theme::selectFor(processor.state);
        auto& bar=rackViewport.getHorizontalScrollBar();
        if(bar.findColour(juce::ScrollBar::thumbColourId)!=Theme::green.withAlpha(.55f)){
            bar.setColour(juce::ScrollBar::thumbColourId,Theme::green.withAlpha(.55f));
            bar.setColour(juce::ScrollBar::trackColourId,Theme::panelAlt);
        }
        bool changed=false;int visible=0;const auto width=juce::jmax(1,(getWidth()-24-2*8)/3);
        int totalVisible=0;for(int lane=1;lane<=P::auxRackCount;++lane)if(exists(lane))++totalVisible;
        const int stripWidth=juce::jmax(rackViewport.getWidth(),totalVisible*(width+8)-8);
        const int stripHeight=juce::jmax(1,rackViewport.getHeight()-(totalVisible>3?rackViewport.getScrollBarThickness():0));
        if(columnStrip.getWidth()!=stripWidth||columnStrip.getHeight()!=stripHeight){columnStrip.setSize(stripWidth,stripHeight);changed=true;}
        for(int i=0;i<P::auxRackCount;++i){const int lane=i+1;auto& c=columns[(size_t)i];const bool show=exists(lane);
            if(c.isVisible()!=show){c.setVisible(show);changed=true;}
            if(!show)continue;
            const auto rect=juce::Rectangle<int>(visible*(width+8),0,width,stripHeight);++visible;
            if(c.getBounds()!=rect){c.setBounds(rect);changed=true;}
            const auto label=processor.auxRackEnabled(lane)?"ON":"MUTED";
            if(c.power.getButtonText()!=label){c.power.setButtonText(label);changed=true;}
            c.power.setToggleState(processor.auxRackEnabled(lane),juce::dontSendNotification);
            const auto tapLabel=processor.auxRackTapMain(lane)?"TAP: MAIN":"TAP: MIC";
            if(c.tap.getButtonText()!=tapLabel){c.tap.setButtonText(tapLabel);changed=true;}
            const auto joinLabel=processor.auxRackInlineReturn(lane)?"RETURN: IN":"RETURN: END";
            if(c.join.getButtonText()!=joinLabel){c.join.setButtonText(joinLabel);changed=true;}
            int row=0;
            for(int s=0;s<P::slotCount;++s){const auto k=(size_t)s;const bool assigned=active(s)&&processor.auxLane(s)==lane&&processor.slotType(s)!=P::Empty;
                if(c.rows[k].isVisible()!=assigned){c.rows[k].setVisible(assigned);c.move[k].setVisible(assigned);changed=true;}}
            const auto cw=juce::jmax(1,c.viewport.getWidth()-14);
            for(int pos=0;pos<processor.activeSlotCount();++pos){const int s=processor.slotIdAt(pos);if(processor.auxLane(s)!=lane||processor.slotType(s)==P::Empty)continue;
                auto& b=c.rows[(size_t)s];const auto name=processor.moduleDisplayName(processor.slotType(s));
                if(b.getButtonText()!=name){b.setButtonText(name);changed=true;}
                const juce::Rectangle<int> r(0,row*35,juce::jmax(1,cw-30),30);if(b.getBounds()!=r){b.setBounds(r);changed=true;}c.move[(size_t)s].setBounds(cw-26,row*35,26,30);++row;}
            c.content.setSize(cw,juce::jmax(c.viewport.getHeight(),row*35));
            c.place.setEnabled(row>0);
            juce::String placement="INSERT AT...";
            if(row>0&&processor.auxRackTapMain(lane)&&processor.auxRackInlineReturn(lane)){
                int last=-1;for(int pos=0;pos<processor.activeSlotCount();++pos){const int id=processor.slotIdAt(pos);if(processor.auxLane(id)==lane&&processor.slotType(id)!=P::Empty)last=pos;}
                if(last>=0){placement="AT END";for(int pos=last+1;pos<processor.activeSlotCount();++pos){const int id=processor.slotIdAt(pos);if(processor.auxLane(id)==0&&processor.slotType(id)!=P::Empty){placement="BEFORE "+processor.moduleDisplayName(processor.slotType(id));break;}}}
            }
            if(c.place.getButtonText()!=placement){c.place.setButtonText(placement);changed=true;}
            c.add.setEnabled(true);
        }
        addRack.setEnabled(visible<P::auxRackCount);
        if(changed)repaint();
        return changed;
    }
    void resized() override {addRack.setBounds(12,8,174,32);rackViewport.setBounds(12,51,juce::jmax(1,getWidth()-24),juce::jmax(1,getHeight()-62));refresh();}
    void paint(juce::Graphics& g) override {
        Theme::selectFor(processor.state);int visible=0;
        for(int lane=1;lane<=P::auxRackCount;++lane)if(exists(lane))++visible;
        if(visible==0){Theme::fittedText(g,"Create your first sidechain rack",{12,100,getWidth()-24,38},22.f,Theme::white,true,juce::Justification::centred);
            Theme::fittedText(g,"Add effects in a separate chain; adjust its send and return.",{12,145,getWidth()-24,30},14.f,Theme::muted,false,juce::Justification::centred);}
    }
private:
    P& processor;
    juce::Component columnStrip;
    juce::Viewport rackViewport;
    std::array<Column,P::auxRackCount> columns;
    SkellActionButton addRack{"+ ADD SIDECHAIN"};
    void before(){if(onBeforeChange)onBeforeChange();}
    void after(){if(onAfterChange)onAfterChange();resized();}
    bool active(int slot)const {for(int i=0;i<processor.activeSlotCount();++i)if(processor.slotIdAt(i)==slot)return true;return false;}
    bool exists(int lane)const {if(processor.auxRackEnabled(lane))return true;for(int i=0;i<processor.activeSlotCount();++i){const int s=processor.slotIdAt(i);if(processor.auxLane(s)==lane&&processor.slotType(s)!=P::Empty)return true;}return false;}
    bool canAdd()const {if(processor.activeSlotCount()<P::slotCount)return true;for(int i=0;i<processor.activeSlotCount();++i)if(processor.slotType(processor.slotIdAt(i))==P::Empty)return true;return false;}
    void showPlace(int lane){
        juce::PopupMenu menu;
        for(int pos=0;pos<processor.activeSlotCount();++pos){
            const int id=processor.slotIdAt(pos);
            if(processor.auxLane(id)==0&&processor.slotType(id)!=P::Empty)
                menu.addItem(id+1,"Before "+processor.moduleDisplayName(processor.slotType(id)));
        }
        menu.addItem(P::slotCount+1,"After main chain");
        juce::Component::SafePointer<SkellAuxRacksPage> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&columns[(size_t)(lane-1)].place),
            [safe,lane](int choice){if(!safe||choice<=0||!safe->exists(lane))return;
                safe->before();safe->processor.placeAuxRack(lane,choice==P::slotCount+1?-1:choice-1);safe->after();safe->refresh();});
    }
    void showAdd(int lane){
        juce::PopupMenu menu,existing,newEffects;
        for(int pos=0;pos<processor.activeSlotCount();++pos){const int s=processor.slotIdAt(pos);if(processor.auxLane(s)!=lane&&processor.slotType(s)!=P::Empty)existing.addItem(s+1,processor.moduleDisplayName(processor.slotType(s)));}
        if(existing.getNumItems()>0)menu.addSubMenu("Move existing effect",existing);
        for(const auto& e:skellpreset::registry::effects)if(e.id>0&&P::supportsEffectSidechain(e.id)&&skellpreset::registry::recommended(e.id))newEffects.addItem(100+e.id,processor.moduleDisplayName(e.id));
        menu.addSubMenu("Insert effect",newEffects,canAdd());
        juce::Component::SafePointer<SkellAuxRacksPage> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&columns[(size_t)(lane-1)].add),[safe,lane](int choice){if(!safe||choice<=0||!safe->exists(lane))return;safe->addChoice(lane,choice);});
    }
    void addChoice(int lane,int choice){
        int slot=choice-1;before();processor.setAuxRackEnabled(lane,true);
        if(choice>=100){slot=-1;for(int i=0;i<processor.activeSlotCount();++i){const int s=processor.slotIdAt(i);if(processor.slotType(s)==P::Empty){slot=s;break;}}
            if(slot<0)slot=processor.appendRackSlot();
            if(slot>=0){processor.setSlotOn(slot,false);processor.setSlotType(slot,choice-100);processor.assignAuxLane(slot,lane);processor.setSlotOn(slot,true);}}
        else if(active(slot))processor.assignAuxLane(slot,lane);
        after();refresh();
    }
};

#include "../Source/ui/MatchFeedbackState.h"
#include <cstdio>
#include <algorithm>
using namespace skellpreset::matchFeedback;
int main(){
    int failures=0;const auto check=[&](bool ok,const char* text){if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",text);}};
    const auto initial=juce::parseXML("<STATE uiScale='0.7' uiTheme='0' uiRackOnRight='0' uiPreviousMode='1' effectPresentation='clean' slotOrder='0,1,2' presetName='Vocal'><PARAM id='s1_type' value='3'/><PARAM id='s1_p1' value='0.5'/><PARAM id='s2_type' value='4'/><PARAM id='s2_p2' value='0.3'/><PARAM id='output' value='-3'/><PARAM id='mode' value='1'/></STATE>");
    if(!initial)return 2;juce::XmlElement ui(*initial);
    ui.setAttribute("uiScale",1.25);ui.setAttribute("uiTheme",2);ui.setAttribute("uiRackOnRight",1);ui.setAttribute("uiPreviousMode",0);ui.setAttribute("effectPresentation","visual");
    check(equivalentSound(*initial,ui),"presentation changes must not reject a valid Match");
    const auto noChanges=changedSlots(*initial,ui);check(std::none_of(noChanges.begin(),noChanges.end(),[](bool b){return b;}),"presentation changes must not light any effect");
    juce::XmlElement setting(*initial);setting.getChildByAttribute("id","s2_p2")->setAttribute("value",.8);
    const auto one=changedSlots(*initial,setting);check(one[1]&&!one[0]&&std::count(one.begin(),one.end(),true)==1,"only the slot with changed settings lights");
    check(!equivalentSound(*initial,setting),"actual parameter edits still invalidate pending analysis");
    juce::XmlElement type(*initial);type.getChildByAttribute("id","s1_type")->setAttribute("value",7);
    const auto replaced=changedSlots(*initial,type);check(replaced[0]&&std::count(replaced.begin(),replaced.end(),true)==1,"replacement lights its physical slot");
    juce::XmlElement reorder(*initial);reorder.setAttribute("slotOrder","1,0,2");const auto moved=changedSlots(*initial,reorder);check(moved[0]&&moved[1]&&!moved[2],"reordering follows physical effects");
    juce::XmlElement level(*initial);level.getChildByAttribute("id","output")->setAttribute("value",-5);const auto global=changedSlots(*initial,level);
    check(!equivalentSound(*initial,level)&&std::none_of(global.begin(),global.end(),[](bool b){return b;}),"global level changes are protected without false effect highlights");
    juce::XmlElement bypass(*initial);bypass.getChildByAttribute("id","mode")->setAttribute("value",3);check(!equivalentSound(*initial,bypass),"bypass remains a sound change");
    juce::XmlElement opaque(*initial);opaque.setAttribute("s2_originalFLState","changed");check(changedSlots(*initial,opaque)[1]&&!equivalentSound(*initial,opaque),"opaque slot state remains protected and visible");
    juce::XmlElement orderOnly(*initial);auto* last=orderOnly.getFirstChildElement();orderOnly.removeChildElement(last,false);orderOnly.addChildElement(last);
    const auto same=changedSlots(*initial,orderOnly);check(std::none_of(same.begin(),same.end(),[](bool b){return b;}),"parameter serialization order is not an effect edit");
    check(slotOf("s0_p1")==-1&&slotOf("s17_p1")==-1&&slotOf("s999999999999_p1")==-1&&slotOf("style_p1")==-1,"invalid slot IDs stay bounded");
    const auto empty=juce::parseXML("<STATE><PARAM id='s1_type' value='0'/><PARAM id='s1_p1' value='.5'/></STATE>");
    juce::XmlElement emptyReset(*empty);emptyReset.getChildByAttribute("id","s1_p1")->setAttribute("value",.2);
    check(!changedSlots(*empty,emptyReset)[0],"resetting an empty slot does not light an effect");
    if(failures)return 1;std::puts("PASS Match sound-state validation and actual changed-effect feedback");return 0;
}

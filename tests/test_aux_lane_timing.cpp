#include "../Source/chain/AuxLaneTiming.h"
#include <algorithm>
#include <cstdio>
using skellpreset::dsp::AuxLaneTiming;
int main() {
    for(int scale:{1,2,4,8}) {
        AuxLaneTiming<3> legacy,tapped;
        const int slots[][2]={{0,33},{1,77},{0,11},{2,13},{1,19},{0,5},{3,2}};
        const int beforeLegacy[]={0,0,33,0,77,44,0};
        const int beforeTap[]={0,33,33,44,110,44,49};
        for(int i=0;i<7;++i) {
            if(legacy.addStage(slots[i][0],slots[i][1]*scale,false)!=beforeLegacy[i]*scale)return 1;
            if(tapped.addStage(slots[i][0],slots[i][1]*scale,true)!=beforeTap[i]*scale)return 2;
        }
        if(legacy.latency!=std::array<int,4>{49*scale,96*scale,13*scale,2*scale})return 3;
        if(tapped.latency!=std::array<int,4>{49*scale,129*scale,57*scale,51*scale})return 4;
        if(*std::max_element(tapped.latency.begin(),tapped.latency.end())!=129*scale)return 5;
        AuxLaneTiming<3> mixed;
        mixed.addStage(1,7,false);mixed.addStage(0,11,false);
        if(mixed.addStage(1,9,true)!=7||mixed.addStage(2,4,true)!=11)return 6;
        if(mixed.addStage(3,0,true)!=11||mixed.addStage(3,1,true)!=11)return 7;
        if(mixed.addStage(4,100,true)!=0||mixed.latency!=std::array<int,4>{11,16,15,12})return 8;
    }
    AuxLaneTiming<3> inlineGraph;
    inlineGraph.addStage(0,10,false);inlineGraph.addStage(1,20,true);
    inlineGraph.addStage(0,5,false);
    if(inlineGraph.joinLane(1)!=std::array<int,2>{15,0})return 9;
    if(inlineGraph.addStage(0,7,false)!=30)return 10;
    if(inlineGraph.addStage(2,3,true)!=37)return 11;
    inlineGraph.addStage(0,10,false);
    if(inlineGraph.joinLane(2)!=std::array<int,2>{0,7})return 12;
    if(inlineGraph.latency[0]!=47)return 13;
    if(skellpreset::dsp::rackKeyDelay(true,30,47)!=17||
       skellpreset::dsp::rackKeyDelay(false,30,47)!=-1||
       skellpreset::dsp::rackKeyDelay(true,47,30)!=-1||
       skellpreset::dsp::rackKeyDelay(true,47,47)!=0)return 14;
    for(int lane=0;lane<=6;++lane){const auto c=skellpreset::dsp::splitRackChoice(lane);if(skellpreset::dsp::rackChoice(c[0],c[1])!=lane)return 15;}
    std::array<int,8> order{0,1,2,3,4,5,6,7},lanes{0,6,0,2,6,0,0,0};
    if(!skellpreset::dsp::placeRack(order,lanes,6,6,2)||order!=std::array<int,8>{0,1,4,2,3,5,6,7})return 16;
    if(!skellpreset::dsp::placeRack(order,lanes,6,6,-1)||order!=std::array<int,8>{0,2,3,5,1,4,6,7})return 17;
    const auto saved=order;if(skellpreset::dsp::placeRack(order,lanes,6,6,3)||order!=saved)return 18;
    skellpreset::dsp::RackKeyHistory history;history.prepare(4,3);
    if(history.storageBytes()!=8*sizeof(float))return 19;
    history.pushBlock(nullptr,nullptr,3);
    const float l[]{-.5f,.1f,0.f},r[]{.2f,-.8f,.3f};
    history.pushBlock(l,r,3);
    if(history.at(3,0,0)!=.5f||history.at(3,1,0)!=.8f||history.at(3,2,0)!=.3f)return 20;
    history.pushBlock(nullptr,nullptr,3);
    if(history.at(3,0,3)!=.5f||history.at(3,1,3)!=.8f||history.at(3,2,0)!=0.f)return 21;
    std::puts("PASS six rack choices, atomic group placement, mono key history and inline timing");
}

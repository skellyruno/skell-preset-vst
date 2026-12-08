#pragma once
#include <JuceHeader.h>

namespace skellpreset::face {
inline bool eq(int type) noexcept {return type==1 || type==26 || type==34;}
inline bool limiter(int type) noexcept {return type==3 || type==35;}
// Classic Saturator exposes exactly two DSP parameters (Drive, Character).
inline bool saturator(int type) noexcept {return type==5;}
inline bool hardware(int type) noexcept {return !eq(type) && type!=0 && type!=12 && type!=32;}
inline bool dynamics(int type) noexcept {
    return type==2 || type==19 || type==27 || type==36 || type==43;
}
inline bool space(int type) noexcept {return type==6 || type==7 || type==9 || type==18 || type==24 || type==38;}
// Full-width instruments with bottom control banks, distinct from the
// four-corner stereo lens and the large single-control exciter.
inline bool wideInstrument(int type) noexcept {
    switch(type){case 13:case 14:case 15:case 22:case 23:case 25:case 33:case 37:case 39:case 41:case 46:case 59:return true;default:return false;}
}
inline juce::Rectangle<int> control(int type,int index) noexcept {
    if(wideInstrument(type))return {38+index*216,368,182,135};
    if(type==8)return {45,177,260,282};
    if(type==48)return {70+index*258,203,220,246};
    if(limiter(type))return {42+index*222,203,202,246};
    // Saturator: two large dials flanking a real transfer-curve screen.
    if(saturator(type))return {230+index*260,368,182,135};
    if(type==4 || type==29) {
        if(index==0)return {45,177,260,282};
        return {328+(index-1)*181,302,170,181};
    }
    if(type==2 || type==36)return {38+index*216,368,182,135};
    if(dynamics(type)) {
        // Keep dial centers fixed while reducing oversized primary caps.
        // Shared geometry is used by the real controls and their captions.
        if(index<2)return {62+index*244,201,200,244};
        return {556+(index-2)*171,306,147,168};
    }
    if(type==11 || type==28) {
        if(index==0)return {48,181,257,278};
        return {329+(index-1)*179,299,164,184};
    }
    if(type==6)return {205+index*310,368,182,135};
    if(space(type)) {
        if(index==0)return {49,179,250,281};
        return {329+(index-1)*179,301,164,182};
    }
    if(type==30)return index<2?juce::Rectangle<int>{81+index*365,166,270,246}:
        juce::Rectangle<int>{81+(index-2)*365,439,270,58};
    if(type==17)return {37+index*216,225,190,237};
    if(type==44)return {38+index*216,178,188,227};
    if(type==31)return {38+index*216,208,188,256};
    if(type==40 || type==42) {
        const int position=type==40?(index==3?2:index):(index==2?1:index==3?2:index);
        return {85+position*258,183,224,274};
    }
    // Paired dial rows need clearance for the lower labels above the
    // sliders: the upper value boxes must not cover those labels.
    return {36+(index%2)*654,index<2?177:354,180,index<2?139:152};
}
inline bool visible(int type,int index) noexcept {
    return type<50 && type!=0 && type!=12 && !((limiter(type)||type==48) && index==3) &&
        // Classic faces retain their historical parameters for preset and host
        // compatibility, but do not expose controls that the DSP does not read.
        !(type==5 && index>1) && !(type==6 && index>1) &&
        !(type==7 && index>2) && !(type==8 && index>0) &&
        !(type==40 && index==2) && !(type==42 && index==1);
}
}

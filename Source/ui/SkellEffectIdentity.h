#pragma once
#include "Theme.h"
#include <array>
#include <string_view>

// Cosmetic instrument identities only. Indexed by the existing immutable
// ModuleType; never used by parameter, preset or DSP serialization.
namespace skellpreset::identity {
enum class Form { curve, press, ceiling, gate, forge, chamber, echo, spectrum, radio, pulse, stereo, pitch, vocal, imported, external };
struct Plate { const char* name; const char* function; Form form; };
inline constexpr std::array<Plate,60> plates{{
    {"EMPTY","",Form::external},
    {"BONE CURVE","CLASSIC EQUALIZATION",Form::curve},
    {"BONE PRESS","PEAK COMPRESSION",Form::press},
    {"LAST RITE","PEAK LIMITING",Form::ceiling},
    {"CRYPT GATE","SIGNAL THRESHOLD",Form::gate},
    {"BLACK FORGE","HARMONIC DRIVE",Form::forge},
    {"MAUSOLEUM","ALGORITHMIC REVERB",Form::chamber},
    {"AFTERLIFE","CLASSIC ECHO",Form::echo},
    {"HALO","HARMONIC EXCITATION",Form::spectrum},
    {"PHANTOM THROW","VOCAL ECHO",Form::echo},
    {"DOPPELGANGER","VOCAL DOUBLING",Form::stereo},
    {"FANG","SIBILANCE CONTROL",Form::gate},
    {"EXTERNAL","",Form::external},
    {"DEAD AIR","BAND-LIMITED RADIO",Form::radio},
    {"BONE DUST","DIGITAL CRUSH",Form::forge},
    {"HEARTBEAT","AMPLITUDE MODULATION",Form::pulse},
    {"SPIRIT FIELD","STEREO WIDTH",Form::stereo},
    {"TRINITY","THREE-BAND DYNAMICS",Form::press},
    {"VAULT","ROOM REFLECTIONS",Form::chamber},
    {"VELVET BONE","SMOOTH COMPRESSION",Form::press},
    {"CHOIR OF SHADES","CHORUS ENSEMBLE",Form::stereo},
    {"SPECTRE","FLANGING",Form::stereo},
    {"SEANCE","RING MODULATION",Form::pulse},
    {"PALLBEARER","VOCAL LEVELING",Form::press},
    {"CROSSING","DUCKED STEREO ECHO",Form::echo},
    {"QUIVER","PITCH MODULATION",Form::pulse},
    {"OSSUARY VIII","EIGHT-BAND EQUALIZATION",Form::curve},
    {"DOUBLE RITE","SERIAL COMPRESSION",Form::press},
    {"BONE SOOTHER","RESONANCE CONTROL",Form::gate},
    {"SILENT CRYPT","ADAPTIVE NOISE CONTROL",Form::gate},
    {"SOUL SHIFT","PITCH AND FORMANT",Form::pitch},
    {"ALCHEMY","VOCAL MATCH FINISH",Form::vocal},
    {"VESSEL","MICROPHONE MODELING",Form::curve},
    {"RESURRECT","MULTIBAND ENHANCEMENT",Form::forge},
    {"OSSUARY","STUDIO EQUALIZATION",Form::curve},
    {"GRAVESTONE","HYBRID LIMITING",Form::ceiling},
    {"COFFIN PRESS","STUDIO COMPRESSION",Form::press},
    {"CINDER","STUDIO DISTORTION",Form::forge},
    {"ECHO VAULT","STUDIO DELAY",Form::echo},
    {"REAPER","RHYTHMIC CHOP",Form::pulse},
    {"WRAITH","STEREO MOTION",Form::stereo},
    {"VEIL","ADLIB FILTER",Form::curve},
    {"HELLFIRE","ADLIB SATURATION",Form::forge},
    {"LANTERN","OPTO COMPRESSION",Form::press},
    {"RITUAL","FIVE-PATH VOCAL SUITE",Form::vocal},
    {"ECLIPSE","PHASE ROTATION",Form::stereo},
    {"BONE FINISH","VOCAL POLISH",Form::vocal},
    {"NIGHT SWEEP","NATIVE FLANGUS",Form::stereo},
    {"WARDEN","RECORDING LEVELER",Form::ceiling},
    {"GHOST CHOIR","NATIVE CHORUS",Form::stereo},
    {"AFTERLIFE II","IMPORTED DELAY CONTROLS",Form::echo},
    {"SKELLAY","NATIVE DELAY CONTROLS",Form::echo},
    {"CATACOMB BANK","IMPORTED DELAY BANK",Form::echo},
    {"BONE PRESS FL","IMPORTED COMPRESSOR",Form::press},
    {"WARDEN FL","IMPORTED LIMITER",Form::ceiling},
    {"TRINITY FL","IMPORTED MULTIBAND",Form::press},
    {"RESURRECT FL","IMPORTED ENHANCER",Form::forge},
    {"VAULT FL","IMPORTED REVERB",Form::chamber},
    {"EXTERNAL FL","",Form::external},
    {"SOULPRINT","MATCHED VOCAL CHAIN",Form::vocal}
}};
constexpr bool distinctNativeIdentities() {
    for(size_t i=0;i<plates.size();++i){
        if(plates[i].form==Form::external)continue;
        if(std::string_view(plates[i].name).empty()||std::string_view(plates[i].function).empty())return false;
        for(size_t j=i+1;j<plates.size();++j)
            if(std::string_view(plates[i].name)==plates[j].name)return false;
    }
    return true;
}
static_assert(distinctNativeIdentities(),"Each native module retains a distinct visual identity");
constexpr const Plate& plate(int id) noexcept {return plates[(size_t)(id>=0&&id<(int)plates.size()?id:0)];}
// Finish 0 is reserved for the approved Home drawer. Native effect caps
// have independently machined families, including modulation vs stereo.
inline int metalForType(int type) noexcept {
    switch(type){case 10:case 15:case 20:case 21:case 22:case 25:case 39:case 40:case 47:case 49:return 3;
        case 16:case 45:return 6;case 13:case 14:case 5:case 8:case 33:case 37:case 42:case 56:return 5;default:break;}
    switch(plate(type).form){
        case Form::press:case Form::ceiling:case Form::gate:return 1;
        case Form::curve:case Form::spectrum:return 2;
        case Form::chamber:case Form::echo:return 4;
        case Form::stereo:case Form::pitch:return 6;
        case Form::forge:case Form::radio:return 5;
        case Form::pulse:return 3;
        default:return 2;
    }
}
// Model-specific grips rather than a one-size-fits-all family dial. Primary
// controls get the heavier machined edge; related fine controls remain round.
inline int gripForType(int type,int control) noexcept {
    switch(type){
        case 2:case 36:return control<2?1:0; // press / ratio and timing
        case 3:case 35:case 48:case 54:return control==0?4:0; // ceiling
        case 4:case 29:return control==0?1:0; // threshold
        case 5:case 37:case 42:return control==0?4:2; // drive
        case 6:case 18:case 38:case 57:return control==0?5:0; // chamber
        case 7:case 9:case 24:case 50:case 51:case 52:return control==0?5:2; // echo time
        case 13:return control<2?3:0; // dual tuning
        case 14:return control<2?4:3; // stepped digital
        case 15:case 21:case 22:case 25:case 39:case 47:return control<2?3:0;
        case 10:case 16:case 20:case 40:case 45:case 49:return control==0?2:0;
        case 17:case 19:case 23:case 27:case 43:case 53:case 55:return control==0?1:0;
        case 8:case 11:case 28:case 33:case 41:case 46:case 56:return control==0?2:0;
        case 30:return control<2?2:0;
        default:return 0;
    }
}
inline juce::Colour accent(Form f) {
    switch(f){
        case Form::press: case Form::ceiling: return Theme::amber;
        case Form::forge: case Form::pulse: return Theme::pink;
        case Form::chamber: case Form::echo: case Form::stereo: case Form::pitch: return Theme::blue;
        case Form::gate: return Theme::amber.interpolatedWith(Theme::green,.35f);
        default:return Theme::green;
    }
}
// Engraved sigils are small static pictograms, never decorative fake meters.
inline void sigil(juce::Graphics& g,juce::Rectangle<float> bounds,Form f,juce::Colour ink) {
    juce::Graphics::ScopedSaveState guard(g);
    g.addTransform(juce::AffineTransform::scale(bounds.getWidth()/24.f,bounds.getHeight()/24.f).translated(bounds.getX(),bounds.getY()));
    juce::Path p;
    const auto line=[&](float a,float b,float c,float d){p.startNewSubPath(a,b);p.lineTo(c,d);};
    switch(f){
        case Form::curve: case Form::spectrum: case Form::radio:
            p.startNewSubPath(3,18);p.cubicTo(8,18,7,5,12,8);p.cubicTo(17,12,15,17,21,6);break;
        case Form::press: case Form::ceiling:
            p.startNewSubPath(4,19);p.lineTo(12,9);p.lineTo(21,6);line(12,3,12,7);line(8,3,16,3);break;
        case Form::gate:
            p.startNewSubPath(4,19);p.lineTo(4,11);p.quadraticTo(12,-2,20,11);p.lineTo(20,19);line(8,19,8,12);line(12,19,12,8);line(16,19,16,12);break;
        case Form::forge:
            p.startNewSubPath(12,2);p.cubicTo(5,11,18,10,8,16);p.cubicTo(3,9,3,20,12,21);p.cubicTo(23,20,20,10,12,2);break;
        case Form::chamber:
            for(int n=0;n<3;++n){const float x=3.f+n*3.f;p.startNewSubPath(x,20);p.lineTo(x,11);p.quadraticTo(12,-5.f+n*5.f,24.f-x,11);p.lineTo(24.f-x,20);}break;
        case Form::echo:
            for(int n=0;n<3;++n){const float x=6.f+n*4.5f;p.addCentredArc(x,12,4,8,0,-.75f,.75f,true);}break;
        case Form::pulse:
            p.startNewSubPath(2,12);p.lineTo(7,12);p.lineTo(10,5);p.lineTo(13,19);p.lineTo(16,12);p.lineTo(22,12);break;
        case Form::stereo:
            p.addEllipse(3,6,12,12);p.addEllipse(9,6,12,12);line(12,3,12,21);break;
        case Form::pitch:
            line(4,18,20,6);line(4,12,4,18);line(4,18,10,18);line(14,6,20,6);line(20,6,20,12);break;
        case Form::vocal:
            p.addRoundedRectangle(8,3,8,12,4);p.startNewSubPath(5,11);p.quadraticTo(5,19,12,19);p.quadraticTo(19,19,19,11);line(12,19,12,22);break;
        default:p.addEllipse(5,5,14,14);break;
    }
    g.setColour(ink);g.strokePath(p,juce::PathStrokeType(1.25f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
// Original emerald radiograph badge: a luminous rib cage on X-ray glass.
// Vector artwork, not a system emoji, so it is identical on Windows/Linux.
inline void xray(juce::Graphics& g,juce::Rectangle<float> r){
    juce::Graphics::ScopedSaveState guard(g);
    g.addTransform(juce::AffineTransform::scale(r.getWidth()/28.f,r.getHeight()/28.f).translated(r.getX(),r.getY()));
    const auto green=juce::Colour(0xff67f5a0),glass=juce::Colour(0xff071b16);
    const juce::Rectangle<float> box(1,1,26,26);
    g.setGradientFill(juce::ColourGradient(glass.brighter(.20f),2,1,juce::Colour(0xff020c09),26,27,false));
    g.fillRoundedRectangle(box,3.5f);g.setColour(green.withAlpha(.55f));g.drawRoundedRectangle(box,3.5f,.8f);
    juce::Path ribs;
    ribs.startNewSubPath(14,5);ribs.lineTo(14,24);
    ribs.startNewSubPath(5,6);ribs.quadraticTo(9,3,14,7);ribs.quadraticTo(19,3,23,6);
    for(int n=0;n<5;++n){const float y=8.f+n*2.8f,span=8.3f-(float)n*.67f;
        for(float sign:{-1.f,1.f}){ribs.startNewSubPath(14.f,y);ribs.cubicTo(14.f+sign*span*.57f,y-3.f,14.f+sign*span,y-1.f,14.f+sign*span,y+1.f);ribs.quadraticTo(14.f+sign*span,y+3.7f,14.f+sign*1.8f,y+3.f);}}
    g.setColour(green.withAlpha(.25f));g.strokePath(ribs,juce::PathStrokeType(2.4f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xffb6ffce));g.strokePath(ribs,juce::PathStrokeType(1.1f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(green.withAlpha(.13f));for(int y=4;y<26;y+=3)g.drawHorizontalLine(y,3.f,25.f);
}
inline void nameplate(juce::Graphics& g,int type) {
    const auto& p=plate(type);if(p.form==Form::external)return;
    const auto tint=accent(p.form);const juce::Rectangle<float> rail(21.f,72.f,465.f,23.f);
    g.setGradientFill(juce::ColourGradient(Theme::panelAlt.brighter(.10f),rail.getTopLeft(),Theme::panel.darker(.10f),rail.getBottomRight(),false));g.fillRoundedRectangle(rail,3.f);
    g.setColour(Theme::stroke.withAlpha(.65f));g.drawRoundedRectangle(rail,3.f,.75f);
    xray(g,{24.f,72.5f,22.f,22.f});
    sigil(g,{51.f,75.f,16.f,17.f},p.form,tint.withAlpha(.88f));
    Theme::fittedText(g,p.name,{72,72,166,23},12.f,Theme::white,true);
    g.setColour(Theme::stroke);g.drawVerticalLine(240,77.f,90.f);
    Theme::fittedText(g,p.function,{250,72,227,23},10.5f,Theme::muted,false);
}
inline void screw(juce::Graphics& g,float x,float y) {
    g.setColour(Theme::bg);g.fillEllipse(x-3.5f,y-3.5f,7,7);
    g.setGradientFill(juce::ColourGradient(Theme::stroke.brighter(.30f),x,y-3.f,Theme::panel.darker(.35f),x,y+3.f,false));g.fillEllipse(x-2.6f,y-2.6f,5.2f,5.2f);
    g.setColour(Theme::bg);g.drawLine(x-1.6f,y+1.2f,x+1.6f,y-1.2f,1.f);
}
inline void chassis(juce::Graphics& g,juce::Rectangle<float> r,Form f) {
    const auto ink=accent(f);
    // Different tinted metal stock per instrument family; no full-size
    // dynamic gradients, random textures or per-row texture loops.
    const float tint=f==Form::press||f==Form::ceiling?.095f:f==Form::forge?.11f:f==Form::chamber||f==Form::echo?.085f:.045f;
    const auto base=Theme::panelAlt.interpolatedWith(ink,tint);
    g.setColour(Theme::bg.withAlpha(.86f));g.fillRoundedRectangle(r,9.f);
    const auto face=r.reduced(3.f);
    juce::ColourGradient finish(base.brighter(.15f),face.getX(),face.getY(),base.darker(.36f),face.getX(),face.getBottom(),false);
    finish.addColour(.08,base.brighter(.04f));finish.addColour(.55,base.darker(.12f));finish.addColour(.93,base.darker(.24f));g.setGradientFill(finish);g.fillRoundedRectangle(face,6.f);
    g.setColour(Theme::stroke.withAlpha(.85f));g.drawRoundedRectangle(r.reduced(.8f),8.f,1.f);
    g.setColour(Theme::white.withAlpha(.09f));g.drawHorizontalLine((int)face.getY()+2,face.getX()+15,face.getRight()-15);
    g.setColour(ink.withAlpha(.19f));g.drawHorizontalLine((int)face.getBottom()-2,face.getX()+15,face.getRight()-15);
    for(float x:{r.getX()+9.f,r.getRight()-9.f})for(float y:{r.getY()+9.f,r.getBottom()-9.f})screw(g,x,y);
    if(r.getWidth()>700.f && r.getHeight()>170.f){
        const auto trim=ink.withAlpha(.24f);
        // Family-specific industrial edge construction; purely static engraving.
        g.setColour(trim);
        if(f==Form::press||f==Form::ceiling||f==Form::gate){
            for(int n=0;n<3;++n){const float y=r.getY()+18.f+4.f*n;g.drawLine(r.getX()+5.f,y,r.getX()+17.f,y,1.f);g.drawLine(r.getRight()-17.f,y,r.getRight()-5.f,y,1.f);}
        }else if(f==Form::chamber||f==Form::echo||f==Form::stereo){
            g.drawRoundedRectangle(r.reduced(4.5f),5.f,.75f);
        }else if(f==Form::forge||f==Form::radio||f==Form::pulse){
            for(int n=0;n<6;++n){const float x=r.getX()+22.f+n*5.f;g.drawLine(x,r.getBottom()-7.f,x+3.f,r.getBottom()-3.f,.8f);}
        }else g.drawHorizontalLine((int)r.getY()+5,r.getX()+24.f,r.getRight()-24.f);
    }
}
}

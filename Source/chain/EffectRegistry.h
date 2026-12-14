#pragma once
// SkellPreset central effect registry. Stable slot IDs are historical API;
// never reorder/remove entries or change host parameter choice ranges.
// Architecture informed by the user-supplied 322 DAW's BUILTIN_PLUGINS
// definitions. This is metadata, not a parallel DSP/audio processor.
#include <array>
#include <cstddef>
#include <string_view>

namespace skellpreset::registry {
struct Effect {
    int id;
    const char* name;
    const char* category;
    const char* terms;
    const char* reference322; // provenance/equivalent only, no Web Audio import
};
inline constexpr std::array<Effect,60> effects{{
    {0,"Empty","Utility","none clear empty bypass",""},
    {1,"EQ (Classic)","Tone","frequency bands low high shelf bell filter","322.EQ"},
    {2,"Compressor","Dynamics","compression level loud voice threshold knee","322.COMP"},
    {3,"Limiter","Dynamics","peak safety brickwall ceiling",""},
    {4,"Gate","Dynamics","noise threshold suppression silence hold",""},
    {5,"Saturator","Tone","drive distortion grit warmth waveshaper","322.DIST"},
    {6,"Reverb","Space","room reverb ambience algorithmic fdn tail","322.VERB"},
    {7,"Delay","Space","echo throw time feedback stereo tape delay","322.DELAY"},
    {8,"Exciter","Tone","harmonics treble air clarity",""},
    {9,"Adlib Throw","Space","echo throw delay adlib phrase",""},
    {10,"Adlib Doubler","Space","stereo layers doubler adlibs",""},
    {11,"De-Esser","Dynamics","sibilance consonants vocal deesser",""},
    {12,"External VST3","External","vst3 third party insert host bridge",""},
    {13,"Broadcast Radio","Tone","radio telephone lo-fi cut nasal",""},
    {14,"Retro Crush","Tone","drive grit distortion lofi bitcrush",""},
    {15,"Tremolo","Motion","sweep wobble amplitude mod",""},
    {16,"Stereo Width","Motion","stereo layers doubler mono bass width",""},
    {17,"Three-Band Dynamics","Dynamics","multiband compression loud voice",""},
    {18,"VoxRack Room","Space","room reverb ambience reflections",""},
    {19,"VoxRack Smooth Comp","Dynamics","compression loud voice opto",""},
    {20,"Studio Chorus","Motion","chorus modulated ensemble layers stereo","322.CHORUS"},
    {21,"Vocal Flanger","Motion","sweep wobble flange feedback",""},
    {22,"Ring Modulator","Motion","alien metallic voice modulation",""},
    {23,"Vocal Rider","Dynamics","auto gain phrase levelling vocal chain",""},
    {24,"Ducking Ping-Pong","Space","duck echo ping pong tempo synced delay stereo adlib",""},
    {25,"Vocal Vibrato","Motion","vibrato voice pitch wobble flutter stereo",""},
    {26,"Parametric EQ / 8-Band","Tone","eight band parametric eq frequency gain bell q equalizer","322.EQ"},
    {27,"FET + Opto","Dynamics","serial compressor peak rms parallel smash","322.COMP"},
    {28,"Harshness Tamer","Dynamics","dynamic resonances sibilance soothe harshness",""},
    {29,"Adaptive Noise Control","Dynamics","noise control gate suppress background floor",""},
    {30,"Studio Pitch + Formant","Pitch","studio pitch shift formant spectral phase vocoder",""},
    {31,"Alchemist Match Finish","Dynamics","alchemist match harmonic cubic envelope learned vocal reference finishing",""},
    {32,"Mic Modeling","Tone","microphone input simulation neutral condenser dynamic ribbon warm focus airy tone",""},
    {33,"Skelldizer","Dynamics","original 3-band enhancer punch warm air grit loudness level match",""},
    {34,"Studio Parametric EQ (Plain)","Tone","studio lemon seven band low shelf high shelf frequency gain width",""},
    {35,"Studio Limiter Hybrid","Dynamics","studio compressor gate threshold SkellCore true peak ceiling",""},
    {36,"Studio Compressor","Dynamics","studio lemon RMS compressor threshold ratio knee attack release",""},
    {37,"Studio Fast Dist","Tone","studio lemon fast distortion waveshaper type a type b pre post",""},
    {38,"Studio Delay","Space","studio fruity delay 3 style stereo ping pong tempo feedback filter saturation diffusion",""},
    {39,"Adlib CHOP","Motion","adlib chop rhythmic stutter tempo gate cuts",""},
    {40,"Adlib MOTION","Motion","adlib motion autopan stereo sweep movement",""},
    {41,"Adlib FILTER","Tone","adlib filter lowpass highpass tone sweep",""},
    {42,"Adlib SATURATE","Tone","adlib saturate drive warmth grit",""},
    {43,"Vocal Feel Opto","Dynamics","vocal feel opto compressor flat warm tube voice profiles parallel blend","Vocal Feel (user-supplied)"},
    {44,"Vocal Feel Suite","Vocal","full signature vocal five chain magic space attack attitude presence EQ deess opto voice styles","Vocal Feel (user-supplied)"},
    {45,"Phase Rotation","Tone","allpass phase alignment polarity rotation frequency q trim",""},
    {46,"Match Polish","Vocal","subtle vocal tone dynamics selective de-essing end of chain",""},
    {47,"Native Flangus","Motion","native flangus chorus flanger order depth speed delay spread cross dry wet","Skell Flang"},
    {48,"Recording Leveler","Dynamics","zero latency peak limiter recording gain loudness ceiling release","Skelliere Brick"},
    {49,"Native Chorus","Motion","FL Fruity Chorus full 12 controls import stereo lfo crossover",""},
    {50,"Native Delay 2","Space","FL Fruity Delay 2 imported classic Skellay state",""},
    {51,"Skellay","Space","Skellay native modern delay echo tempo feedback FL Fruity Delay 3 import",""},
    {52,"Native Delay Bank","Space","FL Fruity Delay Bank eight bank imported Skellay state",""},
    {53,"Native FL Compressor Trial","Dynamics","FL Fruity Compressor imported threshold ratio trim attack release knee",""},
    {54,"Fruity Limiter / Imported","Dynamics","FL native limiter original saved state",""},
    {55,"Maximus / Imported","Dynamics","FL native multiband curves original saved state",""},
    {56,"Soundgoodizer / Imported","Dynamics","FL native A B C D bank original saved state",""},
    {57,"Fruity Reeverb 2 / Imported","Space","FL native reverb original saved state",""},
    {58,"Original FL Studio Effect","External","original installed FL Studio DLL isolated worker editor",""},
    {59,"Sound Match Vocal","Vocal","native matched voice tone dynamics modulation stereo delay room",""}
}};
static_assert(effects.size()==60,"Keep registry in sync with ModuleType");
constexpr const Effect& at(int id) noexcept {
    return effects[static_cast<std::size_t>(id<0||id>=(int)effects.size()?0:id)];
}
inline constexpr std::array<const char*,60> displayNames{{"Empty","Skelly EQ Classic","Skelly Compressor Classic","Skelly Limiter Classic","Skelly Gate","Skelly Drive","Skelly Reverb Classic","Skelly Delay Classic","Skelly Exciter","Skelly Throw","Skelly Doubler","Skelly De-Esser","External VST3","Skelly Radio","Skelly Crush","Skelly Tremolo","Skelly Width","Skelly Multiband","Skelly Room","Skelly Smooth Comp","Skelly Chorus","Skelly Flanger","Skelly Ring Mod","Skelly Rider","Skelly Duck Delay","Skelly Vibrato","Skelly EQ 8","Skelly Dual Comp","Skelly Resonance","Skelly Noise Gate","Skelly Pitch","Skelly Vocal Finish","Skelly Mic","Skelldizer","Skelly EQ","Skelly Limiter","Skelly Compressor","Skelly Distortion","Skelly Delay","Skelly Chop","Skelly Motion","Skelly Filter","Skelly Adlib Drive","Skelly Opto","Skelly Vocal Suite","Skelly Phase","Skelly Polish","Skelly Flangus","Skelly Leveler","Skelly Chorus FL","Skelly Delay 2 FL","Skellay","Skelly Delay Bank FL","Skelly Compressor FL (Trial)","Fruity Limiter FL","Maximus FL","Soundgoodizer FL","Fruity Reeverb 2 FL","Original FL Studio Effect","Sound Match Vocal"}};
constexpr const char* displayName(int id) noexcept {
    return displayNames[static_cast<std::size_t>(id<0 || id>=60?0:id)];
}
// Curated insertion list. Legacy DSP stays addressable by its original ID.
constexpr bool recommended(int id) noexcept {
    if(id==51)return true; // Standalone Skellay, with prepared shared-engine defaults.
    switch(id){case 1:case 2:case 3:case 6:case 7:case 19:case 26:case 31:case 32:return false;default:return id>=0&&id<50&&id!=12;}
}
constexpr int count() noexcept {return static_cast<int>(effects.size());}
// Useful for automated tests and documentation. The 322 processors all have
// existing native counterparts, so none is imported or duplicated in rack.
inline constexpr std::array<std::string_view,6> reference322Names{
    "322.EQ","322.COMP","322.VERB","322.DELAY","322.DIST","322.CHORUS"
};
} // namespace skellpreset::registry

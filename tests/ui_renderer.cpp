// Real Skell-Preset screenshot and interaction tests powered by shared SkellCore.
// Linux: run under Xvfb. Never instantiate a mock editor or call the audio thread.
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "../Source/ui/FlPresetImportUI.h"
#include "../Source/ui/SkellAuxRacksPage.h"
#include "../Source/ui/MatchFeedbackState.h"
#include "../Source/ui/SkellPerformer.h"
#include "../Source/ui/ModulePicker.h"
#include "../Source/chain/AlchemistNativePreset.h"
#include "../Source/chain/NativeSoundMatchTrials.h"
#include "../Source/chain/VocalFeelRecipes.h"
#include "../Source/host/InstalledVST3Index.h"
#include <SkellCore/HeadlessUIRenderer.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <chrono>
#include <algorithm>
#include "NativeWindowCapture.h"
#include "ThemeSwitchAudit.h"
#include "ImportedControlsAudit.h"

namespace {
struct View {
    const char* name;
    int mode;
    bool browser;
};
constexpr std::array<View, 4> views {{
    {"advanced", 1, false},
    {"preset-browser", 1, true},
    {"simple", 0, false},
    {"bypass", 3, false}
}};
constexpr std::array<const char*, 3> themes {{"obsidian", "crimson", "chrome"}};
// Keep the persistent numeric IDs stable (0/2; retired 1 remains reserved).
constexpr std::array<int,3> themeIds {{0,2,3}};
constexpr std::array<float, 4> scales {{.70f, .85f, 1.f, 1.25f}};
} // namespace

int main(int argc, char** argv) {
    bool importedControlsOnly=false;
    bool quick4=true,extras=false,factorySlots=false,releaseAudit=false,motionAudit=false,polishAudit=false,flImportAudit=false,originalAudit=false,auxRackAudit=false,matchFeedbackAudit=false;
    juce::String argument="ui-screenshots",flFixtures;
    juce::String matchedPreset;
    bool homePolishAudit=false,hologramAudit=false,sustainedUiAudit=false;
    bool themeSwitchAudit=false;
    for(int i=1;i<argc;++i) {
        if(juce::String(argv[i])=="--theme-switch-audit")themeSwitchAudit=true;
        if(juce::String(argv[i])=="--output"){
            if(i+1>=argc || juce::String(argv[i+1]).startsWith("--")){
                std::fprintf(stderr,"--output requires a directory\n");return 2;
            }
            argument=juce::String::fromUTF8(argv[++i]);continue;
        }
        if(juce::String(argv[i])=="--full")quick4=false;
        if(juce::String(argv[i])=="--sound-match-preset"){
            if(i+1>=argc)return 2;matchedPreset=juce::String::fromUTF8(argv[++i]);continue;
        }
        if(juce::String(argv[i])=="--motion-audit")motionAudit=true;
        if(juce::String(argv[i])=="--match-feedback-audit")matchFeedbackAudit=true;
        if(juce::String(argv[i])=="--release-audit"){releaseAudit=true;quick4=false;}
        if(juce::String(argv[i])=="--quick4")quick4=true; // compatibility with older launchers
        if(juce::String(argv[i])=="--extras")extras=true;
        if(juce::String(argv[i])=="--imported-controls-audit")importedControlsOnly=true;
        if(juce::String(argv[i])=="--polish-audit")polishAudit=true;
        if(juce::String(argv[i])=="--home-polish-audit")homePolishAudit=true;
        if(juce::String(argv[i])=="--hologram-audit")hologramAudit=true;
        if(juce::String(argv[i])=="--sustained-ui-audit"){hologramAudit=true;sustainedUiAudit=true;}
        if(juce::String(argv[i])=="--aux-rack-audit")auxRackAudit=true;
        if(juce::String(argv[i])=="--fl-import-audit")flImportAudit=true;
        if(juce::String(argv[i])=="--original-fl-audit")originalAudit=true;
        if(juce::String(argv[i])=="--fl-fixtures"&&i+1<argc)flFixtures=juce::String::fromUTF8(argv[++i]);
        if(juce::String(argv[i])=="--factory-slots"){factorySlots=true;quick4=false;}
    }
    if(extras)matchFeedbackAudit=true;
    if(juce::SystemStats::getEnvironmentVariable("SKELL_ORIGINAL_FL_QA",{}).getIntValue()!=0)originalAudit=true;
    if(juce::SystemStats::getEnvironmentVariable("SKELL_FL_IMPORT_QA",{}).getIntValue()!=0)flImportAudit=true;
     const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(argument);
    std::fprintf(stderr,"[Quick4] main entered; processor=%zu bytes editor=%zu bytes\\n",
                 sizeof(SkellPresetAudioProcessor),sizeof(SkellPresetAudioProcessorEditor));
    juce::ScopedJuceInitialiser_GUI gui;
    // Windows shell folders ignore APPDATA/USERPROFILE redirection. Supply a
    // disposable library explicitly so screenshots never scan or mutate the
    // owner's presets and the same production browser can exercise fixtures.
    const auto libraryRoot=juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("SkellUi-"+juce::Uuid().toString().substring(0,8));
    if(libraryRoot.exists()||libraryRoot.createDirectory().failed())return 2;
    struct LibraryCleanup {juce::File root;~LibraryCleanup(){root.deleteRecursively();}} libraryCleanup{libraryRoot};
    auto processorStorage=std::make_unique<SkellPresetAudioProcessor>();
    auto& processor=*processorStorage;
    std::fprintf(stderr,"[Quick4] processor allocated\\n");
    processor.prepareToPlay(48000.0, 512);
    int failures = 0;
    if(!skellpreset::stage::Performer::hasCpuOnlyCacheForTest()){
        std::fprintf(stderr,"Static performer cache retains native GPU images\n");
        ++failures;
    }
    // Verify filesystem-only VST3 browsing independently of installed plugin
    // binaries. This runs in the actual JUCE UI harness on Linux as well.
    {
        const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("skell-ui-vst3-index-"+juce::Uuid().toString());
        const auto first=root.getChildFile("Vendor").getChildFile("Space Echo.vst3");
        const auto second=root.getChildFile("Gate.vst3");
        const auto inside=first.getChildFile("Ignore Inside.vst3");
        const bool created=root.createDirectory().wasOk()
            && first.createDirectory().wasOk()
            && second.createDirectory().wasOk()
            && inside.createDirectory().wasOk();
        if(!created) {
            std::fprintf(stderr,"Could not create UI VST3-browser fixture\n");
            ++failures;
        } else {
            skellpreset::host::InstalledVST3Index index;
            juce::Array<juce::File> paths;
            paths.add(root);paths.add(root);
            index.start(paths);
            for(int pass=0;pass<100 && !index.finished();++pass)index.step(2);
            if(!index.finished() || index.truncated() || index.entries().size()!=2
               || index.filter("SPACE").size()!=1 || index.filter("gate").size()!=1
               || !index.filter("Ignore Inside").empty()) {
                std::fprintf(stderr,"Installed VST3 browser did not filter/stop at opaque bundles\n");
                ++failures;
            }
        }
        root.deleteRecursively();
    }
    // Exact playback/tempo position supplied to hosted effects at each chunk.
    // This tests the JUCE transport bridge without loading arbitrary DLLs.
    {
        skellpreset::host::HostedTransport transport;
        juce::AudioPlayHead::PositionInfo position;
        position.setBpm(120.);
        position.setTimeInSamples(std::int64_t{96000});
        position.setTimeInSeconds(2.);
        position.setPpqPosition(4.);
        position.setIsPlaying(true);
        transport.update(position,512,48000.);
        const auto out=transport.getPosition();
        if(!out || !out->getIsPlaying()
           || !out->getTimeInSamples() || *out->getTimeInSamples()!=96512
           || !out->getTimeInSeconds() || std::abs(*out->getTimeInSeconds()-2.010666666666667)>1.e-9
           || !out->getPpqPosition() || std::abs(*out->getPpqPosition()-4.021333333333333)>1.e-9) {
            std::fprintf(stderr,"Hosted transport chunk position regression\n");
            ++failures;
        }
        transport.update({},0,48000.);
        if(transport.getPosition()) {
            std::fprintf(stderr,"Hosted transport must not invent a missing DAW position\n");
            ++failures;
        }
    }
    // Exercise the real AudioProcessor, not only the portable DSP header.
    // Variable and oversized DAW blocks must be safe after the rack's
    // block-based refactor for external plugin hosting.
    for(double sampleRate:{44100.,48000.,96000.}) {
        processor.prepareToPlay(sampleRate,256);
        processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(25)); // Zero-PDC tracking chain.
        for(int frameCount:{63,256,8193}) {
            juce::AudioBuffer<float> probe(2,frameCount);
            for(int n=0;n<frameCount;++n) {
                const float wave=.12f*std::sin((float)(n*0.06));
                probe.setSample(0,n,wave);
                probe.setSample(1,n,wave*.8f);
            }
            juce::MidiBuffer midi;
            processor.processBlock(probe,midi);
            for(int ch=0;ch<2;++ch)
                for(int n=0;n<frameCount;++n) {
                    const float value=probe.getSample(ch,n);
                    if(!std::isfinite(value) || std::abs(value)>3.f) {
                        std::fprintf(stderr,"DSP invalid output at %.0f Hz block %d\n",
                                     sampleRate,frameCount);
                        ++failures;
                        break;
                    }
                }
        }
    }
    // End-to-end Alchemist regression: THIS tests the same compiled JUCE
    // processor, seven serial factory stages and actual APVTS controls used
    // by the shipped VST3. The separate contour-header smoke is insufficient.
    // Synthetic audio only: owner's reference WAV never enters source control.
    {
        auto renderAlchemist=[&](bool withContour) {
            processor.prepareToPlay(48000.,256);
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            if(!withContour)
                processor.setSlotParam(6,8,.5f); // legacy neutral p9
            const bool correctFactory=processor.slotType(6)==
                    SkellPresetAudioProcessor::AlchemistMatchFinishFX
                && processor.getSlotParam(6,8)==(withContour?1.f:.5f)
                && processor.getLatencySamples()==0;
            if(!correctFactory) {
                std::fprintf(stderr,"Alchemist native contour is not wired into the real VST3 rack\\n");
                ++failures;
            }
            double sumSquares=0.;
            int used=0;
            for(int block=0;block<150;++block) {
                juce::AudioBuffer<float> audio(2,256);
                for(int n=0;n<256;++n) {
                    constexpr double pi=3.14159265358979323846;
                    const double t=(block*256+n)/48000.;
                    const float x=.026f*(float)std::sin(2.*pi*231.*t)
                                 +.006f*(float)std::sin(2.*pi*3900.*t);
                    audio.setSample(0,n,x);
                    audio.setSample(1,n,x*.91f);
                }
                juce::MidiBuffer midi;
                processor.processBlock(audio,midi);
                for(int n=0;n<256;++n) {
                    const float y=audio.getSample(0,n);
                    if(!std::isfinite(y) || std::abs(y)>1.001f) {
                        std::fprintf(stderr,"Alchemist full native rack produced NaN or clipping\\n");
                        ++failures;
                        return 0.;
                    }
                    if(block>=35) {sumSquares+=(double)y*y;++used;}
                }
            }
            return used?std::sqrt(sumSquares/used):0.;
        };
        const double contourOn=renderAlchemist(true);
        const double contourOff=renderAlchemist(false);
        if(contourOff<=1.e-5 || contourOn<=contourOff*1.06) {
            std::fprintf(stderr,"Alchemist factory contour has no real audible VST3 path:"
                                " old RMS %.6f, reference RMS %.6f\\n",
                                contourOff,contourOn);
            ++failures;
        }
    }
    // Genuine processBlock regression for the new FL-style wet/bypass controls.
    // Use a constant, low-level real buffer so a discontinuity is not masked
    // by a waveform transient. The original per-slot APVTS parameters remain
    // the sole source of automation; the DSP must interpolate switches.
    {
        processor.prepareToPlay(48000.,256);
        processor.loadFactoryPreset(0);
        for(int n=0;n<processor.activeSlotCount();++n) {
            const int slotId=processor.slotIdAt(n);
            processor.setSlotType(slotId,SkellPresetAudioProcessor::Empty);
            processor.setSlotOn(slotId,false);
        }
        processor.setSlotType(0,SkellPresetAudioProcessor::Saturator);
        processor.setSlotParam(0,0,.90f);
        processor.setSlotParam(0,1,.48f);
        processor.setSlotOn(0,true);
        auto* wet=processor.state.getParameter("s1_wet");
        if(!wet) {
            std::fprintf(stderr,"Rack wet host automation parameter missing\n");
            ++failures;
        } else {
            const std::array<float,5> wetStages{1.f,0.f,1.f,1.f,1.f};
            const std::array<bool,5> powerStages{true,true,true,false,true};
            std::array<float,5> steady{};
            float previous=0.f;
            bool havePrevious=false;
            float greatestStep=0.f;
            for(int stage=0;stage<5;++stage) {
                wet->setValueNotifyingHost(wet->convertTo0to1(wetStages[(size_t)stage]));
                processor.setSlotOn(0,powerStages[(size_t)stage]);
                // 12 blocks @ 256 = 64 ms, comfortably beyond 20 ms smoothing.
                for(int block=0;block<12;++block) {
                    juce::AudioBuffer<float> probe(2,256);
                    for(int ch=0;ch<2;++ch)probe.clear(ch,0,256);
                    for(int ch=0;ch<2;++ch)
                        for(int n=0;n<256;++n)probe.setSample(ch,n,.04f);
                    juce::MidiBuffer midi;
                    processor.processBlock(probe,midi);
                    for(int n=0;n<256;++n) {
                        const float value=probe.getSample(0,n);
                        if(!std::isfinite(value) || std::abs(value)>1.f ||
                           std::fpclassify(value)==FP_SUBNORMAL) {
                            std::fprintf(stderr,"Rack wet/bypass NaN, clip or denormal\n");
                            ++failures;break;
                        }
                        if(havePrevious)
                            greatestStep=std::max(greatestStep,std::abs(value-previous));
                        previous=value;havePrevious=true;
                    }
                    steady[(size_t)stage]=probe.getSample(0,255);
                }
            }
            if(greatestStep>.08f || std::abs(steady[0]-steady[1])<.002f ||
               std::abs(steady[1]-.04f)>.005f ||
               std::abs(steady[3]-.04f)>.005f ||
               std::abs(steady[4]-steady[0])>.005f) {
                std::fprintf(stderr,"Rack wet/bypass ramp or audible effect regression"
                                    " / max step %f / on %f / dry %f / muted %f / restore %f\n",
                    greatestStep,steady[0],steady[1],steady[3],steady[4]);
                ++failures;
            }
        }
    }
    processor.prepareToPlay(48000.,512);
    processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(25));
    if(auto* mode=processor.state.getParameter("mode"))
        mode->setValueNotifyingHost(mode->convertTo0to1(3.f));
    for(int step=0;step<12;++step) {
        juce::AudioBuffer<float> probe(2,512);
        for(int ch=0;ch<2;++ch)
            for(int n=0;n<512;++n)probe.setSample(ch,n,.125f);
        juce::MidiBuffer midi;
        processor.processBlock(probe,midi);
        if(step==11 && std::abs(probe.getSample(0,511)-.125f)>1.e-4f){
            std::fprintf(stderr,"Bypass did not settle to sample-aligned input\n");
            ++failures;
        }
    }
    processor.prepareToPlay(48000.,512);
    processor.loadFactoryPreset(0);
    {
        std::fprintf(stderr,"[Quick4] creating real editor\\n");
        auto editorStorage=std::make_unique<SkellPresetAudioProcessorEditor>(processor,libraryRoot);
        auto& editor=*editorStorage;
        std::fprintf(stderr,"[Quick4] real editor created\\n");
        if(processor.preparedAudioRate()!=48000.) {
            std::fprintf(stderr,"Processor sample rate was not prepared\n");
            ++failures;
        }
        processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(25));
        if(processor.getLatencySamples()!=0) {
            std::fprintf(stderr,"Live Lead must report zero added PDC samples\n");
            ++failures;
        }
        processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(24));
        if(processor.getLatencySamples()<=0) {
            std::fprintf(stderr,"Vocal Polish limiter must report positive PDC\n");
            ++failures;
        }
        processor.loadFactoryPreset(0);
        editor.dismissGuidedTourForScreenshot(); // no first-launch overlay in normal UI baselines
        if(themeSwitchAudit)return auditThemeSwitch(processor,editor,folder)?0:1;
        std::fprintf(stderr,"[Quick4] running real-editor interaction checks\\n");
        for (const auto& issue : editor.runScreenshotInteractionTests()) {
            std::fprintf(stderr, "UI interaction: %s\n", issue.toRawUTF8());
            ++failures;
        }
        skellcore::ui::headless::Options options;
        options.project = "Skell-Preset actual JUCE AudioProcessorEditor";
        for (int theme = 0; theme < static_cast<int>(themes.size()); ++theme)
            for (const auto& view : views)
                for (auto scale : scales) {
                    skellcore::ui::headless::Scene scene;
                    scene.id = juce::String(themes[(size_t)theme]) + "-" + view.name + "-"
                        + juce::String(juce::roundToInt(scale * 100.f));
                    scene.theme = themeIds[(size_t)theme];
                    scene.mode = view.mode;
                    scene.browser = view.browser;
                    scene.width = juce::roundToInt(1168.f * scale);
                    scene.height = juce::roundToInt(688.f * scale);
                    options.scenes.push_back(scene);
                }
        options.scenes.push_back({"obsidian-guided-tour-70",818,482,0,1,false});
        // Themed Settings is native JUCE and needs actual local visual
        // inspection at both small and large host scales, in both skins.
        options.scenes.push_back({"obsidian-settings-70",818,482,0,0,false});
        options.scenes.push_back({"obsidian-settings-125",1460,860,0,0,false});
        options.scenes.push_back({"crimson-settings-70",818,482,2,0,false});
        options.scenes.push_back({"obsidian-mic-panel-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-expanded-70",818,482,0,1,false});
        options.scenes.push_back({"crimson-deesser-70",818,482,2,1,false});
        options.scenes.push_back({"obsidian-live-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-external-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-rack-wet-dot-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-rack-wet-dot-125",1460,860,0,1,false});
        options.scenes.push_back({"obsidian-installed-vst3-browser-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-rack-right-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-rack-right-browser-70",818,482,0,1,true});
        options.scenes.push_back({"edge-stage-left-hidden-100",1168,688,0,1,false});
        options.scenes.push_back({"edge-stage-right-hidden-70",818,482,0,1,false});
        options.scenes.push_back({"edge-effect-hidden-125",1460,860,0,1,false});
        options.scenes.push_back({"edge-effect-controls-100",1168,688,0,1,false});
        options.scenes.push_back({"edge-sidechain-hidden-100",1168,688,0,1,false});
        options.scenes.push_back({"obsidian-factory-digital-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-threeband-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-vox-velvet-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-module-picker-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-empty-library-100",1168,688,0,1,false});
        options.scenes.push_back({"obsidian-factory-rider-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-eightband-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-opto-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-harsh-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-factory-noise-70",818,482,0,1,false});
        // Dedicated verified captures for every native effect visualization.
        // No mock UI: each scene switches the actual rack module/editor.
        const std::array<std::pair<const char*,int>,49> effectScenes {{
            {"empty",SkellPresetAudioProcessor::Empty},
            {"eq",SkellPresetAudioProcessor::EQ},
            {"studio-eq",SkellPresetAudioProcessor::StudioEQFX},
            {"studio-limiter",SkellPresetAudioProcessor::StudioLimiterFX},
            {"studio-compressor",SkellPresetAudioProcessor::StudioCompressorFX},
            {"studio-fast-dist",SkellPresetAudioProcessor::StudioFastDistFX},
            {"studio-delay",SkellPresetAudioProcessor::StudioDelayFX},
            {"adlib-chop",SkellPresetAudioProcessor::AdlibChop},
            {"adlib-motion",SkellPresetAudioProcessor::AdlibMotion},
            {"adlib-filter",SkellPresetAudioProcessor::AdlibFilter},
            {"adlib-saturate",SkellPresetAudioProcessor::AdlibSaturate},
            {"vocal-feel-opto",SkellPresetAudioProcessor::VocalFeelOptoFX},
            {"compressor",SkellPresetAudioProcessor::Compressor},
            {"limiter",SkellPresetAudioProcessor::Limiter},
            {"gate",SkellPresetAudioProcessor::Gate},
            {"saturator",SkellPresetAudioProcessor::Saturator},
            {"reverb",SkellPresetAudioProcessor::Reverb},
            {"delay",SkellPresetAudioProcessor::Delay},
            {"exciter",SkellPresetAudioProcessor::Exciter},
            {"adlib-throw",SkellPresetAudioProcessor::AdlibThrow},
            {"adlib-doubler",SkellPresetAudioProcessor::AdlibDoubler},
            {"deesser",SkellPresetAudioProcessor::DeEsser},
            {"radio",SkellPresetAudioProcessor::Radio},
            {"retro-crush",SkellPresetAudioProcessor::RetroCrush},
            {"tremolo",SkellPresetAudioProcessor::Tremolo},
            {"stereo-width",SkellPresetAudioProcessor::StereoWidth},
            {"threeband",SkellPresetAudioProcessor::ThreeBandDynamics},
            {"voxrack-room",SkellPresetAudioProcessor::VoxRackRoom},
            {"voxrack-comp",SkellPresetAudioProcessor::VoxRackSmoothComp},
            {"vocal-chorus",SkellPresetAudioProcessor::VocalChorusFX},
            {"vocal-flanger",SkellPresetAudioProcessor::VocalFlangerFX},
            {"ring-mod",SkellPresetAudioProcessor::RingModFX},
            {"vocal-rider",SkellPresetAudioProcessor::VocalRiderFX},
            {"ducking-pingpong",SkellPresetAudioProcessor::DuckingPingPongFX},
            {"vocal-vibrato",SkellPresetAudioProcessor::VocalVibratoFX},
            {"eight-band-eq",SkellPresetAudioProcessor::EightBandToneFX},
            {"fet-opto",SkellPresetAudioProcessor::SerialDynamicsFX},
            {"harshness-tamer",SkellPresetAudioProcessor::DynamicHarshnessFX},
            {"adaptive-noise",SkellPresetAudioProcessor::AdaptiveNoiseFX},
            {"studio-pitch-formant",SkellPresetAudioProcessor::StudioPitchFormantFX},
            {"alchemist-match-finish",SkellPresetAudioProcessor::AlchemistMatchFinishFX},
            {"mic-modeling",SkellPresetAudioProcessor::MicModelFX},
            {"skelldizer",SkellPresetAudioProcessor::SkelldizerFX},
            {"phase-rotation",SkellPresetAudioProcessor::PhaseRotationFX},
            {"match-polish",SkellPresetAudioProcessor::MatchPolishFX},
            {"native-flangus",SkellPresetAudioProcessor::NativeFlangusFX},
            {"sound-match-vocal",SkellPresetAudioProcessor::NativeMatchedVocalFX},
            {"recording-leveler",SkellPresetAudioProcessor::LevelerFX},
            {"native-chorus",SkellPresetAudioProcessor::NativeChorusFX}
        }};
        for(const auto& effect:effectScenes) {
            options.scenes.push_back({juce::String("obsidian-effect-")+effect.first+"-70",818,482,0,1,false});
            options.scenes.push_back({juce::String("obsidian-effect-")+effect.first+"-100",1168,688,0,1,false});
            if(releaseAudit){
                for(int theme=0;theme<(int)themes.size();++theme)
                    for(float scale:scales){
                        if(theme==0 && (scale==.70f || scale==1.f))continue;
                        options.scenes.push_back({juce::String(themes[(size_t)theme])+"-effect-"+effect.first+"-"+
                            juce::String(juce::roundToInt(scale*100.f)),juce::roundToInt(1168.f*scale),
                            juce::roundToInt(688.f*scale),themeIds[(size_t)theme],1,false});
                    }
            }
        }
        options.scenes.push_back({"obsidian-external-100",1168,688,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-voice-100",1168,688,0,1,false});
        // Real JUCE suite captures are part of the deep, local visual audit,
        // not Quick4's four stable fast-start views.
        options.scenes.push_back({"obsidian-vocal-suite-voice-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-dynamics-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-mixes-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-output-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-style-picker-125",1460,860,0,1,false});
        options.scenes.push_back({"obsidian-vocal-suite-spectrum-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-effect-chorus-digital-bones-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-effect-alchemist-calibration-70",
                                  818,482,0,1,false});
        options.scenes.push_back({"obsidian-effect-alchemist-reference-70",
                                  818,482,0,1,false});
        // Complete module inventory: external and vocal suite have independent scenes.
        std::array<bool,SkellPresetAudioProcessor::NumberOfModules> covered{};
        covered[SkellPresetAudioProcessor::ExternalVST3]=true;
        covered[SkellPresetAudioProcessor::OriginalFLFX]=true; // Dedicated original-host audit.
        covered[SkellPresetAudioProcessor::VocalFeelSuiteFX]=true;
        // Imported-only native delay faces require a real state; FL audit below exercises them.
        covered[SkellPresetAudioProcessor::NativeDelay2FX]=true;
        covered[SkellPresetAudioProcessor::NativeDelay3FX]=true;
        covered[SkellPresetAudioProcessor::NativeDelayBankFX]=true;
        covered[SkellPresetAudioProcessor::NativeCompressorFX]=true;
        for(int t=54;t<=57;++t)covered[(size_t)t]=true; // Imported raw-state faces exercised by FL audit.
        for(const auto& effect:effectScenes){
            if(covered[(size_t)effect.second]){std::fprintf(stderr,"Duplicate effect capture type %d\n",effect.second);++failures;}
            covered[(size_t)effect.second]=true;
        }
        for(size_t i=0;i<covered.size();++i)if(!covered[i]){std::fprintf(stderr,"Missing effect capture type %zu\n",i);++failures;}
        options.scenes.push_back({"obsidian-stage-audience-100",1168,688,0,1,false});
        options.scenes.push_back({"obsidian-sidechain-routing-70",818,482,0,1,false});
        options.scenes.push_back({"obsidian-sidechain-routing-100",1168,688,0,1,false});
        const char* directoryNames[]{"default","genres","genre-leaf","tiers","underground","mainstream","artist","artist-main","artist-adlib"};
        for(int page=0;page<9;++page)for(int view=0;view<2;++view)
            options.scenes.push_back({juce::String("audit-browser-")+juce::String(page)+"-"+directoryNames[page]+(view==0?"-thumbnails":"-list"),1168,688,0,1,true});
        if(juce::SystemStats::getEnvironmentVariable("SKELL_ARTIST_BANK_QA",{})=="1"){
            options.scenes.push_back({"audit-browser-9-embedded-artist-directory-list",1168,688,0,1,true});
            options.scenes.push_back({"audit-browser-10-embedded-all-list",1168,688,0,1,true});
            options.scenes.push_back({"audit-browser-11-embedded-main-list",1168,688,0,1,true});
            options.scenes.push_back({"audit-browser-12-embedded-adlib-list",1168,688,0,1,true});
        }
        options.scenes.push_back({"audit-browser-0-minimum",818,482,0,1,true});
        options.scenes.push_back({"audit-browser-0-maximum",1460,860,0,1,true});
        if(factorySlots){
            for(int index=0;index<SkellPresetAudioProcessor::emptyRackProgramIndex;++index){
                processor.loadFactoryPreset(index);
                const int recipe=skellpreset::recipeForFactoryIndex(index);
                for(int pos=0;pos<processor.activeSlotCount();++pos){
                    const int physical=processor.slotIdAt(pos);
                    if(processor.slotType(physical)==SkellPresetAudioProcessor::Empty)continue;
                    options.scenes.push_back({juce::String("audit-factory-")+juce::String(recipe)+"-slot-"+juce::String(physical),1168,688,0,1,false});
                }
            }
            processor.loadFactoryPreset(0);
        }
        if(quick4) {
            // Four actual-editor views; the complete current three-theme
            // matrix and its independent regressions remain available.
            options.scenes={
                {"obsidian-simple-100",1168,688,0,0,false},
                {"obsidian-advanced-100",1168,688,0,1,false},
                {"obsidian-module-picker-70",818,482,0,1,false},
                {"obsidian-mic-panel-70",818,482,0,1,false}
            };
        }
        options.configure = [&](const auto& scene) {
            if(scene.id.startsWith("audit-factory-")){
                const auto recipe=scene.id.fromFirstOccurrenceOf("audit-factory-",false,false).getIntValue();
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(recipe));
            }else if(scene.id=="obsidian-mic-panel-70") {
                processor.loadFactoryPreset(0);
                if(auto* p=processor.state.getParameter("micPreOn"))
                    p->setValueNotifyingHost(p->convertTo0to1(1.f));
                if(auto* p=processor.state.getParameter("micPreInput"))
                    p->setValueNotifyingHost(p->convertTo0to1(1.f));
                if(auto* p=processor.state.getParameter("micPreTarget"))
                    p->setValueNotifyingHost(p->convertTo0to1(3.f));
            }
            if(scene.id=="obsidian-expanded-70") {
                processor.loadFactoryPreset(0);
                while(processor.activeSlotCount()<16)processor.appendRackSlot();
                processor.setSlotType(15,SkellPresetAudioProcessor::DeEsser);
                processor.setSlotOn(15,true);
            } else if(scene.id=="crimson-deesser-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(24)); // Skell Vocal Polish
            } else if(scene.id=="obsidian-live-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(25)); // Skell Live Lead, 0 PDC
            } else if(scene.id=="obsidian-rack-right-70"
                      || scene.id=="obsidian-rack-right-browser-70") {
                processor.loadFactoryPreset(0);
            } else if(scene.id=="obsidian-factory-digital-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(27));
            } else if(scene.id=="obsidian-factory-threeband-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(28));
            } else if(scene.id=="obsidian-factory-vox-velvet-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(29));
            } else if(scene.id=="obsidian-factory-rider-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(34));
            } else if(scene.id=="obsidian-factory-eightband-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(37));
            } else if(scene.id=="obsidian-factory-opto-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(38));
            } else if(scene.id=="obsidian-factory-harsh-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(39));
            } else if(scene.id=="obsidian-factory-noise-70") {
                processor.loadFactoryPreset(skellpreset::factoryIndexForRecipe(40));
            } else if(scene.id=="obsidian-empty-library-100") {
                processor.loadFactoryPreset(0);
                processor.setSlotType(0,SkellPresetAudioProcessor::Empty);
                processor.setSlotOn(0,false);
            } else if(scene.id=="obsidian-module-picker-70") {
                processor.loadFactoryPreset(0);
            } else if(scene.id=="obsidian-rack-wet-dot-70"
                      || scene.id=="obsidian-rack-wet-dot-125") {
                processor.loadFactoryPreset(0);
                processor.setSlotOn(0,false);
                if(auto* wet=processor.state.getParameter("s3_wet"))
                    wet->setValueNotifyingHost(wet->convertTo0to1(.36f));
            } else if(scene.id=="obsidian-external-70" || scene.id=="obsidian-external-100" ||
                      scene.id=="obsidian-installed-vst3-browser-70") {
                processor.loadFactoryPreset(0);
                processor.setSlotType(0,SkellPresetAudioProcessor::ExternalVST3);
                processor.setSlotOn(0,true);
            } else if(scene.id.startsWith("obsidian-vocal-suite-")) {
                processor.clearRackToEmpty();
                processor.setSlotType(0,SkellPresetAudioProcessor::VocalFeelSuiteFX);
                processor.setSlotOn(0,true);
                const auto& recipe=skellpreset::dsp::vocalFeelRecipes[1].values;
                for(int k=0;k<16;++k)
                    processor.setSlotParam(0,k,recipe[(size_t)k]);
            } else if(scene.id=="obsidian-effect-chorus-digital-bones-70") {
                processor.loadFactoryPreset(0);
                processor.setSlotType(0,SkellPresetAudioProcessor::VocalChorusFX);
                processor.setSlotOn(0,true);
                processor.setSlotParam(0,0,.48f);
                processor.setSlotParam(0,1,.87f);
            } else if(scene.id=="obsidian-effect-alchemist-calibration-70"
                      || scene.id=="obsidian-effect-alchemist-match-finish-70"
                      || scene.id=="obsidian-effect-alchemist-reference-70") {
                // Both page captures must use the real Alchemist factory
                // rack and saved match coefficients, not Clean Lead with
                // generic fixture knob values.
                processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
                // Preserve all seven stage types and calibrated controls.
                // Match Finish is already slot 7 (physical index 6).
                if(processor.slotType(6)!=SkellPresetAudioProcessor::AlchemistMatchFinishFX
                    || processor.loadedFactoryPresetIndex()!=skellpreset::alchemist::factoryIndex
                    || processor.getLatencySamples()!=0) {
                    std::fprintf(stderr,"Alchemist factory stage 7 missing or unexpected latency in screenshot fixture\\n");
                    ++failures;
                }
            } else if(scene.id.contains("-effect-") &&
                      (scene.id.startsWith("obsidian-") || scene.id.startsWith("crimson-") || scene.id.startsWith("chrome-"))) {
                processor.loadFactoryPreset(0);
                const auto requested=scene.id.fromFirstOccurrenceOf("-effect-",false,false)
                    .upToLastOccurrenceOf("-",false,false);
                bool matched=false;
                for(const auto& effect:effectScenes)
                    if(requested==effect.first) {
                        matched=true;
                        processor.setSlotType(0,effect.second);
                        processor.setSlotOn(0,effect.second!=SkellPresetAudioProcessor::Empty);
                        processor.setSlotParam(0,0,.68f);
                        processor.setSlotParam(0,1,.42f);
                        break;
                    }
                if(!matched){std::fprintf(stderr,"Unknown native effect scene %s\n",scene.id.toRawUTF8());++failures;}
            }
            editor.dismissGuidedTourForScreenshot();
            editor.configureForScreenshot(scene.theme, scene.mode, scene.browser);
            if(scene.id=="obsidian-rack-right-70"
               || scene.id=="obsidian-rack-right-browser-70")
                editor.dockRackForScreenshot(true);
            if(scene.id.startsWith("obsidian-vocal-suite-")) {
                const int page=scene.id.contains("dynamics")?1:
                               scene.id.contains("mixes")?2:
                               scene.id.contains("output")?3:0;
                editor.setSuiteForScreenshot(page,
                    scene.id.contains("style-picker"));
                if(scene.id.contains("spectrum"))
                    editor.setSuiteSpectrumForScreenshot(true);
            }
            if(scene.id=="obsidian-module-picker-70")
                editor.openModulePickerForScreenshot();
            if(scene.id=="obsidian-empty-library-100"){
                editor.selectRackSlotForScreenshot(0,0);
                editor.openModulePickerForScreenshot();
            }
            if(scene.id=="obsidian-guided-tour-70" && !editor.showGuidedTourForScreenshot())
                std::fprintf(stderr,"Guided tour did not show in real-editor render\\n");
            if(scene.id=="obsidian-expanded-70")
                editor.selectRackSlotForScreenshot(15,6);
            else if(scene.id=="crimson-deesser-70")
                editor.selectRackSlotForScreenshot(9,0);
            else if(scene.id=="obsidian-effect-alchemist-match-finish-70"
                    || scene.id=="obsidian-effect-alchemist-calibration-70"
                    || scene.id=="obsidian-effect-alchemist-reference-70")
                editor.selectRackSlotForScreenshot(6,0);
            else if(scene.id.startsWith("obsidian-effect-") || scene.id.startsWith("crimson-effect-")
                    || scene.id.startsWith("obsidian-vocal-suite-")
                    || scene.id=="obsidian-external-70" || scene.id=="obsidian-external-100"
                    || scene.id=="obsidian-installed-vst3-browser-70")
                editor.selectRackSlotForScreenshot(0,0);
            else if(scene.id=="obsidian-factory-digital-70")
                editor.selectRackSlotForScreenshot(3,0);
            else if(scene.id=="obsidian-factory-threeband-70" ||
                    scene.id=="obsidian-factory-vox-velvet-70")
                editor.selectRackSlotForScreenshot(1,0);
            else if(scene.id=="obsidian-factory-rider-70")
                editor.selectRackSlotForScreenshot(8,0);
            else if(scene.id=="obsidian-factory-eightband-70" ||
                    scene.id=="obsidian-factory-harsh-70" ||
                    scene.id=="obsidian-factory-noise-70")
                editor.selectRackSlotForScreenshot(8,0);
            else if(scene.id=="obsidian-factory-opto-70")
                editor.selectRackSlotForScreenshot(1,0);
            if(scene.id=="obsidian-installed-vst3-browser-70")
                editor.openInstalledVST3BrowserForScreenshot();
            if(scene.id=="obsidian-effect-alchemist-calibration-70")
                editor.setMatchPageForScreenshot(1);
            if(scene.id=="obsidian-effect-alchemist-reference-70")
                editor.setMatchPageForScreenshot(2);
            editor.setModOrbForScreenshot(scene.id=="obsidian-effect-chorus-digital-bones-70");
            editor.setMicPanelForScreenshot(scene.id=="obsidian-mic-panel-70");
            editor.setSettingsPanelForScreenshot(scene.id=="obsidian-settings-70" ||
                scene.id=="obsidian-settings-125" || scene.id=="crimson-settings-70");
            if(scene.id=="obsidian-stage-audience-100")editor.showHomeForScreenshot();
            if(scene.id.startsWith("edge-")){
                if(scene.id.startsWith("edge-stage"))editor.showHomeForScreenshot();
                else editor.selectRackSlotForScreenshot(0,0);
                editor.configureEdgesForScreenshot(scene.id.contains("right"),
                    scene.id.contains("hidden"),scene.id.contains("controls"),scene.id.contains("sidechain"));
            }
            if(scene.id.startsWith("obsidian-sidechain-routing-"))editor.showRoutingForScreenshot();
            if(scene.id.startsWith("audit-browser-")){
                const int page=scene.id.fromFirstOccurrenceOf("audit-browser-",false,false).getIntValue();
                const bool small=scene.id.endsWith("minimum"),large=scene.id.endsWith("maximum");
                if(!editor.configureBrowserForScreenshot(page,small?620:large?1000:780,small?530:large?604:560,scene.id.endsWith("-list"))){
                    std::fprintf(stderr,"Browser scene configuration failed: %s\n",scene.id.toRawUTF8());++failures;
                }
            }
            if(scene.id.startsWith("audit-factory-")){
                const int physical=scene.id.fromLastOccurrenceOf("-slot-",false,false).getIntValue();
                int pos=0;for(int n=0;n<processor.activeSlotCount();++n)if(processor.slotIdAt(n)==physical)pos=n;
                editor.selectRackSlotForScreenshot(physical,juce::jmax(0,pos-6));
            }
        };
        options.inspect = [&] { return editor.getScreenshotLayoutIssues(); };
        options.mustDiffer = {
            {"obsidian-advanced-70", "obsidian-preset-browser-70"},
            {"obsidian-advanced-70", "obsidian-simple-70"},
            {"obsidian-advanced-70", "obsidian-bypass-70"},
            {"obsidian-advanced-70", "crimson-advanced-70"},
            {"obsidian-advanced-70", "obsidian-expanded-70"},
            {"crimson-advanced-70", "crimson-deesser-70"},
            {"obsidian-advanced-70", "obsidian-live-70"},
            {"obsidian-effect-saturator-70", "obsidian-effect-reverb-70"},
            {"obsidian-effect-delay-70", "obsidian-effect-adlib-throw-70"},
            {"obsidian-effect-limiter-70", "obsidian-effect-exciter-70"},
            {"obsidian-effect-adlib-doubler-70", "obsidian-effect-gate-70"},
            {"obsidian-advanced-70", "obsidian-external-70"},
            {"obsidian-advanced-70", "obsidian-rack-wet-dot-70"},
            {"obsidian-external-70", "obsidian-installed-vst3-browser-70"},
            {"obsidian-advanced-70", "obsidian-rack-right-70"},
            {"obsidian-rack-right-70", "obsidian-rack-right-browser-70"},
            {"obsidian-advanced-70", "obsidian-guided-tour-70"},
            {"obsidian-effect-radio-70", "obsidian-effect-retro-crush-70"},
            {"obsidian-effect-tremolo-70", "obsidian-effect-stereo-width-70"},
            {"obsidian-effect-threeband-70", "obsidian-effect-radio-70"},
            {"obsidian-effect-voxrack-room-70", "obsidian-effect-voxrack-comp-70"},
            {"obsidian-advanced-70", "obsidian-module-picker-70"},
            {"obsidian-effect-vocal-chorus-70", "obsidian-effect-vocal-flanger-70"},
            {"obsidian-effect-ring-mod-70", "obsidian-effect-vocal-flanger-70"},
            {"obsidian-effect-vocal-rider-70", "obsidian-effect-vocal-vibrato-70"},
            {"obsidian-effect-ducking-pingpong-70", "obsidian-effect-delay-70"},
            {"obsidian-effect-eight-band-eq-70", "obsidian-effect-fet-opto-70"},
            {"obsidian-effect-harshness-tamer-70", "obsidian-effect-adaptive-noise-70"},
            {"obsidian-factory-eightband-70", "obsidian-factory-opto-70"},
            {"obsidian-effect-studio-pitch-formant-70", "obsidian-effect-vocal-vibrato-70"},
            {"obsidian-effect-alchemist-match-finish-70",
             "obsidian-effect-alchemist-calibration-70"},
            {"obsidian-effect-alchemist-calibration-70",
             "obsidian-effect-alchemist-reference-70"},
            {"obsidian-effect-mic-modeling-70","obsidian-effect-eight-band-eq-70"},
            {"obsidian-effect-skelldizer-70","obsidian-effect-mic-modeling-70"},
            {"obsidian-effect-vocal-chorus-70","obsidian-effect-chorus-digital-bones-70"},
            {"obsidian-advanced-70","obsidian-mic-panel-70"},
            {"obsidian-simple-70","obsidian-settings-70"},
            {"obsidian-settings-70","crimson-settings-70"}
        };
        if(quick4) {
            options.mustDiffer={
                {"obsidian-simple-100","obsidian-advanced-100"},
                {"obsidian-advanced-100","obsidian-module-picker-70"},
                {"obsidian-advanced-100","obsidian-mic-panel-70"}
            };
        }
        std::fprintf(stderr,"[Quick4] rendering %zu real-editor scenes\\n",options.scenes.size());
        const auto report = skellcore::ui::headless::render(editor, folder, options);
        std::fprintf(stderr,"[Quick4] render returned; captured=%d errors=%d\\n",report.captured,report.errors.size());
        for (const auto& error : report.errors) {
            std::fprintf(stderr, "UI screenshot: %s\n", error.toRawUTF8());
            ++failures;
        }
        const int expectedScenes=quick4?4:(int)options.scenes.size();
        if (report.captured != expectedScenes) {
            std::fprintf(stderr,"Expected %d PNGs, captured %d\n",
                         expectedScenes,report.captured);
            ++failures;
        }

        // Feed deterministic dynamic multitone audio through the actual slot, then
        // capture its actual editor using measured telemetry (not an animation mock).
        if(!quick4){
            const std::pair<const char*,int> visuals[]={{"compressor",SkellPresetAudioProcessor::Compressor},{"studio-compressor",SkellPresetAudioProcessor::StudioCompressorFX},{"eq",SkellPresetAudioProcessor::EQ},{"saturator",SkellPresetAudioProcessor::Saturator},{"reverb",SkellPresetAudioProcessor::Reverb},{"radio",SkellPresetAudioProcessor::Radio},{"tremolo",SkellPresetAudioProcessor::Tremolo},{"chorus",SkellPresetAudioProcessor::VocalChorusFX},{"limiter",SkellPresetAudioProcessor::Limiter},{"gate",SkellPresetAudioProcessor::Gate},{"deesser",SkellPresetAudioProcessor::DeEsser},{"delay",SkellPresetAudioProcessor::Delay},{"retro-crush",SkellPresetAudioProcessor::RetroCrush},{"flanger",SkellPresetAudioProcessor::VocalFlangerFX},{"stereo-width",SkellPresetAudioProcessor::StereoWidth},{"ducked-echo",SkellPresetAudioProcessor::DuckingPingPongFX}};
            for(const auto& effect:visuals){
                processor.clearRackToEmpty();processor.setSlotType(0,effect.second);processor.setSlotOn(0,true);
                processor.setSlotParam(0,0,.25f);processor.setSlotParam(0,1,.72f);
                editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
                bool fresh=false;juce::AudioBuffer<float> probe(2,512);juce::MidiBuffer midi;
                for(int block=0;block<192;++block){
                    processor.requestSlotVisual(0);
                    const float envelope=.035f+.55f*(.5f+.5f*std::sin(block*.31f));
                    for(int n=0;n<512;++n){const double t=(block*512+n)/48000.;const float sample=envelope*(.60f*(float)std::sin(t*690.0)+.26f*(float)std::sin(t*2349.0)+.14f*(float)std::sin(t*8831.0));probe.setSample(0,n,sample);probe.setSample(1,n,sample*.82f);}
                    processor.processBlock(probe,midi);
                    if(block%2==0)fresh=editor.updateLiveVisualForScreenshot();
                }
                skellpreset::visual::SlotVisualCapture::Frame measured;
                const bool readable=processor.getSlotVisual(0,measured);
                if(!readable || ((effect.second==SkellPresetAudioProcessor::Compressor || effect.second==SkellPresetAudioProcessor::StudioCompressorFX) &&
                    (!(measured.sharedOutput.flags&skellcore::telemetry::kFlagGrValid) || measured.slowCount==0 ||
                     std::none_of(measured.slow.begin(),measured.slow.begin()+measured.slowCount,[](const auto& b){return b.grDbMax>.1f;}))) ||
                    (effect.second==SkellPresetAudioProcessor::Reverb && (!measured.returnSpectrumReady || !measured.returnAvailable ||
                     measured.returnRms[0]+measured.returnRms[1]<=0.f))){
                    std::fprintf(stderr,"Measured effect telemetry invalid: %s\n",effect.first);++failures;
                }
                const auto shot=skellcore::ui::headless::capture(editor,1168,688);
                if(!fresh || !shot.image.isValid() || !skellcore::ui::headless::writePng(shot.image,folder.getChildFile(juce::String("measured-effect-")+effect.first+"-100.png"))){std::fprintf(stderr,"Measured effect capture failed: %s\n",effect.first);++failures;}
                // Capture the full-width real telemetry, including the drawer,
                // after feeding fresh audio with no forced capture override.
                editor.configureEdgesForScreenshot(false,true,false,false);
                bool focusFresh=false;
                for(int block=0;block<96;++block){
                    const float env=.04f+.48f*(.5f+.5f*std::sin(block*.21f));
                    for(int n=0;n<512;++n){
                        const double time=(block*512+n)/48000.;
                        const float x=env*(.7f*(float)std::sin(time*690.)+.3f*(float)std::sin(time*2349.));
                        probe.setSample(0,n,x);probe.setSample(1,n,x*.82f);
                    }
                    processor.processBlock(probe,midi);focusFresh=editor.updateLiveVisualForScreenshot();
                }
                auto full=skellcore::ui::headless::capture(editor,1168,688);
                if(!focusFresh||!full.image.isValid()||!skellcore::ui::headless::writePng(full.image,folder.getChildFile(juce::String("focus-measured-")+effect.first+"-100.png"))){
                    std::fprintf(stderr,"Full focus capture failed: %s\n",effect.first);++failures;
                }
                editor.configureEdgesForScreenshot(false,true,true,false);
                auto drawer=skellcore::ui::headless::capture(editor,1168,688);
                if(!drawer.image.isValid()||!skellcore::ui::headless::writePng(drawer.image,folder.getChildFile(juce::String("focus-controls-")+effect.first+"-100.png")))++failures;
            }
            processor.requestSlotVisual(-1);processor.loadFactoryPreset(0);
        }
        if(matchFeedbackAudit){
            // Real capture/optimization/application, including a presentation
            // change during analysis. Frozen times sample only the UI trail.
            const bool wasVisible=editor.isVisible();
            editor.addToDesktop(juce::ComponentPeer::windowIsTemporary);
            editor.setVisible(true);
            editor.setSize(818,482);
            if(!editor.smartMatchForScreenshot(13)){std::fprintf(stderr,"Match presentation-change/application regression failed\n");++failures;}
            else {
                juce::MemoryBlock before,after;processor.getStateInformation(before);
                for(bool right:{false,true})for(int width:{818,1168,1460}){
                    editor.dockRackForScreenshot(right);
                    for(float time:{.40f,.88f}){
                        const bool active=editor.advanceMatchFeedbackForScreenshot(time);
                        const auto shot=skellcore::ui::headless::capture(editor,width,juce::roundToInt(width*688./1168.));
                        const auto name="match-feedback-"+juce::String(right?"right-":"left-")+juce::String(width)+(time<.5f?"-stream.png":"-arrival.png");
                        if(!active||!shot.image.isValid()||!skellcore::ui::headless::writePng(shot.image,folder.getChildFile(name))){std::fprintf(stderr,"Match feedback capture failed: %s\n",name.toRawUTF8());++failures;}
                    }
                }
                processor.getStateInformation(after);
                const auto a=juce::AudioProcessor::getXmlFromBinary(before.getData(),static_cast<int>(before.getSize()));
                const auto b=juce::AudioProcessor::getXmlFromBinary(after.getData(),static_cast<int>(after.getSize()));
                if(!a||!b||!skellpreset::matchFeedback::equivalentSound(*a,*b)){std::fprintf(stderr,"Match animation changed sound state\n");++failures;}
            }
            editor.advanceMatchFeedbackForScreenshot(3.f); // release the frozen trail before later scenes
            if(!editor.smartMatchForScreenshot(6)){std::fprintf(stderr,"Match real parameter-edit protection failed\n");++failures;}
            editor.setVisible(false);editor.removeFromDesktop();editor.setVisible(wasVisible);
            // The following pixel checks use the original left-rack layout.
            // The flight matrix above deliberately ends on the right dock.
            editor.dockRackForScreenshot(false);
            processor.loadFactoryPreset(0);
        }
        // Local-only temporal evidence. Each frame is the real editor after
        // 1536 new samples (32ms at 48k), not an interpolated screenshot.
        if(motionAudit){
            const std::pair<const char*,int> viewsToCapture[]={{"compressor",SkellPresetAudioProcessor::StudioCompressorFX},{"eq",SkellPresetAudioProcessor::EQ},{"drive",SkellPresetAudioProcessor::Saturator},{"reverb",SkellPresetAudioProcessor::Reverb},{"stage",SkellPresetAudioProcessor::Empty}};
            for(const auto& view:viewsToCapture){
                const bool stage=view.second==SkellPresetAudioProcessor::Empty;
                const auto motionFolder=folder.getChildFile(juce::String("motion-")+view.first);
                if(motionFolder.createDirectory().failed()){++failures;continue;}
                processor.clearRackToEmpty();
                if(!stage){processor.setSlotType(0,view.second);processor.setSlotOn(0,true);processor.setSlotParam(0,0,.25f);processor.setSlotParam(0,1,.72f);}
                editor.configureForScreenshot(0,1,false);
                if(stage){editor.showHomeForScreenshot();processor.requestSlotVisual(-1);}else editor.selectRackSlotForScreenshot(0,0);
                juce::AudioBuffer<float> probe(2,512);juce::MidiBuffer midi;
                std::uint64_t previousFingerprint=0;int changedFrames=0;
                std::array<double,40> updateMs{},paintMs{};
                for(int frame=0;frame<64;++frame){
                    for(int block=0;block<3;++block){
                        if(!stage)processor.requestSlotVisual(0);
                        for(int n=0;n<512;++n){
                            const double t=((frame*3+block)*512+n)/48000.;
                            const float phrase=(float)(.12+.42*(.5+.5*std::sin(13.*t)))*((frame/12)%3==2?.12f:1.f);
                            const float x=phrase*(.54f*(float)std::sin(t*690.)+.25f*(float)std::sin(t*2349.)+.21f*(float)std::sin(t*8831.)*(float)(.5+.5*std::sin(t*4.1)));
                            probe.setSample(0,n,x);probe.setSample(1,n,x*.82f);
                        }
                        processor.processBlock(probe,midi);
                    }
                    const auto updateStart=std::chrono::steady_clock::now();
                    if(stage)editor.updateStageForScreenshot(frame*32.);else editor.updateLiveVisualForScreenshot();
                    const auto paintStart=std::chrono::steady_clock::now();
                    if(frame<24)continue; // warm the real analysis history before recording
                    const auto shot=skellcore::ui::headless::capture(editor,1168,688);
                    const auto paintEnd=std::chrono::steady_clock::now();
                    updateMs[(size_t)(frame-24)]=std::chrono::duration<double,std::milli>(paintStart-updateStart).count();
                    paintMs[(size_t)(frame-24)]=std::chrono::duration<double,std::milli>(paintEnd-paintStart).count();
                    if(!shot.image.isValid() || !skellcore::ui::headless::writePng(shot.image,motionFolder.getChildFile(juce::String(frame-24).paddedLeft('0',3)+".png"))){++failures;continue;}
                    // Sample the actual moving surface densely, not a sparse
                    // whole-window fingerprint dominated by static chrome.
                    std::uint64_t visualFingerprint=14695981039346656037ull;
                    const int startY=stage?100:235,endY=stage?640:425;
                    for(int yy=startY;yy<endY;yy+=3)for(int xx=280;xx<1100;xx+=3){
                        visualFingerprint^=shot.image.getPixelAt(xx,yy).getARGB();visualFingerprint*=1099511628211ull;
                    }
                    if(previousFingerprint!=0 && previousFingerprint!=visualFingerprint)++changedFrames;
                    previousFingerprint=visualFingerprint;
                }
                std::printf("Motion %s: %d/39 adjacent frames changed\n",view.first,changedFrames);
                std::array<double,40> totalMs{};for(size_t i=0;i<totalMs.size();++i)totalMs[i]=updateMs[i]+paintMs[i];
                const auto report=[](auto values){std::sort(values.begin(),values.end());return std::array<double,3>{(values[19]+values[20])*.5,values[37],values.back()};};
                const auto u=report(updateMs),p=report(paintMs),t=report(totalMs);
                std::printf("Perf %s: update p50 %.3f p95 %.3f; paint p50 %.3f p95 %.3f; total p50 %.3f p95 %.3f max %.3f ms\n",view.first,u[0],u[1],p[0],p[1],t[0],t[1],t[2]);
                if(changedFrames<30)++failures;
                if(stage){
                    for(int width:{818,1168,1460}){
                        const auto live=skellcore::ui::headless::capture(editor,width,juce::roundToInt(width*688./1168.));
                        if(!live.image.isValid()||!skellcore::ui::headless::writePng(live.image,motionFolder.getChildFile("live-"+juce::String(width)+".png")))++failures;
                    }
                    for(int frame=64;frame<128;++frame){for(int block=0;block<3;++block){probe.clear();processor.processBlock(probe,midi);}editor.updateStageForScreenshot(frame*32.);}
                    const auto rest=skellcore::ui::headless::capture(editor,1168,688);
                    if(!rest.image.isValid()||!skellcore::ui::headless::writePng(rest.image,motionFolder.getChildFile("rest.png")))++failures;
                    for(int width:{818,1168,1460}){
                        const auto still=skellcore::ui::headless::capture(editor,width,juce::roundToInt(width*688./1168.));
                        if(!still.image.isValid()||!skellcore::ui::headless::writePng(still.image,motionFolder.getChildFile("rest-"+juce::String(width)+".png")))++failures;
                    }
                }
            }
            processor.requestSlotVisual(-1);processor.loadFactoryPreset(0);
        }
        // Pixel-level branding regression: a previous AttributedString bug
        // drew PRESET at JUCE's 14pt default despite a 27pt design size.
        // Exclude the skull badge and the content area from the measurement.
        editor.dismissGuidedTourForScreenshot();
        editor.configureForScreenshot(0,1,false);
        const auto wordmark=skellcore::ui::headless::capture(editor,818,482);
        int firstX=818,lastX=-1,firstY=482,lastY=-1;
        if(wordmark.image.isValid())
            for(int y=14;y<50;++y)for(int x=53;x<242;++x) {
                const auto colour=wordmark.image.getPixelAt(x,y);
                if(colour.getGreen()>130
                   && colour.getGreen()>colour.getRed()*1.4f
                   && colour.getGreen()>colour.getBlue()*1.2f) {
                    firstX=juce::jmin(firstX,x);lastX=juce::jmax(lastX,x);
                    firstY=juce::jmin(firstY,y);lastY=juce::jmax(lastY,y);
                }
            }
        if(lastX-firstX<56 || lastY-firstY<11) {
            std::fprintf(stderr,"PRESET wordmark is missing or too small at 70%%\n");
            ++failures;
        }
        processor.loadFactoryPreset(0);
        processor.setSlotType(0,SkellPresetAudioProcessor::Radio);
        editor.configureForScreenshot(0,1,false);
        editor.selectRackSlotForScreenshot(0,0);
        // Feed real signal before checking the new radio console's compact
        // output rail. The previous hard-coded crop targeted the retired orb.
        processor.setSlotOn(0,true);processor.requestSlotVisual(0);
        juce::AudioBuffer<float> radioProbe(2,512);juce::MidiBuffer radioMidi;
        bool radioFresh=false;
        for(int block=0;block<32;++block){
            for(int n=0;n<512;++n){const float v=.3f*(float)std::sin((block*512+n)*2.*juce::MathConstants<double>::pi*900./48000.);radioProbe.setSample(0,n,v);radioProbe.setSample(1,n,v*.9f);}
            processor.processBlock(radioProbe,radioMidi);radioFresh=editor.updateLiveVisualForScreenshot();
        }
        const auto legendCheck=skellcore::ui::headless::capture(editor,818,482);
        if(!radioFresh || !legendCheck.image.isValid()||!skellcore::ui::headless::writePng(legendCheck.image,folder.getChildFile("radio-70.png")))++failures;
        int neonTextPixels=0;
        if(legendCheck.image.isValid())
            for(int y=179;y<186;++y)for(int x=624;x<700;++x){
                const auto colour=legendCheck.image.getPixelAt(x,y);
                if(colour.getGreen()>100 && colour.getGreen()>colour.getRed()*1.35f && colour.getGreen()>colour.getBlue()*1.20f)++neonTextPixels;
            }
        if(neonTextPixels<25){std::fprintf(stderr,"Radio measured output rail missing at 70%% (pixels=%d)\n",neonTextPixels);++failures;}
        if(!quick4)processor.loadFactoryPreset(0); // Full-matrix legacy baseline only.
        // Quick4 captures exactly the 4 current-source real editor scenes.
        // Full audits show only the two supported dark themes.
        constexpr int thumbnailWidth = 818, thumbnailHeight = 482;
        juce::Image overview(juce::Image::RGB,2*thumbnailWidth,
                             (quick4?2:(int)themes.size())*thumbnailHeight,true);
        {
        juce::Graphics g(overview);
        if(quick4) {
            // Use the exact four previously saved PNGs. Re-rendering the
            // editor for contact-sheet thumbnails used to reset Alchemist
            // to Clean Lead and made the sheet disagree with each scene.
            for(int i=0;i<4;++i) {
                const auto& scene=options.scenes[(size_t)i];
                const auto saved=juce::ImageFileFormat::loadFrom(
                    folder.getChildFile(scene.id+".png"));
                if(!saved.isValid() || saved.getWidth()<100 || saved.getHeight()<100) {
                    std::fprintf(stderr,"Quick4 saved PNG missing or invalid\n");
                    ++failures;
                } else {
                    g.drawImageWithin(saved,(i%2)*thumbnailWidth,
                        (i/2)*thumbnailHeight,thumbnailWidth,thumbnailHeight,
                        juce::RectanglePlacement::stretchToFit);
                }
            }
        } else {
            for(int theme=0;theme<(int)themes.size();++theme)
                for(int column=0;column<2;++column) {
                    editor.configureForScreenshot(themeIds[(size_t)theme],
                                                  views[(size_t)column].mode,
                                                  views[(size_t)column].browser);
                    const auto capture=skellcore::ui::headless::capture(
                        editor,thumbnailWidth,thumbnailHeight);
                    if(!capture.image.isValid() || capture.distinctColours<12) {
                        std::fprintf(stderr,"Contact sheet scene failed\n");
                        ++failures;
                    } else {
                        g.drawImageAt(capture.image,column*thumbnailWidth,
                                     theme*thumbnailHeight);
                    }
                }
        }
        } // Flush the Windows graphics context before PNG encoding.
        if (!skellcore::ui::headless::writePng(overview, folder.getChildFile("contact-sheet.png")))
            ++failures;
        if(quick4 && auxRackAudit) {
            using P=SkellPresetAudioProcessor;
            const auto check=[&](bool ok,const char* what){if(!ok){++failures;std::fprintf(stderr,"Aux rack audit failed: %s\n",what);}};
            const auto set=[&](const juce::String& key,float value){if(auto* p=processor.state.getParameter(key))p->setValueNotifyingHost(p->convertTo0to1(value));else check(false,"missing parameter");};
            const auto configure=[&]{processor.clearRackToEmpty();for(int i=0;i<4;++i){processor.setSlotType(i,P::Limiter);processor.setSlotOn(i,false);}processor.setAuxRackEnabled(1,true);processor.setAuxRackEnabled(2,true);
                check(processor.assignAuxLane(1,1)&&processor.assignAuxLane(2,1)&&processor.assignAuxLane(3,2),"assign independent serial lanes");
                set("auxRack1Send",.5f);set("auxRack1Return",.25f);set("auxRack2Send",.75f);set("auxRack2Return",.2f);};
            configure();processor.setAuxRackTapMain(1,true);processor.setAuxRackInlineReturn(1,true);set("s4_duckRack",1.f);juce::MemoryBlock hostState;processor.getStateInformation(hostState);
            auto nativePreset=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("skell-aux-audit",".skellpreset");
            check(processor.exportPreset(nativePreset).wasOk(),"write send rack state");processor.clearRackToEmpty();check(!processor.auxRackEnabled(1)&&processor.auxLane(1)==0,"reset routing");
            check(processor.importPreset(nativePreset).wasOk()&&processor.auxRackEnabled(1)&&processor.auxLane(2)==1&&processor.auxLane(3)==2&&processor.auxRackTapMain(1)&&processor.auxRackInlineReturn(1)&&processor.state.getRawParameterValue("s4_duckRack")->load()==1.f,"native package recall");nativePreset.deleteFile();
            processor.clearRackToEmpty();processor.setStateInformation(hostState.getData(),(int)hostState.getSize());check(processor.auxLane(1)==1&&processor.auxRackEnabled(2)&&processor.auxRackTapMain(1)&&processor.auxRackInlineReturn(1)&&processor.state.getRawParameterValue("s4_duckRack")->load()==1.f,"host state recall");
            for(double rate:{44100.,48000.,96000.,192000.})for(bool tap:{false,true})for(bool inlineReturn:{false,true}){
                processor.clearRackToEmpty();processor.setSlotType(0,P::Limiter);processor.setSlotOn(0,false);processor.prepareToPlay(rate,128);const int one=processor.getLatencySamples();processor.releaseResources();
                configure();processor.setAuxRackTapMain(1,tap);processor.setAuxRackInlineReturn(1,inlineReturn);processor.setSlotType(4,P::Limiter);processor.setSlotOn(4,false);processor.prepareToPlay(rate,128);const int latency=processor.getLatencySamples();check(one>0&&latency==(inlineReturn?(tap?4:3):(tap?3:2))*one,"longest lane PDC including positioned fork and downstream stage");
                juce::MidiBuffer midi;int at=0;float peak=0.f;int hit=-1;int nonzero=0;
                while(at<latency+1024){juce::AudioBuffer<float> b(2,257);b.clear();if(at==0){b.setSample(0,0,.2f);b.setSample(1,0,-.1f);}processor.processBlock(b,midi);for(int i=0;i<b.getNumSamples();++i){const float x=b.getSample(0,i),y=b.getSample(1,i);if(std::abs(x)>1.e-6f){++nonzero;peak=x;hit=at+i;check(std::abs(y+.5f*x)<1.e-6f,"stereo alignment");}}at+=b.getNumSamples();}
                check(nonzero==1&&hit==latency&&std::abs(peak-.255f)<1.e-5f,"independent sends, exact aligned impulse sum");
                std::fprintf(stderr,"Aux rack %.0f Hz: one slot PDC %d, graph PDC %d, impulse index %d, amplitude %.7f, nonzero %d\n",rate,one,latency,hit,peak,nonzero);processor.releaseResources();
            }
            // Expanded rack placement preserves stable physical IDs and re-reports PDC.
            processor.clearRackToEmpty();for(int i=0;i<4;++i){processor.setSlotType(i,P::Limiter);processor.setSlotOn(i,false);}
            processor.setAuxRackEnabled(6,true);check(processor.assignAuxLane(1,6)&&processor.assignAuxLane(3,6),"expanded rack six assignment");
            processor.prepareToPlay(48000.,128);
            check(processor.placeAuxRack(6,0)&&processor.slotIdAt(0)==1&&processor.slotIdAt(1)==3&&processor.slotIdAt(2)==0&&processor.slotIdAt(3)==2,"atomic rack insertion before main effect");
            check(processor.auxRackTapMain(6)&&processor.auxRackInlineReturn(6)&&processor.getLatencySamples()==576,"expanded inline PDC");
            processor.setAuxKeyRack(2,6);juce::MemoryBlock expandedState;processor.getStateInformation(expandedState);
            processor.clearRackToEmpty();processor.setStateInformation(expandedState.getData(),(int)expandedState.getSize());
            check(processor.auxLane(1)==6&&processor.auxLane(3)==6&&processor.auxKeyRack(2)==6&&processor.slotIdAt(0)==1,"expanded host state");
            processor.releaseResources();
            // Constant stereo input isolates topology-induced discontinuities
            // without claiming that arbitrary host PDC changes are crossfaded.
            for(double rate:{44100.,48000.,96000.,192000.}){
                processor.clearRackToEmpty();processor.setSlotType(0,P::EQ);processor.setSlotOn(0,false);
                processor.setAuxRackEnabled(1,true);set("auxRack1Return",.35f);
                processor.prepareToPlay(rate,128);juce::MidiBuffer routeMidi;
                const auto dc=[&](juce::AudioBuffer<float>& b){
                    for(int n=0;n<b.getNumSamples();++n){b.setSample(0,n,.2f);b.setSample(1,n,-.2f);}
                    processor.processBlock(b,routeMidi);
                };
                juce::AudioBuffer<float> block(2,127);dc(block);const float before=block.getSample(0,126);
                check(processor.getLatencySamples()==0&&processor.assignAuxLane(0,1),"zero-latency live routing change");
                dc(block);check(std::abs(block.getSample(0,0)-before)<1.e-6f,"same-latency route first-sample continuity");
                float previous=before,largest=0.f;
                for(int b=0;b<32;++b){
                    for(int n=0;n<127;++n){const float x=block.getSample(0,n);largest=std::max(largest,std::abs(x-previous));previous=x;check(std::abs(x+block.getSample(1,n))<1.e-6f,"routing ramp stereo symmetry");}
                    dc(block);
                }
                check(largest<.004f&&std::abs(previous-.27f)<1.e-5f,"routing transition settles without gain error");
                std::fprintf(stderr,"Routing ramp %.0f Hz: largest DC step %.8f, settled %.7f\n",rate,largest,previous);
                processor.releaseResources();
            }
            // A completed muted source must still key a later native target.
            processor.clearRackToEmpty();processor.setSlotType(0,P::EQ);processor.setSlotOn(0,false);processor.setAuxRackEnabled(1,true);processor.assignAuxLane(0,1);processor.setAuxRackEnabled(1,false);
            processor.setSlotType(1,P::EQ);processor.setSlotOn(1,true);set("s2_duckEffect",1.f);set("s2_duckRack",1.f);set("s2_duckDepth",.9f);set("s2_duckThreshold",-40.f);
            processor.prepareToPlay(48000.,128);juce::MidiBuffer keyMidi;
            for(int block=0;block<100;++block){juce::AudioBuffer<float> b(2,128);for(int n=0;n<128;++n){b.setSample(0,n,.2f);b.setSample(1,n,-.2f);}processor.processBlock(b,keyMidi);}
            check(processor.getSlotDuckReductionDb(1)>6.f,"muted pre-return rack keys later native effect");processor.releaseResources();
            processor.loadFactoryPreset(0);check(processor.auxLane(1)==0&&!processor.auxRackEnabled(1)&&!processor.auxRackEnabled(2)&&!processor.auxRackTapMain(1)&&!processor.auxRackInlineReturn(1),"factory routing resets");
            processor.clearRackToEmpty();processor.setSlotType(0,P::StudioEQFX);processor.setSlotOn(0,true);processor.setSlotType(1,P::Compressor);processor.setSlotOn(1,true);
            processor.setAuxRackEnabled(1,true);processor.setAuxRackEnabled(2,true);processor.setSlotType(2,P::StudioDelayFX);processor.setSlotOn(2,true);processor.assignAuxLane(2,1);processor.setSlotType(3,P::StudioEQFX);processor.setSlotOn(3,true);processor.assignAuxLane(3,1);
            processor.setSlotType(4,P::VoxRackRoom);processor.setSlotOn(4,true);processor.assignAuxLane(4,2);processor.setAuxRackTapMain(1,true);processor.setAuxRackInlineReturn(1,true);for(int lane=3;lane<=6;++lane)processor.setAuxRackEnabled(lane,true);processor.prepareToPlay(48000.,512);
            editor.configureForScreenshot(0,1,false);editor.configureEdgesForScreenshot(false,false,false,true);
            const auto findPage=[](auto&& self,juce::Component& root)->SkellAuxRacksPage*{
                if(auto* page=dynamic_cast<SkellAuxRacksPage*>(&root))return page;
                for(int child=0;child<root.getNumChildComponents();++child)if(auto* found=self(self,*root.getChildComponent(child)))return found;
                return nullptr;
            };
            for(int w:{818,1168,1460}){
                const int h=w==818?482:w==1168?688:860;
                auto v=skellcore::ui::headless::capture(editor,w,h);
                check(v.image.isValid()&&v.distinctColours>12&&skellcore::ui::headless::writePng(v.image,folder.getChildFile("aux-racks-"+juce::String(w)+".png")),"send racks screenshot");
                auto* page=findPage(findPage,editor);check(page&&page->focusLaneForTest(6),"horizontal rack strip exposes sixth lane");
                if(page){auto right=skellcore::ui::headless::capture(editor,w,h);check(right.image.isValid()&&right.distinctColours>12&&skellcore::ui::headless::writePng(right.image,folder.getChildFile("aux-racks-right-"+juce::String(w)+".png")),"expanded right-side screenshot");page->focusLaneForTest(1);}
            }
            editor.configureEdgesForScreenshot(false,false,false,false);processor.clearRackToEmpty();
        }
        if(quick4&&originalAudit){
            const auto check=[&](bool ok,const char* label){if(!ok){++failures;std::fprintf(stderr,"Original UI audit failed: %s\n",label);}};
            const auto pump=[](const std::function<bool()>& ready){return pumpNativeAuditUntil(ready);};
            const auto attached=[&](auto&& self,juce::Component& c)->bool{if(c.getProperties().getWithDefault("originalEditorAttached",false))return true;for(auto* child:c.getChildren())if(self(self,*child))return true;return false;};
            editor.addToDesktop(juce::ComponentPeer::windowIsTemporary);editor.setAlwaysOnTop(true);editor.setTopLeftPosition(0,0);editor.setVisible(true);
            const auto shot=[&](const juce::String& name){for(int w:{818,1168,1460}){editor.setSize(w,w==818?482:w==1168?688:860);if(name=="original-loaded"){check(pump([&]{return attached(attached,editor);}),"original editor automatically embedded");editor.toFront(true);const auto settle=juce::Time::getMillisecondCounter();pump([&]{return juce::Time::getMillisecondCounter()-settle>=250u;});const auto image=captureVisibleNativeClient(editor);check(image.isValid()&&skellcore::ui::headless::writePng(image,folder.getChildFile(name+"-"+juce::String(w)+".png")),"native window capture");}else{const auto frame=skellcore::ui::headless::capture(editor,w,editor.getHeight());check(frame.image.isValid()&&skellcore::ui::headless::writePng(frame.image,folder.getChildFile(name+"-"+juce::String(w)+".png")),"real capture");}}};
            const auto button=[&](auto&& self,juce::Component& component,const juce::String& text)->juce::Button*{
                if(auto* b=dynamic_cast<juce::TextButton*>(&component))if(b->isVisible()&&b->getButtonText()==text)return b;
                for(auto* child:component.getChildren())if(auto* b=self(self,*child,text))return b;
                return nullptr;
            };
            processor.clearRackToEmpty();editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);shot("original-sources");
            auto nativeEntries=skellpreset::nativecatalog::installedEffects();for(const auto& e:nativeEntries)if(skellpreset::nativecatalog::displayPath(e.name)=="Fruity Limiter"){check(processor.loadOriginalFL(1,e).wasOk(),"original load requested");break;}
            auto* original=button(button,editor,"DAW PLUGINS");check(original!=nullptr,"original source action");
            if(original){original->triggerClick();check(pump([&]{const auto findList=[&](auto&& self,juce::Component& c)->bool{if(auto* list=dynamic_cast<juce::ListBox*>(&c))if(list->getName()=="Installed VST3 bundles"&&list->isVisible()&&list->getModel()&&list->getModel()->getNumRows()>0)return true;for(auto* child:c.getChildren())if(self(self,*child))return true;return false;};return findList(findList,editor)&&processor.slotType(1)==SkellPresetAudioProcessor::OriginalFLFX;}),"installed original catalog rows");shot("original-installed-browser");}
            editor.selectRackSlotForScreenshot(1,0);shot("original-loaded");
            // A real missing-plugin state, without executing a serialized path.
            processor.clearRackToEmpty();processor.setSlotType(0,SkellPresetAudioProcessor::OriginalFLFX);processor.state.state.setProperty("s1_originalFLId","Missing original effect",nullptr);
            editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);shot("original-missing");
            check(button(button,editor,"DETACH UI")!=nullptr,"original editor action");
            processor.clearRackToEmpty();
            editor.removeFromDesktop();
        }
        if(quick4 && flImportAudit) {
            namespace F=skellpreset::flimport;
            const auto check=[&](bool ok,const char* name){if(!ok){++failures;std::fprintf(stderr,"FL audit failed: %s\n",name);}};
            const auto shot=[&](const juce::String& name){for(int w:{818,1168,1460}){const auto v=skellcore::ui::headless::capture(editor,w,w==818?482:w==1168?688:860);check(v.image.isValid()&&v.distinctColours>12&&skellcore::ui::headless::writePng(v.image,folder.getChildFile(name+"-"+juce::String(w)+".png")),"image capture");}};
            using RawFlang=skellpreset::dsp::NativeFlangus;
            processor.clearRackToEmpty();processor.setSlotType(0,SkellPresetAudioProcessor::NativeFlangusFX);
            processor.setSlotParam(0,1,.157f);
            const float legacyDepth=processor.getSlotParam(0,1);
            juce::MemoryBlock legacyState;processor.getStateInformation(legacyState);
            if(auto xml=juce::AudioProcessor::getXmlFromBinary(legacyState.getData(),static_cast<int>(legacyState.getSize()))){
                auto old=juce::ValueTree::fromXml(*xml);
                for(int i=old.getNumChildren()-1;i>=0;--i){const auto id=old.getChild(i).getProperty("id").toString();if(id.contains("flangusPrecise")||id.contains("flangusRaw")||id.contains("chorusRaw")||id.endsWith("fxExt16"))old.removeChild(i,nullptr);}
                juce::AudioProcessor::copyXmlToBinary(*old.createXml(),legacyState);
            }else check(false,"legacy fixture XML");
            F::Settings fl;fl.effect=F::Effect::flangus;fl.params.fill(.5f);fl.q.fill(.5f);
            check(processor.importFlStandalone(fl,"FL audit").wasOk()&&processor.slotType(0)==47&&processor.usesPreciseFlangus(0),"standalone precise Flangus");
            int rawValuesChecked=0,rawErrors=0;
            for(int k=0;k<8;++k)for(int rawValue=RawFlang::minimum[k];rawValue<=RawFlang::maximum[k];++rawValue){
                processor.setSlotParam(0,k,RawFlang::normalized(k,rawValue));++rawValuesChecked;
                if(RawFlang::raw(k,processor.getSlotParam(0,k))!=rawValue)++rawErrors;
            }
            check(rawErrors==0,"every native Flangus raw value through APVTS");
            std::fprintf(stderr,"FL precise Flangus: %d raw values, %d errors\n",rawValuesChecked,rawErrors);
            constexpr RawFlang::State exactRaw{{4,21,1003,8,128,-77,0,96}};
            for(int k=0;k<8;++k)fl.params[(size_t)k]=RawFlang::normalized(k,exactRaw[(size_t)k]);
            check(processor.importFlEffect(0,fl).wasOk(),"precise effect import");
            const auto exact=[&]{for(int k=0;k<8;++k)if(RawFlang::raw(k,processor.getSlotParam(0,k))!=exactRaw[(size_t)k])return false;return processor.usesPreciseFlangus(0);};
            check(exact(),"non-grid raw import");
            juce::MemoryBlock preciseState;processor.getStateInformation(preciseState);
            processor.setStateInformation(legacyState.getData(),static_cast<int>(legacyState.getSize()));
            check(!processor.usesPreciseFlangus(0)&&processor.getSlotParam(0,1)==legacyDepth,"pre-R12 state uses legacy p automation");
            processor.setSlotParam(0,1,.379f);check(RawFlang::raw(1,processor.getSlotParam(0,1))==RawFlang::raw(1,.379f),"legacy automation still drives DSP");
            processor.setStateInformation(preciseState.getData(),static_cast<int>(preciseState.getSize()));check(exact(),"precise host state recall");
            const auto flTmp=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("skell-fl-precise-test",".skellpreset");
            check(processor.exportPreset(flTmp).wasOk(),"precise package write");
            processor.clearRackToEmpty();check(processor.importPreset(flTmp).wasOk()&&exact(),"precise package recall");flTmp.deleteFile();
            processor.setSlotOn(0,false);fl.params[0]=.25f;
            check(processor.importFlEffect(0,fl).wasOk()&&std::abs(processor.getSlotParam(0,0)-.25f)<.001f,"slot apply");
            skellpreset::package::Document doc;check(processor.makePresetDocument(doc).wasOk()&&!doc.slots[0].enabled,"slot bypass preserved");
            F::Settings eq;eq.effect=F::Effect::eq2;eq.params.fill(.5f);eq.q.fill(.5f);eq.on[0]=true;eq.kind[0]=3;
            check(processor.importFlEffect(0,eq).failed(),"wrong effect rejected");
            processor.setSlotOn(0,true);editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);shot("flangus-import");
            F::RackPlan plan;plan.entries={{2,eq,true,.5f},{8,fl,false,1.f}};
            check(processor.importFlRack(plan,"FL partial audit").wasOk(),"partial rack apply");
            check(processor.makePresetDocument(doc).wasOk()&&doc.slots[2].type==34&&doc.slots[2].enabled&&std::abs(doc.slots[2].wet-.5f)<.001f&&doc.slots[8].type==47&&!doc.slots[8].enabled&&doc.slots[0].type==0,"rack positions wet bypass");
            juce::MemoryBlock saved;processor.getStateInformation(saved);processor.clearRackToEmpty();processor.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            check(processor.slotType(2)==34&&processor.slotType(8)==47,"state recall");
            const auto masterBefore=processor.state.getRawParameterValue("output")->load();
            eq.mainDb=2.65f;check(processor.importFlEffect(2,eq).wasOk()&&std::abs(processor.state.getRawParameterValue("s3_eqOutputDb")->load()-2.65f)<.001f&&processor.state.getRawParameterValue("output")->load()==masterBefore,"per-EQ output gain preserves master");
            editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(2,0);shot("eq2-import");
            F::Settings chorus;chorus.effect=F::Effect::chorus;chorus.params.fill(.5f);chorus.q.fill(.5f);
            using C=skellpreset::studio::Chorus;
            constexpr C::Values raw{241,4337,415,123,789,783,5,66,1023,64,4637,95};
            for(std::size_t i=0;i<raw.size();++i)chorus.params[i]=float(raw[i])/float(C::maxima[i]);
            processor.setSlotType(2,SkellPresetAudioProcessor::VocalChorusFX);processor.setSlotOn(2,false);
            check(processor.importFlEffect(2,chorus).wasOk()&&processor.slotType(2)==49,"legacy Chorus converts to full-control module");
            check(processor.makePresetDocument(doc).wasOk()&&!doc.slots[2].enabled&&std::abs(doc.slots[2].wet-.5f)<.001f&&C::rawFromNormalized(doc.slots[2].params)==raw,"all twelve raw controls and wet/bypass retained");
            processor.getStateInformation(saved);processor.clearRackToEmpty();processor.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            check(processor.makePresetDocument(doc).wasOk()&&doc.slots[2].type==49&&C::rawFromNormalized(doc.slots[2].params)==raw,"full-control Chorus host state recall");
            const auto tmp=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("skell-fl-chorus-test",".skellpreset");
            check(processor.exportPreset(tmp).wasOk(),"full-control Chorus package write");
            processor.clearRackToEmpty();check(processor.importPreset(tmp).wasOk()&&processor.makePresetDocument(doc).wasOk()&&doc.slots[2].type==49&&C::rawFromNormalized(doc.slots[2].params)==raw,"full-control Chorus package recall");tmp.deleteFile();
            if(auto* p=processor.state.getParameter("stereoSeparation")){
                check(p->getText(0.f,32)=="-100%"&&p->getText(.5f,32)=="0%"&&p->getText(1.f,32)=="100%","stereo host percentage text");
                check(std::abs(p->getValueForText("100%")-1.f)<.0001f&&std::abs(p->getValueForText("-100%"))<.0001f,"stereo host percent parse");
            }else check(false,"stereo host parameter present");
            F::RackPlan stereo;stereo.stereoOnly=true;stereo.stereoSeparation=-64;
            check(processor.importFlRack(stereo,"Stereo QA").wasOk()&&processor.makePresetDocument(doc).wasOk()&&doc.stereoSeparation==-64&&doc.slots[2].type==49&&doc.slots[8].type==47,"stereo-only keeps rack");
            processor.setSlotOn(2,true);editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(2,0);shot("chorus-fl-import");
            editor.configureForScreenshot(0,1,true);check(editor.configureBrowserForScreenshot(0,0,0,true),"preset browser");shot("preset-fl-import");
            namespace D=skellpreset::nativeDelay;
            for(const auto model:{skellay::Model::classic,skellay::Model::modern,skellay::Model::bank}){
                auto cfg=skellay::defaults(model);const int type=D::type(model);
                const F::Record record{F::label(F::effectForModule(type)),cfg.bytes};
                const auto v=F::translate(record,F::Effect::unknown,F::installedSoundgoodizerBank);
                processor.prepareToPlay(48000.,256);
                check(v.error.empty()&&v.nativeState==cfg.bytes&&processor.importFlStandalone(v,"Native delay QA").wasOk()&&processor.nativeDelayReady(0),"native delay import and preparation");
                check(processor.makePresetDocument(doc).wasOk()&&doc.slots[0].type==type&&doc.slots[0].nativeDelayState==D::encode(cfg.bytes),"complete delay state saved");
                const auto file=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("native-delay-test",".skellpreset");
                check(processor.exportPreset(file).wasOk(),"native delay package write");
                processor.getStateInformation(saved);processor.clearRackToEmpty();processor.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
                processor.prepareToPlay(48000.,256);
                check(processor.nativeDelayReady(0)&&processor.makePresetDocument(doc).wasOk()&&doc.slots[0].nativeDelayState==D::encode(cfg.bytes),"delay host state recall");
                processor.clearRackToEmpty();check(processor.importPreset(file).wasOk()&&processor.nativeDelayReady(0)&&processor.makePresetDocument(doc).wasOk()&&doc.slots[0].nativeDelayState==D::encode(cfg.bytes),"delay package recall");file.deleteFile();
                auto bad=v;bad.nativeState.pop_back();check(processor.importFlEffect(0,bad).failed()&&processor.nativeDelayReady(0),"invalid delay state leaves original intact");
                check(!D::decode(type,"2147483647.A")&&!D::decode(type,D::encode(cfg.bytes)+"A"),"reject oversized and noncanonical delay state");
                editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
                shot(type==50?"delay-2-import":type==51?"delay-3-import":"delay-bank-import");
                // Snapshotting an unattached editor does not make its root
                // visible. Find the actual locally visible slider without
                // requiring a desktop peer or visible top-level parent.
                const auto findControl=[](auto&& self,juce::Component& root)->juce::Slider*{
                    if(root.getComponentID()=="native-delay-control-0"&&root.isVisible())return dynamic_cast<juce::Slider*>(&root);
                    for(int child=0;child<root.getNumChildComponents();++child)
                        if(auto* found=self(self,*root.getChildComponent(child)))return found;
                    return nullptr;
                };
                auto* slider=findControl(findControl,editor);
                check(slider!=nullptr,"native delay control visible");
                auto edited=cfg.bytes;
                const int lo=skellay::liveControlMin(model,0),hi=skellay::liveControlMax(model,0);
                const int value=skellay::liveControls(cfg).values[0]==lo?hi:lo;
                if(slider){
                    check(D::editRawControl(type,edited,0,value),"expected native word edit");
                    slider->setValue(value,juce::sendNotificationSync);
                    check(processor.nativeDelayStateForUI(0)==D::encode(edited),"actual native slider edits raw state");
                    check(!processor.editNativeDelayControl(0,0,hi+1)&&processor.nativeDelayStateForUI(0)==D::encode(edited),"invalid edit preserves state");
                    processor.getStateInformation(saved);processor.clearRackToEmpty();processor.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
                    processor.prepareToPlay(48000.,256);
                    check(processor.nativeDelayReady(0)&&processor.nativeDelayStateForUI(0)==D::encode(edited),"edited native delay host recall");
                    const auto editedFile=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("skell-delay-edited",".skellpreset");
                    check(processor.exportPreset(editedFile).wasOk(),"edited delay package export");
                    processor.clearRackToEmpty();check(processor.importPreset(editedFile).wasOk()&&processor.nativeDelayReady(0)&&processor.nativeDelayStateForUI(0)==D::encode(edited),"edited delay package recall");editedFile.deleteFile();
                }
            }
            {
                // Synthetic raw compressor fixture: no owner or vendor preset bytes.
                skell::state::Bytes raw(32,0);skell::state::put32(raw,0,2);skell::state::put32(raw,28,1);
                constexpr int values[]{-180,40,0,110,1800,1};
                for(size_t n=0;n<6;++n)skell::state::put32(raw,4+4*n,values[n]);
                const auto imported=F::translate(F::Record{F::label(F::Effect::compressor),raw},F::Effect::unknown,F::installedSoundgoodizerBank);
                processor.prepareToPlay(48000.,256);
                check(imported.error.empty()&&processor.importFlStandalone(imported,"Compressor UI QA").wasOk()&&processor.slotType(0)==53,"native compressor fixture import");
                editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);shot("native-compressor-import");
            }
            if(flFixtures.isNotEmpty()){
                int imported=0,rejected=0;
                const auto directory=juce::File(flFixtures);
                for(const auto& file:directory.findChildFiles(juce::File::findFiles,false,"*.fst")){
                    auto inventory=F::readFile(file);const auto decision=F::directImport(inventory,F::installedSoundgoodizerBank);const auto rack=F::planRack(inventory,F::installedSoundgoodizerBank);
                    if(rack.error.empty()&&inventory.mixer)check(decision.kind==F::DirectImport::Kind::rack&&decision.rack.entries.size()==rack.entries.size()&&decision.rack.omitted==rack.omitted,"direct mixer decision");
                    bool loaded=false;
                    if(rack.error.empty()){
                        loaded=processor.importFlRack(rack,"Fixture QA").wasOk();check(loaded,"real mixer import");
                        check(processor.makePresetDocument(doc).wasOk(),"real mixer document");
                        if(file.getFileName().equalsIgnoreCase("angelic.fst")||file.getFileName().equalsIgnoreCase("angeliclib.fst")){
                            check(rack.entries.size()==10&&rack.omitted.empty()&&processor.nativeDelayReady(7)&&doc.slots[7].type==52&&doc.slots[5].type==53,"Angelic ten imported effects including all four native adapters");
                            const auto checkNative=[&]{for(const auto& e:rack.entries)if(skellpreset::nativeFl::isType(F::module(e.settings.effect)))check(processor.nativeFlReady(e.slot),"prepared native FL insert");};
                            checkNative();
                            check(processor.hasOriginalFlMixer()&&rack.sourceMixer==inventory.sourceMixer&&!rack.sourceMixer.empty(),"original full Angelic archive");
                            const auto original=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("original-angelic",".fst");
                            const auto pkg=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("archived-angelic",".skellpreset");
                            juce::MemoryBlock a;check(file.loadFileAsData(a),"original Angelic fixture bytes");
                            const auto sourceMatches=[&]{juce::MemoryBlock b;return processor.exportOriginalFlMixer(original).wasOk()&&original.loadFileAsData(b)&&a==b;};
                            check(sourceMatches(),"original Angelic export byte exact");
                            check(processor.exportPreset(pkg).wasOk(),"Angelic package archive");
                            juce::MemoryBlock host;processor.getStateInformation(host);processor.clearRackToEmpty();check(!processor.hasOriginalFlMixer(),"empty rack clears source archive");
                            processor.setStateInformation(host.getData(),static_cast<int>(host.getSize()));processor.prepareToPlay(48000.,256);
                            check(sourceMatches(),"Angelic host source recall");checkNative();
                            processor.clearRackToEmpty();check(processor.importPreset(pkg).wasOk()&&sourceMatches(),"Angelic package source recall");
                            checkNative();
                            check(processor.getLatencySamples()==64+96+96+167,"Angelic full native PDC at 48 kHz");
                            for(double sampleRate:{44100.,48000.,96000.,192000.}){
                                processor.prepareToPlay(sampleRate,256);checkNative();
                                for(int block=0;block<20;++block){juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
                                    for(int ch=0;ch<2;++ch)for(int n=0;n<256;++n)audio.setSample(ch,n,.01f*std::sin(float(block*256+n)*.071f));
                                    processor.processBlock(audio,midi);
                                    for(int ch=0;ch<2;++ch)for(int n=0;n<256;++n)check(std::isfinite(audio.getSample(ch,n)),"finite full Angelic rack render");
                                }
                            }
                            processor.prepareToPlay(48000.,256);
                            original.deleteFile();pkg.deleteFile();
                            std::fprintf(stderr,"Angelic: %zu of %zu playable, original source bytes preserved\n",rack.entries.size(),inventory.records.size());
                            editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(7,0);shot(file.getFileName().equalsIgnoreCase("angeliclib.fst")?"angeliclib-delay-bank":"angelic-delay-bank");
                            editor.selectRackSlotForScreenshot(5,0);shot(file.getFileName().equalsIgnoreCase("angeliclib.fst")?"angeliclib-compressor":"angelic-compressor");
                        }
                        if(rack.stereoSeparation)check(doc.stereoSeparation==*rack.stereoSeparation,"real stereo separation");
                        for(const auto& e:rack.entries)check(doc.slots[static_cast<size_t>(e.slot)].type==F::module(e.settings.effect)&&doc.slots[static_cast<size_t>(e.slot)].enabled==e.enabled&&std::abs(doc.slots[static_cast<size_t>(e.slot)].wet-e.wet)<.001f,"real mixer slot");
                    }else if(!inventory.mixer&&inventory.records.size()==1){
                        auto v=F::translate(inventory.records.front(),F::Effect::unknown,F::installedSoundgoodizerBank);
                        if(!v.error.empty()&&inventory.records.front().name.empty()){v=F::translate(inventory.records.front(),F::Effect::flangus);if(!v.error.empty())v=F::translate(inventory.records.front(),F::Effect::chorus);}
                        if(v.error.empty()){loaded=processor.importFlStandalone(v,"Fixture QA").wasOk();check(loaded,"real Flangus import");}
                    }
                    if(loaded){++imported;for(double rate:{44100.,48000.,96000.,192000.}){
                        processor.prepareToPlay(rate,256);for(const auto& e:rack.entries)if(D::isType(F::module(e.settings.effect)))check(processor.nativeDelayReady(e.slot),"native delay prepared at host sample rate");juce::MidiBuffer midi;juce::AudioBuffer<float> audio(2,256);double sum=0;
                        for(int b=0;b<32;++b){for(int c=0;c<2;++c)for(int n=0;n<256;++n)audio.setSample(c,n,.1f*std::sin(6.283185307179586*(220.+c*110.)*(b*256+n)/rate));
                            processor.processBlock(audio,midi);for(int c=0;c<2;++c)for(int n=0;n<256;++n){const auto x=audio.getSample(c,n);check(std::isfinite(x)&&std::abs(x)<10.f,"finite imported rack output");sum+=std::abs(x);}}
                        check(sum>0,"nonzero imported rack output");processor.releaseResources();
                    }}else ++rejected;
                    std::fprintf(stderr,"FL fixture %s: %s\n",file.getFileName().toRawUTF8(),loaded?"native loaded and rendered":"unsupported or unmapped (not applied)");
                }
                std::fprintf(stderr,"FL real fixtures: %d imported, %d unsupported\n",imported,rejected);
                check(imported>0,"real fixture coverage");
            }
            std::fprintf(stderr,"FL import native audit complete; total failures %d\n",failures);
        }
        if(quick4 && hologramAudit) {
            // Exercise actual attached sliders and processor telemetry, with a
            // repeatable synthetic harmonic probe, not a mock waveform.
            processor.prepareToPlay(48000.,512);
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            editor.dismissGuidedTourForScreenshot();
            editor.configureForScreenshot(0,1,false);editor.showHomeForScreenshot();
            int captured=0;
            const auto check=[&](bool ok,const char* label){if(!ok){std::fprintf(stderr,"Hologram FAIL: %s\n",label);++failures;}};
            const auto shot=[&](const juce::String& name,int width=1168,int height=688){
                const auto image=skellcore::ui::headless::capture(editor,width,height);
                if(!image.image.isValid()||image.distinctColours<12||!skellcore::ui::headless::writePng(image.image,folder.getChildFile(name)))++failures;else ++captured;
            };
            const auto macro=[&](int n,float v){if(auto* p=processor.state.getParameter("rackSound"+juce::String(n)))p->setValueNotifyingHost(p->convertTo0to1(v));};
            for(int i=1;i<=4;++i)macro(i,0.f);
            juce::MidiBuffer midi;juce::AudioBuffer<float> probe(2,512);
            int64_t sampleIndex=0;int frame=0;
            double lastUpdateMs=0.,lastProbeMs=0.;
            const auto feed=[&](float amp){
                const auto begin=std::chrono::steady_clock::now();
                for(int b=0;b<3;++b){for(int n=0;n<512;++n,++sampleIndex){
                    const double t=(double)sampleIndex/48000.;
                    const float x=amp*(float)(.54*std::sin(2.*3.141592653589793*180.*t)+.29*std::sin(2.*3.141592653589793*430.*t)+.17*std::sin(2.*3.141592653589793*1230.*t));
                    probe.setSample(0,n,x);probe.setSample(1,n,x*.94f);
                }processor.processBlock(probe,midi);}
                const auto beforeUi=std::chrono::steady_clock::now();
                editor.updateStageForScreenshot(frame++*32.);
                const auto afterUi=std::chrono::steady_clock::now();
                lastProbeMs=std::chrono::duration<double,std::milli>(beforeUi-begin).count();
                lastUpdateMs=std::chrono::duration<double,std::milli>(afterUi-beforeUi).count();
            };
            for(int i=0;i<8;++i)feed(0.f);
            shot("hologram-home-standby-100.png");
            editor.configureForScreenshot(0,0,false);editor.showHomeForScreenshot();
            shot("hologram-drawer-neutral-100.png");shot("hologram-drawer-neutral-70.png",818,482);shot("hologram-drawer-neutral-125.png",1460,860);
            for(int i=0;i<32;++i)feed(.018f);
            const auto quiet=editor.hologramMetricsForScreenshot();
            shot("hologram-low-audio-100.png");
            check(quiet[0]>.00001f&&quiet[1]>0.f,"quiet signal must use measured RMS");
            feed(.85f);
            const auto neutral=editor.hologramMetricsForScreenshot();
            shot("hologram-active-neutral-100.png");
            macro(2,1.f);macro(3,1.f);macro(4,1.f);
            const auto linked=editor.hologramMetricsForScreenshot();
            check(neutral[0]>quiet[0]*5.f&&neutral[1]>quiet[1]&&neutral[5]>.0001f,"real input RMS and real output waveform");
            check(linked[0]==neutral[0]&&linked[1]==neutral[1]&&linked[5]==neutral[5],"macro mappings preserve measured snapshot");
            check(linked[2]>neutral[2]&&linked[3]>neutral[3]&&linked[4]>neutral[4],"PUNCH pulse, GRIT jitter and SPACE haze independently linked");
            shot("hologram-macros-attack-100.png");
            macro(2,0.f);macro(3,0.f);macro(4,1.f);shot("hologram-grit-only-100.png");
            macro(4,0.f);macro(3,1.f);shot("hologram-space-only-100.png");
            macro(3,0.f);macro(2,1.f);shot("hologram-punch-only-100.png");
            macro(3,.6f);macro(4,.65f);macro(1,.25f);
            const size_t samples=sustainedUiAudit?600u:20u;
            std::vector<double> ms(samples),updates(samples),paints(samples),probes(samples);std::uint64_t previous=0;int changes=0;
            unsigned warmedCache=0;
            for(size_t i=0;i<samples+4;++i){
                const auto start=std::chrono::steady_clock::now();
                feed(.72f);
                const auto beforePaint=std::chrono::steady_clock::now();
                const auto capture=skellcore::ui::headless::capture(editor,1168,688);
                const auto end=std::chrono::steady_clock::now();
                if(i==3)warmedCache=editor.stageCacheBuildsForScreenshot();
                if(i>=4){const auto index=(size_t)(i-4);
                    ms[index]=std::chrono::duration<double,std::milli>(end-start).count();
                    updates[index]=lastUpdateMs;probes[index]=lastProbeMs;
                    paints[index]=std::chrono::duration<double,std::milli>(end-beforePaint).count();
                }
                if(previous!=0&&previous!=capture.fingerprint)++changes;
                previous=capture.fingerprint;
                check(capture.image.isValid(),"animation capture");
            }
            const auto sustained=editor.hologramMetricsForScreenshot();
            if(editor.stageCacheBuildsForScreenshot()!=warmedCache)
                std::fprintf(stderr,"Stage cache builds: warmed %u, final %u\n",warmedCache,editor.stageCacheBuildsForScreenshot());
            check(editor.stageCacheBuildsForScreenshot()==warmedCache,"no stage cache rebuild during steady animation");
            check(sustained[2]<linked[2]*.55f&&changes>=18,"pulse decays and live pose/wave frames move");
            shot("hologram-drawer-active-100.png");
            editor.configureForScreenshot(0,1,false);editor.showHomeForScreenshot();
            shot("hologram-home-active-100.png");shot("hologram-home-active-70.png",818,482);shot("hologram-home-active-125.png",1460,860);
            for(int i=0;i<40;++i)feed(0.f);
            const auto released=editor.hologramMetricsForScreenshot();
            check(released[0]<.002f&&released[1]<.005f&&released[2]<.005f,"measured emitter and pulse release to silence");
            shot("hologram-silent-release-100.png");
            std::sort(ms.begin(),ms.end());std::sort(updates.begin(),updates.end());std::sort(paints.begin(),paints.end());std::sort(probes.begin(),probes.end());
            const auto p50=[&](const auto& v){return (v[samples/2-1]+v[samples/2])*.5;};
            const auto p95=[&](const auto& v){return v[(size_t)std::ceil(.95*samples)-1];};
            std::fprintf(stderr,"Hologram sample count %zu, snapshot maximum %.2f ms, over 33.3 ms %zu/%zu\n",samples,paints.back(),(size_t)std::count_if(paints.begin(),paints.end(),[](double t){return t>1000./30.;}),samples);
            std::fprintf(stderr,"Hologram timings (local build; compiler flags in build provenance), UI update p50 %.3f p95 %.3f ms; whole-editor snapshot p50 %.2f p95 %.2f ms; probe DSP p95 %.2f ms; cached stage unchanged\n",p50(updates),p95(updates),p50(paints),p95(paints),p95(probes));
            std::fprintf(stderr,"Hologram local real UI: %d captures; quiet RMS %.6f level %.6f; attack RMS %.6f level %.6f output scope %.6f; pulse %.6f -> %.6f; GRIT jitter %.3f; SPACE haze %.3f; sustained pulse %.6f; silent level %.6f; %d moving frames; probe+update+snapshot p50 %.2f p95 %.2f ms\n",captured,quiet[0],quiet[1],neutral[0],neutral[1],neutral[5],neutral[2],linked[2],linked[3],linked[4],sustained[2],released[1],changes,p50(ms),p95(ms));
            // Fixed measured snapshot to compare the TONE tint; no sample
            // or envelope change may be used to manufacture the difference.
            editor.configureForScreenshot(0,0,false);editor.showHomeForScreenshot();
            for(int i=0;i<12;++i)feed(.48f);
            macro(1,-1.f);shot("hologram-tone-warm-100.png");
            const auto toneMeasured=editor.hologramMetricsForScreenshot();
            macro(1,1.f);shot("hologram-tone-cool-100.png");
            check(toneMeasured==editor.hologramMetricsForScreenshot(),"TONE preserves the same measured snapshot");
            macro(1,0.f);
            if(auto* mode=processor.state.getParameter("mode")){
                const auto old=mode->getValue();
                mode->setValueNotifyingHost(mode->convertTo0to1(3.f));
                for(int i=0;i<20;++i)feed(.48f);
                shot("hologram-bypass-100.png");
                mode->setValueNotifyingHost(old);
                for(int i=0;i<20;++i)feed(.48f);
                shot("hologram-bypass-return-100.png");
            }
            std::fprintf(stderr,"Hologram premium total: %d focused captures (including TONE and bypass)\n",captured);
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            editor.configureForScreenshot(0,1,false);editor.showHomeForScreenshot();
            processor.releaseResources();
        }
        if(quick4 && homePolishAudit) {
            processor.prepareToPlay(48000.,512);
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            editor.dismissGuidedTourForScreenshot();
            const auto shot=[&](const juce::String& file,int width,int height){
                const auto image=skellcore::ui::headless::capture(editor,width,height);
                if(!image.image.isValid()||image.distinctColours<12||!skellcore::ui::headless::writePng(image.image,folder.getChildFile(file)))++failures;
            };
            editor.configureForScreenshot(0,1,false);editor.showHomeForScreenshot();
            shot("home-polish-closed-100.png",1168,688);
            for(int scale:{70,100,125}){
                editor.configureForScreenshot(0,0,false);
                shot("home-polish-neutral-"+juce::String(scale)+".png",juce::roundToInt(1168.*scale/100.),juce::roundToInt(688.*scale/100.));
            }
            // Exercise the actual attached macro and measured audio meters.
            for(int i:{1,3})if(auto* p=processor.state.getParameter("rackSound"+juce::String(i)))
                p->setValueNotifyingHost(p->convertTo0to1(i==1?.25f:.5f));
            juce::MidiBuffer midi;juce::AudioBuffer<float> probe(2,512);
            for(int block=0;block<12;++block){
                for(int n=0;n<512;++n){const float sample=.96f*std::sin((float)(2.*3.141592653589793*220.*(block*512+n)/48000.));probe.setSample(0,n,sample);probe.setSample(1,n,sample*.94f);}
                processor.processBlock(probe,midi);editor.updateStageForScreenshot(block*512.*1000./48000.);
            }
            shot("home-polish-active-100.png",1168,688);
            std::fprintf(stderr,"Home polish actual peak input=%f output=%f\n",processor.getInputPeak(),processor.getOutputPeak());
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            editor.configureForScreenshot(0,0,false);
            if(editor.openRackContextMenuForScreenshot(0))shot("home-polish-context-100.png",1168,688);else ++failures;
            editor.configureForScreenshot(0,1,false);editor.showHomeForScreenshot();
        }
        if(quick4 && polishAudit) {
            // Real click on Match and Polish, with occupied-rack rejection.
            const auto shot=[&](const char* file,int w,int h){const auto v=skellcore::ui::headless::capture(editor,w,h);return v.image.isValid()&&v.distinctColours>12&&skellcore::ui::headless::writePng(v.image,folder.getChildFile(file));};
            if(!editor.smartMatchForScreenshot(0)||!shot("match-select-100.png",1168,688)||!shot("match-select-70.png",818,482)){std::fprintf(stderr,"Match choose-style capture failed\n");++failures;}
            if(!editor.smartMatchForScreenshot(7)||!shot("polish-listening-100.png",1168,688)){std::fprintf(stderr,"Polish live entry failed\n");++failures;}
            if(!editor.smartMatchForScreenshot(8)||!shot("polish-occupied-100.png",1168,688)){std::fprintf(stderr,"Occupied rack protection failed\n");++failures;}
            processor.clearRackToEmpty();
            const skellpreset::liveMatch::PolishSettings settings{{.5f,.5f,0.f,1.f}};
            if(!processor.canPolishInput()||processor.applyMatchPolish(settings).failed()||processor.slotType(0)!=SkellPresetAudioProcessor::MatchPolishFX||processor.canPolishInput()||processor.getLatencySamples()!=0){std::fprintf(stderr,"Native Polish rack apply failed\n");++failures;}
            juce::MemoryBlock saved;processor.getStateInformation(saved);processor.clearRackToEmpty();processor.setStateInformation(saved.getData(),(int)saved.getSize());
            if(processor.slotType(0)!=SkellPresetAudioProcessor::MatchPolishFX||std::abs(processor.getSlotParam(0,3)-1.f)>.001f){std::fprintf(stderr,"Polish state recall failed\n");++failures;}
            for(double rate:{44100.,48000.,96000.,192000.}){
                processor.prepareToPlay(rate,256);
                juce::MidiBuffer midi;double lowDry=0,lowWet=0,highDry=0,highWet=0;size_t at=0;
                for(int block=0;block<(int)(rate*2/256);++block){juce::AudioBuffer<float> audio(2,256);for(int n=0;n<256;++n){const auto i=at+(size_t)n;const float x=.12f*std::sin(6.283185307179586*(i<rate?300.:7800.)*i/rate);audio.setSample(0,n,x);audio.setSample(1,n,x);if(i>rate*.25&&i<rate*.95)lowDry+=x*x;if(i>rate*1.25)highDry+=x*x;}processor.processBlock(audio,midi);for(int n=0;n<256;++n){const auto i=at+(size_t)n;const float x=audio.getSample(0,n);if(!std::isfinite(x)||std::abs(x)>1.f){++failures;break;}if(i>rate*.25&&i<rate*.95)lowWet+=x*x;if(i>rate*1.25)highWet+=x*x;}at+=256;}
                const double low=10*std::log10(lowWet/std::max(1.e-20,lowDry)),high=10*std::log10(highWet/std::max(1.e-20,highDry));
                std::fprintf(stderr,"Native Polish %.0f Hz vowel %.3f dB burst %.3f dB PDC %d\n",rate,low,high,processor.getLatencySamples());
                if(std::abs(low)>.25||high>-3.0||processor.getLatencySamples()!=0)++failures;
            }
            // Verify the optimizer's de-ess stage maps into the same rack effect.
            skellpreset::liveMatch::Profile profile;skellpreset::liveMatch::Analyzer analyzer;analyzer.prepare(48000.,true);
            for(int i=0;i<48000*6;++i){const float x=.12f*std::sin(6.283185307179586*220.*i/48000.);analyzer.push(&x,&x,1);}profile=analyzer.result();
            processor.clearRackToEmpty();skellpreset::liveMatch::Recipe recipe;recipe.selectiveDeess=.6f;
            if(processor.applyLiveMatch(profile,nullptr,&recipe).failed()||processor.slotType(2)!=SkellPresetAudioProcessor::MatchPolishFX||std::abs(processor.getSlotParam(2,3)-.6f)>.001f){std::fprintf(stderr,"Auto Mix selective rack mapping failed\n");++failures;}
            processor.clearRackToEmpty();juce::MemoryBlock oldEmpty;processor.getStateInformation(oldEmpty);
            recipe.leveler.wet=1.f;recipe.leveler.p=skellpreset::dsp::RecordingLeveler::controls(6.f,-2.f,65.f);
            if(processor.applyLiveMatch(profile,nullptr,&recipe).failed()||processor.slotType(3)!=SkellPresetAudioProcessor::LevelerFX||processor.getLatencySamples()!=0){std::fprintf(stderr,"Recording Leveler rack mapping failed\n");++failures;}
            juce::MemoryBlock levelState;processor.getStateInformation(levelState);processor.clearRackToEmpty();processor.setStateInformation(levelState.getData(),(int)levelState.getSize());
            if(processor.slotType(3)!=SkellPresetAudioProcessor::LevelerFX){std::fprintf(stderr,"Recording Leveler state recall failed\n");++failures;}
            if(auto legacy=juce::AudioProcessor::getXmlFromBinary(oldEmpty.getData(),(int)oldEmpty.getSize())){
                for(int i=legacy->getNumChildElements()-1;i>=0;--i){auto* child=legacy->getChildElement(i);if(child->getStringAttribute("id").endsWith("_fxExt15"))legacy->removeChildElement(child,true);}
                juce::MemoryBlock bytes;juce::AudioProcessor::copyXmlToBinary(*legacy,bytes);processor.setStateInformation(bytes.getData(),(int)bytes.getSize());
                if(processor.slotType(3)!=SkellPresetAudioProcessor::Empty){std::fprintf(stderr,"Legacy state retained Leveler\n");++failures;}
            }else ++failures;
            processor.clearRackToEmpty();processor.applyMatchPolish(settings);editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
            if(!shot("polish-effect-100.png",1168,688)||!shot("polish-effect-70.png",818,482))++failures;
        }
        if(quick4 && matchedPreset.isNotEmpty()) {
            if(processor.importPreset(juce::File(matchedPreset)).failed()||processor.slotType(0)!=SkellPresetAudioProcessor::NativeMatchedVocalFX)++failures;
            else {
                editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
                const auto frame=skellcore::ui::headless::capture(editor,1168,688);
                if(!frame.image.isValid()||!skellcore::ui::headless::writePng(frame.image,folder.getChildFile("sound-match-vocal-100.png")))++failures;
            }
        }
        if(quick4 && (extras||importedControlsOnly)) {
            if(!auditImportedControls(processor,editor,folder)){std::fprintf(stderr,"Imported controls/drop workflow audit failed\n");++failures;}
        }
        if(quick4 && extras) {
            // Inspect the real palette changes at each supported audit scale.
            for(int theme:{Theme::Crimson,Theme::Chrome})for(int scale:{70,100,125})for(int mode:{0,1}){
                editor.configureForScreenshot(theme,mode,false);
                const auto shot=skellcore::ui::headless::capture(editor,
                    juce::roundToInt(1168.f*scale/100.f),juce::roundToInt(688.f*scale/100.f));
                const auto name=juce::String(theme==Theme::Chrome?"chrome":"crimson")+
                    (mode==0?"-stage-":"-editor-")+juce::String(scale)+".png";
                if(!shot.image.isValid()||!skellcore::ui::headless::writePng(shot.image,folder.getChildFile(name)))++failures;
            }
            // Exercise the real picker callback: standalone Skellay starts with
            // the shared native engine, without requiring an imported FL file.
            processor.clearRackToEmpty();editor.configureForScreenshot(0,1,false);editor.selectRackSlotForScreenshot(0,0);
            std::vector<SkellModulePicker*> pickers;
            std::function<void(juce::Component&)> findPicker=[&](juce::Component& component){
                if(auto* picker=dynamic_cast<SkellModulePicker*>(&component))pickers.push_back(picker);
                for(int i=0;i<component.getNumChildComponents();++i)findPicker(*component.getChildComponent(i));
            };
            findPicker(editor);
            if(pickers.size()!=1)++failures;
            else{
                pickers.front()->chooseForTest(SkellPresetAudioProcessor::NativeDelay3FX);
                if(processor.slotType(0)!=SkellPresetAudioProcessor::NativeDelay3FX||!processor.nativeDelayReady(0))++failures;
                juce::Slider* send=nullptr;juce::Slider* time=nullptr;
                std::function<void(juce::Component&)> findControls=[&](juce::Component& component){
                    if(auto* slider=dynamic_cast<juce::Slider*>(&component)){
                        if(slider->getComponentID()=="native-delay-control-0")send=slider;
                        if(slider->getComponentID()=="native-delay-control-4")time=slider;
                    }
                    for(int i=0;i<component.getNumChildComponents();++i)findControls(*component.getChildComponent(i));
                };
                findControls(editor);
                if(!send||send->getTextFromValue(6000)!="100%"||std::abs(send->getValueFromText("50%")-3000.)>.001||
                   !time||time->isTextBoxEditable()||!time->getTextFromValue(192).contains("ms"))++failures;
                for(int scale:{70,100}){
                    const auto capture=skellcore::ui::headless::capture(editor,scale==70?818:1168,scale==70?482:688);
                    if(!capture.image.isValid()||!skellcore::ui::headless::writePng(capture.image,folder.getChildFile("skellay-"+juce::String(scale)+".png")))++failures;
                }
            }
            // Actual browser layouts from the production component, not a mockup.
            for(int page:{0,13,15,14,16,17,18,19}){
                editor.configureForScreenshot(0,1,true);
                if(!editor.configureBrowserForScreenshot(page,0,0,page!=19)){++failures;continue;}
                const auto shot=skellcore::ui::headless::capture(editor,1168,688);
                const char* name=page==0?"library-list-100.png":page==13?"library-showcase-100.png":page==15?"artist-library-real-100.png":page==16?"manage-library-100.png":page==17?"my-presets-100.png":page==18?"artist-default-cascade-100.png":page==19?"library-grid-view-100.png":"artist-showcase-qa-100.png";
                if(!shot.image.isValid()||!skellcore::ui::headless::writePng(shot.image,folder.getChildFile(name)))++failures;
            }
            for(int scene=0;scene<7;++scene){
                if(!editor.smartMatchForScreenshot(scene)){std::fprintf(stderr,"Live Match interaction %d failed\n",scene);++failures;}
                if(scene<3||(scene>=4&&scene<6)){const auto shot=skellcore::ui::headless::capture(editor,1168,688);const char* names[]{"match-style","match-insufficient","match-done","","match-listening-active","match-refine"};if(!shot.image.isValid()||!skellcore::ui::headless::writePng(shot.image,folder.getChildFile(juce::String(names[scene])+"-100.png")))++failures;const auto small=skellcore::ui::headless::capture(editor,818,482);if(!small.image.isValid()||!skellcore::ui::headless::writePng(small.image,folder.getChildFile(juce::String(names[scene])+"-70.png")))++failures;}
            }
            for(int scene=9;scene<=12;++scene){
                if(!editor.smartMatchForScreenshot(scene)){++failures;continue;}
                const char* names[]{"match-reading","match-refining","match-more","match-problem"};
                for(int scale:{70,100}){
                    const auto shot=skellcore::ui::headless::capture(editor,scale==70?818:1168,scale==70?482:688);
                    if(!shot.image.isValid()||!skellcore::ui::headless::writePng(shot.image,folder.getChildFile(juce::String(names[scene-9])+"-"+juce::String(scale)+".png")))++failures;
                }
            }
            // Two EXTRA real-editor scene PNGs. Quick4 remains four primary
            // screenshots and the contact sheet is unchanged.
            // Output-stage separation: capture the actual STEREO dial at both
            // audible extremes so widen/merge are verified in the real editor.
            struct SeparationShot {const char* file;int raw;};
            constexpr SeparationShot separationShots[]{
                {"obsidian-stereo-wide-100.png",-96},
                {"obsidian-stereo-mono-100.png",96}
            };
            for(const auto& shot:separationShots) {
                processor.loadFactoryPreset(0);
                // Drive the real host parameter exactly as automation would.
                if(auto* p=processor.state.getParameter("stereoSeparation"))
                    p->setValueNotifyingHost(p->convertTo0to1((float)shot.raw));
                editor.configureForScreenshot(0,0,false);
                const auto separation=skellcore::ui::headless::capture(editor,1168,688);
                if(!separation.image.isValid() || separation.distinctColours<12 ||
                   !skellcore::ui::headless::writePng(separation.image,
                       folder.getChildFile(shot.file))) {
                    std::fprintf(stderr,"Actual STEREO separation screenshot failed\n");
                    ++failures;
                }
            }
            processor.loadFactoryPreset(skellpreset::alchemist::factoryIndex);
            editor.configureForScreenshot(0,1,false);
            editor.showHomeForScreenshot();
            const auto home=skellcore::ui::headless::capture(editor,1168,688);
            if(!home.image.isValid() || home.distinctColours<12 ||
               !skellcore::ui::headless::writePng(
                   home.image,folder.getChildFile("obsidian-home-100.png"))) {
                std::fprintf(stderr,"Actual animated home screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(0);
            processor.setSlotType(0,SkellPresetAudioProcessor::StudioLimiterFX);
            processor.setSlotOn(0,true);
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(0,0);
            const auto limiter=skellcore::ui::headless::capture(editor,1168,688);
            if(!limiter.image.isValid() || limiter.distinctColours<12 ||
               !skellcore::ui::headless::writePng(
                   limiter.image,folder.getChildFile("obsidian-studio-limiter-100.png"))) {
                std::fprintf(stderr,"Actual Studio limiter editor screenshot failed\n");
                ++failures;
            }
            // User-requested native listening trials. These are screenshots
            // of REAL plugin factory states, not renders of protected audio.
            processor.loadFactoryPreset(skellpreset::deuce::factoryIndex);
            if(processor.activeSlotCount()!=12 ||
               processor.slotType(6)!=SkellPresetAudioProcessor::Compressor ||
               processor.slotType(7)!=SkellPresetAudioProcessor::DeEsser) {
                std::fprintf(stderr,"Deuce D/Max native 12-slot factory not loaded\n");
                ++failures;
            }
            editor.configureForScreenshot(0,0,false);
            const auto deuceSimple=skellcore::ui::headless::capture(editor,1168,688);
            if(!deuceSimple.image.isValid() || deuceSimple.distinctColours<12 ||
               !skellcore::ui::headless::writePng(deuceSimple.image,
                   folder.getChildFile("obsidian-deuce-dmax-native-simple-100.png"))) {
                std::fprintf(stderr,"Deuce D/Max native Simple screenshot failed\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(6,3);
            const auto deuceRack=skellcore::ui::headless::capture(editor,1168,688);
            if(!deuceRack.image.isValid() || deuceRack.distinctColours<12 ||
               !skellcore::ui::headless::writePng(deuceRack.image,
                   folder.getChildFile("obsidian-deuce-dmax-native-rack-100.png"))) {
                std::fprintf(stderr,"Deuce D/Max native rack screenshot failed\n");
                ++failures;
            }
            // Latest *approved listening winner* v2.5 is a separate native
            // 13-slot preview, not a 1:1 recreation of offline v2.3 DSP.
            processor.loadFactoryPreset(skellpreset::deuce_v25::factoryIndex);
            if(processor.activeSlotCount()!=13 ||
               processor.slotType(12)!=SkellPresetAudioProcessor::EightBandToneFX)
                ++failures;
            editor.configureForScreenshot(0,0,false);
            const auto v25Simple=skellcore::ui::headless::capture(editor,1168,688);
            if(!v25Simple.image.isValid() || v25Simple.distinctColours<12 ||
               !skellcore::ui::headless::writePng(v25Simple.image,
                   folder.getChildFile("obsidian-deuce-v25-native-simple-100.png"))) {
                std::fprintf(stderr,"Deuce v2.5 native Simple screenshot failed\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(12,6);
            const auto v25Rack=skellcore::ui::headless::capture(editor,1168,688);
            if(!v25Rack.image.isValid() || v25Rack.distinctColours<12 ||
               !skellcore::ui::headless::writePng(v25Rack.image,
                   folder.getChildFile("obsidian-deuce-v25-native-7khz-100.png"))) {
                std::fprintf(stderr,"Deuce v2.5 presence EQ screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(skellpreset::alchemist_trial::factoryIndex);
            if(processor.getSlotParam(6,12)<=.75f ||
               processor.slotType(6)!=SkellPresetAudioProcessor::AlchemistMatchFinishFX) {
                std::fprintf(stderr,"Alchemist refined opt-in factory not loaded\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(6,0);
            const auto refined=skellcore::ui::headless::capture(editor,1168,688);
            if(!refined.image.isValid() || refined.distinctColours<12 ||
               !skellcore::ui::headless::writePng(refined.image,
                   folder.getChildFile("obsidian-alchemist-refined-trial-100.png"))) {
                std::fprintf(stderr,"Alchemist refined factory screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(skellpreset::alchemist_lighter_dynamics_trial::factoryIndex);
            if(processor.slotType(2)!=skellpreset::alchemist_lighter_dynamics_trial::stages[2].module ||
               processor.slotType(3)!=skellpreset::alchemist_lighter_dynamics_trial::stages[3].module) {
                std::fprintf(stderr,"Alchemist lighter-dynamics factory did not load\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(2,0);
            const auto lighterDynamics=skellcore::ui::headless::capture(editor,1168,688);
            if(!lighterDynamics.image.isValid() || lighterDynamics.distinctColours<12 ||
               !skellcore::ui::headless::writePng(lighterDynamics.image,
                   folder.getChildFile("obsidian-alchemist-lighter-dynamics-100.png"))) {
                std::fprintf(stderr,"Alchemist lighter-dynamics factory screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(skellpreset::alchemist_fast_compressor_blend_trial::factoryIndex);
            if(processor.slotType(2)!=skellpreset::alchemist_fast_compressor_blend_trial::stages[2].module ||
               processor.slotType(3)!=skellpreset::alchemist_fast_compressor_blend_trial::stages[3].module) {
                std::fprintf(stderr,"Alchemist fast-compressor blend factory did not load\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(2,0);
            const auto fastBlend=skellcore::ui::headless::capture(editor,1168,688);
            if(!fastBlend.image.isValid() || fastBlend.distinctColours<12 ||
               !skellcore::ui::headless::writePng(fastBlend.image,
                   folder.getChildFile("obsidian-alchemist-fast-compressor-blend-100.png"))) {
                std::fprintf(stderr,"Alchemist fast-compressor blend screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(skellpreset::alchemist_smooth_compressor_blend_trial::factoryIndex);
            if(processor.slotType(2)!=skellpreset::alchemist_smooth_compressor_blend_trial::stages[2].module ||
               processor.slotType(3)!=skellpreset::alchemist_smooth_compressor_blend_trial::stages[3].module) {
                std::fprintf(stderr,"Alchemist smooth-compressor blend factory did not load\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(3,0);
            const auto smoothBlend=skellcore::ui::headless::capture(editor,1168,688);
            if(!smoothBlend.image.isValid() || smoothBlend.distinctColours<12 ||
               !skellcore::ui::headless::writePng(smoothBlend.image,
                   folder.getChildFile("obsidian-alchemist-smooth-compressor-blend-100.png"))) {
                std::fprintf(stderr,"Alchemist smooth-compressor blend screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(skellpreset::alchemist_serial_dynamics_trial::factoryIndex);
            if(processor.slotType(2)!=SkellPresetAudioProcessor::SerialDynamicsFX ||
               processor.slotType(5)!=SkellPresetAudioProcessor::AlchemistMatchFinishFX ||
               processor.slotType(6)!=SkellPresetAudioProcessor::Limiter) {
                std::fprintf(stderr,"Alchemist serial-dynamics trial factory did not load\n");
                ++failures;
            }
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(2,0);
            const auto serialDynamics=skellcore::ui::headless::capture(editor,1168,688);
            if(!serialDynamics.image.isValid() || serialDynamics.distinctColours<12 ||
               !skellcore::ui::headless::writePng(
                   serialDynamics.image,folder.getChildFile("obsidian-alchemist-serial-dynamics-100.png"))) {
                std::fprintf(stderr,"Alchemist serial-dynamics factory screenshot failed\n");
                ++failures;
            }
            processor.loadFactoryPreset(0);
            editor.configureForScreenshot(0,1,false);
            editor.selectRackSlotForScreenshot(0,0);
            // The rack menu was previously never photographed, so clipped
            // bottom actions could pass the full UI-scene audit unnoticed.
            if(!editor.openRackContextMenuForScreenshot(0)) {
                std::fprintf(stderr,"Real rack context menu out of bounds\n");
                ++failures;
            } else {
                const auto menu=skellcore::ui::headless::capture(editor,1168,688);
                if(!menu.image.isValid() || menu.distinctColours<12 ||
                   !skellcore::ui::headless::writePng(
                       menu.image,folder.getChildFile("obsidian-rack-context-menu-100.png"))) {
                    std::fprintf(stderr,"Real rack context menu screenshot failed\n");
                    ++failures;
                }
            }
            for(bool redoAvailable:{false,true}) {
                editor.configureForScreenshot(0,1,false);
                if(!editor.showHistoryForScreenshot(redoAvailable)){
                    std::fprintf(stderr,"History screenshot fixture failed\n");++failures;continue;
                }
                for(int width:{818,1168}) {
                    const auto shot=skellcore::ui::headless::capture(editor,width,width==818?482:688);
                    const auto file=juce::String("obsidian-history-")+(redoAvailable?"redo":"undo")+(width==818?"-70.png":"-100.png");
                    if(!shot.image.isValid() || shot.distinctColours<12 ||
                       !skellcore::ui::headless::writePng(shot.image,folder.getChildFile(file)))++failures;
                }
            }
        }
        editor.configureForScreenshot(0, 1, false);
        std::printf("Skell-Preset shared SkellCore renderer: %d scenes, %d failures\n",
                    report.captured, failures);
    }
    processor.releaseResources();
    return failures == 0 ? 0 : 1;
}

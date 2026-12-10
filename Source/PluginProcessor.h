#pragma once
#include "chain/NativeMatchedVocalRack.h"
#include <JuceHeader.h>
#include <SkellCore/Core.h>
#if SKELL_IR_REVERB_RESEARCH
#include <SkellCore/experimental/research/convolution/HybridRoom.h>
#endif
#include "chain/LimiterDSP.h"
#include <SkellCore/AdlibFX.h>
#include "chain/BasicDSP.h"
#include "chain/AuxLaneTiming.h"
#include "chain/LiveAudioScope.h"
#include "analysis/AsyncVocalAnalysis.h"
#include "chain/LiveSpectrum.h"
#include "chain/SlotVisualCapture.h"
#include "../SkellCore/include/SkellCore/PresentationMode.h"
#include "chain/ClipRecorder.h"
#include "chain/VocalEffects.h"
#include "chain/ModulationFX.h"
#include "chain/NativeFlangus.h"
#include "chain/FlPresetImport.h"
#include "chain/RecordingLeveler.h"
#include "chain/StudioChorusDSP.h"
#include "chain/StudioNativeDSP.h"
#include "chain/StudioDelayBank.h"
#include "chain/MixerStereoSeparation.h"
#include "chain/RackSoundControls.h"
#include "chain/PhaseRotation.h"
#include "chain/VocalFeelOptoDSP.h"
#include "chain/VocalFeelSuiteDSP.h"
#include "chain/WetDuckerDSP.h"
#include "chain/ImportedVocalFX.h"
#include "chain/AdvancedVocalDSP.h"
#include "chain/AlchemistMatchDSP.h"
#include "chain/LiveVocalMatch.h"
#include "chain/MatchPolishDSP.h"
#include "chain/MicModelDSP.h"
#include "chain/TubePreampCandidate.h"
#include "chain/SkelldizerDSP.h"
#include "chain/SpectralPitchFormant.h"
#include "chain/VoxRackFX.h"
#include "chain/FactoryPresets.h"
#include "chain/PresetPackage.h"
#include "chain/NativeDelaySerialization.h"
#include "chain/NativeFlSerialization.h"
#include "chain/FlCompressorDSP.h"
#include "host/HostedVST3.h"
#include "host/HostedNativeFL.h"
#include <array>
#include <atomic>
#include <cstdint>

class SkellPresetAudioProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener {
public:
    enum ModuleType { Empty, EQ, Compressor, Limiter, Gate, Saturator, Reverb, Delay, Exciter, AdlibThrow, AdlibDoubler, DeEsser, ExternalVST3, Radio, RetroCrush, Tremolo, StereoWidth, ThreeBandDynamics, VoxRackRoom, VoxRackSmoothComp, VocalChorusFX, VocalFlangerFX, RingModFX, VocalRiderFX, DuckingPingPongFX, VocalVibratoFX, EightBandToneFX, SerialDynamicsFX, DynamicHarshnessFX, AdaptiveNoiseFX, StudioPitchFormantFX, AlchemistMatchFinishFX, MicModelFX, SkelldizerFX, StudioEQFX, StudioLimiterFX, StudioCompressorFX, StudioFastDistFX, StudioDelayFX, AdlibChop, AdlibMotion, AdlibFilter, AdlibSaturate, VocalFeelOptoFX, VocalFeelSuiteFX, PhaseRotationFX, MatchPolishFX, NativeFlangusFX, LevelerFX, NativeChorusFX, NativeDelay2FX, NativeDelay3FX, NativeDelayBankFX, NativeCompressorFX, NativeLimiterFX, NativeMaximusFX, NativeSoundgoodizerFX, NativeReeverb2FX, OriginalFLFX, NativeMatchedVocalFX, NumberOfModules };
    static constexpr int slotCount=16;
    juce::String moduleDisplayName(int type) const;
    static bool supportsWetSidechain(int type) noexcept {
        return type==Reverb || type==VoxRackRoom || type==Delay ||
               type==StudioDelayFX || type==AdlibThrow ||
               type==DuckingPingPongFX || type==AdlibDoubler;
    }
    static bool supportsEffectSidechain(int type) noexcept {
        return type>Empty && type<NumberOfModules && type!=ExternalVST3 && type!=OriginalFLFX && type!=NativeMatchedVocalFX && type!=NativeCompressorFX && !skellpreset::nativeDelay::isType(type) && !skellpreset::nativeFl::isType(type);
    }
    static const char* sidechainEnableSuffix(int type) noexcept {
        return type==AdlibDoubler?"dubDuckOn":supportsWetSidechain(type)?"duckOn":"duckEffect";
    }
    static bool supportsParallelReturn(int type) noexcept {
        return type==Delay || type==VoxRackRoom || type==AdlibDoubler;
    }
    bool nativeFlReady(int slot) {return nativeFlEffects.ready(slot,slotType(slot));}
    std::vector<skellpreset::nativeFl::Control> nativeFlControls(int slot)const;
    juce::Result setNativeFlRecording(int slot,bool enabled);
    bool nativeFlRecording(int slot)const;
    juce::Result editNativeFlControl(int slot,int index,int value,const std::vector<std::uint8_t>& bank={});
    bool nativeDelayReady(int slot) const noexcept {return nativeDelays.ready(slot);}
    juce::String nativeDelayStateForUI(int slot) const;
    bool editNativeDelayControl(int slot,int index,int value);
    juce::Result insertSkellay(int physicalSlot);
    static constexpr int auxRackCount=skellpreset::dsp::expandedAuxCount;
    int auxLane(int slot) const noexcept;
    int auxKeyRack(int slot) const noexcept;
    void setAuxKeyRack(int slot,int lane);
    bool placeAuxRack(int lane,int beforePhysicalSlot);
    bool auxRackEnabled(int lane) const noexcept;
    bool auxRackTapMain(int lane) const noexcept;
    bool auxRackInlineReturn(int lane) const noexcept;
    void setAuxRackInlineReturn(int lane,bool inlineReturn);
    void setAuxRackTapMain(int lane,bool tapMain);
    void setAuxRackEnabled(int lane,bool enabled);
    bool assignAuxLane(int slot,int lane);
    static constexpr int defaultSlotCount=10;
    static constexpr int emptyRackProgramIndex=static_cast<int>(skellpreset::factoryPresets.size());
    static constexpr int customRackProgramIndex=emptyRackProgramIndex+1;
    SkellPresetAudioProcessor();
    ~SkellPresetAudioProcessor() override;
    void prepareToPlay(double sampleRate,int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override {return true;}
    const juce::String getName() const override {return "Skell-Preset";}
    bool acceptsMidi() const override {return false;}
    bool producesMidi() const override {return false;}
    bool isMidiEffect() const override {return false;}
    double getTailLengthSeconds() const override {return 8.0;}
    int getNumPrograms() override {return customRackProgramIndex+1;}
    int getCurrentProgram() override {
        if(selectedProgram>=0)return selectedProgram;
        return selectedProgram==-2 && emptyRackIdentity.load(std::memory_order_acquire)
            ? emptyRackProgramIndex : customRackProgramIndex;
    }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState state;
    void loadFactoryPreset(int index);
    void clearRackToEmpty();
    bool startLiveMatch() noexcept {return liveMatchCapture.start();}
    bool copyLiveMatchAudio(skellpreset::liveMatch::Audio& audio) const {return liveMatchCapture.copyCompleted(audio);}
    void cancelLiveMatch() noexcept {liveMatchCapture.cancel();}
    bool readLiveMatch(skellpreset::liveMatch::Profile& profile,bool& done) const noexcept {return liveMatchCapture.read(profile,done);}
    bool canPolishInput() const noexcept;
    juce::Result applyMatchPolish(const skellpreset::liveMatch::PolishSettings&);
    juce::Result applyLiveMatch(const skellpreset::liveMatch::Profile& dry,const skellpreset::liveMatch::Profile* reference=nullptr,const skellpreset::liveMatch::Recipe* optimized=nullptr);
    // Original opt-in chain templates, not new host program IDs.
    juce::Result loadVocalStarter(int profile,int variant=0);
    // Message-thread only, validated native .skellpreset ZIP packages.
    juce::Result exportPreset(const juce::File& file) const;
    bool hasOriginalFlMixer() const;
    juce::Result exportOriginalFlMixer(const juce::File& file) const;
    // Snapshot of the live chain. Runs on the message thread so the ZIP
    // writer can compress the result later on a background thread without
    // ever touching APVTS or host parameter state off the message thread.
    juce::Result makePresetDocument(skellpreset::package::Document&) const;
    using PresetCaptureTicket=skellpreset::host::HostedNativeFL::CaptureTicket;
    juce::Result beginPresetStateCapture(const skellpreset::package::Document&,PresetCaptureTicket&);
    juce::Result pollPresetStateCapture(const PresetCaptureTicket&,skellpreset::package::Document&,bool& ready);
    juce::Result importPreset(const juce::File& file);
    // Message-thread only: replace one effect or create a new standalone rack.
    juce::Result importFlEffect(int physicalSlot,const skellpreset::flimport::Settings&,bool replace=false);
    juce::Result importFlStandalone(const skellpreset::flimport::Settings&,const juce::String& name);
    juce::Result importFlRack(const skellpreset::flimport::RackPlan&,const juce::String& name);
    void reorderSlot(int from,int to);
    // Remove an extra rack row without renumbering any APVTS slot identity.
    // The first ten physical rack positions remain for legacy-state safety.
    bool removeRackSlot(int visualPosition);
    // Message-thread operation: expands the real processing rack, not just a placeholder.
    // Returns the new physical slot ID, or -1 when all sixteen slots are visible.
    int appendRackSlot();
    int activeSlotCount() const noexcept {return activeSlots.load(std::memory_order_acquire);}
    int slotIdAt(int position) const noexcept {return (int)((packedOrder.load(std::memory_order_acquire) >> (4*juce::jlimit(0,slotCount-1,position)))&0x0fU);}
    juce::String presetName() const {
        if(selectedProgram>=0 && selectedProgram<(int)skellpreset::factoryPresets.size()) {
            const juce::String factoryName(skellpreset::factoryPresets[(size_t)selectedProgram].name);
            if(factoryName=="Alchemist (Native Preview)")return "Alchemist";
            if(factoryName=="Deuce v2.5 (Native Trial)")return "Deuce";
        }
        return selectedProgram==-2 && !emptyRackIdentity.load(std::memory_order_acquire)
            ? juce::String("Custom Rack") : name;
    }
    // Negative identities are not factory presets; the host program index is
    // mapped separately to Empty Rack or Custom Rack without shifting factories.
    int loadedFactoryPresetIndex() const noexcept {return selectedProgram>=0?selectedProgram:-1;}
    juce::String moduleName(int type) const;
    void setSlotType(int slot,int type);
    // Decodes the backward-compatible legacy type + optional extended effect.
    int slotType(int slot) const noexcept;
    // Message-thread query: which loaded effects a Simple macro actually
    // modulates. Tone drives EQ gain, Punch compressor threshold, Space
    // reverb/delay wet, Grit saturator/limiter drive. A macro with no target
    // must be presented as inactive rather than as a working control.
    juce::StringArray macroTargets(int macroIndex) const;
    bool macroHasTarget(int macroIndex) const {return !macroTargets(macroIndex).isEmpty();}
    bool usesPreciseFlangus(int slot) const noexcept;
    float getSlotParam(int slot,int param) const noexcept;
    void setSlotParam(int slot,int param,float normalised);
    void setSlotOn(int slot,bool on);
    juce::Result loadHostedVST3(int slot,const juce::File& path,const juce::String& identifier={},
                                const juce::PluginDescription* scanned=nullptr);
    juce::Result importHostedFlVst3(int slot,const skellpreset::flimport::Record& record);
    juce::Result importHostedPreset(int slot,const juce::MemoryBlock&,bool preserveClass=false,const juce::String& bundleHint={},const juce::String& labelHint={});
    juce::Result importOriginalFlPreset(int slot,const juce::File&);
    juce::Result importPresetFile(const juce::File&,int targetSlot);
    juce::Result useImportedOriginalFL(int slot);
    bool hasNativeFLEquivalent(int slot)const;
    juce::Result beginUseNativeFL(int slot,skellpreset::host::HostedNativeFL::CaptureTicket&);
    juce::Result pollUseNativeFL(int slot,const skellpreset::host::HostedNativeFL::CaptureTicket&,bool& ready);
    void closeHostedVST3Editor(int slot);
    void openHostedVST3Editor(int slot);
    void closeHostedVST3Editors();
    juce::String hostedVST3Name(int slot) const {
        const auto displayName=hosted.getName(slot);
        const auto saved=state.state.getProperty("hostLabel"+juce::String(slot+1)).toString();
        return displayName.isNotEmpty()?displayName:saved.isNotEmpty()?saved:state.state.getProperty("hostBundle"+juce::String(slot+1)).toString().dropLastCharacters(5);
    }
    bool missingHostedVST3(int slot)const{return slotType(slot)==ExternalVST3&&!hasHostedVST3(slot)&&state.state.hasProperty("hostPreset"+juce::String(slot+1));}
    bool hasHostedVST3(int slot) const noexcept {return hosted.get(slot)!=nullptr;}
    // Message-thread-only borrowed pointer for optional inline JUCE editor.
    // The message-thread host retires old instances only after editors close.
    juce::AudioPluginInstance* hostedVST3InstanceForUI(int slot) const noexcept {
        return hosted.get(slot);
    }
    int hostedVST3LatencySamples(int slot) const noexcept {return hosted.getLatency(slot);}
    juce::String hostedVST3AudioStatus(int slot) const {
        if(!hosted.get(slot)&&state.state.getProperty("hostBundle"+juce::String(slot+1)).toString().isNotEmpty())
            return "Saved VST3 is unavailable. Choose its installed bundle to restore the retained settings.";
        return hosted.latencySupported(slot)?juce::String{}:juce::String("Hosted latency exceeds the rack budget. Dry fallback; choose a lower-latency mode.");
    }
    juce::Result loadOriginalFL(int slot,const skellpreset::nativecatalog::Effect& effect,const juce::String& payload={});
    std::function<void()> beforeOriginalCommit,afterOriginalCommit;
    juce::String originalFLStatus(int slot){return originalFL.status(slot);}
    void openOriginalFLEditor(int slot){originalFL.openEditor(slot);}
    std::unique_ptr<juce::Component> createOriginalFLEditorView(int slot){return originalFL.createEditorView(slot);}
    void refreshHostedLatency();
    double preparedAudioRate() const noexcept {
        return displayedRate.load(std::memory_order_acquire);
    }
    template<std::size_t N> void getLiveWaveform(std::array<float,N>& samples) const noexcept {
        liveScope.snapshot(samples);
    }
    // Audio producer progress is lock-free; the editor can avoid repainting
    // an unchanged waveform while FL Studio's transport is idle.
    unsigned liveScopeSampleCount() const noexcept {return liveScope.samplesCaptured();}
    // The full-rate spectrum is UI telemetry, not part of the audio path.
    // The editor lifetime controls demand; the callback owns capture/reset.
    void setLiveSpectrumConsumer(bool enabled) noexcept {
        liveSpectrumRequested.store(enabled,std::memory_order_release);
    }
    std::uint64_t liveSpectrumFramesCaptured() const noexcept {return liveSpectrumOutput.samplesCaptured();}
    void getLiveSpectrumInput(
        std::array<float,skellpreset::visual::LiveSpectrumCapture::capacity>& samples) const noexcept {
        liveSpectrumInput.snapshot(samples);
    }
    void getLiveSpectrumOutput(
        std::array<float,skellpreset::visual::LiveSpectrumCapture::capacity>& samples) const noexcept {
        liveSpectrumOutput.snapshot(samples);
    }
    // UI-triggered WAV capture of the processed host channel; never opens a
    // microphone independently or overwrites DAW input/recording settings.
    juce::Result startCapture(const juce::File& path);
    juce::Result stopCapture();
    bool isCapturing() const noexcept {return capture.isRecording();}
    double capturedSeconds() const noexcept {return capture.secondsWritten();}
    std::uint64_t droppedCaptureSamples() const noexcept {return capture.droppedFrames();}
    // Opt-in measurement only; no recording, audio modification or added PDC.
    void requestVoiceAnalysis() noexcept {voiceInput.request();voiceTail.request();}
    void stopVoiceAnalysis() noexcept {voiceInput.stop();voiceTail.stop();}
    skellcore::intelligence::VocalMetrics voiceInputMetrics() const noexcept {return voiceInput.snapshot();}
    skellcore::intelligence::VocalMetrics voiceTailMetrics() const noexcept {return voiceTail.snapshot();}
    float getInputPeak() const noexcept {return inputPeak.load();}
    float getOutputPeak() const noexcept {return outputPeak.load();}
    float getSlotPeak(int slot) const noexcept {return slotPeaks[(size_t)juce::jlimit(0,slotCount-1,slot)].load();}
    // Diagnostic scope history is collected only for the currently requested
    // visual slot; use getSlotVisual for generation-checked current frames.
    template<size_t N> void getSlotScope(int slot,std::array<float,N>& input,std::array<float,N>& output) const noexcept {
        const auto i=(size_t)juce::jlimit(0,slotCount-1,slot);
        slotInputScope[i].snapshot(input);slotOutputScope[i].snapshot(output);
    }
    using Presentation=skellcore::ui::Presentation;
    Presentation presentation() const noexcept {return effectPresentation.load(std::memory_order_relaxed);}
    void setPresentation(Presentation value) noexcept {effectPresentation.store(value,std::memory_order_relaxed);}
    void requestSlotVisual(int slot) noexcept {slotVisual.request(slot);}
    bool getSlotVisual(int slot,skellpreset::visual::SlotVisualCapture::Frame& frame) const noexcept {
        return slotVisual.read(slot,frame);
    }
    float getSlotDuckReductionDb(int slot) const noexcept {
        return slotDuckReductionDb[(size_t)juce::jlimit(0,slotCount-1,slot)].load(std::memory_order_relaxed);
    }
    float getSlotEqReductionDb(int slot,int band) const noexcept {
        return slot>=0&&slot<slotCount&&band>=0&&band<8?slotEqReductionDb[(size_t)slot][(size_t)band].load(std::memory_order_relaxed):0.f;
    }
    float getSlotGainReductionDb(int slot) const noexcept {
        return slotGainReductionDb[(size_t)juce::jlimit(0,slotCount-1,slot)].load(std::memory_order_relaxed);
    }
    float getSlotDeessReductionDb(int slot) const noexcept {
        return slotDeessReductionDb[(size_t)juce::jlimit(0,slotCount-1,slot)].load(std::memory_order_relaxed);
    }
    float getSuiteReturnRms(int slot,int chain) const noexcept {
        return suiteReturnRms[(size_t)juce::jlimit(0,slotCount-1,slot)]
                             [(size_t)juce::jlimit(0,4,chain)].load(std::memory_order_relaxed);
    }
private:
    friend class PresetBrowser;
    juce::Result applyValidatedPresetDocument(const skellpreset::package::Document& doc);
    struct EngineSlot {
        skellpreset::dsp::SmoothedBiquad peak, highpass;
        skellpreset::dsp::PhaseRotation phaseRotation;
        skellpreset::dsp::Compressor comp;
        skellpreset::dsp::Gate gate;
        skellpreset::dsp::SplitDeEsser deesser;
        skellpreset::liveMatch::PolishDSP polish;
        skellpreset::dsp::BroadcastRadio radio;
        skellpreset::dsp::RetroCrusher crusher;
        skellpreset::dsp::VocalTremolo tremolo;
        skellpreset::dsp::VocalWidth width;
        skellpreset::dsp::ThreeBandDynamics threeBand;
#if SKELL_IR_REVERB_RESEARCH
        skellcore::experimental::convolution::HybridVocalRoom voxRoom;
#else
        skellpreset::dsp::VoxRackRoom voxRoom;
#endif
        skellpreset::dsp::VoxRackSmoothCompressor voxComp;
        skellpreset::studio::Chorus chorus;
        skellpreset::studio::ParametricEQ studioEq;
        skellpreset::studio::Compressor studioComp,studioLimiterComp;
        skellpreset::dsp::FlCompressor flComp;
        skellpreset::dsp::StereoSampleDelay flCompDry;
        skellpreset::studio::Gate studioGate;
        skellpreset::studio::FastDist studioDist;
        skellpreset::dsp::VocalFlanger flanger;
        skellpreset::dsp::NativeFlangus nativeFlangus;
        skellpreset::dsp::RecordingLeveler leveler;
        skellpreset::dsp::VocalRingMod ring;
        skellcore::adlibfx::Processor adlibFx;
        skellpreset::dsp::VocalRider rider;
        skellpreset::dsp::DuckingPingPongDelay duckingDelay;
        skellpreset::dsp::VocalVibrato vibrato;
        skellpreset::dsp::EightBandTone eightBand;
        skellpreset::dsp::SerialVocalDynamics serialDynamics;
        skellpreset::dsp::AlchemistMatchFinish matchFinish;
        skellpreset::dsp::MicModelTone micModel;
        skellpreset::dsp::Skelldizer skelldizer;
        skellpreset::dsp::DynamicHarshness harshness;
        skellpreset::dsp::AdaptiveNoiseControl noiseControl;
        skellpreset::dsp::SpectralPitchFormant studioPitch;
        skellpreset::dsp::StereoSampleDelay pitchDry;
        skellpreset::dsp::Delay delay;
        skellpreset::studio::StereoDelay* studioDelay=nullptr; // borrowed from processor bank
        skellpreset::dsp::VocalFeelOpto vocalFeel;
        skellpreset::dsp::VocalFeelSuite vocalSuite;
        skellpreset::dsp::VoiceWetDucker voiceDuck;
        skellpreset::dsp::AdlibDoubler doubler;
        skellpreset::dsp::StereoSampleDelay limiterDry,hostDry;
        skellpreset::dsp::CompatibleLimiter limiter;
        skellcore::PhraseTracker phrase;
        std::array<std::vector<float>,2> throwHistory;
        size_t throwWrite=0,throwRead=0;
        int throwRemaining=0;
        bool phrasePreviouslyActive=false,manualPreviouslyActive=false;
        float throwFilterL=0,throwFilterR=0,throwFilterPole=.6f;
        void processThrow(float l,float r,float& outL,float& outR,float amount,float feedback,float tone,float trigger,double sampleRate) noexcept;
#if SKELL_IR_REVERB_RESEARCH
        std::array<skellcore::experimental::convolution::HybridRoom,1> reverb;
#else
        std::array<skellcore::FDNReverb,1> reverb;
#endif
        void prepare(double sampleRate);
    };
    skellpreset::studio::StudioDelayBank<slotCount> studioDelayBank;
    std::array<EngineSlot,slotCount> engines;
    skellpreset::nativeDelay::Rack nativeDelays;
    skellpreset::nativeFl::Rack nativeFlEffects;
    skellpreset::nativeMatch::Rack nativeMatchEffects;
    std::atomic<bool> pendingNativeMatchRestore{false};
    bool restoreNativeMatch();
    std::atomic<bool> pendingNativeFlRestore{false};
    bool restoreNativeFl();
    std::atomic<bool> pendingNativeDelayRestore{false};
    bool restoreNativeDelays();
    skellpreset::host::HostedVST3 hosted;
    skellpreset::host::HostedNativeFL originalFL;
    std::atomic<bool> originalRestore{false},hostTransportPlaying{false};
    std::array<std::atomic<bool>,16> originalSelections;
    std::array<juce::String,16> originalSelectionStamps;
    std::array<bool,16> originalSelectionPower{};
    juce::String originalSelectionStamp(int slot)const;
    // Destroy floating native editors before their hosted processors.
    std::array<std::unique_ptr<juce::DialogWindow>,slotCount> hostedEditorWindows;
    juce::AudioBuffer<float> rackWork,hostWork,dryWork,sidechainWork,rawDetectorWork,parallelWork;
    std::array<juce::AudioBuffer<float>,auxRackCount> auxWork;
    std::array<skellpreset::dsp::StereoSampleDelay,auxRackCount+1> lanePdc;
    std::array<bool,auxRackCount+1> laneHistoryUsed{};
    std::array<skellpreset::dsp::StereoSampleDelay,auxRackCount> inlineMainPdc;
    std::array<skellpreset::dsp::RackKeyHistory,auxRackCount> auxKeyHistory;
    std::array<bool,auxRackCount> inlineHistoryUsed{};
    skellpreset::dsp::RoutingTransition<slotCount> routingTransition;
    std::array<juce::SmoothedValue<float>,auxRackCount> auxSendSmooth,auxReturnSmooth;
    std::array<std::atomic<float>*,auxRackCount> rawAuxEnabled{},rawAuxSend{},rawAuxReturn{},rawAuxTapMain{},rawAuxInlineReturn{};
    int hostChunkCapacity=512;
    struct Controls {
        int type=0;bool on=false;float wet=1;float eqLowCut=0,eqHighCut=0;
        bool duckOn=false,rightFirst=false,parallelReturn=false,duckExternal=false;
        int duckSource=0,lane=0,duckRack=0;
        float duckDepth=.65f,duckThreshold=-32.f,duckRelease=320.f,
              duckAttack=12.f;
        float limitAttack=0.f,limitRelease=70.f;
        std::array<float,16> p{};std::array<float,8> q{};
        std::array<int,8> studioEqKinds{{3,0,0,0,0,0,4,0}};
        std::array<bool,8> studioEqEnabled{{true,true,true,true,true,true,true,false}};
        std::array<float,8> studioEqDynamic{};
    std::array<float,8> studioEqThreshold{{-24.f,-24.f,-24.f,-24.f,-24.f,-24.f,-24.f,-24.f}};
    std::array<float,8> studioEqAttack{{12.f,12.f,12.f,12.f,12.f,12.f,12.f,12.f}};
    std::array<float,8> studioEqRelease{{110.f,110.f,110.f,110.f,110.f,110.f,110.f,110.f}};
    std::array<float,8> studioEqSlope{{0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f}};
        std::array<float,8> studioEqExtraShape{};
    };
    std::array<Controls,slotCount> controlCache;
    std::atomic<std::uint64_t> packedOrder{0};
    std::atomic<int> activeSlots{defaultSlotCount};
    struct RawSlot {
        std::atomic<float>* type=nullptr;std::atomic<float>* extension=nullptr;
        std::atomic<float>* nativeDelayType=nullptr,*nativeComp=nullptr,*nativeFlEffect=nullptr,*originalFl=nullptr,*matchedVocal=nullptr;
        std::array<std::atomic<float>*,6> nativeCompRaw{};
        std::atomic<float>* extension2=nullptr;
        std::atomic<float>* extension3=nullptr;
        std::atomic<float>* extension4=nullptr;
        std::atomic<float>* extension5=nullptr;
        std::atomic<float>* extension6=nullptr;
        std::atomic<float>* extension7=nullptr;
        std::atomic<float>* extension8=nullptr;
        std::atomic<float>* extension9=nullptr;
        std::atomic<float>* extension10=nullptr;
        std::atomic<float>* extension11=nullptr;
        std::atomic<float>* extension12=nullptr;
        std::atomic<float>* extension13=nullptr;
        std::atomic<float>* extension14=nullptr;
        std::atomic<float>* extension15=nullptr;
        std::atomic<float>* extension16=nullptr;
        std::atomic<float>* on=nullptr;
        std::atomic<float>* auxLane=nullptr,*auxLaneExtra=nullptr;
        std::atomic<float>* wet=nullptr;
        std::atomic<float>* eqLowCut=nullptr,*eqHighCut=nullptr;
        std::atomic<float>* eqOutputDb=nullptr;
        std::atomic<float>* duckOn=nullptr,*duckDepth=nullptr;
        std::atomic<float>* rightFirst=nullptr,*dubDuckOn=nullptr,*duckSource=nullptr,*parallelReturn=nullptr,*duckExternal=nullptr,*duckEffect=nullptr,*duckRack=nullptr,*duckRackExtra=nullptr;
        std::atomic<float>* duckThreshold=nullptr,*duckRelease=nullptr,
                          *duckAttack=nullptr;
        std::atomic<float>* limitAttack=nullptr,*limitRelease=nullptr;
        std::array<std::atomic<float>*,16> p{};
        std::array<std::atomic<float>*,12> chorusRaw{};
        std::atomic<float>* flangusPrecise=nullptr;
        std::array<std::atomic<float>*,8> flangusRaw{};
        std::array<std::atomic<float>*,8> q{};
        std::array<std::atomic<float>*,8> studioEqKind{};
        std::array<std::atomic<float>*,8> studioEqOn{},studioEqDynamic{},studioEqThreshold{},studioEqAttack{},studioEqRelease{},studioEqSlope{},studioEqExtraShape{};
    };
    struct RawMic {
        std::atomic<float>* on=nullptr;
        std::atomic<float>* input=nullptr;
        std::atomic<float>* target=nullptr;
        std::atomic<float>* amount=nullptr;
        std::atomic<float>* trim=nullptr;
        std::atomic<float>* gateOn=nullptr;
        std::atomic<float>* gateThreshold=nullptr;
        std::atomic<float>* gateRelease=nullptr;
        std::atomic<float>* gateHold=nullptr;
        std::atomic<float>* gateAttack=nullptr,*gateHysteresis=nullptr,*gateDepth=nullptr;
        std::atomic<float>* tubeOn=nullptr,*tubeGain=nullptr,*tubeDrive=nullptr,*tubeAir=nullptr,*tubeTrim=nullptr;
    } rawMic;
    skellpreset::research::MicTubeStage micTube;
    skellpreset::dsp::MicModelTone micFrontEnd;
    skellpreset::dsp::Gate micInputGate;
    juce::SmoothedValue<float,juce::ValueSmoothingTypes::Linear> micFrontWet,micGateWet;
    struct RawGlobal {
        std::atomic<float>* mode=nullptr;std::atomic<float>* input=nullptr;
        std::atomic<float>* mix=nullptr;std::atomic<float>* output=nullptr;
        std::atomic<float>* gate=nullptr;std::atomic<float>* threshold=nullptr;
        std::atomic<float>* delta=nullptr;
        // Native Stereo Enhancer separation of the final output stage.
        std::atomic<float>* stereoSeparation=nullptr;
        std::array<std::atomic<float>*,4> macros{};
        std::array<std::atomic<float>*,4> rackSound{};
    } rawGlobal;
    std::array<RawSlot,slotCount> rawSlots;
    std::array<skellpreset::visual::LiveAudioScope,slotCount> slotInputScope,slotOutputScope;
    skellpreset::visual::SlotVisualCapture slotVisual;
    std::array<float,skellpreset::visual::SlotVisualCapture::maxBlock> visualDynamics{},visualWetL{},visualWetR{};
    std::atomic<Presentation> effectPresentation{Presentation::Clean};
    std::array<std::atomic<float>,slotCount> slotPeaks;
    std::array<std::atomic<float>,slotCount> slotGainReductionDb,slotDuckReductionDb;
    std::array<std::atomic<float>,slotCount> slotDeessReductionDb;
    std::array<std::array<std::atomic<float>,8>,slotCount> slotEqReductionDb{};
    std::array<std::array<std::atomic<float>,5>,slotCount> suiteReturnRms;
    std::atomic<float> inputPeak{0},outputPeak{0};
    skellpreset::visual::LiveAudioScope liveScope;
    skellpreset::visual::LiveSpectrumCapture liveSpectrumInput,liveSpectrumOutput;
    std::atomic<bool> liveSpectrumRequested{false};
    bool liveSpectrumActive=false; // audio-thread only (prepare when stopped)
    skellpreset::analysis::AsyncVocalAnalysis voiceInput,voiceTail;
    skellpreset::capture::ClipRecorder capture;
    skellpreset::liveMatch::Capture liveMatchCapture;
    double rate=48000;
    std::atomic<double> displayedRate{48000.}; // message-thread PDC readout
    int selectedProgram=-2; // -2 empty rack, -1 imported/edited custom chain, >=0 factory
    std::atomic<bool> emptyRackIdentity{true};
    std::atomic<bool> suppressProgramIdentityUpdates{false};
    juce::StringArray programIdentityListenerIds;
    juce::String name="Empty Rack";
    skellpreset::dsp::StereoSampleDelay dryPdc,parallelPdc;
    bool parallelHistoryUsed=false; // audio-thread-only after prepare; never skip a previously used return
    skellpreset::dsp::RackKeyHistory preMicHistory,postMicHistory,externalKeyHistory;
    // Native Stereo Enhancer separation matrix on the final output stage.
    // Owned here (not per slot) so it applies after the whole vocal chain,
    // including stereo modulation, delay and reverb, exactly once.
    skellpreset::dsp::MixerStereoSeparation stereoSeparation;
    skellpreset::dsp::RackSoundControls rackSound;
    std::atomic<int> limiterLookahead{0};
    int currentReportedLatency=0;
    int hostingLatencyBudget();
    void updateHostLatency();
    void handleAsyncUpdate() override;
    void timerCallback() override;
    juce::SmoothedValue<float,juce::ValueSmoothingTypes::Linear> inputSmooth,outputSmooth,mixSmooth,bypassSmooth;
    // Continuous per-slot wet/bypass fades; all memory is owned by processor.
    std::array<juce::SmoothedValue<float,juce::ValueSmoothingTypes::Linear>,slotCount> slotWetSmooth;
    void setReal(const juce::String& id,float value);
    void addProgramIdentityListeners();
    void removeProgramIdentityListeners() noexcept;
    void parameterChanged(const juce::String&,float) override;
    float value(const juce::String& id) const noexcept;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SkellPresetAudioProcessor)
};

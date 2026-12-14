#pragma once
#include <JuceHeader.h>
#include <array>

namespace skellpreset::package {
constexpr int schemaVersion = 2;
constexpr int resourceSchemaVersion = 3;
constexpr juce::int64 maxArchiveBytes = 52ll * 1024 * 1024;
constexpr int legacySlotCount = 10;
constexpr int slotCount = 16;
constexpr int parameterCount = 16;

struct Slot {
    int slotId = 0;
    int type = 0;
    bool enabled = false;
    float wet = 1.0f;
    float eqOutputDb=0.f;
    juce::String originalFLId,originalFLInstall,originalFLState;
    juce::String importedFLName,importedFLState; // bounded original source for mapped native effects
    juce::String nativeFlState; // original state plus selected Soundgoodizer bank
    juce::String nativeMatchState; // bounded data-only shared vocal chain recipe
    juce::String nativeDelayState; // bounded opaque native FL delay bytes; model is slot type
    juce::String hostBundle,hostClass,hostState; // basename, portable class key, standard VST3 preset
    juce::String hostLabel; // readable identity retained when the VST3 is unavailable
    bool flangusPrecise=false; // Optional v2; missing preserves legacy p automation.
    // A blank native package must agree with APVTS' 50% parameter defaults.
    // Otherwise importing a programmatically-created empty rack leaves new
    // effects at their minimum values instead of their neutral positions.
    std::array<float, parameterCount> params = [] {
        std::array<float, parameterCount> values {};
        values.fill(.5f);
        return values;
    }();
    // Optional v2 extension, ignored by older readers. Preserves all eight
    // parametric-EQ bandwidths when saving and reloading native rack presets.
    std::array<float,8> eqQ {{.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f}};
    // Optional Studio EQ shape/active state. Readers of older archives
    // retain original 7-band defaults; eighth band starts switched off.
    std::array<int,8> studioEqKind {{3,0,0,0,0,0,4,0}};
    std::array<bool,8> studioEqOn {{true,true,true,true,true,true,true,false}};
    std::array<float,8> studioEqDynamic{};
    std::array<float,8> studioEqThreshold{{-24.f,-24.f,-24.f,-24.f,-24.f,-24.f,-24.f,-24.f}};
    std::array<float,8> studioEqAttack{{12.f,12.f,12.f,12.f,12.f,12.f,12.f,12.f}};
    std::array<float,8> studioEqRelease{{110.f,110.f,110.f,110.f,110.f,110.f,110.f,110.f}};
    std::array<float,8> studioEqSlope{{0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f}};
    std::array<float,8> studioEqExtraShape{};
    // Optional v2 fields; absent in old presets, so both filters are flat.
    float eqLowCut=0.f,eqHighCut=0.f;
    // Native v2 optional extension, default OFF on original archives.
    bool duckOn=false;
    bool rightFirst=false,dubDuckOn=false; // optional v2, legacy off
    int duckSource=0,auxLane=0,duckRack=0;
    bool parallelReturn=false,duckExternal=false,duckEffect=false;
    float duckDepth=.65f,duckThreshold=-32.f,duckRelease=320.f,
          duckAttack=12.f;
    float limitAttack=0.f,limitRelease=70.f;
};

struct Document {
    juce::String name = "Custom";
    juce::String author = "Skell Audio";
    juce::String bank = "My Presets";
    juce::String originalFlMixer; // optional inert, byte-exact source archive
    int mode = 1;
    int activeSlotCount = legacySlotCount;
    float inputDb = 0, mix = 1, outputDb = 0;
    // Optional schema-v2 fields. Older ZIPs remain neutral/off on import.
    bool micPreOn = false;
    int micPreInput = 0, micPreTarget = 0;
    float micPreAmount = 1.f, micPreTrim = .5f;
    // Optional v2 extension; absence means the original input gate stays OFF.
    // Keep old .skellpreset packages readable and allow new gate state recall.
    bool micGateOn = false;
    float micGateThreshold = -45.f, micGateRelease = 160.f, micGateHold = 55.f;
    float micGateAttackMs=4.f,micGateHysteresisDb=3.f,micGateDepth=1.f;
    // Optional v2 extension: native output-stage stereo separation, raw
    // -96..+96 (negative widens, positive merges, 0 neutral). Absent in older
    // packages, so every existing preset loads at verified neutral.
    int stereoSeparation = 0;
    std::array<bool,6> auxEnabled{},auxTapMain{},auxInlineReturn{};
    std::array<float,6> auxSend{{1.f,1.f,1.f,1.f,1.f,1.f}},auxReturn{{.35f,.35f,.35f,.35f,.35f,.35f}};
    // Independent optional MIC preamp; legacy archives remain neutral/off.
    bool micTubeOn=false;
    float micTubeGain=0.f,micTubeDrive=0.f,micTubeAir=0.f,micTubeTrim=0.f;
    std::array<float, 8> macros {{.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f}};
    std::array<float,4> rackSound{}; // optional centered post-rack controls
    std::array<Slot, slotCount> slots = [] {
        std::array<Slot, slotCount> result {};
        for (int i = 0; i < slotCount; ++i)
            result[static_cast<size_t>(i)].slotId = i;
        return result;
    }();
};

// Runs on the message thread only. ZIP reading has strict size and entry limits,
// rejects symlinks and unsupported members, and NEVER extracts archive paths.
juce::Result write(const juce::File& target, const Document& document);
juce::Result read(const juce::File& source, Document& result);
juce::Result readMemory(const juce::MemoryBlock& source, Document& result);
} // namespace skellpreset::package

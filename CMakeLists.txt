cmake_minimum_required(VERSION 3.22)
project(SkellPreset VERSION 0.7.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SKELL_IR_REVERB_RESEARCH "Opt in to experimental shared hybrid room (different sound)" OFF)
option(SKELL_PRESET_PORTABLE_ONLY "Build portable DSP and MATCH tests without JUCE" OFF)
enable_testing()
option(SKELL_PRESET_TEST_NATIVE_FL_FOUR "Validate the four remaining native FL engines" OFF)
if(SKELL_PRESET_TEST_NATIVE_FL_FOUR OR NOT SKELL_PRESET_PORTABLE_ONLY)
    include(cmake/NativeFlFour.cmake)
endif()
if(SKELL_PRESET_TEST_NATIVE_FL_FOUR)
    add_executable(SkellPresetNativeFlFourTest tests/test_native_fl_four.cpp)
    target_link_libraries(SkellPresetNativeFlFourTest PRIVATE SkellNativeFlFour)
    target_compile_features(SkellPresetNativeFlFourTest PRIVATE cxx_std_17)
    add_test(NAME SkellPresetNativeFlFourTest COMMAND SkellPresetNativeFlFourTest)
endif()
option(SKELL_PRESET_TEST_SHARED_SKELLAY "Compile and test the real shared Skellay DSP" OFF)
if(SKELL_PRESET_TEST_SHARED_SKELLAY OR NOT SKELL_PRESET_PORTABLE_ONLY)
    include(cmake/SharedSkellay.cmake)
endif()
include(cmake/SharedNativeFlangus.cmake)
include(cmake/SharedMatchedVocal.cmake)
add_subdirectory(tests)
if(SKELL_PRESET_PORTABLE_ONLY)
    return()
endif()

include(FetchContent)
if(DEFINED JUCE_PATH AND EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${JUCE_PATH}" JUCE)
else()
    FetchContent_Declare(JUCE
      GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
      GIT_TAG 8.0.12
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Immutable SkellCore v0.2 template revision. No changing upstream main branch.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/SkellCore/CMakeLists.txt")
    # Template checkout: use the bundled SkellCore directly (no duplicate fetch).
    add_subdirectory(SkellCore)
elseif(DEFINED SKELLCORE_PATH AND EXISTS "${SKELLCORE_PATH}/CMakeLists.txt")
    add_subdirectory("${SKELLCORE_PATH}" SkellCoreLocal)
else()
    FetchContent_Declare(SkellCoreDependency
      GIT_REPOSITORY https://github.com/skellyruno/skell-vst-template.git
      GIT_TAG 1f759e4f6ab08d950aaccfc2dfc0415825461ff1
      SOURCE_SUBDIR SkellCore)
    FetchContent_MakeAvailable(SkellCoreDependency)
endif()


# GuidedTour and HardwareIconButton come from the same pinned SkellCore
# revision. Fetch headers only: the existing bundled SkellCore targets are
# preserved so duplicate CMake targets and DSP changes are impossible.
FetchContent_Declare(SkellGuidedTourHeaders
    GIT_REPOSITORY https://github.com/skellyruno/skellcore-vst-template.git
    GIT_TAG 6a2077b3275819dcc1166f8c5a4a04a5f3558caf
    GIT_SHALLOW FALSE
    SOURCE_SUBDIR _guided_tour_headers_only)
FetchContent_MakeAvailable(SkellGuidedTourHeaders)

# Optional SkellWorld presence uses a separately pinned headers-only SkellCore
# snapshot. It adds no audio target, APVTS parameter, or audio-thread work.
FetchContent_Declare(SkellWorldPresenceHeaders
    GIT_REPOSITORY https://github.com/skellyruno/skellcore-vst-template.git
    GIT_TAG c4ae09c896fa84279d3cc42f19925f97a7e5c124
    GIT_SHALLOW FALSE
    SOURCE_SUBDIR _world_presence_headers_only)
FetchContent_MakeAvailable(SkellWorldPresenceHeaders)

# Shared JUCE-free AdlibFX effect header at immutable tested revision.
# Include headers only; do not configure duplicate SkellCore audio targets.
FetchContent_Declare(SkellAdlibFXHeaders
    GIT_REPOSITORY https://github.com/skellyruno/skellcore-vst-template.git
    GIT_TAG cf2d182a1c4b1b45f97253f5e1b17dd91343aeaa
    GIT_SHALLOW FALSE
    SOURCE_SUBDIR _adlib_effect_headers_only)
FetchContent_MakeAvailable(SkellAdlibFXHeaders)

juce_add_plugin(SkellPreset
    COMPANY_NAME "Skell Audio"
    BUNDLE_ID "audio.skell.preset"
    PLUGIN_MANUFACTURER_CODE SkAu
    PLUGIN_CODE SkPr
    FORMATS VST3
    PRODUCT_NAME "Skell-Preset"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(SkellPreset)
set(SKELL_NATIVE_WORKER_FILE "" CACHE FILEPATH "Matching pinned original-FL worker executable for the Windows bundle")
if(WIN32 AND EXISTS "${SKELL_NATIVE_WORKER_FILE}")
    # A worker-only rebuild must refresh the complete bundle even when the
    # plugin DLL itself does not need relinking in the persistent workspace.
    add_custom_target(SkellPresetStageNativeWorker
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SkellPreset_VST3>/SkellNativeWorkers"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SKELL_NATIVE_WORKER_FILE}" "$<TARGET_FILE_DIR:SkellPreset_VST3>/SkellNativeWorkers/skell-preset-native-worker.exe"
        DEPENDS "${SKELL_NATIVE_WORKER_FILE}"
        VERBATIM)
    add_dependencies(SkellPreset_VST3 SkellPresetStageNativeWorker)
endif()
# Public: EngineSlot layout is shared with the native renderer/test executables.
target_compile_definitions(SkellPreset PUBLIC SKELL_IR_REVERB_RESEARCH=$<BOOL:${SKELL_IR_REVERB_RESEARCH}>)

# Regenerate original placeholder PNGs on clean source checkouts. No Pillow required.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/bg_panel.png")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_assets.py"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE SKELL_ASSET_RESULT)
    if(NOT SKELL_ASSET_RESULT EQUAL 0)
        message(FATAL_ERROR "Failed to generate the SKELL original placeholder assets")
    endif()
endif()

juce_add_binary_data(SkellPresetAssets
    SOURCES
    assets/bg_panel.png
    assets/logo_skull.png
    assets/cover_0.png
    assets/cover_1.png
    assets/cover_2.png
    assets/cover_3.png
    assets/cover_4.png
    assets/cover_5.png)

# Original SkellHub / SkellyMotion branding. The exact owner-supplied
# PNGs are versioned and validated before embedding in every native build.
set(SKELL_HUB_ART_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/hub" CACHE PATH "Original SkellHub artwork directory")
if(EXISTS "${SKELL_HUB_ART_DIR}/skelly-radar.png" AND EXISTS "${SKELL_HUB_ART_DIR}/skelly-skull.png")
    file(SHA256 "${SKELL_HUB_ART_DIR}/skelly-radar.png" SKELL_RADAR_SHA)
    file(SHA256 "${SKELL_HUB_ART_DIR}/skelly-skull.png" SKELL_SKULL_SHA)
    if(NOT SKELL_RADAR_SHA STREQUAL "993ee9c5254542a397b0e4cf3207df7444b281c38b9127d42df7b19ec8c724d8" OR
       NOT SKELL_SKULL_SHA STREQUAL "9faacd04ea4daf5086e1779d945d3285c0ab4da29b3da0e6bb9c87a44798cf8a")
        message(FATAL_ERROR "SkellHub artwork differs from the approved SkellyMotion source")
    endif()
    juce_add_binary_data(SkellHubMatchArt HEADER_NAME SkellHubMatchArtData.h NAMESPACE SkellHubMatchArtData
        SOURCES "${SKELL_HUB_ART_DIR}/skelly-radar.png" "${SKELL_HUB_ART_DIR}/skelly-skull.png")
    target_link_libraries(SkellPreset PRIVATE SkellHubMatchArt)
    target_compile_definitions(SkellPreset PRIVATE SKELL_MATCH_HUB_ART=1)
else()
    message(FATAL_ERROR "Missing original Hub artwork: restore assets/hub or use tools/install_hub_match_art.py")
endif()

# Every native build carries an offline, versioned artist catalog.
# An explicit verified bank file can override the checked-in snapshot.
set(SKELL_ARTIST_BANK_FILE "$ENV{SKELL_ARTIST_BANK_FILE}" CACHE FILEPATH "Native artist bank JSON override")
option(SKELL_REQUIRE_ARTIST_BANK "Require a native artist bank" ON)
if(NOT SKELL_ARTIST_BANK_FILE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/catalog/artist-bank.json")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(SKELL_ARTIST_BANK_FILE "${CMAKE_CURRENT_BINARY_DIR}/default_artist_bank.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/catalog/artist-bank.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/materialize_artist_bank.py")
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/materialize_artist_bank.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/catalog/artist-bank.json" "${SKELL_ARTIST_BANK_FILE}"
        RESULT_VARIABLE SKELL_BANK_RESULT)
    if(NOT SKELL_BANK_RESULT EQUAL 0)
        message(FATAL_ERROR "Invalid bundled artist catalog")
    endif()
endif()
if(SKELL_ARTIST_BANK_FILE)
    if(NOT EXISTS "${SKELL_ARTIST_BANK_FILE}")
        message(FATAL_ERROR "Artist bank input not found")
    endif()
    configure_file("${SKELL_ARTIST_BANK_FILE}" "${CMAKE_CURRENT_BINARY_DIR}/skell_artist_bank.json" COPYONLY)
    juce_add_binary_data(SkellArtistBankAssets HEADER_NAME SkellArtistBankData.h NAMESPACE SkellArtistBankData
        SOURCES "${CMAKE_CURRENT_BINARY_DIR}/skell_artist_bank.json")
    target_link_libraries(SkellPreset PRIVATE SkellArtistBankAssets)
    target_compile_definitions(SkellPreset PRIVATE SKELL_EMBEDDED_ARTIST_BANK=1)
elseif(SKELL_REQUIRE_ARTIST_BANK)
    message(FATAL_ERROR "Native build requires an artist bank")
endif()

target_sources(SkellPreset PRIVATE
    Source/chain/ArtistBank.h Source/chain/ArtistBank.cpp
    Source/PluginProcessor.h Source/PluginProcessor.cpp Source/PresetFileLoading.cpp Source/host/HostedNativeFL.cpp Source/host/NativeHostedEditorView.cpp
    Source/PluginEditor.h Source/PluginEditor.cpp
    Source/chain/BasicDSP.h Source/chain/StudioChorusDSP.h Source/chain/StudioNativeDSP.h Source/chain/VocalFeelOptoDSP.h Source/chain/VocalFeelSuiteDSP.h Source/chain/ModulationFX.h Source/chain/ImportedVocalFX.h Source/chain/AdvancedVocalDSP.h Source/chain/SpectralPitchFormant.h Source/chain/EffectRegistry.h Source/chain/LiveAudioScope.h Source/chain/LiveSpectrum.h Source/chain/ClipRecorder.h Source/chain/VocalEffects.h Source/chain/VoxRackFX.h Source/chain/FactoryPresets.h Source/chain/AlchemistNativePreset.h Source/chain/AlchemistMatchDSP.h Source/chain/AlchemistReferenceContour.h Source/chain/MicModelDSP.h
    Source/chain/PresetPackage.h Source/chain/PresetPackage.cpp
    Source/host/HostedVST3.h
    Source/ui/Theme.h Source/ui/ModulePicker.h Source/ui/SkullThemeButton.h Source/ui/ChainPanel.h Source/ui/ChainPanel.cpp
    Source/ui/SlotEditor.h Source/ui/SlotEditor.cpp Source/ui/HardwareFace.cpp Source/ui/HardwareLayout.h
    Source/ui/VocalFeelStyles.h Source/ui/PresetBrowser.h Source/ui/PresetBrowser.cpp Source/ui/PresetBrowserVoice.cpp Source/ui/BrowserViews.cpp
    Source/match/MatchCore.h)
target_compile_definitions(SkellPreset PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
# JUCE's in-process VST3 host is enabled only for Windows builds. Other
# targets retain an explicit unsupported result rather than a dummy processor.
if(WIN32)
    target_compile_definitions(SkellPreset PRIVATE JUCE_PLUGINHOST_VST3=1)
endif()
target_link_libraries(SkellPreset PRIVATE
    SkellPresetAssets SkellCore::DSP SkellCore::UI
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra juce::juce_cryptography)
target_include_directories(SkellPreset PRIVATE "${skellguidedtourheaders_SOURCE_DIR}/SkellCore/include")
target_include_directories(SkellPreset PRIVATE "${skellworldpresenceheaders_SOURCE_DIR}/SkellCore/include")
target_include_directories(SkellPreset PRIVATE "${skelladlibfxheaders_SOURCE_DIR}/SkellCore/include")
target_link_libraries(SkellPreset PUBLIC SkellNativeFlangus skellay_shared_native SkellNativeFlFour SkellMatchedVocalNative)
target_compile_definitions(SkellPreset PUBLIC SKELL_PRESET_NATIVE_DELAY=1 SKELL_PRESET_NATIVE_FL_FOUR=1)
target_compile_features(SkellPreset PRIVATE cxx_std_17)

# UI strings carry UTF-8 glyphs (star, separator dot, arrow, en dash). Without
# /utf-8 MSVC decodes BOM-less sources as the system code page and those
# literals reach the editor as mojibake such as "â..." on the preset tiles.
if(MSVC)
    target_compile_options(SkellPreset PRIVATE /utf-8)
endif()

if(MSVC)
    target_compile_options(SkellPreset PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(SkellPreset PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# End-to-end native package regression tests (JUCE core only; no DAW required).
option(SKELL_PRESET_PACKAGE_TESTS "Build .skellpreset security and roundtrip tests" ON)
if(SKELL_PRESET_PACKAGE_TESTS)
    juce_add_console_app(SkellPresetPackageTests PRODUCT_NAME "Skell-Preset Package Tests")
    juce_generate_juce_header(SkellPresetPackageTests)
    target_sources(SkellPresetPackageTests PRIVATE
        Source/chain/PresetPackage.h Source/chain/PresetPackage.cpp
        tests/test_preset_package.cpp)
    target_compile_definitions(SkellPresetPackageTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SkellPresetPackageTests PRIVATE juce::juce_core juce::juce_cryptography skellay_shared_native SkellNativeFlFour SkellMatchedVocalNative)
    target_compile_features(SkellPresetPackageTests PRIVATE cxx_std_17)
    add_test(NAME NativePresetPackage COMMAND SkellPresetPackageTests)
    juce_add_console_app(SkellArtistBankTests PRODUCT_NAME "Skell-Preset Artist Bank Tests")
    juce_generate_juce_header(SkellArtistBankTests)
    target_sources(SkellArtistBankTests PRIVATE Source/chain/ArtistBank.cpp Source/chain/PresetPackage.cpp tests/test_artist_bank.cpp)
    target_compile_definitions(SkellArtistBankTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SkellArtistBankTests PRIVATE juce::juce_core juce::juce_cryptography skellay_shared_native SkellNativeFlFour SkellMatchedVocalNative)
    target_compile_features(SkellArtistBankTests PRIVATE cxx_std_17)
    add_test(NAME NativeArtistBank COMMAND SkellArtistBankTests)
    juce_add_console_app(SkellPresetNativeMatchedVocalTests PRODUCT_NAME "Skell-Preset Shared Vocal Tests")
    juce_generate_juce_header(SkellPresetNativeMatchedVocalTests)
    target_sources(SkellPresetNativeMatchedVocalTests PRIVATE Source/chain/PresetPackage.cpp tests/test_native_matched_vocal.cpp)
    target_compile_definitions(SkellPresetNativeMatchedVocalTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SkellPresetNativeMatchedVocalTests PRIVATE juce::juce_core juce::juce_cryptography skellay_shared_native SkellNativeFlFour SkellMatchedVocalNative)
    add_test(NAME NativeMatchedVocalChain COMMAND SkellPresetNativeMatchedVocalTests)
    if(SKELL_ARTIST_BANK_FILE)
        target_link_libraries(SkellArtistBankTests PRIVATE SkellArtistBankAssets)
        target_compile_definitions(SkellArtistBankTests PRIVATE SKELL_EMBEDDED_ARTIST_BANK=1)
        add_test(NAME BundledArtistBank COMMAND SkellArtistBankTests --embedded)
    endif()
endif()

# The plugin's SharedCode already owns the compiled JUCE modules. Linking
# their INTERFACE_SOURCES into each diagnostic executable recompiles them
# again. Reuse its compile settings and link closure without adding sources.
function(skell_link_processor_harness target)
    target_link_libraries(${target} PRIVATE SkellPreset SkellPresetAssets)
    target_include_directories(${target} PRIVATE
        "$<TARGET_PROPERTY:SkellPreset,INCLUDE_DIRECTORIES>"
        "${CMAKE_CURRENT_BINARY_DIR}/SkellPreset_artefacts/JuceLibraryCode")
    target_compile_definitions(${target} PRIVATE
        "$<TARGET_PROPERTY:SkellPreset,COMPILE_DEFINITIONS>")
endfunction()

add_executable(SkellPresetVoiceAnalysisTests tests/test_async_voice_analysis.cpp)
skell_link_processor_harness(SkellPresetVoiceAnalysisTests)
add_test(NAME SkellPresetVoiceAnalysisTests COMMAND SkellPresetVoiceAnalysisTests)
set_tests_properties(SkellPresetVoiceAnalysisTests PROPERTIES TIMEOUT 30)

# Real file-based clip recorder smoke test. It uses the same writer worker as
# the shipping plugin, but only writes to a unique temporary WAV.
add_executable(SkellPresetCaptureTests
    Source/chain/ClipRecorder.h tests/test_clip_recorder.cpp)
target_compile_definitions(SkellPresetCaptureTests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
skell_link_processor_harness(SkellPresetCaptureTests)
target_include_directories(SkellPresetCaptureTests PRIVATE Source)
target_compile_features(SkellPresetCaptureTests PRIVATE cxx_std_17)
add_test(NAME SkellPresetCaptureTests COMMAND SkellPresetCaptureTests)

# Optional real-editor visual regression renderer. It has no third-party screenshot
# dependency; Linux execution needs an X server such as xvfb-run.
option(SKELL_PRESET_BUILD_UI_RENDERER "Build real JUCE editor PNG capture harness" OFF)
if(SKELL_PRESET_BUILD_UI_RENDERER)
    # This must be a plain executable. juce_add_console_app sets
    # JUCE_STANDALONE_APPLICATION=1, which conflicts with the plugin SharedCode
    # target's definitions. Reuse the plugin-generated JuceHeader and asset
    # include directories explicitly instead of creating a second JUCE app.
    add_executable(SkellPresetUIRenderer tests/ui_renderer.cpp)
    target_include_directories(SkellPresetUIRenderer PRIVATE
    "${skellguidedtourheaders_SOURCE_DIR}/SkellCore/include"
    "${skelladlibfxheaders_SOURCE_DIR}/SkellCore/include"
        "${CMAKE_CURRENT_BINARY_DIR}/SkellPreset_artefacts/JuceLibraryCode")
    skell_link_processor_harness(SkellPresetUIRenderer)

    target_compile_definitions(SkellPresetUIRenderer PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(WIN32)
        target_compile_definitions(SkellPresetUIRenderer PRIVATE JUCE_PLUGINHOST_VST3=1)
    endif()
    target_compile_features(SkellPresetUIRenderer PRIVATE cxx_std_17)
    if(MSVC)
        # The real JUCE editor and rack processor are large; keep the test-only
        # screenshot harness off the 1 MiB default Windows executable stack.
        target_link_options(SkellPresetUIRenderer PRIVATE /STACK:8388608)
        target_compile_options(SkellPresetUIRenderer PRIVATE /utf-8)
    endif()
endif()

# Optional cross-platform diagnostic: run the exact compiled Skell-Preset factory
# processBlock against a local owner-provided dry WAV, never embed that audio.
# This exercises the plugin DSP directly; VST3 wrapper/FL Studio checks remain
# separate and must not be treated as passing by this tool alone.
option(SKELL_PRESET_ALCHEMIST_RENDERER "Build same-take Alchemist native WAV renderer" OFF)
if(SKELL_PRESET_ALCHEMIST_RENDERER)
    add_executable(SkellPresetAlchemistRender tests/render_alchemist_native.cpp)
    target_include_directories(SkellPresetAlchemistRender PRIVATE
        "${skellguidedtourheaders_SOURCE_DIR}/SkellCore/include"
        "${skelladlibfxheaders_SOURCE_DIR}/SkellCore/include"
        "${CMAKE_CURRENT_BINARY_DIR}/SkellPreset_artefacts/JuceLibraryCode")
    target_compile_definitions(SkellPresetAlchemistRender PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(WIN32)
        target_compile_definitions(SkellPresetAlchemistRender PRIVATE JUCE_PLUGINHOST_VST3=1)
    endif()
    skell_link_processor_harness(SkellPresetAlchemistRender)
    target_compile_features(SkellPresetAlchemistRender PRIVATE cxx_std_17)
    if(MSVC)
        # The full processor plus a prepared editor is larger than the 1 MiB
        # default Windows stack; this harness needs the same headroom as the
        # UI renderer or it faults before the first check.
        target_link_options(SkellPresetAlchemistRender PRIVATE /STACK:8388608)
        target_compile_options(SkellPresetAlchemistRender PRIVATE /utf-8)
    endif()
    add_test(NAME SkellPresetAlchemistNativeRenderSmoke
        COMMAND SkellPresetAlchemistRender --smoke)
    add_test(NAME SkellPresetBlankStartupStateRestore
        COMMAND SkellPresetAlchemistRender --smoke-blank)
    add_test(NAME SkellPresetPhaseStateRecall
        COMMAND SkellPresetAlchemistRender --phase-state-smoke)
    add_test(NAME SkellPresetStrictSlotOrderRestore
        COMMAND SkellPresetAlchemistRender --smoke-slot-order)
    add_test(NAME SkellPresetHostPercentageReadout
        COMMAND SkellPresetAlchemistRender --percent-smoke)
    # Real JUCE editor interaction/layout probe, no images or screenshot workflow.
    add_test(NAME SkellPresetWindowsUIInteractionSmoke
        COMMAND SkellPresetAlchemistRender --ui-smoke)
    add_test(NAME SkellPresetStandaloneSkellay
        COMMAND SkellPresetAlchemistRender --skellay-smoke)
    set_tests_properties(SkellPresetStandaloneSkellay PROPERTIES TIMEOUT 60)
    add_test(NAME SkellPresetSpectrumDemandSmoke
        COMMAND SkellPresetAlchemistRender --spectrum-demand-smoke)
    add_test(NAME SkellPresetPlainRackParity
        COMMAND SkellPresetAlchemistRender --plain-rack-parity)
    set_tests_properties(SkellPresetPlainRackParity PROPERTIES TIMEOUT 180)
    add_test(NAME SkellPresetStereoSeparationProcessor
        COMMAND SkellPresetAlchemistRender --stereo-separation)
    add_test(NAME SkellPresetAlchemistMonoWavRenderSmoke
        COMMAND SkellPresetAlchemistRender --smoke-mono)
    add_test(NAME SkellPresetVocalPreviewSmoke
        COMMAND SkellPresetAlchemistRender --preview-smoke)
    if(SKELL_ARTIST_BANK_FILE)
        add_test(NAME SkellPresetArtistGainSmoke COMMAND SkellPresetAlchemistRender --artist-gain-smoke)
    endif()
    add_test(NAME SkellPresetNativeSoundMatchTrialSmoke
        COMMAND SkellPresetAlchemistRender --native-trials-smoke)
    # Serial 5/10/20-instance workload of the real native processor with
    # finite/peak checks and host-PDC assertions (not DAW CPU certification).
    add_test(NAME SkellPresetRealRackStress
        COMMAND SkellPresetAlchemistRender --stress)
    set_tests_properties(SkellPresetRealRackStress PROPERTIES TIMEOUT 240)
endif()

# Portable FL wrapper / VST3 state conversion regression.
add_executable(SkellFlVst3BridgeTests tests/test_fl_vst3_bridge.cpp)
target_compile_features(SkellFlVst3BridgeTests PRIVATE cxx_std_17)
add_test(NAME SkellFlVst3BridgeTests COMMAND SkellFlVst3BridgeTests)

# Windows-only in-process hosting integration fixture. It proves that an
# actual VST3 bundle can be scanned, instantiated and processed. This fixture
# is not included in the shipping Skell-Preset VST3 bundle.
option(SKELL_PRESET_HOST_TESTS "Build local nested-VST3 hosting regression" ON)
if(WIN32 AND SKELL_PRESET_HOST_TESTS)
    juce_add_plugin(SkellHostFixture
        COMPANY_NAME "Skell Audio"
        BUNDLE_ID "audio.skell.hostfixture"
        PLUGIN_MANUFACTURER_CODE SkAu
        PLUGIN_CODE SkHx
        FORMATS VST3
        PRODUCT_NAME "SkellHostFixture"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(SkellHostFixture)
    target_sources(SkellHostFixture PRIVATE tests/host_fixture.cpp)
    target_compile_definitions(SkellHostFixture PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(SkellHostFixture PRIVATE juce::juce_audio_utils)
    if(WIN32 AND TARGET SkellPresetAlchemistRender)
        find_program(SKELL_PWSH_EXECUTABLE NAMES pwsh powershell REQUIRED)
        add_test(NAME SkellInstalledVstPresetWorkflow COMMAND "${SKELL_PWSH_EXECUTABLE}" -NoProfile -File
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_installed_vstpreset.ps1"
            -Fixture "${CMAKE_CURRENT_BINARY_DIR}/SkellHostFixture_artefacts/$<CONFIG>/VST3/SkellHostFixture.vst3"
            -Renderer "$<TARGET_FILE:SkellPresetAlchemistRender>")
    endif()

    add_executable(SkellPresetHostProbe
        Source/host/HostedVST3.h tests/test_hosted_vst3.cpp)
    target_compile_definitions(SkellPresetHostProbe PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    skell_link_processor_harness(SkellPresetHostProbe)
    target_include_directories(SkellPresetHostProbe PRIVATE Source)
    add_executable(SkellPresetOriginalHostProbe tests/test_original_host.cpp)
    skell_link_processor_harness(SkellPresetOriginalHostProbe)
    target_include_directories(SkellPresetOriginalHostProbe PRIVATE Source)
    add_executable(SkellPresetOfflineHostProbe tests/test_original_offline.cpp)
    skell_link_processor_harness(SkellPresetOfflineHostProbe)
    target_include_directories(SkellPresetOfflineHostProbe PRIVATE Source)
    add_test(NAME SkellOfflineWorkerTimeout COMMAND SkellPresetOfflineHostProbe --signals-only)
    set_tests_properties(SkellOfflineWorkerTimeout PROPERTIES TIMEOUT 20)
    add_executable(SkellPresetHostedEditorProbe tests/test_hosted_editor.cpp)
    target_compile_definitions(SkellPresetHostedEditorProbe PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    skell_link_processor_harness(SkellPresetHostedEditorProbe)
    target_include_directories(SkellPresetHostedEditorProbe PRIVATE Source)
    add_executable(SkellMatchFeedbackTests tests/test_match_feedback.cpp)
    skell_link_processor_harness(SkellMatchFeedbackTests)
    add_test(NAME SkellMatchFeedbackState COMMAND SkellMatchFeedbackTests)
endif()

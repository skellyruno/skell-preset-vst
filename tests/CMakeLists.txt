# Keep C++ assert() enabled in test Release builds without causing MSVC
# warning D9025 by passing /UNDEBUG after the global /DNDEBUG.
# Flags in this subdirectory do not affect the shipping plugin.
foreach(_config RELEASE RELWITHDEBINFO MINSIZEREL)
    string(REPLACE "/DNDEBUG" "" CMAKE_CXX_FLAGS_${_config} "${CMAKE_CXX_FLAGS_${_config}}")
    string(REPLACE "-DNDEBUG" "" CMAKE_CXX_FLAGS_${_config} "${CMAKE_CXX_FLAGS_${_config}}")
endforeach()

add_executable(SkellPresetMatchTest test_match.cpp)
target_compile_features(SkellPresetMatchTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetMatchTest COMMAND SkellPresetMatchTest)
add_executable(SkellPresetLimiterTimingTest test_limiter_timing.cpp)
target_include_directories(SkellPresetLimiterTimingTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetLimiterTimingTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetLimiterTimingTest COMMAND SkellPresetLimiterTimingTest)
# Owner-authorized pre-release 39-factory catalog and retained identity checks.
add_executable(SkellPresetFactoryHistoryTest test_factory_catalog_history.cpp)
target_compile_features(SkellPresetFactoryHistoryTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetFactoryHistoryTest COMMAND SkellPresetFactoryHistoryTest)

add_executable(SkellPresetDSPTest test_dsp.cpp)
target_compile_features(SkellPresetDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetDSPTest COMMAND SkellPresetDSPTest)
add_executable(SkellPresetRestrictedChainFitTest test_chain_fitter.cpp)
target_compile_features(SkellPresetRestrictedChainFitTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetRestrictedChainFitTest COMMAND SkellPresetRestrictedChainFitTest)
add_executable(SkellPresetAutomationTest test_automation.cpp)
target_compile_features(SkellPresetAutomationTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAutomationTest COMMAND SkellPresetAutomationTest)
add_executable(SkellPresetLatencyAdlibTest test_latency_adlib.cpp)
target_compile_features(SkellPresetLatencyAdlibTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetLatencyAdlibTest COMMAND SkellPresetLatencyAdlibTest)

add_executable(SkellPresetGateEqTest test_gate_eq.cpp)
target_compile_features(SkellPresetGateEqTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetGateEqTest COMMAND SkellPresetGateEqTest)
add_executable(SkellPresetRealtimeStressTest test_realtime_stress.cpp)
target_compile_features(SkellPresetRealtimeStressTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetRealtimeStressTest COMMAND SkellPresetRealtimeStressTest)
# Regression for faster-than-crossfade delay automation and gate hold semantics.
add_executable(SkellPresetDelayGateRegressionTest test_delay_gate_automation.cpp)
target_compile_features(SkellPresetDelayGateRegressionTest PRIVATE cxx_std_17)

add_test(NAME SkellPresetDelayGateRegressionTest COMMAND SkellPresetDelayGateRegressionTest)

add_executable(SkellPresetDoublerModulationTest test_doubler_modulation.cpp)
target_compile_features(SkellPresetDoublerModulationTest PRIVATE cxx_std_17)

add_test(NAME SkellPresetDoublerModulationTest COMMAND SkellPresetDoublerModulationTest)

add_executable(SkellPresetDeEsserTest test_deesser.cpp)
target_compile_features(SkellPresetDeEsserTest PRIVATE cxx_std_17)

add_test(NAME SkellPresetDeEsserTest COMMAND SkellPresetDeEsserTest)

# Owner-authorized VoxRack feedback filtering port; no extra plugin latency.
add_executable(SkellPresetVoxRackDelayTest test_voxrack_delay.cpp)
target_compile_features(SkellPresetVoxRackDelayTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVoxRackDelayTest COMMAND SkellPresetVoxRackDelayTest)

# Independent portable tests for imported vocal-effect behaviour.
add_executable(SkellPresetVocalEffectsTest test_vocal_effects.cpp)
target_compile_features(SkellPresetVocalEffectsTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVocalEffectsTest COMMAND SkellPresetVocalEffectsTest)

add_executable(SkellPresetVoxRackFXTest test_voxrack_fx.cpp)
target_compile_features(SkellPresetVoxRackFXTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVoxRackFXTest COMMAND SkellPresetVoxRackFXTest)

# Original modulation DSP (VML concepts reimplemented, no GPL code copied).
add_executable(SkellPresetModulationFXTest test_modulation_fx.cpp)
target_compile_features(SkellPresetModulationFXTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetModulationFXTest COMMAND SkellPresetModulationFXTest)

# User-authorized adaptation regression: Voice Changer vibrato and FLAMEEWRLD vocal rider/ducking delay.
add_executable(SkellPresetImportedVocalFXTest test_imported_vocal_fx.cpp)
target_compile_features(SkellPresetImportedVocalFXTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetImportedVocalFXTest COMMAND SkellPresetImportedVocalFXTest)

add_executable(SkellPresetAdvancedVocalDSPTest test_advanced_vocal_dsp.cpp)
target_compile_features(SkellPresetAdvancedVocalDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAdvancedVocalDSPTest COMMAND SkellPresetAdvancedVocalDSPTest)

add_executable(SkellPresetSpectralPitchFormantTest test_spectral_pitch_formant.cpp)
target_compile_features(SkellPresetSpectralPitchFormantTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetSpectralPitchFormantTest COMMAND SkellPresetSpectralPitchFormantTest)

# 322 DAW architecture: canonical native effect registry and real output scope.
add_executable(SkellPreset322RegistryScopeTest test_322_registry_scope.cpp)
target_compile_features(SkellPreset322RegistryScopeTest PRIVATE cxx_std_17)
add_test(NAME SkellPreset322RegistryScopeTest COMMAND SkellPreset322RegistryScopeTest)

# Alchemist factory study is an editable native rack preset, not an offline
# WAV replacement. Exercise its exact stage values and audio path portably.
add_executable(SkellPresetAlchemistNativeTest test_alchemist_native.cpp)
target_compile_features(SkellPresetAlchemistNativeTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAlchemistNativeTest COMMAND SkellPresetAlchemistNativeTest)

# Factory 48's three measured tonal corrections are relative to protected
# factory 43. Verify normalized deltas and actual filter response in Release builds.
add_executable(SkellPresetAlchemistToneMatchMappingTest test_alchemist_tone_match_mapping.cpp)
target_compile_features(SkellPresetAlchemistToneMatchMappingTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAlchemistToneMatchMappingTest COMMAND SkellPresetAlchemistToneMatchMappingTest)

# Native causal Alchemist finish is portable, stereo-linked and has no
# audio-thread allocations, Python dependency, or external VST3.
add_executable(SkellPresetAlchemistMatchDSPTest test_alchemist_match_dsp.cpp)
target_compile_features(SkellPresetAlchemistMatchDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAlchemistMatchDSPTest COMMAND SkellPresetAlchemistMatchDSPTest)

# Auditable same-take Alchemist tone-fit constraints. Avoid regressing to the
# incorrect upper-band cuts from the first native preview.
add_executable(SkellPresetAlchemistReferenceToneTest test_alchemist_reference_tone.cpp)
target_compile_features(SkellPresetAlchemistReferenceToneTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAlchemistReferenceToneTest COMMAND SkellPresetAlchemistReferenceToneTest)

# Native Mic Modeling profile (append-only ID 32): frequency coloration,
# stereo-linked zero-latency processing and safe host automation.
add_executable(SkellPresetMicModelTest test_mic_model_dsp.cpp)
target_compile_features(SkellPresetMicModelTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetMicModelTest COMMAND SkellPresetMicModelTest)

# Five opt-in zero-latency DSP refinements plus 12-slot Deuce D/Max
# native TRIAL, with exact bypass parity for all historical Alchemist states.
add_executable(SkellPresetRefinedNativeTrialTest test_refined_native_trials.cpp)
target_compile_features(SkellPresetRefinedNativeTrialTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetRefinedNativeTrialTest COMMAND SkellPresetRefinedNativeTrialTest)

# The fitted contour is opted into only by Alchemist factory p9=1;
# all historic p9=0.5 finish slots must retain their original signal path.
add_executable(SkellPresetAlchemistContourTest test_alchemist_reference_contour.cpp)
target_compile_features(SkellPresetAlchemistContourTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetAlchemistContourTest COMMAND SkellPresetAlchemistContourTest)
add_executable(SkellPresetSkelldizerDSPTest test_skelldizer_dsp.cpp)
target_compile_features(SkellPresetSkelldizerDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetSkelldizerDSPTest COMMAND SkellPresetSkelldizerDSPTest)

# Portable zero-latency policy and 20-instance Skelldizer CPU stress.
add_executable(SkellPresetRealtimePolicyTests test_rack_realtime_policy.cpp)
target_compile_features(SkellPresetRealtimePolicyTests PRIVATE cxx_std_17)
add_test(NAME SkellPresetRealtimePolicyTests COMMAND SkellPresetRealtimePolicyTests)
add_executable(SkellPresetSkelldizerStress test_skelldizer_multinstance_stress.cpp)
target_compile_features(SkellPresetSkelldizerStress PRIVATE cxx_std_17)
add_test(NAME SkellPresetSkelldizerStress COMMAND SkellPresetSkelldizerStress)

# Portable, offline-only synchronized A/B metrics (no extra dependency).
add_executable(SkellPresetABMetricsTest test_alchemist_ab_metrics.cpp)
target_compile_features(SkellPresetABMetricsTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetABMetricsTest COMMAND SkellPresetABMetricsTest)

# Exact output parity against uncached 8-band filter coefficient designs.
add_executable(SkellPresetEightBandCacheParityTest test_eight_band_cache.cpp)
target_compile_features(SkellPresetEightBandCacheParityTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetEightBandCacheParityTest COMMAND SkellPresetEightBandCacheParityTest)

# Direct GPL C++ port of Skell Studio's three-LFO chorus.
add_executable(SkellPresetStudioChorusDSPTest test_studio_chorus.cpp)
target_compile_features(SkellPresetStudioChorusDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStudioChorusDSPTest COMMAND SkellPresetStudioChorusDSPTest)

# Optional Studio-derived DSP side-by-side tests. No JUCE, no allocations
# inside process() and no change to any legacy module automation identity.
add_executable(SkellPresetStudioNativeDSPTest test_studio_native_dsp.cpp)
target_compile_features(SkellPresetStudioNativeDSPTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStudioNativeDSPTest COMMAND SkellPresetStudioNativeDSPTest)

# Opt-in, JUCE-free stereo-linked vocal-driven wet sidechain regression.
add_executable(SkellPresetWetDuckTest test_wet_ducker.cpp)
target_compile_features(SkellPresetWetDuckTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetWetDuckTest COMMAND SkellPresetWetDuckTest)

# Opt-in Skell Studio-style delay: portable echo, feedback and tempo stress.
add_executable(SkellPresetLiveSpectrumTest test_live_spectrum.cpp)
target_compile_features(SkellPresetLiveSpectrumTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetLiveSpectrumTest COMMAND SkellPresetLiveSpectrumTest)

add_executable(SkellPresetVocalFeelRecipesTest test_vocal_feel_recipes.cpp)
target_compile_features(SkellPresetVocalFeelRecipesTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVocalFeelRecipesTest COMMAND SkellPresetVocalFeelRecipesTest)

add_executable(SkellPresetVocalFeelSuiteTest test_vocal_feel_suite.cpp)
target_compile_features(SkellPresetVocalFeelSuiteTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVocalFeelSuiteTest COMMAND SkellPresetVocalFeelSuiteTest)

add_executable(SkellPresetVocalFeelOptoTest test_vocal_feel_opto.cpp)
target_compile_features(SkellPresetVocalFeelOptoTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVocalFeelOptoTest COMMAND SkellPresetVocalFeelOptoTest)

add_executable(SkellPresetStudioDelayTest test_studio_delay.cpp)
target_compile_features(SkellPresetStudioDelayTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStudioDelayTest COMMAND SkellPresetStudioDelayTest)
add_executable(SkellPresetStudioDelayBankTest test_studio_delay_bank.cpp)
target_compile_features(SkellPresetStudioDelayBankTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStudioDelayBankTest COMMAND SkellPresetStudioDelayBankTest)

# Native output-stage stereo separation (Stereo Enhancer matrix, raw -96..96,
# 10 ms sample-count smoothing, exact neutral bypass, mono compatibility).
add_executable(SkellPresetStereoSeparationTest test_stereo_separation.cpp)
target_compile_features(SkellPresetStereoSeparationTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStereoSeparationTest COMMAND SkellPresetStereoSeparationTest)

# Isolated limiter-inspired gate release research, not shipping signal routing.
add_executable(SkellPresetLimiterGateCandidateTest test_limiter_gate_candidate.cpp)
target_compile_features(SkellPresetLimiterGateCandidateTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetLimiterGateCandidateTest COMMAND SkellPresetLimiterGateCandidateTest)

add_executable(SkellPresetStageClockTest test_stage_clock.cpp)
target_compile_features(SkellPresetStageClockTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetStageClockTest COMMAND SkellPresetStageClockTest)

if(TARGET skellay_shared_native)
    add_executable(SkellPresetSharedSkellayTest test_shared_skellay.cpp)
    target_link_libraries(SkellPresetSharedSkellayTest PRIVATE skellay_shared_native)
    add_test(NAME SkellPresetSharedSkellayTest COMMAND SkellPresetSharedSkellayTest)
endif()

add_executable(SkellPresetSendRoutingTest test_send_routing.cpp)
target_compile_features(SkellPresetSendRoutingTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetSendRoutingTest COMMAND SkellPresetSendRoutingTest)
add_executable(SkellPresetRightFirstDelayTest test_right_first_delay.cpp)
target_compile_features(SkellPresetRightFirstDelayTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetRightFirstDelayTest COMMAND SkellPresetRightFirstDelayTest)

# --- Shared telemetry / presentation mode / visual geometry (JUCE-free, header-only SkellCore) ---
find_package(Threads REQUIRED)
add_executable(SkellPresetTelemetryTest test_telemetry.cpp)
target_include_directories(SkellPresetTelemetryTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetTelemetryTest PRIVATE cxx_std_17)
target_link_libraries(SkellPresetTelemetryTest PRIVATE Threads::Threads)
add_test(NAME SkellPresetTelemetryTest COMMAND SkellPresetTelemetryTest)
add_executable(SkellPresetPresentationModeTest test_presentation_mode.cpp)
target_include_directories(SkellPresetPresentationModeTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetPresentationModeTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetPresentationModeTest COMMAND SkellPresetPresentationModeTest)
add_executable(SkellPresetVisualMathTest test_visual_math.cpp)
target_include_directories(SkellPresetVisualMathTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetVisualMathTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVisualMathTest COMMAND SkellPresetVisualMathTest)

add_executable(SkellPresetVocalPreviewAnalysisTest test_vocal_preview_analysis.cpp)
target_compile_features(SkellPresetVocalPreviewAnalysisTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetVocalPreviewAnalysisTest COMMAND SkellPresetVocalPreviewAnalysisTest)

add_executable(SkellPresetTubePreampCandidateTest test_tube_preamp_candidate.cpp)
target_compile_features(SkellPresetTubePreampCandidateTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetTubePreampCandidateTest COMMAND SkellPresetTubePreampCandidateTest)

# Recovered from closed preview branch; isolated offline utilities, no plugin state changes.
add_executable(SkellPresetFLRawStateTest test_fl_raw_state.cpp)
target_compile_features(SkellPresetFLRawStateTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetFLRawStateTest COMMAND SkellPresetFLRawStateTest)
add_executable(SkellPresetDynamicsPeakHistoryTest test_dynamics_peak_history.cpp)
target_compile_features(SkellPresetDynamicsPeakHistoryTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetDynamicsPeakHistoryTest COMMAND SkellPresetDynamicsPeakHistoryTest)
add_executable(SkellPresetStateInspect ../tools/state_inspect.cpp)
target_compile_features(SkellPresetStateInspect PRIVATE cxx_std_17)

add_executable(SkellPresetDetectorHistoryTest test_detector_history.cpp)
target_compile_features(SkellPresetDetectorHistoryTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetDetectorHistoryTest COMMAND SkellPresetDetectorHistoryTest)

add_executable(SkellPresetPhaseRotationTest test_phase_rotation.cpp)
target_compile_features(SkellPresetPhaseRotationTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetPhaseRotationTest COMMAND SkellPresetPhaseRotationTest)

add_executable(SkellPresetLiveVocalMatchTest test_live_vocal_match.cpp)
target_compile_features(SkellPresetLiveVocalMatchTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetLiveVocalMatchTest COMMAND SkellPresetLiveVocalMatchTest)

# Research-only automatic pitch correction gate using the existing SkellyTune core.
add_executable(SkellPresetMatchPitchCandidateTest test_match_pitch_candidate.cpp)
target_include_directories(SkellPresetMatchPitchCandidateTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetMatchPitchCandidateTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetMatchPitchCandidateTest COMMAND SkellPresetMatchPitchCandidateTest)

# Additive Sound Match research; no production rack or parameter changes.
add_executable(SkellPresetCausalMatchCompressorTest test_causal_match_compressor.cpp)
target_include_directories(SkellPresetCausalMatchCompressorTest PRIVATE ../SkellCore/include)
target_compile_features(SkellPresetCausalMatchCompressorTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetCausalMatchCompressorTest COMMAND SkellPresetCausalMatchCompressorTest)
if(TARGET skellay_shared_native)
    add_executable(SkellPresetMatchDelayChainTest test_match_delay_chain.cpp)
    target_include_directories(SkellPresetMatchDelayChainTest PRIVATE ../SkellCore/include)
    target_link_libraries(SkellPresetMatchDelayChainTest PRIVATE skellay_shared_native)
    add_test(NAME SkellPresetMatchDelayChainTest COMMAND SkellPresetMatchDelayChainTest)
endif()

# Reference search uses existing rack width and decorrelated double inserts.
add_executable(SkellPresetMatchStereoCandidateTest test_match_stereo_candidate.cpp)
target_compile_features(SkellPresetMatchStereoCandidateTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetMatchStereoCandidateTest COMMAND SkellPresetMatchStereoCandidateTest)

# Training-only paired echo-period evidence; never a reference replay filter.
add_executable(SkellPresetMatchEchoEvidenceTest test_match_echo_evidence.cpp)
target_compile_features(SkellPresetMatchEchoEvidenceTest PRIVATE cxx_std_17)
add_test(NAME SkellPresetMatchEchoEvidenceTest COMMAND SkellPresetMatchEchoEvidenceTest)

# Same exact shared Core research header; independent of selected plugin build.
add_executable(SkellPresetHybridRoomTest test_hybrid_room.cpp)
target_include_directories(SkellPresetHybridRoomTest PRIVATE ../SkellCore/include/SkellCore/experimental/research/convolution)
target_compile_features(SkellPresetHybridRoomTest PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(SkellPresetHybridRoomTest PRIVATE /UNDEBUG)
else()
    target_compile_options(SkellPresetHybridRoomTest PRIVATE -UNDEBUG)
endif()
add_test(NAME SkellPresetHybridRoomTest COMMAND SkellPresetHybridRoomTest)
add_executable(SkellPresetMatchPolishTest test_match_polish.cpp)
target_compile_features(SkellPresetMatchPolishTest PRIVATE cxx_std_17)
target_include_directories(SkellPresetMatchPolishTest PRIVATE ../SkellCore/include)
add_test(NAME SkellPresetMatchPolishTest COMMAND SkellPresetMatchPolishTest)

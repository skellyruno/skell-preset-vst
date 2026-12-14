# FL Studio compatibility: Studio-to-Preset transfer (2026-12-01)

Source audit: skellyruno/skell-studio at e215efa9845b8eb07c59801ce68472d20df443cf.
- crates/os-flp/src/wrapper.rs: event 201 identifies Fruity Wrapper, event 213 contains state. Record 52 is the 16-byte class identity, record 53 the state, record 55 the path. The path is metadata, never permission to load a module.
- crates/os-vst3/src/fl_state.rs: version 1 nested state, 64-byte header (1 then zeros), component chunk 3, optional controller chunk 2, parameter-ID table 4. Parameter IDs are not controller state.
- crates/os-vst3/src/preset.rs and lib.rs: construct standard VST3 preset chunks and restore the exact matching component/controller. JUCE 8.0.12 exposes the equivalent SDK preset loader, which checks the full class ID.
- crates/os-app/src/presets.rs: direct FST import is limited to compatible native engines (Citrus/Sytrus, Smith/Ogun, Trio/3x Osc); it is not universal FST compatibility.
- crates/os-native/src/{lib,library,adapter,check}.rs: separate Windows x64 native SDK host, scanning only an installed FL directory. Loading is opt-in; a separate child process probes create/activate/render/state/destruction with a timeout and caches verdicts by DLL version. This is not a VST3 loader.
- crates/os-app/src/project_plugins.rs: preserve original state when an installed native plugin is missing, fails, or normalizes the imported bytes; do not silently substitute another effect.

This change enables importing a single supported Fruity Wrapper FST into an already-loaded matching VST3 effect via the face's existing FL import action. It constructs a bounded standard preset candidate; no DLL is loaded from an FST path. The SDK verifies class identity and state acceptance on a fresh unpublished replacement. On failure the old slot remains active; wet/bypass/order and automation IDs are unchanged. Full mixer wrapper chains and VST2 remain unsupported by this path. An accepted state is not proof of sound parity.

Native FL plugins: retain existing native Skell adapters and the FloopHole in-process block (previous host hang). Do not bundle FL DLLs or bypass licensing. Before integrating direct native FL SDK hosting into a DAW-hosted VST3, build a Windows x64 helper/probe using the public SDK, explicit user-installed paths, per-version timeout/crash containment, state-preservation tests and an audited audio/control transport. A probe alone does not contain later in-process crashes; independent process isolation, latency reporting, failure/bypass behavior, multiple instance stress and real FL Studio tests are release gates. The helper is not implemented in this commit.

Portable codec framing/rejection tests ran under ASan/UBSan locally; actual third-party restore and nested host fixture tests require Windows validation. No UI screenshots or FL audio parity claimed.

## Windows build recovery (2026-12-01)

Replace the deprecated JUCE preset helper with an `ExtensionsVisitor::VST3Client`
and `setPreset()` on the unpublished replacement. A missing VST3 extension or
rejected preset still fails before publication. Existing Windows host tests cover
wrong-class rejection, retention of the original instance, successful matching
restore and rendered audio after replacement.

Rename the compressor control labels local to avoid shadowing the effect names.
Pin Skellay `ceb72dd8c87b57fa50b1cfe23224dce2ae9564f9`, which only renames the
three shadowing locals in native Delay.cpp relative to the previous pin. DSP
arithmetic, parameter IDs, VST3 identity and approved UI layout remain unchanged.
Windows CI must validate this revision before its artifact is offered for testing;
real FL Studio compatibility and audio parity remain separate owner tests.

The subsequent stability audit also moves opaque JUCE host-project state restore
onto the unpublished replacement. It no longer calls the active instance's state
setter while an audio callback can use it. This path retains exact-class selection
and validates restored latency. The opaque setter has no acceptance result, so
actual third-party recall and audio remain independent validation requirements.
See `AUDIT_2026-12-01.md` for the private Angelic audit and remaining native effects.

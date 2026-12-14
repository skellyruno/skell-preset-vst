# Imported presets and editor fixes — December 4, 2026

Preview source: `9714ed5381268c3fb1f4953febbd6e163f7dc602`, Windows x64,
JUCE 8.0.12. This is the actual compiled Skell Preset processor/editor, with
local Quick4 evidence. Physical FL Studio project testing remains owner acceptance.
Private FST files, vendor DLLs and installed Soundgoodizer banks are not shipped.

## Behavior

Selecting Soundgoodizer previously decoded and validated its native state twice
on every editor refresh. That validation builds Maximus curve tables, starving
the message thread while audio could continue. The recording-mode readout now
updates only when the selected slot, effect type or serialized state changes.
The old editor-navigation audit exceeded its five-second polling budget at
Soundgoodizer; both reported presets now complete repeated slot navigation,
message-loop/input-readiness checks and original-editor detach/reattach.

Original FL effects with a supported native counterpart show **USE SKELL VERSION**.
Switching back requests fresh live vendor state through the asynchronous worker
mailbox; it does not silently reuse the initial imported snapshot. Power, wet
level, rack position and supported translated settings remain with the slot.
Effects without a native counterpart retain the original-plugin relink action.

**REATTACH UI** returns a detached FL or VST3 interface to the effect page. A
floating VST3 remains reattachable after selecting another rack slot and returning.
Returning to a native effect also clears stale detached-view state.

Identified single-effect imports use the common file importer. A different named
effect can replace the selected effect, and unsupported native FL translations
fall back to the installed original plugin. Wrapped VST3s retain their class and
opaque state. An unavailable VST3 becomes a missing/relinkable insert. A matching
VST3 already loaded by the user also works when its bundle has no module metadata.
Explicit class-preserving settings import still rejects another class without
discarding the current instance. Unnamed FST files still require identity selection.

## EQ output gain

The first EQ previously used original FL because its nonzero main gain could not
be represented by the native EQ. The native EQ now has an **OUTPUT** control,
−18 to +18 dB, with 0 dB neutral and double-click reset. Imported main gain belongs
to that EQ, before its rack wet/dry mix; it does not change the rack output knob.
Initial imported gain applies from the first sample; live changes use a 10 ms ramp.
The total response display includes output gain.

Both supported EQs in the supplied mixer presets now import as native EQs,
including the first EQ's +2.65 dB. The sixteen new per-slot parameter IDs are
appended to the existing layout. Old presets/projects without the optional
`eqOutputDb` field default to 0 dB; existing saved original-FL instances remain
original until the user requests conversion. Native EQ filter/HQ/phase behavior
is not certified identical to FL's original.

## Fit to page

The VST3 viewport requests content zoom through the plugin's supported interface,
using the available effect-page area. It leaves the outer Skell window alone and
supports shrinking or enlarging the view. A settled 100% baseline and delayed
resize verification prevent compounded zoom and false acceptance. A plugin that
rejects or later overrides zoom returns to its original scrollable canvas.

Installed Auto-Tune Pro passed automatic embedding, three window sizes,
detach/reattach and navigation while detached. It accepted a 0.52 zoom on one
tested open, but overrode zoom on other opens; those safely used scrolling.
Auto-Tune is therefore **not guaranteed to fit on every open**. Fixed original-FL
windows retain their scrollable native view. No bitmap surrogate or unverified
mouse-coordinate scaling is used.

## Validation

- Exact-source Windows native build and **116/116 ordinary regressions passed**
  in 255.79 seconds.
- EQ DSP tests cover positive/negative gain, neutral identity, initial gain and
  smooth live changes across sample rates. Package tests cover gain recall,
  legacy defaulting and invalid gain rejection.
- Both private supplied files passed complete import, fresh state capture,
  package save and cold reload. The six-effect and ten-effect chains retained
  order, bypass and exact wet values. Convolver retained its >1 MiB state and
  mixer wet `1762/12800`; unavailable Waves/soothe2 states remain preserved.
- Real original/native round trips for EQ, Limiter and Soundgoodizer passed with
  bypass off, wet 37%, supported settings and EQ gain retained. A standalone
  Convolver FST fell back to its installed original successfully.
- Actual Auto-Tune standard-preset import into the matching loaded class passed
  with module metadata resolution unavailable, preserving parameter values.
- Targeted package and installed-VST3 preset workflow gates also passed.
- Real 5/10/20-instance rack stress passed after the EQ gain change (186.72 s).
  Later changes are importer/UI/test changes; this is finite-output/PDC evidence,
  not sustained DAW CPU certification.
- Shipping module passed pluginval 1.0.4 level 5: six sample rates from 32 to
  192 kHz and seven buffer sizes from 32 to 2048 samples. The module hash remained
  unchanged after the renderer-only final QA flag.
- Pinned LOCAL Quick4 `da1ce7221fc81e6d1bd4658cb220a0a4a0ae81a5` passed with
  **129 real editor PNGs**, including imported EQ gain at 70/100/125% and the
  original/native header controls. The import audit checked 3,088 raw Flangus
  values with zero errors. No screenshot Actions were triggered.
- The matching protocol-6 worker passed its regression and provenance checks;
  C++ and Rust state capacity remains 2 MiB. The Angelic recording audit still
  measured 423 → 64 samples at 48 kHz for three native monitoring switches.

LOW LATENCY remains manual and saved per effect, preserving imported sound by
default as requested. VST3 latency/monitoring modes remain vendor-controlled.

Shipping VST3 SHA-256:
`e81ea655e760ae3b3f74ecbc31e45033085f1d0c9e6d319505f7c0090fb745d5`.
Worker SHA-256:
`e91165d741cf09f8c0d1d3292f9cc1cc4214bca90becc548e23e68e741a39d51`.

The packaged preview is `Skell-Preset-Original-FL-9714ed5-PREVIEW.zip`.
All **144 manifest entries**, including 129 UI PNGs, passed size/SHA-256 and
source/protocol identity verification. No private presets/audio/banks or vendor
DLLs are present. Archive SHA-256:
`2afc897ebafc18c2a893d572ae381cf3ebf445ecd92d7268e5341eee01d69c27`.

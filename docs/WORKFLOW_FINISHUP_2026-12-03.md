# Workflow completion and local validation — December 3, 2026

Compiled/captured source: `f31bb809e0fedc4b09fbb1753303ec9e0fa2e08f`.
Development branch: `feature/sound-match-r132-native-presets-20261202`.
Draft review: https://github.com/skellyruno/skell-preset-vst/pull/102.
Later documentation commits do not change the packaged implementation.

## Delivered behavior

- Editable native Limiter, Maximus, Soundgoodizer and Reeverb 2 controls, with
  physical-unit readouts, paging and package recall. Maximus exposes 59 controls
  over six pages. Existing native curves and unrelated state bytes are retained.
- Use Original FL loads the locally installed original effect with imported
  settings, retaining bypass/routing and rejecting an intervening slot edit.
  Original FL and hosted VST3 editors attach inside the selected slot; the
  separate-window option remains available.
- Installed VST3 presets resolve by complete class ID and restore component and
  controller state. Missing/wrong classes fail without replacing the current
  effect. Supported mixer imports also retain wrapped VST3 presets.
- Drop .skellpreset/.fst/.vstpreset/.vst3 files onto the rack with a visible
  target. Unnamed single native FSTs request their identity rather than guessing.
- Load DAW Plugin is available in Add and the rack context menu. FL Studio is
  currently the implemented provider; the label allows future providers.
- Reference loading retains bounded audio instead of decoding an entire long
  recording. Request-local immutable source/echo analysis reuse preserves the
  candidate search, separate-phrase validation and full-render safety checks.
- Match feedback uses 56–72 particles, 800–1060 ms travel, a short stagger and
  45 Hz UI updates; affected rack rows light on arrival. Presentation changes
  during analysis and animation do not edit the sound.
- Crimson and Chrome palettes and the theme-cache fix are retained. The
  previously approved performer and improved hands are preserved.

## Native/DSP and hosting checks

- All 113 ordinary native tests passed at 8a124e2 in 261.40 seconds. Later
  commits through f31bb80 change only the screenshot fixture. The compiled
  shipping module remains byte-identical.
- pluginval 1.0.4 strictness 5 passed, exit 0: 32/44.1/48/88.2/96/192 kHz and
  32/64/128/256/512/1024/2048-sample buffers, including editor, automation,
  state, bus and audio checks.
- Angelic mixer import and four installed-original conversions passed. All
  97 exposed controls matched (19/59/2/17), with bypass retained.
- Installed VST3 class-ID discovery, parameter recall, wrong-class rejection
  and preservation of the existing instance passed. The test fixture now uses
  the redirected local VST3 folder actually searched by discovery.
- Love Philter passed real installed DSP, fresh-state capture, automatic inline
  attachment, resize, detach/reopen, state replacement and deferred retirement.
- Love Philter offline/live output was sample-identical (max/RMS error 0).
  A 4.085-second synthetic render completed in 0.0531 seconds (76.87x), with
  zero missed packets. Main-processor 48/96 kHz, arbitrary blocks, cold recall,
  fixed PDC, sample-rate transition and failed-worker handling passed. This is
  a short local probe, not a measurement of an entire FL Studio project.
- Matching worker built and tested at f31bb80, protocol 4, pinned SDK
  e215efa9845b8eb07c59801ce68472d20df443cf; installed-data-path test passed.
  Worker provenance/architecture rejection checks passed.
- Previously completed unchanged Intelligence checks: 46 analysis tests,
  four export tests and 46 Node parameter-mapping cases passed.
- Separate full-rack DSP stress passed in 191.24 seconds. Together with the ordinary suite, all 114 registered native checks passed.

## Real UI review

Pinned LOCAL Quick4 da1ce7221fc81e6d1bd4658cb220a0a4a0ae81a5 passed at f31bb80:
4 primary and 88 auxiliary captures, renderer exit 0, zero renderer failures.
Actual compiled JUCE editor only; no mockups or screenshot Actions.
Reviewed native controls, Maximus page six, small Chrome view, Add/DAW picker,
drop highlight, and Match stream/arrival at both docks and three sizes.
The real Radio output text is readable: its former pixel assertion sampled
its signal-dependent ring instead. The assertion now samples the text, and
an actual Radio panel capture is retained. Match orb software paint measured
3.170 ms median / 10.660 ms p95 over 120 frames; this is not a DAW frame-rate claim.

## Reference-Match timing limitation

Controlled worker comparison on the same retained 20-second, stereo 44.1 kHz
recording, 428 candidates, independent-performance mode, valid accepted result:
source reuse off 66.776 seconds, on 67.990 seconds. Scores, candidate count and
full rendered output were exact matches. This does **not** demonstrate an
end-to-end speedup from caching on this recording. Do not advertise faster
reference fitting or an unmeasured accuracy gain. Hardware environment reports
AMD64 Family 23 Model 24 Stepping 1, AuthenticAMD, eight logical processors.
No owner recording or private preset is included in source or the package.

## Verified package

`dependencies/release-f31bb80-verified/Skell-Preset-Original-FL-f31bb80-PREVIEW.zip`

SHA-256: `d5a194bd9418ce4ce631ba7467711c9ebb795e103c5acd3482135ad7e9f08070`.
All 107 manifest entries verified against the ZIP, including all 92 images,
matching source IDs, worker protocol/provenance and module metadata.

VST3 module SHA-256:
`a1d5331d2575e8fc20731711d80dbd6b689a22c4e80b9b39b33de1a43a5e462b`.
Worker SHA-256:
`f894c0893b9399b14a0640c46352b86fd1a568dd01e3ee912539f76d073207e8`.
Renderer SHA-256:
`fd08750cc9a0b086b857d4cd256e72ff7f6b80577c10d082c6b9f78bb9343100`.

Copy the complete Skell-Preset.vst3 bundle, including SkellNativeWorkers, then
rescan in FL Studio. Installed original FL effects and the x64 VC++ runtime
are required. No Image-Line DLLs or banks are redistributed.

## Release boundary

This is the verified development preview for the owner's FL Studio scan and
project/listening acceptance, not a stable production certification. Keep the
PR draft. Immediate DAW-save freshness after native edits, complete native
transport/automation/sidechains, Vocodex carrier routing, sustained multi-instance
stress and physical project export still require acceptance. Original FL hosting
adds 1024 samples plus vendor PDC. In-process VST3 hosting is not crash-isolated.
Previously documented high-rate paced-worker misses remain a separate CPU gate.
Repository CI for the final push must be assessed separately from local checks.


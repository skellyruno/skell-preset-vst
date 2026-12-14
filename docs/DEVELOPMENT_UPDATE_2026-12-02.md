# Windows development preview - December 2, 2026

Follow-up: [the offline-export update](OFFLINE_EXPORT_2026-12-02.md) supersedes
this older preview's original-FL export restriction. Its archive remains preserved.

Verified plugin/UI code: `d2d7d35eea32fe06fa16a6899d3635b3eece26cf`.
This is a development preview; PR #99 remains draft. Documentation commits
after this revision do not change the packaged binary.

## Changes

- Love Philter's installed-data service now writes the expected bounded UTF-8
  path buffer. Its original DSP and editor load successfully.
- Selected original FL and installed VST3 effects automatically show their real
  interfaces inside Skell Preset. Native child windows use an opaque host and
  correctly scaled clipping panes. Fixed-size editors retain their native size;
  scrollbars expose controls beyond the available area. Separate-window actions
  and editor close/reopen remain available.
- The performer uses the original body and crossed-leg pose, retaining the
  improved hands. Skull/jaw shading, microphone grip and feet have modest
  refinements. The rejected full-body redesign is superseded.
- Successful Match, reference, refinement and Polish application can send a
  short particle stream to the rack. Before/after slot settings and physical
  order determine the highlights. Empty-to-empty resets do not highlight an
  effect; removed effects can highlight their vacated row. Global-only changes
  use the rack header. The animation has fixed storage, no audio parameters,
  and stops when complete or dismissed.
- Match validation ignores only window scale, theme, dock, previous UI mode and
  graph presentation. Actual parameter, bypass, routing, preset and native-state
  edits still invalidate stale work. Undo retains full snapshots.
- Match's default placement mirrors away from a right-docked rack; manual
  placement remains supported. Layout refreshes keep particles visible.

## Local verification

Windows x64, JUCE 8.0.12, Release build in the persistent native workspace.
The actual JUCE editor was captured locally; no screenshot workflow ran.

| Check | Result |
| --- | --- |
| Main VST3, renderer and native diagnostic targets | Compiled successfully |
| Match sound-state / changed-slot regression | Passed |
| Real Match application with resize, theme and dock changes during analysis | Passed |
| Real parameter edit during Match analysis | Edited rack preserved |
| Match trail and arrival captures | Both docks, 818/1168/1460 pixels; sound state unchanged |
| Quick4 and UI interactions, plus Match/motion/original-FL audit | Four default scenes, zero failures |
| Performer motion | 39/39 adjacent frames changed; live/rest captures at three sizes |
| Original Love Philter and Limiter | Nonzero DSP, 88 wet / 0 missed packets each, bounded state capture/restore, deferred replacement |
| Original editor lifecycle | Automatic attachment, resize, detach and reopen passed for both effects |
| Installed ComebackKid and Skell Spacer Native DEV VST3 | Automatic inline attachment at three sizes through two editor lifecycles; native scrolling passed |
| Owned nested VST3 fixture | Load, transport, audio, PDC, state and deferred replacement passed |
| Native preset package/security regression | Passed |
| Preview ZIP | CRC, exact inventory, 13 file hashes, metadata, main/worker identity and source revision passed |

The earlier portable DSP suite passed 79/79 before these GUI changes. The
previous pushed revision's Linux/Windows core, portable, sanitizer, native-host
and Windows VST3 CI checks passed; this does not certify newer pending CI runs.

Local evidence is under `dependencies/ui-d2d7d35` and the corresponding
`ui-d2d7d35.log`, `final-d2d7d35-*.log`, `host-d2d7d35.log`,
`package-d2d7d35.log`, and `match-final-build.log`. These generated files are
not shipped as source. Reproduce the opt-in UI checks with the compiled real
renderer: `--output <folder> --match-feedback-audit --motion-audit --original-fl-audit`.

## Preview and remaining gates

Local archive: `dist/skell-preset-d2d7d35-preview/Skell-Preset-Original-FL-d2d7d35-PREVIEW.zip`.
SHA-256: `fcbffe210070104028c73ab427266a1345324a34aab896849501bb251d51e3cc`.
Keep the complete VST3 bundle and its `SkellNativeWorkers` helper together.
No vendor DLL, bank, private recording or native state is distributed.

Physical FL Studio scan, project reload and listening still need verification.
Original hosting adds 1024 samples plus vendor latency; offline rendering,
immediate-save freshness after native edits, full native transport/automation,
sidechains, sustained CPU/multiple-instance behavior and crash/freeze stress
remain release gates. Vocodex's silent default/routing remains unvalidated.
Software stage capture measured roughly 63 ms median / 80 ms p95 on this run;
that is neither a DAW frame-rate result nor an animation-performance claim.

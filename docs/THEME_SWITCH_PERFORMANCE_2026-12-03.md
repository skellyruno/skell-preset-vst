# Theme switching: 2026-12-03

The editor retains cemetery, floor and audience artwork for each palette at
the current geometry. Previously every switch discarded that artwork, and
the control tree received two consecutive LookAndFeel changes. Theme changes
now apply one style notification pass, skip redundant requests for the active
theme, and reuse warmed artwork. Image generation stays on the message thread.
Resizing releases the previous geometry's images, so repeated switches cannot
grow the cache without bound. Cached images use CPU storage.

The palette button cycles Obsidian (0), Crimson (2), Chrome (3). The retired
Cream ID (1) still loads as Obsidian. No automation or module IDs changed.

## Measured comparison

Baseline: `4ee8133e33d5ec2838fd6681dd8fff7ab8de6758`.
Patched build: `20a6f194fb5e23db09cada28ebd832ef63c1c4d1`.
Windows x64, Ryzen 5 3450U, four cores/eight logical processors. The actual
compiled JUCE editor was prepared at 48 kHz/512 samples, with no audio callback
running. Each view used eight alternating Obsidian/Crimson switches at 70%,
100% and 125%. The same benchmark additionally checked the three-theme cycle.

| View | Handler mean, before → after | First software repaint mean, before → after |
| --- | --- | --- |
| Stage | 6.72 → 5.10 ms | 583.72 → 78.63 ms |
| Effect editor | 7.36 → 4.76 ms | 30.04 → 26.13 ms |
| Preset browser | 7.40 → 5.05 ms | 28.51 → 24.15 ms |

These are local offscreen software-paint measurements. The baseline includes
native GPU-image readback into the software target; the results must not be
reported as physical FL Studio frame times or an equivalent percentage speedup
inside a DAW. Cold theme rendering still has a cost, and this does not promise
zero UI latency. In particular, the editor's measured maximum repaint did not
improve in this short run. See the [aggregate evidence](validation/theme-switch-2026-12-03.json).

## Verification

- Windows VST3 and actual JUCE renderer built from the patched commit.
- All 126 switch measurements preserved sound parameter values. Once warmed,
  switching between all three palettes caused zero stage-image rebuilds.
- Local pinned Quick4 contract passed; four main scenes and 65 additional
  captures passed. Inspected Obsidian stage, Chrome stage at 100%, Chrome editor
  at 70%, Crimson stage at 125%, Crimson editor at 70%, and Skellay controls.
- Pluginval 1.0.4, level 5, seed 132: six sample rates from 32–192 kHz and
  seven block sizes from 32–2048 samples; success and process exit 0, including
  editor creation/destruction and DLL unload.

The theme benchmark is opt-in: run `SkellPresetUIRenderer --theme-switch-audit
--output <new-folder>`. It emits timing JSON without screenshot files. Routine
visual capture continues through local Quick4. Physical FL Studio theme
switching while playing a project remains a separate acceptance check.

# Skell-Preset development agent rules

- Follow ../SkellCore/AGENTS.md where available and the shared SkellWorld/AGENTS.md.
- Real current UI means the actual JUCE SkellPresetAudioProcessorEditor
  compiled from a named exact Git commit. No mockup images or prior commits
  may be presented as current.
- Routine screenshots use LOCAL Quick4 only; do not trigger screenshot
  GitHub Actions. Windows VST3 CI may compile renderer source but must not
  capture images.
- Shared launcher: skellcore-vst-template/quick4.ps1 (Windows) or quick4.sh
  (Linux), feeding the persistent Quick4 workspace. See
  docs/LOCAL_UI_SCREENSHOTS.md and docs/UI_RENDERER.md.
- The renderer's default invocation captures the four Quick4 scenes; use `--output <folder>` to choose the destination and `--full` only for the complete deep visual audit. Do not pass an unsupported `--quick4` switch.
- Owner direction 2026-11-26: one rack workspace with a moon-triggered stage drawer for Tone/Punch/Space/Grit and Input/Mix/Output. Retain legacy mode values and all automation IDs/VST3 IDs; never change audio during UI navigation.
- Owner-approved pre-release exception (2026-11-23): remove 16 unwanted factory
  Adlibs and compact host program indexes; retain Digital Bones, all other
  factory recipes, personal files, DSP module IDs and APVTS parameter IDs.
- Maintain Windows VST3, real DSP, low-latency, CPU and FL Studio gates
  independently from visual capture. Keep PRs draft until verified.

- Latest owner correction (supersedes prior layout): Power is the rightmost header control, after Settings. Remove the dedicated Live Stage button. The wordmark returns to the stage; presets sit immediately beside undo/redo. Keep the logo theme switch separate. Verify the exact order at all UI scales.

- Empty effect slots use the native category chooser and existing searchable library; browsing must never change the selected slot until a real effect is chosen. Do not restore the single floating plus on an empty face. Sidechain must remain a direct signal/target/link workflow; no decorative cable maze.

- Owner correction: clean header with preset, undo, redo, Settings and Power aligned to the right. No header latency/signal-path readouts. Wordmark sits close to tagline; version under the final ET. Rack removal is an X, not a bin. No separate stage output peak/readout or waveform rail; actual audio can light the stage. Keep the moon arrow. Use the owner-provided comp-live, eq-live, sat-live and reverb-live references for measured effect visual layouts, not prerecorded graph animations.

- Owner correction: move the live input/output peak meters into the header gap between branding and presets, with a shared dBFS scale. Remove the footer meters and their rail. Keep header latency/signal-path readouts removed.

- Owner correction: header peak meters have no numeric labels or dBFS text; keep measured IN/OUT bars, with a tight four-pixel gap between preset, undo, redo, Settings and Power. Default browser opens aligned under preset controls, clear of the rack; retain manual browser positioning and either rack dock. Anatomical reference: OpenStax Anatomy & Physiology 2e, sections 7.1 and 8.1; original procedural contours, no downloaded art.

- Owner workspace: hover/click either rack border to collapse or restore. Native effect focus expands a measured view rather than stretching controls. Lateral visual edges toggle actual sidechain routing; bottom vertical handle toggles sound controls. Presentation only. Anatomy references: https://openstax.org/books/anatomy-and-physiology-2e/pages/7-1-divisions-of-the-skeletal-system and https://openstax.org/books/anatomy-and-physiology-2e/pages/8-1-the-pectoral-girdle . Original vector geometry.

- Owner correction: bare chevrons, no boxes; rack edges are hover/focus only and full-width native effect visuals alone retain faint navigation hints. Replaced the old front-facing stage performer with original three-quarter skull and articulated asymmetric anatomy; anatomy reference: https://openstax.org/books/anatomy-and-physiology-2e/pages/7-2-the-skull . Keep audio-reactive jaw movement and cached body rendering.

- Owner correction: visual navigation chevrons are hover-only, restricted to the stage and expanded live visual bounds. Ordinary effect faces and routing pages must have no visual arrow hit targets. Rack hide/restore remains independent of the active editor, on both actual physical borders, without covering the rack scrollbar. Test real component hit targets and hover pixels.

- Owner 2026-11-27: unified header faces and alignment; order preset / Match / undo / redo / settings / power. Match runs as a compact overlay on the actual live stage. Analyze dry input locally, preserve rack until sufficient audio, add an undo snapshot before applying, support isolated dry/reference files and retry. Do not claim voice/stem classification or exact vendor/artist matching from coarse measured statistics.

- Owner 2026-11-27: Match must be draggable, use the same original Hub radar/artwork as SkellyMotion, retain a visible stage performer and compact actions. Align IN/OUT meters with the header switches and unify rack MIC/stereo hardware. Preserve approved audience composition and keep all stage animation on the UI thread; no generated mockups.

- Owner 2026-11-27 follow-up: Match opens centered, 25% larger in each dimension, remains draggable, uses the Skell Preset theme accent, and animates a breathing particle sphere during analysis. Preserve original Hub artwork for completed/attention states. No generated images or new DSP workload.

- Owner follow-up: the preset browser is now a docked workspace page, not a draggable or resizable modal. Fill the stage workspace on either rack dock; preserve the header, meters, rack and audio state. Ignore legacy floating browser coordinates, retaining recents and list preferences. QA artist placeholders are renderer-only and must never be shipped as real presets.

## Quick4 repository standard (staged adoption)

Use the pinned Quick4 revision in `.quick4/project.json` and the [shared Quick4 standard](https://github.com/skellyruno/quick4/blob/da1ce7221fc81e6d1bd4658cb220a0a4a0ae81a5/docs/REPOSITORY_STANDARD.md). Run `python /local/quick4/quick4.py --quick4-tool repo_contract --project . --juce /local/verified/juce --build /local/offline-build`. Resolve all findings, reuse exact cached dependencies and run the appropriate native renderer, inspect/fix/recapture actual scenes, and retain DSP, preset, timing and Windows/FL Studio evidence. Preserve existing project-specific instructions, approved UIs, automation IDs, states and production workflows. A staged contract is not a passed build or release; never merge unverified changes.


The verified rollout renderer uses `--preset-protocol legacy-extras` in `tools.project_audit`. Use the exact switches in the repository contract; do not substitute a newer renderer's protocol. Exact rollout source compilation and real captures passed; physical FL Studio verification remains outstanding.

**Consolidation note:** `.quick4/project.json` records the historical audited main revision 339bbd9, not the current release candidate. Reinspect the candidate with the matching JUCE and pinned dependencies and update evidence only after exact-revision capture. The historical legacy-extras protocol must be checked against the current renderer before invocation.

## Owner decision — unified native-first Sound Match (2026-12-07)

**One engine, one optimization, one winning preset.** This supersedes any previous workflow that creates offline-only winners and then reconstructs them in plugin DSP. Do not repeat that migration cycle.

- SkellCore is the authoritative DSP implementation. Sound Match proposes parameters, analyzes references and scores candidates; it must not implement a second production audio renderer. Skell Preset and Live Match consume the same native implementation and exact serialized preset.
- Every new release-oriented candidate must be an actual importable native preset BEFORE it is scored. Render the candidate through the existing SkellPresetAudioProcessor preview path (SkellPresetAlchemistRender --preview-preset) or an independently verified identical shared native engine. Never substitute Python, SciPy, Pedalboard or research FIR approximations as the audio renderer when the native renderer is missing. Offline analysis, parameter search, and research experiments remain allowed, but experimental audio scores are not eligible production winners.
- Use the exact same preset bytes for scoring, listening, validation, cache delivery and playback. Require pinned renderer/build and package hashes, real processor import/state/PDC parity, unchanged geometry, peak safety including +6 dB stress, component and held-out nonregression, and independent takes before promotion. No conversion or second fit after selection. If the DSP needs improvement, change the shared engine first, validate the plugin consumer, then optimize directly against that engine.
- Preserve all historical offline winners, approved anchors, preset/automation IDs, factory bank and production state. Keep a master vocal-wide ledger separating historical recorded scores, reproducible native scores and owner approval. A worse native experiment never overwrites a stronger historical benchmark. Compare retained native baselines on the same renderer/source/metric; if a baseline is missing or unsafe, record the blocker rather than replacing it. No score relabeling, fabricated validation or unqualified cache publication.
- At the beginning of EVERY Sound Match session, recover the latest Library checkpoint and Quick4 kit, read this rule and the active draft PRs: Sound Match #2, Skell Preset #102, SkellCore #55. Resume exact branch heads. Prioritize all vocal families toward 0.500, shared engine integration, independent validation and efficient native playback; do not spend another campaign fitting offline-only winners for later reconstruction.
- Keep the existing R157–R163 research as historical experiments, not a second authoritative engine. Move useful DSP into SkellCore only after testing compatibility, source provenance and actual consumer behavior. Do not merge unverified work into main or publish private audio, coefficients or models.

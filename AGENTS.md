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
- Preserve Simple mode Tone/Punch/Space/Grit and remove them ONLY from
  Advanced. No UI code may rename any automation parameter, factory ID,
  VST3 ID, or saved FL Studio state.
- Maintain Windows VST3, real DSP, low-latency, CPU and FL Studio gates
  independently from visual capture. Keep PRs draft until verified.


## Quick4 repository standard (staged adoption)

Use the pinned Quick4 revision in `.quick4/project.json` and the [shared Quick4 standard](https://github.com/skellyruno/quick4/blob/da1ce7221fc81e6d1bd4658cb220a0a4a0ae81a5/docs/REPOSITORY_STANDARD.md). Run `python /local/quick4/quick4.py --quick4-tool repo_contract --project . --juce /local/verified/juce --build /local/offline-build`. Resolve all findings, reuse exact cached dependencies and run the appropriate native renderer, inspect/fix/recapture actual scenes, and retain DSP, preset, timing and Windows/FL Studio evidence. Preserve existing project-specific instructions, approved UIs, automation IDs, states and production workflows. A staged contract is not a passed build or release; never merge unverified changes.


The verified rollout renderer uses `--preset-protocol legacy-extras` in `tools.project_audit`. Use the exact switches in the repository contract; do not substitute a newer renderer's protocol. Exact rollout source compilation and real captures passed; physical FL Studio verification remains outstanding.

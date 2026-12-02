# Original FL hosting integration milestone

This continues PR #99 from `1dda9272beafa369456d6831edb9f19f27da2e20`.
It is development work, not a release certification.

This milestone's pending editor/follow-up notes below are historical.
[December 2 verification](DEVELOPMENT_UPDATE_2026-12-02.md) supersedes them:
automatic FL and VST3 inline display, Love Philter, the restored performer and
Match feedback are now implemented and locally tested. Physical DAW and
remaining audio/hosting gates are still open.

## Implemented

- Fixed the trial bridge's three invalid JUCE `toStdWString()` calls with supported UTF-16 conversions. JUCE remains 8.0.12.
- Added original FL effects to the main rack as appended module 58 and appended per-slot `originalFl` flags. Prior module and automation IDs remain intact.
- Reused the existing installed-effects index and Studio SDK worker. The main browser now distinguishes Skelly effects, installed VST3 and original FL effects, with search, rescan and machine-local custom FL installation folders. Discovery is explicitly marked unverified compatibility.
- Workers are located beside the installed VST3 module. `SKELL_NATIVE_WORKER_FILE` stages the matching worker inside the bundle; the environment override remains for development.
- Added bounded protocol-v3 native state capture/restore. Original DLL paths are resolved from saved identities against trusted local installations; serialized DLL/executable paths are not launched.
- Worker startup and initial native-state capture precede publication. Failed loads retain the old audio insert. Original instances and mappings are retired after audio leases finish. Windows job objects contain child failures and terminate workers when the parent dies.
- The audio path uses fixed storage, nonblocking packets, PDC-aligned dry fallback and an optional 64-sample loss/recovery fade. Vendor state APIs and original editor windows remain in the worker.
- Native loading commits through the existing undo history once the initial state is available. Windows process implementation is private to a C++ implementation file, avoiding Win32 macro pollution of DSP/UI headers.

- Added automatic embedding of the real worker-owned FL interface in the selected main slot, with clipping, scrollbars and a separate-window action. Parenting/positioning requests are posted to the worker; no vendor GUI calls occur on the DAW audio thread. Embedded attachment and final visual checks are pending.
- Added a preview packager that verifies x64 modules, strict VST3 metadata, matching helper staging, source commit and SHA-256 manifests. CI combines matching main/worker artifacts only after their independent build jobs succeed; it does not capture images.

## Compiled

Local Windows x64: the isolated JUCE bridge VST3, isolated VST3 worker and pinned Studio native Rust worker compiled. A workspace-local Rust toolchain and checksum-verified libclang dependency were recovered without modifying the system PATH. The main integrated VST3, actual UI/audio harnesses, package tests and original-host probe compiled successfully at c2e85f2. The subsequent automatic embedded FL view is being rebuilt and must pass attachment/lifecycle tests before packaging.

## Tested

Do not treat discovery or compilation as successful original plugin operation. The owned runtime probe tests Unicode path conversion, bounded state decoding, actual returned wet packets, native state capture/restore and held-reader replacement. The original Limiter and Love Philter both return nonzero audio, capture/restore state and open/close/reopen their real interfaces. Love Philter's empty-filename failure is fixed by the bounded installed-data path buffer service. See the compatibility matrix for other observed results and limitations. Portable regression suite: 79/79 passed before the editor addition; native package, owned VST3 probe and UI smoke also passed at c2e85f2.

## Failed

The original isolated-host CI failed at JUCE wide-string conversion. Local compilation now passes that source. The first main integration exposed legacy Win32 `small`/`near` macros in UI headers; process APIs were moved out of public headers. No diagnostics were suppressed.

## Blocked

No hard external blocker has been established for the initial Windows native-host milestone. Physical-host and original-plugin behavior remain separate verification gates.

## Unverified and remaining

- Real original-plugin/editor compatibility and physical FL Studio/other-DAW reload/listening.
- Freshness of asynchronous cached state when a DAW requests save immediately after a vendor edit. Captured state is bounded and preserved, but instantaneous save fidelity is not certified.
- Sample-accurate transport, looping, native automation mappings and sidechain services. Workers currently receive BPM and play/stop only.
- Offline rendering is explicitly unsupported; the active original-worker path reports the condition and does not silently substitute dry audio. Real-time capture is required for this trial.
- Dynamic native PDC and sample-rate transitions, crash/freeze/recovery stress, sanitizer/pluginval, sustained CPU and multiple-instance scaling.
- Exact-commit Quick4 captures of the new browser, original effect and missing-effect faces.

Transport remains 512-sample packets and a 1024-sample delay plus native PDC. At 48 kHz the transport alone adds 21.33 ms. Lower-latency configurations require measurements before changing that protocol.

The existing public-SDK host includes an experimental undocumented FL context shim. Isolating it limits DAW damage; it does not establish universal compatibility or license-related behavior. No vendor DLL, bank, private preset or audio is included.

Follow-up order from the owner: after this original-host integration, make loaded VST3 editors appear inline automatically; performer refinement remains after that. Neither follow-up is completed by this milestone.

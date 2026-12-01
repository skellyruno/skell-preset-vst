# Original FL hosting integration milestone

This continues PR #99 from `1dda9272beafa369456d6831edb9f19f27da2e20`.
It is development work, not a release certification.

## Implemented

- Fixed the trial bridge's three invalid JUCE `toStdWString()` calls with supported UTF-16 conversions. JUCE remains 8.0.12.
- Added original FL effects to the main rack as appended module 58 and appended per-slot `originalFl` flags. Prior module and automation IDs remain intact.
- Reused the existing installed-effects index and Studio SDK worker. The main browser now distinguishes Skelly effects, installed VST3 and original FL effects, with search, rescan and machine-local custom FL installation folders. Discovery is explicitly marked unverified compatibility.
- Workers are located beside the installed VST3 module. `SKELL_NATIVE_WORKER_FILE` stages the matching worker inside the bundle; the environment override remains for development.
- Added bounded protocol-v3 native state capture/restore. Original DLL paths are resolved from saved identities against trusted local installations; serialized DLL/executable paths are not launched.
- Worker startup and initial native-state capture precede publication. Failed loads retain the old audio insert. Original instances and mappings are retired after audio leases finish. Windows job objects contain child failures and terminate workers when the parent dies.
- The audio path uses fixed storage, nonblocking packets, PDC-aligned dry fallback and an optional 64-sample loss/recovery fade. Vendor state APIs and original editor windows remain in the worker.
- Native loading commits through the existing undo history once the initial state is available. Windows process implementation is private to a C++ implementation file, avoiding Win32 macro pollution of DSP/UI headers.

## Compiled

Local Windows x64: the isolated JUCE bridge VST3, isolated VST3 worker and pinned Studio native Rust worker compiled. A workspace-local Rust toolchain and checksum-verified libclang dependency were recovered without modifying the system PATH. Main integrated VST3 and original-host probe are being rebuilt after the implementation split; their result must be recorded before distribution.

## Tested

Do not treat discovery or compilation as successful original plugin operation. The owned runtime probe tests Unicode path conversion, bounded state decoding, actual returned wet packets, native state capture/restore and held-reader replacement. Actual plugin results and exact commits belong in the compatibility matrix when observed.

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

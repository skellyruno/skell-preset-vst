# Experimental Windows x64 bridge (not production)

The main Skell Preset rack now has its own **FL Studio** installed-effect
browser and matching native-worker staging through `SKELL_NATIVE_WORKER_FILE`.
It does not require users to load this separate bridge or import an FST.
See [main integration status](../../docs/ORIGINAL_FL_INTEGRATION_2026-12-01.md)
and [observed compatibility](../../docs/ORIGINAL_FL_COMPATIBILITY.md).
The instructions below describe the older standalone trial harness.
Use `build-studio-worker.ps1 -RunTests` to exercise the worker path-service
regressions before building. Current main/native state protocol is version 4.
The main rack supports bounded offline rendering; see
[verified export behavior](../../docs/OFFLINE_EXPORT_2026-12-02.md).
The separate legacy trial described below retains its historical limitations.

This is a separate test VST3 that can be loaded into Skell Preset using its existing External VST3 slot. It does not replace a stock module or remove the in-process FloopHole guard. Selected installed FL x64 effects use Studio's existing public native SDK host in a separate process; FloopHole runs in a separate JUCE process. Each worker owns the original plugin's actual editor window. The bridge does not load third-party DLLs into FL Studio itself.

Build with the already recovered JUCE 8.0.12:
```powershell
cmake -S tools/isolated-host -B build-isolated -DJUCE_PATH="C:/path/to/JUCE-8.0.12"
cmake --build build-isolated --config Release --parallel 2
# Reuse the exact existing Studio checkout and Rust cache:
./tools/isolated-host/build-studio-worker.ps1 -StudioCheckout C:/path/to/pinned-studio -OutputDirectory C:/SkellTrialWorkers
```
The Studio pin is e215efa9845b8eb07c59801ce68472d20df443cf. Preserve its GPL notices and provide corresponding source if distributing the worker. Do not distribute Image-Line DLLs or banks. Set SKELL_NATIVE_BRIDGE_DIR to the local folder containing both worker executables before starting FL Studio, or place them in the local Skell/NativeBridge application-data folder. Install the separate trial VST3 in your usual VST3 folder. Start an empty test project, add Skell Preset, choose External VST3 > Skell Isolated Bridge Trial, stop transport, then select an automatically discovered FL effect and click Load selected FL effect, or select the installed FloopHole bundle. Use FL folder only for nonstandard installations. Wait for Online before pressing play. Open original editor launches its real worker-owned window. Never use a valuable session for this initial trial.

Transport is 1024 samples plus plugin PDC. The parent never waits for audio IPC; late packets use aligned dry and are counted. Startup timeout 15s; each child is assigned to a kill-on-close Windows job before it starts. Job assignment failures reject the launch. Parent never runs a third-party native editor. One worker per bridge instance; sample-rate or dynamic native PDC changes fail closed. A heartbeat watchdog stops an unresponsive isolated process after three seconds; audio uses latency-aligned dry. Native workers receive basic BPM and play/stop snapshots. Current limitations: no saved third-party state, no sample-accurate transport, automation or sidechain IPC, no offline faster-than-real-time rendering, no click-free packet loss crossfade, no worker restart in same instance. This is not a production hosting solution. Only folder discovery and portable transport tests establish local evidence; Windows compilation, actual original plugin/editor behavior, real FL Studio audio, lifecycle and latency stress tests are pending. Discovery is not a compatibility guarantee, and the separate trial is not yet a dedicated main-rack FL browser. Install the matching version-2 bridge and both workers together. No license checks are bypassed.

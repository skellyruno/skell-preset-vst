# Original FL offline export - December 2, 2026

Verified processing/worker code: `7aa522a56c6fea5ebc55262be08b264e02d50649`.
Later documentation-only commits retain this compiled code. This replaces the
previous preview's original-FL offline-export restriction. PR #99 remains draft.

## Behavior

Original FL workers previously silenced non-realtime blocks. Offline rendering
now waits for the exact completed wet packet and immediately continues; it is
independent of song playback time. Fixed 512-frame packets, transport PDC of
1024 samples, native plugin PDC, automation IDs and VST3 IDs are unchanged.

Only offline calls use the bounded event wait. Playback keeps its nonblocking
transport and established worker sleep/poll scheduling. Export failures latch a
diagnostic and silence the affected processed output; they cannot silently pass
an unprocessed dry packet as successful rendering. The production packet wait
is bounded to five seconds, with earlier failure on a dead worker or missing
sequence. Repeated blocks after failure do not repeat the wait.

Non-realtime preparation captures fresh native state when the live worker is
available, restores workers at the requested sample rate, and waits for readiness
before rendering. It does not require a GUI message pump. New original effects
initialize through their own native saved-state codec. Both fresh and restored
instances reset DSP after loading state and reapply transport context before
publication. This fixes observed fresh-versus-restored differences in Love
Philter's pattern phase and Reeverb 2's defaults. Existing saved payloads are
loaded unchanged; Skelly factory DSP/recipes and parameter identities are intact.

Protocol 4 adds named request/completion signals and an explicit offline mode
bit. Install the matching main VST3 and worker together; old previews retain
their previous restrictions.

The VST3 build refreshes the staged helper even when only the worker changes and
the main DLL is already current. Preview packaging also copies and verifies the
matching helper explicitly.

## Measured local validation

Windows x64 Release, JUCE 8.0.12, FL Studio 2025 installed effects, AMD Ryzen 5
3450U / 8 logical processors, 48 kHz stereo. Each short synthetic fixture contains
4 seconds of two-tone input and 4096 trailing samples: 4.085 seconds total.
The offline input uses varying buffers from 1 to 8192 samples; the worker always
receives 512-frame packets. Startup/state preparation is excluded from these
render timings. They are individual-effect measurements, not whole-song or
physical-DAW speed guarantees.

| Original effect | Offline wall time | Audio / wall time | Wet / missed packets | Max / RMS error vs live-path reference |
| --- | ---: | ---: | ---: | ---: |
| Fruity Limiter | 0.0452 s | 90.40x | 381 / 0 | 0 / 0 |
| Fruity Love Philter | 0.0493 s | 82.85x | 381 / 0 | 0 / 0 |
| Fruity Delay 3 | 0.0771 s | 52.98x | 381 / 0 | 0 / 0 |
| Fruity Reeverb 2 | 0.1120 s | 36.48x | 381 / 0 | 0 / 0 |

The reference uses the nonblocking live processing path with a completion
barrier and pacing **outside** its audio callback. Initial normal-priority
wall-clock reference attempts suffered scheduling drops; this test therefore
establishes audio parity, not realtime scheduling/CPU certification. No tolerance
was relaxed to obtain the zero-error results.

All four also passed actual processor rendering at 48/96 kHz with 8192-sample
blocks, cold project restoration without message dispatch, stable PDC at each
rate, finite nonzero output, child-process death, and a bounded stalled-worker
event timeout (about 29-34 ms using the test's 30 ms limit). Limiter reports 1120
samples at 48 kHz and 1216 at 96 kHz; the other tested defaults report 1024.

Portable regressions passed for exact stereo timing/PDC, irregular blocks,
live/offline switches, absent workers and invalid wet data. The existing live
transport regression and Rust installed-path regression passed. Love Philter
and Limiter retained automatic native editor attachment, resizing, detach/reopen,
bounded state restore and held-reader replacement after the initialization fix.

Local evidence: `dependencies/offline-7aa522a-*.log`,
`offline-final-native-build.log`, and `offline-canonical-worker-build.log`.
Reproduce installed-effect checks with `SkellPresetOfflineHostProbe.exe "<effect>"`;
`--signals-only` needs no installed effect and is included in Windows CTest.

## Remaining release gates

Physical FL Studio scan, export and listening; other original effects and
user-edited native states; full native musical-position/automation/sidechain
services; long tails, sustained load and multiple-instance stress remain open.
General immediate DAW-save freshness is not certified, including hosts that
destroy workers before offline preparation can capture their latest state.
Vocodex routing remains unvalidated. Keep this as a development preview.

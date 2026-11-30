# Compact context menu, history batching and memory reclamation (R5)

Baseline `4fbfb5bd1af6625572bdd54bafd44fb40d060414`, draft PR 90. Preserve native IDs, existing recipes and automation. No changes to delay ranges or factory sounds. No private audio or artwork committed.

## Implemented
- Rack context menu 174 x 208 logical px instead of 202 x 244; shared layout and hit-test bounds, all eight actions, tests for row edges/gaps and docking.
- PreparedBuffer reclaims high-water capacity on a smaller prepare geometry. Same-size reuse; zero allocations in tested delay process paths. Classic delay, detector/PDC histories, doubler, fractional modulation, room, vocal, ducking and studio delay histories use it. This does not reduce initial full-size reservations; immediate effect automation remains supported.
- DetectorHistory::pushBlock uses contiguous spans and absent-bus fills; pre/post-MIC/external histories remain complete before processing the rack, even when sidechains are inactive. Tests cover wrap, oversized/zero chunks and nonfinite values.

## Verification
Offline pinned JUCE 8.0.12 kit checksums pass; serial compilation resolves earlier memory limit. Native Release Linux VST3 and UI renderer linked through CMake. Audio diagnostic renderer linked with exact matching UI-target JUCE object commands (17 module source compilations identical except object/dependency paths); processor and renderer source compiled from this revision. Unchanged comparison compiled all nine original processor/UI translation units and audio harness against original headers with same compiler flags and reused unchanged JUCE/assets. 70/70 portable tests, 68/68 fast/general native parity tests, new buffer ASan/UBSan strict tests pass. Quick4 full 189/189, extended 471/471, standard 4/4 and extras pass. Recovered verified build-only catalog artwork from cache, rematerialized 39 presets/5 covers and rebuilt renderer/VST3; actual populated cascade and compact menu visually checked. No screenshot mockup.

Classic stereo delay storage at 192 -> 48 kHz 1536016 -> 384016 bytes; direct StudioDelay 9331280 -> 2332880 bytes. No same-geometry or realtime allocations/frees in dedicated test. Isolated history writes three stereo rings, two active and one absent, 200000x256 frames; three scalar vs batched timings (s) .153404/.056420, .153721/.059742, .158841/.057896, identical checksum 10218.472350127995. Shared environment; isolated kernel result, not a full rack speedup.

## Same-host paired sustained timing
Xeon 8370C Linux container, pinned logical CPU 2, GCC Release, 256 samples, 16 populated effects, 250 ms warmup; three alternating two-second runs, serialized actual processBlock. Median mean callback budget fraction and p95; aggregate missed deadlines. Input generation outside timing; build/test workers not running during paired measurements. Shared host timing can vary. All output peak/sum and PDC diagnostics identical. No claim of exhaustive sample parity against prior version based on checksum alone.

| Load | R4 avg | R5 avg | R4 p95 | R5 p95 | R4 misses | R5 misses |
|---|---:|---:|---:|---:|---:|---:|
|20 x 48 kHz|.60682|.59709|.76665|.72453|13/1125|15/1125|
|10 x 96 kHz|.64475|.61516|.84579|.75047|53/2250|23/2250|
|20 x 96 kHz|1.28308|1.25559|1.77600|1.75091|2250/2250|2245/2250|

New ten-second unpaired run averages .77557/.76259/1.71973 and misses 107/1875, 524/3750, 3750/3750 respectively. Different host performance than previous session; compare only paired numbers for this batch. Extreme deadline stability not solved. Standard Windows/FL host validation remains outstanding.

## Alchemist R3 listening candidate (not promoted)
86 portable kernel candidates on the recovered archived same-take 15s 44.1kHz excerpt; select on .8-5.7s only, then evaluate 6.1-10.4s and 10.8-14.4s reserved sections. Previously reused recording, not independent blind matching. R2/R3 rendered via actual processor --preview-preset, 132 samples latency compensation, 661500 frames. Direct kernel vs native RMS residual <8e-8. Multi-resolution spectral and active 20/200ms envelope dB MAE:

| Window | R2 spectral / 20ms / 200ms | R3 spectral / 20ms / 200ms |
|---|---|---|
| train | 4.075065 / 2.235397 / 1.337499 | 3.832226 / 1.808672 / .912637 |
| validation | 4.257721 / 2.218548 / 1.215761 | 4.038849 / 1.876468 / 1.158407 |
| test | 3.795531 / 2.141055 / 1.079224 | 3.643245 / 1.811128 / .898980 |
| full | 4.069570 / 2.206170 / 1.284447 | 3.868357 / 1.832701 / 1.010080 |

Reference -14.261 LUFS, R2 -14.743, R3 -14.938. Estimated 4x true peaks -1.699 and -1.191 dBTP. Two additional ten-second recordings tested at nominal bounded input and +/-6dB, both trials 12 renders total; finite outputs, R3 worst estimated peak -1.205 dBTP, no clipping. No matching target for those two recordings: stability/level evidence only. R3 is quieter and has less headroom on reference; listening and independent matching still required. Factory Alchemist and original R2 untouched. Keep R3 as a separate audition preset.

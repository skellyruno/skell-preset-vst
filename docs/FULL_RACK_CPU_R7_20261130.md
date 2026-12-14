# R7 full-rack CPU verification — 2026-11-30

Baseline: ead1a28a1589e18cca42486b3e5ce8d16a0bbcc5. Candidate retains preset recipes, IDs, delay capacities and original DSP operation order. Changes: exact cached compressor gain and conservative threshold bypass, cached chorus weights, normalized flanger phase, packed room comb storage and SSE2 with scalar fallback, settled-off MIC shortcut, untouched parallel-return zero history advancement. Parallel history shortcut disables after first use; existing tails remain processed. New diagnostic reports thread CPU and elapsed callback time separately on Linux.

## Same-host paired measurements

O2 native JUCE 8.0.12 build, pinned CPU core 2, 256 samples, 16 populated slots per rack, three alternating two-second runs each. Median of per-run average elapsed callback budget percentages, p99 median, total missed deadlines across runs. Output checksums, peaks and latency identical between each baseline/candidate pair.

| Workload | Average before/after | p99 before/after | Misses before/after |
|---|---:|---:|---:|
| 20 x 48k | 62.693 / 56.261% | 193.882 / 132.857% | 38 / 24 of 1125 |
| 10 x 96k | 57.752 / 57.485% | 100.369 / 102.003% | 30 / 35 of 2250 |
| 20 x 96k | 119.676 / 114.244% | 220.358 / 173.040% | 2211 / 2103 of 2250 |

Ten-second candidate diagnostic: 20x48k 149/1875 elapsed misses, mean thread CPU 70.494%; 10x96k 438/3750 misses, 71.976%; 20x96k 3453/3750 misses, 115.385% thread CPU and 115.422% elapsed. Thread and wall measurement boundaries differ slightly. Actual DSP cost remains excessive; do not attribute all overruns to OS scheduling. This serialized stress fixture is not FL Studio's host scheduler. Isolated comb bank approximately 34% faster; not a full-rack claim.

## Verification

- 70/70 portable CTest tests passed; native Linux VST3 linked successfully using verified offline Quick4 dependencies.
- 68/68 native plain/general routing cases: identical samples, PDC and meters. Master gain/mix, smoothing, PDC and personal state recall checks passed.
- Compiled native baseline/candidate transition hashes match across 800814 frames: 48k 33e0d85839b4f60a; 96k 4d9efab19dd8db16; 192k 66a3c024cf1fc92c.
- Direct compressor/chorus/flanger parity: 3.6 million frames each, six rates. Packed room SSE2 and scalar paths passed. PDC and tube tests passed. Four targeted tests passed ASan/UBSan.
- Real Quick4 standard four scenes and interaction checks passed, contact sheet inspected. No UI source changes; not a claim of another full 475-scene audit.
- Windows candidate build and physical FL Studio tests not yet verified. Keep draft; withhold VST3. Further full-rack instrumentation and block-level DSP work needed; do not reduce quality or delay capacities to meet a benchmark.

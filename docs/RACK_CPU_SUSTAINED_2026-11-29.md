# Sustained rack CPU pass (2026-11-29)

Baseline: draft head `5a2fcd2e8c5ae107a05b9ecf7d12d691963fbb52`. Preserve parameter IDs, recipes, latency, routing, and existing Alchemist factory identities. No private audio included. Windows baseline build 967 failed MSVC C4456 (local `count` shadow at PresetBrowser.cpp:713); renamed the inner result count. Local syntax-only `-Wshadow=local` checks for PresetBrowser.cpp and PluginProcessor.cpp pass; exact new Windows CI remains required.

## Hot paths
- Gate: cache rounded dB threshold boundaries in detector-amplitude space, using the original libm law and direct evaluation in a conservative neighborhood of either boundary; nonfinite/out-of-range thresholds use original comparisons. No smoothing/hold change.
- VoxRack room: independent comb recurrences packed into four SSE2 lanes, preserving sequential output summation, clamps, wrap and history. Original scalar path for unsupported architectures or compiler FMA/AVX2 targets.
- Skelldizer: exact packed three-band arithmetic and scalar fallback, conditional square-root work when all bands are below thresholds; preserve control slew, level match and ceiling. Scalar reference is directly testable.
- Studio FastDist: one bounded unsigned truncation supplies fractional index and capped table address, preserving extrapolation and sign handling.

## Local validation
Reused checksum-verified offline JUCE 8.0.12 and existing Ninja caches. Linux native VST3 and renderer compile; 67/67 portable tests pass; 68/68 native fast/general routing comparisons pass samples, PDC and meters; full native finite-output/latency stress passes (7 full-rack + 108 real-rack cases). Native Quick4 full 189/189 and initial 4/4 scenes pass; actual contact sheet and 70% rack inspected. No UI redesign. Direct comparisons to previous source: 3M gate, 1.8M room, 3M Skelldizer frames and 2.4M FastDist scalar samples across six rates, exact outputs, automation, resets, invalid inputs. Gate, room and Skelldizer ASan/UBSan comparison runs pass. Both Factory 55 and Alchemist R2 same-take native renders match previous samples exactly (661500 stereo frames each, 44.1kHz). All tests remain assertions-enabled where previously required. No new Alchemist tonal candidate or promotion.

## Sustained measurement
Linux, one logical CPU pinned with taskset -c 2; 256-sample buffers, serial processBlock calls, 16 populated slots per rack, 250 ms warmup; three 2 s runs per version, input generation outside timing, automation retained, no competing builds/test processes. Median of average budget fractions (not OS CPU %) and aggregate deadline misses:

| Workload | Baseline avg | Revised avg | Baseline misses | Revised misses | Median p95 old/new |
|---|---:|---:|---:|---:|---:|
| 20 x 48k | .49576 | .45832 | 5/1125 | 3/1125 | .59218/.54085 |
| 10 x 96k | .48331 | .43362 | 8/2250 | 5/2250 | .56838/.48412 |
| 20 x 96k | .99030 | .91364 | 738/2250 | 162/2250 | 1.15917/1.02821 |

New optional `--rack-sustained-long` reports p50/p95/p99, max, misses; 10 seconds per workload. 20 x 48k avg .43836 p95 .49586 p99 .67300 misses 3/1875; 10 x 96k avg .43603 p95 .48441 p99 .56776 misses 4/3750; 20 x 96k avg .91073 p95 1.01643 p99 1.13234 misses 261/3750. Shared container preemption affects wall-clock peaks; do not subtract observed misses or infer FL scheduling. Normal-load averages have headroom but the hardest single-thread workload still fails sustained deadline stability. Full stress tests check safety, not a real-time deadline guarantee. Physical FL Studio verification and exact Windows compiler/build/host validation remain outstanding. Keep draft and do not claim release-ready or distribute an older revision as latest.

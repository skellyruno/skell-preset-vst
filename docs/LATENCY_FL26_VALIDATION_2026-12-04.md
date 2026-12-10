# Latency, FL26 import and Windows preview validation

The candidate code is `1a45b75` (Windows x64, JUCE 8.0.12). This report records
local development evidence; the owner's FL Studio scan, project recall and
listening acceptance remain separate. No personal FST files or vendor binaries
are committed or distributed.

## Changes

- Native FL Limiter, Maximus and Soundgoodizer have a reversible LOW LATENCY
  monitoring option. It removes lookahead in a temporary engine configuration;
  original preset bytes remain intact. Turning it off restores that configuration.
  Imported presets keep their original sound until the user changes this option.
- The original-FL worker negotiates 128–512 frames: the bridge adds 256–1024
  samples per effect, plus vendor latency. A large export buffer preserves the
  previously negotiated live quantum. Cold offline instances use the conservative
  default. Real-time audio never waits for the worker.
- The first embedded FL editor now measures its visible parent after attachment
  and updates its content bounds. Larger vendor windows retain working scrollbars.
- Removed the conditional original-FST export menu entry. Native equivalents,
  original FL effects and VST3 effects have an explicit Import Preset action.
  Supported current native settings can open in the installed original effect
  without requiring a previously imported FST.
- Whole-rack Tone, Punch, Space and Grit are centered at 0 (unchanged), with
  negative and positive adjustment after the rack. Existing legacy macro values
  retain their sound; the new controls default to zero. Existing parameter IDs
  remain intact. Negative controls cannot undo processing already baked into audio.
- Integrated the FL26 preamble parser and comprehensive ten-slot regression.
  Preserved exact wet values, disabled-slot states and order; nonzero EQ main gain
  uses original FL hosting. Both worker protocols now use version 6 and a 2 MiB
  state capacity, checked by provenance and layout assertions.
- FL wrapper GUIDs are converted to canonical VST3 FUIDs in Windows GUID order.
  Bundles containing several classes select by the complete saved class identity.
  Missing effects retain opaque state, bypass and wet level in a red missing slot;
  relinking rejects the wrong class instead of discarding the saved state.

## FL26 owner fixtures

At `192d9a0`, all three private fixtures passed actual processor import, fresh
vendor-state capture, preset-package save and cold processor reload. These checks
compare slot order, bypass, wet, native source bytes, original-FL state and hosted
VST3 parameter values. The GUID fix was verified with installed Auto-Tune Pro.

| Fixture | Records | Installed VST3 restored | Missing VST3 retained | Original FL restored |
|---|---:|---:|---:|---:|
| `1.fst` | 2 | 1 | 0 | 1 |
| `dfgfdgdgfd.fst` | 6 | 0 | 0 | 2 |
| `tetrtetr.fst` | 10 | 1 | 3 | 2 |

The ten-slot chain retains the two separate Waves class IDs, disabled Auto-Tune
Pro, Limiter, soothe2 and Convolver, the first EQ's +2.65 dB main gain, and
Convolver's 1,090,814-byte state with wet `1762/12800` (13.765625%, subject only
to float representation). Waves and soothe2 are unavailable on this machine:
their saved identities and states passed recall, but their actual DSP restoration
cannot be certified here. Both same-bundle class selection and wrong-class
rejection have independent regression coverage.

## Measured gates

- `192d9a0`: full Windows native build, 116/116 ordinary tests passed; separate
  real-rack stress passed in 191.89 seconds. This exercises 5/10/20 real processor
  instances; it is not a DAW CPU certification.
- `192d9a0`: pluginval 1.0.4 level 5 passed at 32/44.1/48/88.2/96/192 kHz and
  buffers 32/64/128/256/512/1024/2048.
- Imported Angelic monitoring test: 423 to 64 samples at 48 kHz, three native
  effects switched, with original source and package recall retained. The
  remaining compressor latency is not removed.
- Current-setting conversion to installed original Chorus (both native paths),
  Flangus, Compressor and Parametric EQ 2 passed without an imported FST.
- `192d9a0`: pinned local Quick4 passed with 108 actual editor captures; inspected
  native monitoring controls, centered sound controls, missing-plugin relink and
  original-FL editors at multiple sizes. No screenshot workflow was triggered.

## Final code and package

Exact code: `1a45b75b7635d77170bc7fbf4a0958db119f1480`.
The full rebuilt Windows suite passed 116/116 tests in 255.25 seconds.
The three FL26 recalls, Angelic latency/recall and five current-setting original
conversions passed again on this revision. Final pluginval level 5 passed the same
sample-rate/buffer matrix. Pinned local Quick4 passed with 108 real editor PNGs;
centered controls and the actual embedded original editor were reinspected.

| Original effect | 128-frame bridge total PDC | Offline/live maximum error | 4.085 s offline render |
|---|---:|---:|---:|
| Love Philter | 256 samples | 0 | 0.0516 s (79.15x) |
| Limiter | 352 samples | 0 | 0.0443 s (92.17x) |

Offline parity uses the default 512-frame worker (PDC 1024 and 1120 respectively).
The main processor retained its live 256-frame worker setting across an
8192-frame export preparation (PDC 512 and 608). Cold restore at 96 kHz also
passed without a message pump, as did worker-death and stalled-worker failures.
Timings are short local synthetic probes, not full-song export guarantees.

The low-latency live editor probes passed capture/restore, automatic attachment,
first-pane bounds (466x246), resize and detach/reopen. Limiter returned 358 wet
packets with no misses. Love Philter had four missed packets during concurrent
CPU-heavy validation, so a 128-frame setting is not certified dropout-free under
load. Repeating Love Philter without that concurrent workload returned 358 wet
packets with zero misses and passed the same editor/state checks. The host buffer
remains the latency/stability choice; no real-time waits
were introduced to hide late packets.

The verified preview archive is
`Skell-Preset-Original-FL-1a45b75-PREVIEW.zip`, with 123 manifest entries including
108 real UI images. Every entry's size and SHA-256 was checked; source identities,
protocol 6 and the 2 MiB state capacity match. SHA-256:
`40e41ab1bb6ad6531d8cee94761f3181dc92300fe3a3cf1b4424bb0100037f5e`.
Shipping VST3 SHA-256:
`e4d78c25e131188651e21400e6411cafd860a36c89f3f2a80960a3978b13277d`.
Worker SHA-256:
`e91165d741cf09f8c0d1d3292f9cc1cc4214bca90becc548e23e68e741a39d51`.

## Remaining acceptance

The first remote Windows run stopped at the intentional Intelligence source-blob
guard before compiling. Re-audited the processor/package changes: the fixed EQ
and compressor physical mappings and BasicDSP implementation remain unchanged,
legacy macros are neutral at .5, and the new post-rack controls default to exact
zero bypass. Refreshed the reviewed source fingerprints, also pinning
RackSoundControls.h. Rebuilt the fixed-parameter DLL with warnings as errors:
46 analysis tests, four export tests and 46 Node checks passed locally. This
metadata correction does not change the packaged product binary.

The next remote run passed portable tests, the Windows worker, VST3 compilation,
native preset validation and rack stress (59.20 seconds on the runner). Its
separately invoked hosted-VST3 probe still expected an explicit selection to
overwrite a missing class. Updated that regression to verify rejection leaves
the class, opaque state, wet and bypass intact, then verify a deliberate slot
clear permits replacement. The complete owned-fixture host probe passed locally,
including two distinct recalled states, transport, audio, PDC and deferred
replacement. This is a test correction; shipping code remains `1a45b75`.

The build is a development preview. Physical FL Studio scan/playback/export,
immediate host-project save after vendor edits, full native transport/automation,
sidechains, Vocodex carrier routing and long DAW sessions remain acceptance gates.
Hosted VST3 effects run in process. Short synthetic audio checks do not establish
listening parity or universal scheduling reliability.

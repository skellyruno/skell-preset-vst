# R133 native Sound Match test integration

This branch extends the current December 2 preview. It consumes shared SkellCore
commit `ea87e7896b7189289bd363798310f3364f48ff3f` (draft Core PR #55).
No merge or production-quality approval is implied.

## Implemented

- Native **Sound Match Vocal** rack stage, module 59, with bounded data-only
  recipe import, off-callback preparation, reader-protected replacement and
  deferred reclamation. It reports 20 samples of latency and aligns wet/dry.
- Actual shared native EQ/compression/de-essing/saturation/conditioned tone,
  native Flangus, stereo feedback delay, ducker and pinned native Studio room.
  No Python, reference audio or original FL plugin binaries are used in playback.
- Input trim and independent motion/delay/room return controls; return gains
  smooth per sample. Frozen settings remain in the native preset package and
  host state. Import validates arrays, finite ranges, filter stability and JSON
  nesting/size before changing the live rack.
- One canonical Alchemist in Main Presets/Favorites when the managed artist-bank
  version exists. The older factory preview is hidden by curation. The managed
  Alchemist DSP, personal files and archived factory algorithms are unchanged.
- `tools/build_soundmatch_bank.py` generates a private bank from authenticated
  frozen plans. Existing entries remain byte-identical. The owner's test bank
  adds Adynify, Pray, BabyStayDown, Young Thug, Benjifr and Take 2 R132 trials.
  Original models/audio and the resulting personal bank remain outside Git.
- Portable MSVC Flangus annotation translation after verifying the original
  source hash; no DSP arithmetic changes or warning suppression.

## Verification and scope

The direct port passed comparisons on Onoma and new-mic DAMN DAMN for all six
styles. Complete native chains also matched the R132 saved renders: maximum
sample difference 7.83e-7, excluding the final file-padding boundary. This is
port agreement, not perceptual similarity to an artist.

Actual native Flangus/room chain tests passed at 32/44.1/48/96/192 kHz with
zero block-size differences and 20-sample PDC. Native preset-package roundtrip,
wrong-type/depth/invalid-recipe rejection passed. The Windows x64 VST3 and real
processor renderer compiled. BabyStayDown rendered the full DAMN DAMN dry take
through `SkellPresetAudioProcessor`, with 20 samples correctly removed and no
over-full-scale samples. Final host-state and real-editor checks are recorded
with the test bundle; do not infer FL Studio validation from those checks.

Final actual-processor checks passed all six preset imports and host-state
roundtrips with zero restore/live/offline difference and 20-sample PDC after
merging the preview base's offline-export changes through `aa41dea`. All six full DAMN
DAMN processor renders passed finite/peak checks; aligned relative RMS against
the saved R132 output after the first second was below 5.17e-5. The final real
JUCE Quick4 run had four scenes and zero interaction failures, including the
canonical Alchemist count. A separate loaded Sound Match face was captured
locally and inspected. No screenshot workflow was triggered.

The send filter is redesigned at the host sample rate. Its coefficients matched
an independent SciPy oracle within 6.7e-16 across five rates/two cutoffs.
Local builds reused cached JUCE 8.0.12. Embedded debug information resolves a
local Visual Studio PDB-service mismatch; a short source path avoids Windows
compiler-generated path failures. No JUCE source was changed.

The presets default to the input-only trim calibrated for DAMN DAMN. Adjust the
existing global input gain for other microphones/recording levels. This batch
does not add an automatic live gain rider. SkellCore's R132 chain is otherwise
shared across recordings. The R131 original-preset FIR/limiter transfers are
separate research and are not part of these six new live profiles.

## Matching continuation

Nine bounded Take 2 EQ trials and nine Adynify fundamental-stage alternatives
were rebuilt from original dry takes with separate development selection.
Take 2 remained mixed and was not promoted. Adynify's +2 dB native direct-drive
trial improved envelope measurements across the five repeated source diagnostics
and tone on four, with a small tonal regression on Without You. The frozen R132
test bank is retained for listening; experimental follow-ups are archived.
These are reused unpaired recordings and do not establish independent validation
or new owner approvals. Remaining matching errors are not all below one.

Eleven distinct direct-stage recipes each were additionally tested for Pray,
BabyStayDown, Young Thug and Benjifr. Later mean tone/level errors were:

| Style | Tone before -> trial | Level-envelope before -> trial |
| --- | ---: | ---: |
| Adynify | 5.515872 -> 5.468627 | 1.723923 -> 1.506923 |
| Pray | 4.919572 -> 5.086453 | 2.127838 -> 2.051065 |
| BabyStayDown | 4.748570 -> 4.960328 | 2.104885 -> 1.957608 |
| Young Thug | 4.942265 -> 4.837304 | 2.172379 -> 1.925904 |
| Benjifr | 6.120344 -> 6.101729 | 3.489197 -> 3.470203 |
| Take 2 | 3.871524 -> 3.884929 | 1.716366 -> 1.667381 |

These descriptor units are not a common perceptual error scale. Young Thug's
selected trial failed the +6 dB Overtime peak gate (-0.333 dBTP), so it is not
distributed. Pray/BabyStayDown/Take 2 tonal regressions prevent replacement.
Benjifr's small averages hide individual regressions. The nine Adynify evaluations
included one clamped duplicate of baseline; do not count it as a distinct recipe.

One separately importable **Adynify R133 Drive Trial** is included privately for
owner listening; it changes only direct drive by +2 dB and does not replace R132.
Actual processor Onoma and DAMN DAMN nominal/+6 dB renders passed peak checks,
host restore/live/offline parity and agreement with the offline challenger.
The embedded bank retains 45 entries (six R132 additions); the optional trial is
not embedded. Alchemist/Angelic algorithms and approved anchors remain frozen.

The actual native Flangus/room chain additionally passed five-rate callback
C++ allocation checks and +6 dB input/alternating return-control stress with
finite output below full scale. This is bounded synthetic stress, not a sustained
multi-instance CPU or external host certification.

Real FL Studio scan/listening, project reload, sustained multi-instance CPU,
and the original-preset transfer ports remain separate open gates. Keep draft.

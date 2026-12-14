# Original FL Studio compatibility â€” local development evidence

For the current protocol-6, 2 MiB worker, adaptive latency and FL26 preset
restoration evidence, see [the December 4 validation report](LATENCY_FL26_VALIDATION_2026-12-04.md).
For the subsequent Soundgoodizer freeze fix, native EQ output gain, original/native
switching, reattachment and VST3 view fitting, see
[the imported-editor validation report](IMPORT_EDITOR_FIXES_2026-12-04.md).
The measurements below are historical: Windows x64, installed FL Studio 2025,
pinned Studio SDK host `e215efa9845b8eb07c59801ce68472d20df443cf`, protocol 4,
48 kHz stereo.

The newer main-rack worker supports offline rendering. Limiter, Love Philter,
Delay 3 and Reeverb 2 passed sample-identical offline/live-path comparisons and
48/96 kHz processor/project-recall checks. See
[offline measurements and remaining gates](OFFLINE_EXPORT_2026-12-02.md).
The short-probe table below records earlier playback evidence.

December 2 update: the final preview also passes automatic inline attachment,
resize, detach/reopen and audio/state checks for Love Philter and Limiter.
Actual main-editor screenshots cover three sizes. See
[the exact-code validation report](DEVELOPMENT_UPDATE_2026-12-02.md).

The owned native-host probe sent 46,080 frames per effect through a separate
worker, counted returned wet packets and tested saved-state replacement while
holding an old audio lease. These are short synthetic-signal probes, not DAW
certification, listening parity, sustained CPU results or universal support.

| Original effect | Audio result | Native state | Total PDC samples | Wet / missed packets | Original editor |
|---|---|---|---:|---:|---|
| Fruity Limiter | Nonzero wet audio | Capture + restore passed | 1120 | 88 / 0 | Opened, closed, reopened (658Ã—364, 96 DPI) |
| Fruity Parametric EQ 2 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Maximus | Nonzero wet audio | Capture + restore passed | 1216 | 88 / 0 | Not tested |
| Soundgoodizer | Nonzero wet audio | Capture + restore passed | 1191 | 88 / 0 | Not tested |
| Fruity Reeverb 2 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity Delay 3 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Gross Beat | Nonzero wet audio | Capture + restore passed | 1039 | 88 / 0 | Not tested |
| Fruity Love Philter | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Opened, closed, reopened (702Ã—464, 96 DPI) |
| Fruity Flangus | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity Chorus | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity WaveShaper | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Vocodex | Wet packets returned; silence | Captured; restore not reached | 1216 | 88 / 0 | Not tested |

Love Philter's installed data-path service now fills its caller-owned 1024-byte
UTF-8 buffer and returns success. The initial empty-filename failure is fixed
in the actual installed-plugin probe. Reads remain restricted to the selected
effect's installation folder. Regression coverage checks Unicode paths,
missing directories, missing files, traversal, invalid modes and bounded output.

Vocodex produced silence despite returning wet packets and a serialized state.

Carrier/modulator and native routing services are not validated. This result
does not establish useful vocoder operation or a successful state restore.

Gross Beat and synchronized effects still lack sample-accurate musical position,
looping and full native automation services. Their static 120 BPM audio/state
probe does not certify musical timing. Limiter and Love Philter's original editor lifecycles
were tested; other editors and display scaling remain separate gates.

Transport adds 1024 samples (21.33 ms at 48 kHz), in addition to original plugin
PDC. The matching protocol-4 main-rack worker supports offline rendering;
physical DAW export remains a separate gate. General state is captured
asynchronously; immediate DAW saves after a vendor edit still need a freshness gate.

No original-plugin recording, DLL, bank or opaque native state is committed.

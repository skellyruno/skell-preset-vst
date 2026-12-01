# Original FL Studio compatibility — local development evidence

Windows x64, installed FL Studio 2025, pinned Studio SDK host
`e215efa9845b8eb07c59801ce68472d20df443cf`, protocol 3, 48 kHz stereo.
The owned native-host probe sent 46,080 frames per effect through a separate
worker, counted returned wet packets and tested saved-state replacement while
holding an old audio lease. These are short synthetic-signal probes, not DAW
certification, listening parity, sustained CPU results or universal support.

| Original effect | Audio result | Native state | Total PDC samples | Wet / missed packets | Original editor |
|---|---|---|---:|---:|---|
| Fruity Limiter | Nonzero wet audio | Capture + restore passed | 1120 | 88 / 0 | Opened, closed, reopened (658×364, 96 DPI) |
| Fruity Parametric EQ 2 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Maximus | Nonzero wet audio | Capture + restore passed | 1216 | 88 / 0 | Not tested |
| Soundgoodizer | Nonzero wet audio | Capture + restore passed | 1191 | 88 / 0 | Not tested |
| Fruity Reeverb 2 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity Delay 3 | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Gross Beat | Nonzero wet audio | Capture + restore passed | 1039 | 88 / 0 | Not tested |
| Fruity Love Philter | Failed in isolated worker | Not reached | — | — | Not tested |
| Fruity Flangus | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity Chorus | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Fruity WaveShaper | Nonzero wet audio | Capture + restore passed | 1024 | 88 / 0 | Not tested |
| Vocodex | Wet packets returned; silence | Captured; restore not reached | 1216 | 88 / 0 | Not tested |

Love Philter reports a native SDK creation error: `Cannot open file ""`.
Its worker failed without crashing the parent. The missing file/FL host-service
dependency needs further investigation. Do not label it supported.

Vocodex produced silence despite returning wet packets and a serialized state.
Carrier/modulator and native routing services are not validated. This result
does not establish useful vocoder operation or a successful state restore.

Gross Beat and synchronized effects still lack sample-accurate musical position,
looping and full native automation services. Their static 120 BPM audio/state
probe does not certify musical timing. Only Limiter's original editor lifecycle
was tested; other editors and display scaling remain separate gates.

Transport adds 1024 samples (21.33 ms at 48 kHz), in addition to original plugin
PDC. Offline rendering is unsupported for this trial. State is captured
asynchronously; immediate DAW saves after a vendor edit need a freshness gate.
No original-plugin recording, DLL, bank or opaque native state is committed.

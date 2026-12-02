# Experimental measured EQ/compressor fit

This worker uses fixed-parameter Biquad and Compressor DSP from the audited Skell Preset source. It intentionally does **not** simulate the full JUCE processor's startup smoothing, APVTS state transitions, rack wet mixing, global PDC, host behavior or other effects. Two native effect IDs (classic EQ=1, compressor=2), neutral macros, full wet, input unity and bounded output trim. Do not promote the output or overwrite an existing approved preset.

Build from an exact checkout (Linux C++17):

```
python tools/build_fit_primitives.py /absolute/new/fit_primitives.so
python tools/intelligence_fit.py dry.wav reference.wav /absolute/new/fit_primitives.so new-run --renderer-sha256 <printed-sha256> --confirmed-pair
```

The build worker checks the full BasicDSP and processor source blob pins. The local proof compiled reconstructed current class fragments; Biquad and Compressor fragment lengths and FNV checks matched fetched current source. It did not compile the full JUCE processor or the checkout build script. Renderer DLLs are trusted local binaries, never untrusted files. The input reference must be an explicitly confirmed same-take same-stage aligned mono/stereo export, 4–30 seconds, 16–192 kHz, and pass correlation/alignment and headroom diagnostics. Search first half only, bounded grid plus coordinate refinement; waveform normalized RMS residual and nonpositive fitted output trim. Freeze candidate and inspect second half independently, no fallback selection. Full-file finite/geometry checks are safety prerequisites, not candidate scoring. Export uses existing exact `intelligence_export.py` validator and new output path. `eligible_for_listening` never indicates native approval.

Local proof: 7 regression tests passed, including held-out level perturbation without training selection change, invalid geometry, unconfirmed pair, misalignment, binary digest mismatch, export gate and no overwrite. Real dry recording (12 s, 44.1 kHz) with two synthetic controlled EQ/compressor references. Exact-grid reference: 77 candidates, holdout normalized waveform error 1.160878 to 0. Off-grid reference: 77 candidates, training error 1.040215 to 0.009498; holdout 1.346557 to 0.011142; fitted output estimated peak -13.115 dBFS. The original historical reference was rejected by alignment diagnostics; this is not a match to the original FL processing or an artist. No private audio committed. Native recall, independent real reference render, listening, FL Studio and Windows VST3 remain unverified.

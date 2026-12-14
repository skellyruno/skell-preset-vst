# R8 MIC tube exact-output cache — 2026-11-30

Baseline dce6db2c950a2e9bb6121bebed07a5d2e6e952a0. Cache the nonlinear primitive endpoint and coefficient normalization only while drive/bias remain unchanged; invalidate during parameter movement, near-zero delta fallback and reset. No algorithm substitution, preset or parameter ID change, UI change, new dependency, or added latency.

Local GCC C++17 -O2 -Wall -Wextra -Werror direct tests: 1,440,000 stereo frames bit-identical to the R7 fixture at 8/32/44.1/48/96/192 kHz, including enable/disable, parameter ramps, resets, repeated values and NaN input. Existing tube test passed, including identical 5.946 dB folded-third rejection. Both tests passed ASan/UBSan.

Five alternating isolated 600,000-frame stereo MIC tube runs at 96 kHz, same host (AMD EPYC 9V74), elapsed milliseconds: 74.687/48.465, 77.233/48.240, 78.791/57.284, 74.778/51.089, 85.991/52.233. Median 77.233/51.089 ms (33.85% reduction). Not a full-rack or FL Studio CPU claim. Test contains a diagnostic benchmark, not a timing-dependent assertion.

Recovered pinned JUCE 8.0.12 and offline source cache 3452420, but this runtime lacks ALSA, Xext, Xrandr, Xinerama, Xcursor, FreeType, Fontconfig and GL development packages and GitHub DNS resolution; no current native build or Quick4 capture. Full-rack timing, recorded vocal A/B, Windows and FL Studio still unverified. Keep draft and withhold binary.

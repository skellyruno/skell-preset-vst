# Intelligence native rendering and hosted descriptor intake
Use existing SkellPresetAlchemistRender target, not a parallel DSP implementation.
```
SkellPresetAlchemistRender --intelligence-package trial.skellpreset dry.wav new-output.wav
SkellPresetAlchemistRender --describe-vst3 /absolute/path/to/plugin.vst3
```
The first mode creates an isolated actual SkellPresetAudioProcessor, imports a validated experimental native package, refuses external inserts, renders mono/stereo with bounded length, verifies reported PDC remains constant and aligns output to input by dropping exactly the reported delay. The output contains input-length stereo float WAV; no tail extension. No factory changes. The second mode explicitly loads an existing VST3 through the existing Windows-only host and exports actual normalized parameter descriptors without setting values. No claim of crash isolation, stable vendor class identity or third-party DSP parity. Run in a disposable subprocess; not in a live DAW session. Native compilation and physical host verification pending.

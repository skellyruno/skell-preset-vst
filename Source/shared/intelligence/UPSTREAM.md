# SkellCore Voice Intelligence snapshot
Source: https://github.com/skellyruno/skellcore-vst-template/tree/3f08d081df9283f7fa87d45fd386b80c339c501b/SkellCore/include/SkellCore/intelligence
Exact upstream commit 3f08d081df9283f7fa87d45fd386b80c339c501b. Vendored headers only to preserve the existing offline JUCE and other SkellCore pins. Do not fork the command logic here; update the canonical source and then sync the pinned copy. Product-specific JUCE capture and rack adapters stay in Preset.

Native assistant discovery/advice headers pinned from SkellCore 22efa1b56c5e9df44ed7c350dea0526423e5c8dd. Existing analyzer pin unchanged. Shared canonical catalog and advisory logic; no new DSP or automation changes. Native editor build remains a separate gate.

Reference-match stress gate pinned from SkellCore 4f201e0757caaf05d4773bf540b5b21e6fcfe378, exact blob 142f01275f5300b76cc53b9034e939dfb7b9fd67. Worker-only native policy; separate from the existing offline Python module pin. Do not edit this vendored header independently.

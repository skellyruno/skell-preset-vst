# SkellCore Voice Intelligence snapshot
Source: https://github.com/skellyruno/skellcore-vst-template/tree/3f08d081df9283f7fa87d45fd386b80c339c501b/SkellCore/include/SkellCore/intelligence
Exact upstream commit 3f08d081df9283f7fa87d45fd386b80c339c501b. Vendored headers only to preserve the existing offline JUCE and other SkellCore pins. Do not fork the command logic here; update the canonical source and then sync the pinned copy. Product-specific JUCE capture and rack adapters stay in Preset.

Native assistant discovery/advice headers pinned from SkellCore 22efa1b56c5e9df44ed7c350dea0526423e5c8dd. Existing analyzer pin unchanged. Shared canonical catalog and advisory logic; no new DSP or automation changes. Native editor build remains a separate gate.

Reference-match stress gate pinned from SkellCore 4f201e0757caaf05d4773bf540b5b21e6fcfe378, exact blob 142f01275f5300b76cc53b9034e939dfb7b9fd67. Worker-only native policy; separate from the existing offline Python module pin. Do not edit this vendored header independently.

Cumulative quality gate from Core f7c0d76dd5ecfab6acc1be0a7f38f4ad77cbe94a, exact blob ae395ecc1991ad5156c67cbb57e6208328ad9bf6. Caller-specific live profile metric adapter is local to Preset. No paired metric scale conversion.

Sparse echo native renderer pinned from Core f2878d60055881dabf9e461b7ce132642f05e54d, exact blob 30b1f6f0f60d7ff10e24b1eb989c4dba4429e9ca. Experimental reusable primitive only; no rack module/state or live Match selection change in this revision.

Causal two-band stereo finish pinned from Core 36047bb64e2a51402832b55a587ef4efea6498d8, exact blob 43d2ae1fcde347b4977dc62f2c563d5793f8a925. Reusable native backend; not yet mapped to rack or live reference search. No existing width effect replacement.

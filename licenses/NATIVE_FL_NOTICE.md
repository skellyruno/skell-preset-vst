# Native FL compatibility engines

The Fruity Limiter, Maximus, Soundgoodizer and Fruity Reeverb 2 compatibility
adapters use the clean-room C++ engines from
[LYNX SHARE](https://github.com/Ka1-S/LYNX-SHARE), pinned to
`88ec555ea2bce9714c92707cc06a5abfd317c900` (0.1.30).
Upstream license: GNU Affero General Public License version 3; its complete
license is included as `LYNX-AGPL-3.0.txt`. Preserve upstream notices and provide
the corresponding source, including the pinned source and build-time patches,
with distributions of the combined binary.

Used components: FruityDynamics, HarmlessFx/MaximusProcessor, Reeverb2 engine,
and their supporting core headers. CMake fetches the exact revision; it does
not build the upstream DAW or its plugin factories. The compatibility script
extracts the Reeverb 2 engine and makes explicit MSVC portability changes
(intrinsic annotation, shadowed identifiers, secure environment lookup).
DSP equations are retained. Skell Preset supplies validation, original-state
serialization, preparation, rack ownership and latency compensation.

No Image-Line executable, preset bank or private FST fixture is distributed.
Soundgoodizer reads its selected A-D bank from the owner's installed FL Studio
during import and retains those data in that owner's project/preset for recall.
These engines are compatibility implementations; FL audio parity is not certified.

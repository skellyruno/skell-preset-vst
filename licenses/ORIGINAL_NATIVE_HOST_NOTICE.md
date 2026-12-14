# Original native SDK worker

The worker reuses Skell Studio's native SDK host at commit
`e215efa9845b8eb07c59801ce68472d20df443cf`:
https://github.com/skellyruno/skell-studio/tree/e215efa9845b8eb07c59801ce68472d20df443cf/crates/os-native

Copyright (C) 2026 ItsAlphaNeon / Lemon Studio; GPL-3.0-or-later.
The complete GPL text is included in `StudioDSP-GPL-3.0.txt`.
Corresponding source includes that pinned Studio workspace and this repository's
`tools/isolated-host/skell-preset-native-worker.rs` and
`tools/isolated-host/build-studio-worker.ps1`. Preserve attribution and supply
these sources and build instructions with distributions of the worker.

The worker loads only the owner's installed plugins. No Image-Line DLL, bank,
private preset or recording is distributed. The experimental host context and
unimplemented FL services limit compatibility; successful discovery or loading
alone is not evidence of full functionality or licensing behavior.

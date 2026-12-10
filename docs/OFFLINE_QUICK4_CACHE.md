# Offline Quick4 source cache

The ChatGPT local environment may not resolve github.com. This source-only workflow packages the exact plugin commit and the pinned JUCE/SkellCore/Skellay dependencies. It does not compile, execute, or capture screenshots. Source provenance is recorded in PLUGIN_COMMIT and DEPENDENCIES. The existing Windows and portable workflows remain independent. Run only on explicit dispatch or a change to the cache workflow itself.

Extract the archive locally and configure with explicit source directories:
```sh
cmake -S "$ROOT/plugin" -B "$ROOT/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSKELL_PRESET_BUILD_UI_RENDERER=ON \
  -DJUCE_PATH="$ROOT/juce" -DSKELLCORE_PATH="$ROOT/core/SkellCore" \
  -DFETCHCONTENT_SOURCE_DIR_SKELLGUIDEDTOURHEADERS="$ROOT/guided" \
  -DFETCHCONTENT_SOURCE_DIR_SKELLWORLDPRESENCEHEADERS="$ROOT/presence" \
  -DFETCHCONTENT_SOURCE_DIR_SKELLADLIBFXHEADERS="$ROOT/adlib" \
  -DSKELLAY_SOURCE_DIR="$ROOT/skellay" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build "$ROOT/build" --target SkellPresetUIRenderer
xvfb-run -a "$ROOT/build/SkellPresetUIRenderer" --output "$ROOT/captures"
```

Check the manifest and inspect actual images. A successfully transferred archive is not a successful UI build. Use the shared Quick4 launcher when the persistent checkout is available.

## Consolidated PR #102 local runner recovery

The Windows VST3 workflow's source-cache and Debian 13 compile-only jobs also
run for the authoritative same-repository PR #102. They package its exact
head commit, pinned dependencies (including matched vocal core and Gridline)
and a native Linux renderer for **local** screenshot capture. No CI screenshots
are generated. Download the matching `Quick4-offline-source-cache` and
`Skell-Preset-Quick4-Linux-local-runner` artifacts and verify `PLUGIN_COMMIT`
against the requested head before running. For offline local compilation add
`-DSKELL_FLANGUS_SOURCE_DIR="$ROOT/native-flangus"`,
`-DSKELL_NATIVE_FL_SOURCE_DIR="$ROOT/native-fl-four"`,
`-DSKELL_MATCH_CORE_SOURCE_DIR="$ROOT/matched-core"`, and
`-DSKELL_MATCH_GRIDLINE_SOURCE_DIR="$ROOT/matched-gridline"` to the configure
command above. The system must have the matching Debian 13 JUCE development
headers; otherwise use the exact precompiled Linux renderer and capture locally.
Keep verified archives and their dependency manifests in the persistent Quick4
workspace. For Home with the sound controls closed, use the actual renderer's
`--full` scene matrix and inspect `obsidian-home-100.png`.

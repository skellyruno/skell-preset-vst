# Artist preset delivery

## Current catalog and compatibility

The development snapshot and the public compatibility tag carry generation 121 with 39 native packages. Preserve all existing IDs, exact ZIP bytes and revision histories. At the R156 audit, main did not contain catalog/artist-bank.json; the public artist-presets tag supplied generation 121. The push-only catalog workflow validates and uploads an artifact; it does not automatically publish a new data branch or move the release tag. Do not describe a draft bank as live.

The current updater checks the fixed public HTTPS main path first and uses the artist-presets tag when the first fetch is empty. A successful fetch is attempted at most every five minutes per host process when the library opens/scans. Accepted newer catalogs are cached in PublicArtistBank.json. Managed updates protect local edits and revision history and do not change the currently loaded chain. No network or disk work occurs on the audio callback. Windows HTTPS and full host unload behavior still need host verification.

A compatible installed VST3 can receive new data-only recipes without reinstalling. Native matched vocal packages require support for slot type 59 and skell.native-vocal-style.v1; a legacy updater alone is insufficient. A new DSP primitive or unsupported state schema may require a one-time VST3 update before subsequent compatible data-only releases.

## Private research preview

Use tools/stage_soundmatch_cache.py BASE MANIFEST PACKAGE_DIRECTORY OUTPUT to build a separate append-only research preview. The manifest has schema skell.native-cache-preview.v1, base_generation, a higher generation, and entries carrying id (distinct suffix _research), artistId, artist, title, type, pair, sha256, file, status research_only. The tool checks exact ZIP hashes, current rack geometry and the existing v1 native state schema, then delegates to the canonical catalog validator and history preservation check. It never modifies the base or publishes; structural validation is not native DSP certification. Do not put previews into the managed production cache or release endpoint. Run python -m unittest discover -s tools -p test_stage_soundmatch_cache.py.

R156 tested the exact generation-121 snapshot (Git blob 4db47a0237cc3230cddedf72a71a7ca495b2d2f6), staged two distinct private research packages, and validated 41 entries at preview generation 122, preserving all 39 prior rows. Poor and Lonely trial packages decoded with the exact current NativeMatchedVocalSerialization.h using cached JUCE and the restored R133 native engine, reproducing the research render at blocks 64/127/512/1024. This is a module decode and renderer test, not full processor import or a live Windows cache download. Their offline retained winners remain stronger. Passionate and SUWOO have no qualified compatible native candidate in this round. No public update.

## Production update

Prepare native-compatible, reviewed recipes using the existing frozen native-plan exporter. Validate against the published bank with python tools/materialize_artist_bank.py bank.json validated-bank.json --previous previous-bank.json. Increment generation for any change. Preserve existing IDs, package revisions, local edits and approved sounds. Require actual host import/recall, playback and stress evidence plus explicit release approval before publishing. Do not publish private fits or recordings. Do not move a release tag or merge unverified source simply to expose a research preview.

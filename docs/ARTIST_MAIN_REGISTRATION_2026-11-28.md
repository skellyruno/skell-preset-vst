# Four artist main identities

The shared registry reserves four additive identities: Pray Main (Luh Pray), Adynify Main (Adynify), Thugger Main (Young Thug), and BabyStayDown Main (Babystaydown). Stable IDs are listed in tools/artist_main_registry.json. These are independent style-inspired presets, not artist-endorsed products.

Use the same registry in Skell Preset and SkellCore. To register the identities in an existing private catalog, run:

    python tools/artist_main_registry.py /private/catalog/catalog.json /private/catalog-registered.json

Review the new JSON before adopting it. It preserves all existing artist metadata, native revision bytes and history and refuses conflicting identities. Newly registered identities have empty revision lists and no latest pointer. They are not playable or publishable until a real native preset package is validated and staged using the existing private catalog tooling. Offline listening approval is not native release approval.

The registry contains researched profile links and two candidate image URLs for review. No artist photo bytes were committed or embedded. Artwork rights and availability must be confirmed before use; owner-cleared PNGs can be imported using the existing checksum-backed private artwork mechanism. Do not fetch arbitrary profiles or use the URLs at runtime. Use the existing neutral motif when there is no approved artwork. No network or artwork processing on the audio thread.

Verification: six registry tests in each repo, existing five artwork tests and one new bank test in Preset, plus a real signed-feed test in Core. On the recovered private 35-entry catalog, all 38 native revision hashes and packages validated, and the embedded-bank output and signed trial manifest remained identical after registering the four pending entries. No DSP changes, factory identity or automation ID changes, or new native preset sound claims. Exact-head CI, native ports, plugin builds and UI validation are separate.

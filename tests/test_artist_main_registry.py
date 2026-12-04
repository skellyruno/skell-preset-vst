import copy
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("artist_main_registry", Path(__file__).resolve().parents[1] / "tools" / "artist_main_registry.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class ArtistMainRegistryTests(unittest.TestCase):
    def setUp(self):
        self.original = {"schema": 1, "artists": {"old": {"name": "Old"}}, "presets": {"old_main": {"artist_id": "old", "name": "Old Main", "category": "main", "latest": "abc", "revisions": [{"sha256": "abc", "status": "approved"}]}}}

    def test_additive_and_idempotent(self):
        old = copy.deepcopy(self.original)
        new = module.register(self.original)
        self.assertEqual(self.original, old)
        self.assertEqual(len(new["artists"]), 5)
        self.assertEqual(len(new["presets"]), 5)
        self.assertEqual(new["presets"]["old_main"], old["presets"]["old_main"])
        self.assertEqual(module.register(new), new)
        for row in module.registry():
            p = new["presets"][row["id"]]
            self.assertEqual(p["revisions"], [])
            self.assertNotIn("latest", p)
            self.assertEqual(p["name"], row["title"])
            self.assertEqual(new["artists"][p["artist_id"]]["name"], row["artist"])

    def test_existing_revision_preserved(self):
        c = module.register(self.original)
        p = c["presets"]["pray_main"]
        p.update(latest="xyz", revisions=[{"sha256": "xyz", "status": "trial"}])
        self.assertEqual(module.register(c), c)
        self.assertEqual(module.ready_artist_ids(c), {"old", "luh_pray"})

    def test_conflicts_refused(self):
        for field, value in (("artist_id", "other"), ("name", "Wrong"), ("category", "adlib")):
            c = module.register(self.original)
            c["presets"]["pray_main"][field] = value
            snapshot = copy.deepcopy(c)
            with self.assertRaises(ValueError):
                module.register(c)
            self.assertEqual(c, snapshot)

    def test_artist_conflict(self):
        c = module.register(self.original)
        c["artists"]["adynify"]["name"] = "Wrong"
        with self.assertRaises(ValueError):
            module.register(c)

    def test_pending_no_artwork_requirement(self):
        self.assertEqual(module.ready_artist_ids(module.register(self.original)), {"old"})

    def test_invalid_schema(self):
        with self.assertRaises(ValueError):
            module.register({"schema": 2})


if __name__ == "__main__":
    unittest.main()

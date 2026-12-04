import copy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("exporter", HERE.parent / "tools" / "intelligence_export.py")
exporter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(exporter)
fixture = json.loads((HERE / "fixtures" / "intelligence_seed.json").read_text(encoding="utf-8"))

class ExportTests(unittest.TestCase):
    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "test.skellpreset"
            exporter.export(fixture, p)
            with zipfile.ZipFile(p) as z:
                self.assertEqual(z.namelist(), ["preset.json"])
                self.assertIsNone(z.testzip())
                self.assertEqual(json.loads(z.read("preset.json")), exporter.validate(fixture))
            with self.assertRaises(FileExistsError):
                exporter.export(fixture, p)
    def test_invalid_parameter(self):
        x = copy.deepcopy(fixture)
        x["document"]["chain"][0]["params"][0] = float("nan")
        with self.assertRaises(ValueError):
            exporter.validate(x)
    def test_approved_rejected(self):
        x = copy.deepcopy(fixture)
        x["approval"] = "approved"
        with self.assertRaises(ValueError):
            exporter.validate(x)
    def test_unknown_effect(self):
        x = copy.deepcopy(fixture)
        x["document"]["chain"][0]["type"] = 999
        with self.assertRaises(ValueError):
            exporter.validate(x)

if __name__ == "__main__":
    unittest.main()

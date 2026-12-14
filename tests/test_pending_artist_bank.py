"""Pending identities must not block artwork-required builds or become fake presets."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from artist_main_registry import register
import prepare_artist_bank as bank


class PendingArtistBankTests(unittest.TestCase):
    def test_pending_identity_does_not_enter_embedded_bank(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            p = root / 'fixture.skellpreset'
            with zipfile.ZipFile(p, 'w') as z:
                z.writestr('preset.json', '{}')  # package layout fixture only
            h = hashlib.sha256(p.read_bytes()).hexdigest()
            folder = root / 'revisions' / 'old_main'
            folder.mkdir(parents=True)
            p.rename(folder / (h + '.skellpreset'))
            old = {'schema': 1, 'artists': {'old': {'name': 'Old'}}, 'presets': {'old_main': {'artist_id': 'old', 'name': 'Old Main', 'category': 'main', 'latest': h, 'revisions': [{'sha256': h, 'status': 'trial'}]}}}
            (root / 'catalog.json').write_text(json.dumps(register(old)))
            def artwork(_root, catalog, _cache, *, offline, required):
                self.assertEqual(set(catalog['artists']), {'old'})
                self.assertTrue(required)
                return []
            with patch.object(bank, 'prepare_artwork', side_effect=artwork):
                result = bank.prepare(root, 1, offline=True, require_artwork=True)
            self.assertEqual([row['id'] for row in result['entries']], ['old_main'])
            self.assertEqual(result['entries'][0]['sha256'], h)


if __name__ == '__main__':
    unittest.main()

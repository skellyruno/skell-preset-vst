"""Stage an append-only native Sound Match cache preview; never publish it.

Research packages use distinct IDs. Publication and production revision approval
are separate. Use existing materialize_artist_bank for canonical validation.
"""
import argparse
import base64
import copy
import hashlib
import io
import json
from pathlib import Path
import zipfile
from materialize_artist_bank import check, preserve, LIMIT


def stage(base, manifest, package_dir):
    check(base)
    if manifest.get('schema') != 'skell.native-cache-preview.v1' or manifest.get('base_generation') != base['generation']:
        raise ValueError('Preview base generation mismatch')
    if type(manifest.get('generation')) is not int or manifest['generation'] <= base['generation']:
        raise ValueError('Preview needs a newer generation')
    rows = manifest.get('entries')
    if not isinstance(rows, list) or not 1 <= len(rows) <= 64:
        raise ValueError('Invalid preview entries')
    root = Path(package_dir).resolve(strict=True)
    result = copy.deepcopy(base)
    result['generation'] = manifest['generation']
    used = {row['id'] for row in result['entries']}
    for row in rows:
        if row.get('status') != 'research_only' or not row['id'].endswith('_research') or row['id'] in used:
            raise ValueError('Preview must use a distinct research identity')
        used.add(row['id'])
        name = row['file']
        if not isinstance(name, str) or Path(name).name != name or '\\' in name or not name.endswith('.skellpreset'):
            raise ValueError('Invalid package filename')
        p = root / name
        if p.is_symlink() or not p.is_file() or p.stat().st_size > 256000:
            raise ValueError('Invalid package path or size')
        raw = p.read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        if digest != row['sha256']:
            raise ValueError('Package checksum mismatch')
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            if z.namelist() != ['preset.json'] or z.getinfo('preset.json').file_size > 256000 or z.testzip() is not None:
                raise ValueError('Invalid native archive')
            doc = json.loads(z.read('preset.json'))
        slots = doc.get('chain')
        if doc.get('schemaVersion') != 2 or not isinstance(slots, list) or len(slots) != 16:
            raise ValueError('Expected current native rack archive')
        if [s.get('slotId') for s in slots] != list(range(16)):
            raise ValueError('Invalid slot identities')
        active = [s for s in slots if s.get('enabled') is True]
        if len(active) != 1 or active[0].get('type') != 59:
            raise ValueError('Preview requires exactly one native matched vocal slot')
        state = active[0].get('nativeMatchState')
        if not isinstance(state, str) or len(state.encode('utf-8')) > 24000:
            raise ValueError('Invalid native state length')
        state = json.loads(state)
        if state.get('schema') != 'skell.native-vocal-style.v1' or not isinstance(state.get('recipe'), dict):
            raise ValueError('Cache-only preview must use supported v1 native state')
        result['entries'].append(dict(id=row['id'], artistId=row['artistId'], artist=row['artist'], title=row['title'], type=row['type'], pair=row['pair'], sha256=digest, history=[digest], payload=base64.b64encode(raw).decode('ascii')))
    check(result)
    preserve(result, base)
    data = json.dumps(result, ensure_ascii=False, separators=(',', ':'), allow_nan=False).encode('utf-8')
    if len(data) > LIMIT:
        raise ValueError('Preview exceeds catalog size limit')
    return data


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ('base', 'manifest', 'package_dir', 'output'):
        p.add_argument(key, type=Path)
    a = p.parse_args()
    if a.base.stat().st_size > LIMIT or a.manifest.stat().st_size > 256000:
        p.error('Input exceeds size limit')
    data = stage(json.loads(a.base.read_bytes()), json.loads(a.manifest.read_bytes()), a.package_dir)
    with a.output.open('xb') as out:
        out.write(data)
    print('Private preview staged; no public catalog changed')


if __name__ == '__main__':
    main()

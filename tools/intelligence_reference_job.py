"""Trusted local reference-job adapter. Never call on an audio or web request thread."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import re

ROLES = {'dry': ('.wav', 1024**3), 'reference': ('.wav', 1024**3),
         'preview': ('.json', 1_000_000), 'renderer': (None, 256*1024**2)}


def token(x):
    return isinstance(x, str) and re.fullmatch(r'[A-Za-z0-9_:.-]{1,96}', x) is not None


def read_json(path, limit=262144):
    p = Path(path)
    if not p.is_file() or p.stat().st_size > limit:
        raise ValueError('Invalid or oversized JSON file')
    return json.loads(p.read_text(encoding='utf-8'))


def resolve_job(handoff, registry, root, *, confirmed=False):
    # Handoff is a proposal, not a credential; the separate local confirmation
    # and selected registry are the actual human authorization boundary.
    if confirmed is not True:
        raise ValueError('Explicit local confirmation required')
    if (not isinstance(handoff, dict) or handoff.get('schema') != 'skell.intelligence.assistant.v1'
            or handoff.get('status') != 'handoff' or handoff.get('userApproved') is not True
            or handoff.get('executed') is not False or handoff.get('intent') != 'reference.compare'):
        raise ValueError('Expected unexecuted reference handoff')
    c, d = handoff.get('context'), handoff.get('details')
    if (not isinstance(c, dict) or c.get('surface') not in ('plugin', 'studio', 'cli')
            or not token(c.get('id')) or type(c.get('revision')) is not int or c['revision'] < 0
            or not isinstance(d, dict) or d.get('mode') != 'paired'
            or d.get('requiresMeasuredRender') is not True or d.get('requiresListening') is not True
            or d.get('automaticPromotion') is not False or not token(d.get('referenceId'))
            or not token(d.get('sourceId'))):
        raise ValueError('Expected paired native request with explicit identities')
    if (not isinstance(registry, dict) or registry.get('schema') != 'skell.intelligence.local-reference.v1'
            or registry.get('context') != c or registry.get('referenceId') != d['referenceId']
            or registry.get('sourceId') != d['sourceId'] or registry.get('pairConfirmed') is not True):
        raise ValueError('Registry/context/pair mismatch')
    files = registry.get('files')
    if not isinstance(files, dict) or set(files) != set(ROLES):
        raise ValueError('Registry must explicitly name all four input roles')
    root = Path(root).resolve(strict=True)
    resolved, hashes = {}, {}
    for role, (suffix, budget) in ROLES.items():
        entry = files[role]
        if not isinstance(entry, dict) or not isinstance(entry.get('file'), str) or not isinstance(entry.get('sha256'), str) or not re.fullmatch(r'[0-9a-f]{64}', entry['sha256']):
            raise ValueError('Invalid local file identity')
        relative = Path(entry['file'])
        if relative.is_absolute() or '..' in relative.parts or len(entry['file']) > 512:
            raise ValueError('Registry paths must be relative to its directory')
        path = (root / relative).resolve(strict=True)
        if not path.is_relative_to(root) or not path.is_file() or path.stat().st_size > budget or (suffix and path.suffix.lower() != suffix):
            raise ValueError('File outside registry directory or role budget')
        with path.open('rb') as f:
            digest = hashlib.file_digest(f, 'sha256').hexdigest()
        if digest != entry['sha256']:
            raise ValueError('Local input digest changed')
        resolved[role], hashes[role] = path, digest
    if len(set(resolved.values())) != len(ROLES):
        raise ValueError('Input roles must be distinct files')
    return {'paths': resolved, 'sha256': hashes, 'referenceId': d['referenceId'], 'sourceId': d['sourceId']}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('handoff', type=Path)
    p.add_argument('registry', type=Path)
    p.add_argument('--confirm', action='store_true', required=True)
    p.add_argument('--check-only', action='store_true')
    p.add_argument('--output', type=Path)
    p.add_argument('--limit', type=int, default=8)
    p.add_argument('--timeout', type=int, default=180)
    a = p.parse_args()
    job = resolve_job(read_json(a.handoff), read_json(a.registry), a.registry.resolve().parent, confirmed=a.confirm)
    if a.check_only:
        print(json.dumps({'status': 'validated-inputs-only', 'referenceId': job['referenceId'], 'sourceId': job['sourceId'], 'sha256': job['sha256'], 'executed': False}, indent=2))
        return
    if a.output is None:
        p.error('Choose a new output directory explicitly')
    from intelligence_optimize import run
    paths = job['paths']
    report = run(read_json(paths['preview'], 1_000_000), paths['renderer'], paths['dry'], paths['reference'], a.output, job['sha256']['renderer'], confirmed_pair=True, limit=a.limit, timeout=a.timeout)
    print(json.dumps({'status': 'experimental-render-report', 'referenceId': job['referenceId'], 'selected_by_training': report['selected_by_training'], 'calibrated': report['calibrated'], 'production_modified': False}, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()

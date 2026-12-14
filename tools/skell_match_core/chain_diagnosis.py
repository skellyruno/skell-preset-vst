"""Bounded native-recipe probes for offline matching, not effect attribution.

These edits describe the candidate's own controls. They cannot establish which
plugins the reference used. The native renderer remains the final validator.
"""
from copy import deepcopy
from hashlib import sha256
import json
import math

STAGES = ('eq', 'compression', 'deess', 'saturation', 'modulation', 'delay', 'room')
SEND = {'modulation': 'motion_mix', 'delay': 'echo_mix', 'room': 'room_mix'}


def _number(x, lo, hi):
    if type(x) not in (int, float) or not math.isfinite(x) or not lo <= x <= hi:
        raise ValueError('Invalid native control')
    return float(x)


def probe_recipe(recipe, stage, factor):
    """Scale one control group, preserving every other setting and raw state.

    Factor zero neutralizes the chosen group (EQ bells only, not highpass;
    compression reduction only, not its makeup). 1.0 is an exact no-op.
    """
    factor = _number(factor, 0, 1.5)
    if stage not in STAGES:
        raise ValueError('Unknown editable control group')
    r = deepcopy(recipe)
    d = r['direct']
    def scaled(value, lo, hi):
        return min(hi, max(lo, _number(value, lo, hi)*factor))
    if stage == 'eq':
        for key in ('bells', 'post_bells'):
            if key not in d:
                continue
            if not isinstance(d[key], list) or len(d[key]) > 8:
                raise ValueError('Invalid bell list')
            for bell in d[key]:
                if not isinstance(bell, list) or len(bell) != 3:
                    raise ValueError('Invalid bell')
                bell[2] = scaled(bell[2], -18, 18)
    elif stage == 'compression':
        if len(d['compressor']) not in (4, 8):
            raise ValueError('Invalid compressor geometry')
        d['compressor'][3] = scaled(d['compressor'][3], 0, .98)
    elif stage in ('deess', 'saturation'):
        key = 'deess' if stage == 'deess' else 'drive'
        d[key] = scaled(d.get(key, 0), 0, 1 if key == 'deess' else 4)
    else:
        key = SEND[stage]
        r[key] = scaled(r[key], 0, 1)
    return r


def recipe_digest(recipe):
    """Hash canonical finite JSON recipe bytes, not a native binary or preset."""
    return sha256(json.dumps(recipe, sort_keys=True, separators=(',', ':'),
                             allow_nan=False).encode('utf-8')).hexdigest()


def editable_proposal(recipe, *, seed, reference_sha256, engine_sha256):
    """Private editable research recipe, not a host state or approved preset."""
    if not isinstance(seed, str) or not seed.strip():
        raise ValueError('Missing seed identity')
    for digest in (reference_sha256, engine_sha256):
        if not isinstance(digest, str) or len(digest) != 64 or any(c not in '0123456789abcdef' for c in digest):
            raise ValueError('Invalid provenance digest')
    r = deepcopy(recipe)
    return dict(schema='skell.editable-native-recipe.v1', status='research_only',
                seed=seed, reference_sha256=reference_sha256,
                engine_sha256=engine_sha256, recipe_sha256=recipe_digest(r),
                recipe=r, editable_groups=list(STAGES),
                original_effect_identity='unknown')

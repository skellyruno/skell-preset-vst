"""Offline shared handoff. Research receipts are caller evidence, not signatures.
No plugin state mutation, audio playback, or factory-bank promotion occurs here.
"""
import json
import math
from copy import deepcopy
from .chain_diagnosis import recipe_digest


def select_training(records):
    """Rank feasible training records; never inspect held-out data.

    The earlier paired optimizer supplies predicted training peaks. These are
    not full-render or +6 dB safety evidence: its final rerender remains required.
    """
    valid=[]
    seen=set()
    for row in records:
        name=row.get('id')
        if not isinstance(name,str) or not name or name in seen:
            raise ValueError('Invalid or duplicate candidate ID')
        seen.add(name)
        score=row.get('training_score')
        peak=row.get('diagnostic',{}).get('training_estimated_peak_db')
        if (type(score) in (float,int) and math.isfinite(score) and score>=0
                and type(peak) in (float,int) and math.isfinite(peak) and peak<=-1):
            valid.append(row)
    return min(valid,key=lambda row:(row['training_score'],row['id'])) if valid else None


def _hash(value):
    return isinstance(value,str) and len(value)==64 and all(c in '0123456789abcdef' for c in value)


def _number(value,lo,hi):
    if type(value) not in (int,float) or not math.isfinite(value) or not lo<=value<=hi:
        raise ValueError('Invalid numeric handoff field')
    return value


def native_state(proposal, receipt, *, input_gain_db):
    """Return bounded module-59 JSON for explicit research import.

    Receipts must bind the exact recipe, engine, reference and tested input
    calibration. They describe actual full nominal/stress renders on at least
    three distinct known recordings; they are not independent validation.
    Native consumer decode/prepare is the authoritative DSP validator.
    """
    _number(input_gain_db,-18,18)
    if proposal.get('schema')!='skell.editable-native-recipe.v1' or proposal.get('status')!='research_only':
        raise ValueError('Expected a research proposal')
    r=deepcopy(proposal['recipe'])
    for key in ('recipe_sha256','engine_sha256','reference_sha256'):
        if not _hash(proposal.get(key)) or receipt.get(key)!=proposal[key]:
            raise ValueError('Receipt provenance mismatch')
    if recipe_digest(r)!=proposal['recipe_sha256']:
        raise ValueError('Recipe digest mismatch')
    if receipt.get('scope')!='full_nominal_plus6' or receipt.get('selection_qualified') is not True:
        raise ValueError('Missing selection or full-render evidence')
    rows=receipt.get('recordings')
    if not isinstance(rows,list) or not 3<=len(rows)<=64:
        raise ValueError('Insufficient full-render evidence')
    ids=set(); hashes=set(); matched=False
    for row in rows:
        name=row.get('recording'); h=row.get('source_sha256')
        if not isinstance(name,str) or not name or name in ids or not _hash(h) or h in hashes:
            raise ValueError('Duplicate or invalid recording evidence')
        ids.add(name);hashes.add(h)
        gain=_number(row.get('input_gain_db'),-18,18)
        _number(row.get('nominal_dbtp'),-200,-1);_number(row.get('stress_dbtp'),-200,-1)
        if row.get('stress_input_db')!=6:
            raise ValueError('Expected actual +6 dB stress evidence')
        matched |= abs(gain-input_gain_db)<1e-9
    if not matched:
        raise ValueError('Input gain was not tested')
    # Match the existing native renderer: recompute the two send SOS sections.
    from scipy import signal
    high=_number(r['send_high_hz'],1000,12000)
    r['send_sos']=signal.butter(2,[220,high],btype='bandpass',fs=44100,output='sos').tolist()
    text=json.dumps(dict(schema='skell.native-vocal-style.v1',recipe=r),separators=(',',':'),allow_nan=False)
    if len(text.encode('utf-8'))>24000:
        raise ValueError('Native state exceeds size bound')
    return text

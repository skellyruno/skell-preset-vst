"""Write a separate Skell Preset module-59 research package from a Core proposal.
The host must still decode/prepare and validate it. Never modifies a factory bank.
"""
import argparse
import io
import json
from pathlib import Path
import zipfile
from skell_match_core.handoff import native_state


def package(proposal, receipt, *, title, input_gain_db):
    if not isinstance(title,str) or not title.strip() or len(title)>80 or any(ord(c)<32 for c in title):
        raise ValueError('Invalid research preset title')
    state=native_state(proposal,receipt,input_gain_db=input_gain_db)
    slots=[dict(slotId=k,type=0,enabled=False,wet=1.,params=[.5]*16,eqQ=[.5]*8) for k in range(16)]
    slots[0].update(type=59,enabled=True,nativeMatchState=state)
    doc=dict(schemaVersion=2,name=title,author='Skell Audio',bank='Sound Match Research',activeSlotCount=10,
             globals=dict(mode=1,inputDb=input_gain_db,mix=1.,outputDb=0.,macros=[.5]*8,micGateOn=False),chain=slots)
    data=json.dumps(doc,separators=(',',':'),allow_nan=False).encode('utf-8')
    stream=io.BytesIO()
    entry=zipfile.ZipInfo('preset.json',(2026,12,6,0,0,0));entry.create_system=3;entry.external_attr=0o600<<16
    with zipfile.ZipFile(stream,'w') as z:
        z.writestr(entry,data,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
    return stream.getvalue()


def load(path):
    p=Path(path)
    if p.stat().st_size>256000:raise ValueError('Input exceeds size budget')
    return json.loads(p.read_bytes())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('proposal','receipt','output'):p.add_argument(key,type=Path)
    p.add_argument('--title',required=True);p.add_argument('--input-gain-db',required=True,type=float)
    a=p.parse_args()
    if a.output.suffix!='.skellpreset':p.error('Expected a .skellpreset output')
    data=package(load(a.proposal),load(a.receipt),title=a.title,input_gain_db=a.input_gain_db)
    with a.output.open('xb') as f:f.write(data)

if __name__=='__main__':main()

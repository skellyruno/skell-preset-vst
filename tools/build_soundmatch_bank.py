"""Build a private native test bank from hash-verified standalone style plans.

Only frozen recipe data enters the bank. Audio, source paths, DLLs, models in
other formats and reference recordings are never read or embedded.
"""
import argparse
import base64
import cmath
import copy
import hashlib
import io
import json
import math
from pathlib import Path
import re
import zipfile
from materialize_artist_bank import check, preserve


def bandpass(high, rate=44100):
    fs=2*rate;lo=fs*math.tan(math.pi*220/rate);hi=fs*math.tan(math.pi*high/rate)
    bw=hi-lo;center=lo*hi;analog=[]
    for sign in (-1,1):
        term=bw*complex(-math.sqrt(.5),sign*math.sqrt(.5))
        root=cmath.sqrt(term*term-4*center)
        analog.extend(((term+root)*.5,(term-root)*.5))
    denominator=1;digital=[]
    for p in analog:
        denominator*=fs-p;z=(fs+p)/(fs-p)
        if z.imag>0:digital.append(z)
    digital.sort(key=abs);gain=bw*bw*fs*fs/denominator.real
    return [[gain,2*gain,gain,1,-2*digital[0].real,abs(digital[0])**2],
            [1,-2,1,1,-2*digital[1].real,abs(digital[1])**2]]


def write_once(path, data):
    if path.exists():
        if path.read_bytes()!=data:raise FileExistsError(path)
    else:
        with path.open('xb') as f:f.write(data)


def build(base_path, manifest_path, output, preset_directory):
    base=check(json.loads(Path(base_path).read_bytes()));manifest_path=Path(manifest_path)
    manifest=json.loads(manifest_path.read_bytes());bank=copy.deepcopy(base)
    if type(manifest['generation']) is not int or manifest['generation']<=base['generation']:
        raise ValueError('The test bank needs a newer generation')
    bank['generation']=manifest['generation'];existing={r['id'] for r in bank['entries']}
    preset_directory=Path(preset_directory);preset_directory.mkdir(parents=True,exist_ok=True)
    for item in manifest['entries']:
        if not re.fullmatch('[a-z0-9_-]{1,64}',item['id']) or item['id'] in existing:
            raise ValueError('New trial identities must be distinct')
        existing.add(item['id']);path=Path(item['plan'])
        if not path.is_absolute():path=manifest_path.parent/path
        raw=path.read_bytes()
        if len(raw)>256000 or hashlib.sha256(raw).hexdigest()!=item['sha256']:
            raise ValueError('Frozen plan checksum differs')
        plan=json.loads(raw)
        if plan['schema']!='skell.native-spatial-style.v1':raise ValueError('Unsupported style plan')
        gain=item['input_gain_db']
        if not isinstance(gain,(int,float)) or not math.isfinite(gain) or not -18<=gain<=18:
            raise ValueError('Invalid declared input trim')
        recipe=copy.deepcopy(plan['recipe']);recipe['send_sos']=bandpass(recipe['send_high_hz'])
        state=json.dumps(dict(schema='skell.native-vocal-style.v1',recipe=recipe),separators=(',',':'),allow_nan=False)
        if len(state.encode())>24000:raise ValueError('Native recipe exceeds its bounded schema')
        slots=[dict(slotId=k,type=0,enabled=False,wet=1.,params=[.5]*16,eqQ=[.5]*8)for k in range(16)]
        slots[0].update(type=59,enabled=True,nativeMatchState=state)
        doc=dict(schemaVersion=2,name=item['title'],author='Skell Audio',bank='Main Vocals',activeSlotCount=10,
                 globals=dict(mode=1,inputDb=gain,mix=1.,outputDb=0.,macros=[.5]*8,micGateOn=False),chain=slots)
        data=json.dumps(doc,separators=(',',':'),allow_nan=False).encode()
        stream=io.BytesIO();info=zipfile.ZipInfo('preset.json',(2026,12,2,0,0,0))
        info.create_system=3;info.external_attr=0o600<<16
        with zipfile.ZipFile(stream,'w')as z:z.writestr(info,data,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
        package=stream.getvalue();digest=hashlib.sha256(package).hexdigest()
        bank['entries'].append(dict(id=item['id'],artistId=item['artist_id'],artist=item['artist'],title=item['title'],
             type='main',pair=item['pair'],sha256=digest,history=[digest],payload=base64.b64encode(package).decode('ascii')))
        write_once(preset_directory/(item['id']+'.skellpreset'),package)
    check(bank);preserve(bank,base)
    encoded=json.dumps(bank,separators=(',',':'),allow_nan=False).encode()
    write_once(Path(output),encoded)
    return dict(entries=len(bank['entries']),added=len(manifest['entries']),sha256=hashlib.sha256(encoded).hexdigest())


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('base','manifest','output','preset_directory'):p.add_argument(key,type=Path)
    a=p.parse_args();print(json.dumps(build(a.base,a.manifest,a.output,a.preset_directory),indent=2))

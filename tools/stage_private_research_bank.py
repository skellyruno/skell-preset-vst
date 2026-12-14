"""Append native Sound Match research packages to a PRIVATE build-only bank.

Do not use this output for public catalog publication. The actual native
ArtistBank/PresetPackage decoder and private build validation remain required.
"""
import argparse
import base64
import copy
import hashlib
import importlib.util
import json
from pathlib import Path
import re
from materialize_artist_bank import check, preserve, LIMIT

KEY=re.compile(r'[a-z0-9_-]{1,64}')
HEX=re.compile(r'[0-9a-f]{64}')


def stage(base, manifest, root, decode):
    check(base)
    if (manifest.get('schema')!='skell.private-research-overlay.v1' or
            manifest.get('base_generation')!=base['generation'] or
            type(manifest.get('generation')) is not int or manifest['generation']<=base['generation']):
        raise ValueError('private overlay generation mismatch')
    entries=manifest.get('entries')
    if not isinstance(entries,list) or not 1<=len(entries)<=64:
        raise ValueError('invalid research catalog size')
    root=Path(root).resolve(strict=True);result=copy.deepcopy(base)
    result['generation']=manifest['generation'];used={r['id'] for r in base['entries']}
    for row in entries:
        if (row.get('status')!='research_only' or row.get('production_approved') is not False or
                not all(isinstance(row.get(k),str) and KEY.fullmatch(row[k]) for k in ('id','artistId','pair')) or
                not row['id'].endswith('_research') or row['id'] in used or row.get('type') not in ('main','adlib')):
            raise ValueError('invalid distinct research identity')
        if not all(isinstance(row.get(k),str) and 0<len(row[k])<=n and not any(c in row[k] for c in '\r\n\t\0') for k,n in [('artist',60),('title',72)]):
            raise ValueError('invalid research labels')
        name=row.get('file');h=row.get('sha256')
        if not isinstance(name,str) or Path(name).name!=name or '\\' in name or not name.endswith('.skellpreset') or not isinstance(h,str) or not HEX.fullmatch(h):
            raise ValueError('invalid research package path/hash')
        p=root/name
        if p.is_symlink() or not p.is_file() or not 0<p.stat().st_size<=262500:
            raise ValueError('native artist bank payload exceeds limit')
        raw=p.read_bytes();payload=base64.b64encode(raw).decode('ascii')
        if len(payload)>350000 or hashlib.sha256(raw).hexdigest()!=h:
            raise ValueError('research package hash/size mismatch')
        doc=decode(raw) # shared bounded native schema-2/3 resource validator
        if doc.get('schemaVersion') not in (2,3) or not any(s.get('enabled') is True for s in doc['chain']):
            raise ValueError('empty or unsupported native rack')
        used.add(row['id']);result['entries'].append(dict(**{k:row[k] for k in ('id','artistId','artist','title','type','pair','sha256')},history=[h],payload=payload))
    if len(result['entries'])>1000:raise ValueError('bank size limit')
    preserve(result,base)
    data=json.dumps(result,ensure_ascii=False,separators=(',',':'),allow_nan=False).encode('utf-8')
    if len(data)>LIMIT:raise ValueError('private bank exceeds runtime limit')
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('base','manifest','package_dir','output'):p.add_argument(k,type=Path)
    p.add_argument('--decoder',type=Path,required=True);a=p.parse_args()
    if a.base.stat().st_size>LIMIT or a.manifest.stat().st_size>256000:raise ValueError('oversized input')
    raw=a.base.read_bytes();m=json.loads(a.manifest.read_bytes())
    blob=hashlib.sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()
    if blob!=m['base_blob_sha1']:raise ValueError('base catalog Git blob mismatch')
    if hashlib.sha256(a.decoder.read_bytes()).hexdigest()!=m['decoder_sha256']:raise ValueError('shared decoder checksum mismatch')
    spec=importlib.util.spec_from_file_location('verified_native_package_io',a.decoder);mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    data=stage(json.loads(raw),m,a.package_dir,mod.decode)
    with a.output.open('xb') as f:f.write(data)
    print('Private append-only research bank staged; no installed or public catalog changed')

if __name__=='__main__':main()

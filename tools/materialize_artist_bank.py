"""Materialize the versioned artist catalog without network or private recordings.
The source archive is a lossless transport of the native preset documents and
ZIP metadata. The published JSON contains exact original package bytes.
"""
import argparse
import base64
import hashlib
import io
import json
import lzma
from pathlib import Path
import re
import zipfile

LIMIT = 8 * 1024 * 1024
KEY = re.compile(r'[a-z0-9_-]{1,64}')
HEX = re.compile(r'[0-9a-f]{64}')


def check(bank):
    if bank.get('schema') != 1 or type(bank.get('generation')) is not int or not 0 < bank['generation'] < 2**31:
        raise ValueError('invalid catalog generation')
    rows = bank['entries']
    if not 0 < len(rows) <= 1000:
        raise ValueError('invalid catalog size')
    seen = set()
    for row in rows:
        for key in ('id', 'artistId', 'pair'):
            if not KEY.fullmatch(row[key]):
                raise ValueError('invalid stable identity')
        if row['id'] in seen or row['type'] not in ('main', 'adlib'):
            raise ValueError('duplicate or invalid preset identity')
        seen.add(row['id'])
        if not all(0 < len(row[key]) <= limit and not any(c in row[key] for c in '\r\n\t\0') for key,limit in [('artist',60),('title',72)]):
            raise ValueError('invalid label')
        history = row['history']
        if not 0 < len(history) <= 256 or any(not HEX.fullmatch(h) for h in history) or row['sha256'] not in history:
            raise ValueError('invalid history')
        raw = base64.b64decode(row['payload'], validate=True)
        if hashlib.sha256(raw).hexdigest() != row['sha256']:
            raise ValueError('package checksum mismatch: '+row['id'])
        with zipfile.ZipFile(io.BytesIO(raw)) as archive:
            if archive.namelist() != ['preset.json'] or not 0 < archive.getinfo('preset.json').file_size <= 256 * 1024 or archive.testzip():
                raise ValueError('invalid preset archive: '+row['id'])
            doc = json.loads(archive.read('preset.json'))
            if doc.get('schemaVersion') not in (1,2):
                raise ValueError('unknown native preset schema')
    return bank


def unpack(source):
    compressed = source.read_bytes()
    if len(compressed)>LIMIT:
        raise ValueError('oversized source')
    decoder = lzma.LZMADecompressor(memlimit=128*1024*1024)
    raw = decoder.decompress(compressed, max_length=LIMIT+1)
    if len(raw)>LIMIT or not decoder.eof or decoder.unused_data:
        raise ValueError('invalid compressed catalog')
    data = json.loads(raw)
    # Future exports may use the canonical bank JSON directly, with every
    # package carried verbatim, even when a different ZIP writer is used.
    if data['entries'] and isinstance(data['entries'][0],dict):
        return check(data)
    entries=[]
    for pid,aid,artist,title,kind,pair,history,date,doc,sha in data['entries']:
        for level in (6,1,2,3,4,5,7,8,9):
            output=io.BytesIO()
            info=zipfile.ZipInfo('preset.json',tuple(date))
            info.create_system=3
            info.external_attr=0o600 << 16
            with zipfile.ZipFile(output,'w') as archive:
                archive.writestr(info,doc.encode('utf-8'),compress_type=zipfile.ZIP_DEFLATED,compresslevel=level)
            payload=output.getvalue()
            if hashlib.sha256(payload).hexdigest()==sha:
                break
        else:
            raise ValueError('could not reproduce original native bytes: '+pid)
        entries.append(dict(id=pid,artistId=aid,artist=artist,title=title,type=kind,pair=pair,sha256=sha,history=history,payload=base64.b64encode(payload).decode('ascii')))
    return check(dict(schema=data['schema'],generation=data['generation'],entries=entries,artwork=[]))


def preserve(next_bank, previous):
    check(previous)
    if next_bank['generation'] < previous['generation']:
        raise ValueError('catalog downgrade')
    if next_bank['generation'] == previous['generation'] and next_bank != previous:
        raise ValueError('conflicting generation; bump generation for any change')
    current = {row['id']: row for row in next_bank['entries']}
    for old in previous['entries']:
        row = current.get(old['id'])
        if not row or row['artistId'] != old['artistId'] or not set(old['history']).issubset(row['history']):
            raise ValueError('catalog must preserve prior identities and revisions: '+old['id'])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--pack',action='store_true',help='Pack a validated canonical JSON for a subsequent release')
    p.add_argument('--previous',type=Path,help='Previously published JSON; reject rollback or lost revision history')
    p.add_argument('--artwork',type=Path,help='Verified build-only artwork rows; leave published preset data unchanged')
    args=p.parse_args()
    if args.pack and args.artwork:
        p.error('--artwork is for build-only JSON')
    if args.pack:
        bank=check(json.loads(args.source.read_bytes()))
        result=lzma.compress(json.dumps(bank,ensure_ascii=False,separators=(',',':')).encode('utf-8'))
    else:
        bank=unpack(args.source) if args.source.suffix=='.xz' else check(json.loads(args.source.read_bytes()))
        if args.artwork:
            rows=json.loads(args.artwork.read_bytes())
            if not isinstance(rows,list) or len(rows)>128:
                raise ValueError('invalid artwork list')
            known={row['artistId']:row['artist'] for row in bank['entries']}
            seen=set()
            for row in rows:
                aid=row['artistId'];raw=base64.b64decode(row['payload'],validate=True)
                if aid in seen or known.get(aid)!=row['artist'] or not 24<=len(raw)<=1024*1024 or hashlib.sha256(raw).hexdigest()!=row['sha256'] or raw[:8]!=b'\x89PNG\r\n\x1a\n':
                    raise ValueError('invalid owner artwork')
                seen.add(aid)
            bank['artwork']=rows
        result=json.dumps(bank,ensure_ascii=False,separators=(',',':')).encode('utf-8')
    if args.previous:
        preserve(bank, json.loads(args.previous.read_bytes()))
    if len(result)>LIMIT:
        raise ValueError('oversized catalog')
    args.output.parent.mkdir(parents=True,exist_ok=True)
    pending=args.output.with_suffix(args.output.suffix+'.tmp')
    pending.write_bytes(result)
    pending.replace(args.output)
    print(f"Validated {len(bank['entries'])} native presets, generation {bank['generation']}")

if __name__=='__main__':
    main()

"""Verify the exact x64 original-FL worker and its matching source inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

SDK_COMMIT = 'e215efa9845b8eb07c59801ce68472d20df443cf'

def sha(path, text=False):
    data=Path(path).read_bytes()
    return hashlib.sha256(data.replace(b'\r\n',b'\n') if text else data).hexdigest()

def expected(root, worker):
    root=Path(root);worker=Path(worker)
    if not worker.is_file() or not 64<=worker.stat().st_size<=64*1024*1024:
        raise ValueError('Missing or oversized native worker')
    data=worker.read_bytes();offset=struct.unpack_from('<I',data,0x3c)[0]
    if data[:2]!=b'MZ' or offset>len(data)-6 or data[offset:offset+4]!=b'PE\0\0' or struct.unpack_from('<H',data,offset+4)[0]!=0x8664:
        raise ValueError('Native worker is not an x64 PE executable')
    cpp=(root/'Source/host/IsolatedAudioTransport.h').read_text(encoding='utf-8')
    rust=root/'tools/isolated-host/skell-preset-native-worker.rs'
    cpp_version=re.search(r'\bversion\s*=\s*(\d+)',cpp)
    rust_version=re.search(r'\bversion\s*!=\s*(\d+)',rust.read_text(encoding='utf-8'))
    if not cpp_version or not rust_version or cpp_version[1]!=rust_version[1]:
        raise ValueError('C++ and Rust worker protocols differ')
    cpp_capacity=re.search(r'\bmaxStateBytes\s*=\s*(\d+)\s*\*\s*1024\s*\*\s*1024',cpp)
    rust_capacity=re.search(r'\bSTATE_BYTES\s*:\s*usize\s*=\s*(\d+)\s*\*\s*1024\s*\*\s*1024',rust.read_text(encoding='utf-8'))
    if not cpp_capacity or not rust_capacity or cpp_capacity[1]!=rust_capacity[1]:
        raise ValueError('C++ and Rust native state capacities differ')
    commit=subprocess.check_output(['git','-C',str(root),'rev-parse','HEAD'],text=True).strip()
    if not re.fullmatch('[a-f0-9]{40}',commit):raise ValueError('Invalid source commit')
    return dict(schema=1,sourceCommit=commit,sdkCommit=SDK_COMMIT,protocol=int(cpp_version[1]),maxStateBytes=int(cpp_capacity[1])*1024*1024,
                workerSha256=sha(worker),workerSourceSha256=sha(rust,True),
                buildScriptSha256=sha(root/'tools/isolated-host/build-studio-worker.ps1',True))

def verify(root, worker, metadata):
    if not Path(metadata).is_file() or Path(metadata).stat().st_size>16384:raise ValueError('Invalid worker metadata bounds')
    found=json.loads(Path(metadata).read_text(encoding='utf-8-sig'))
    if not isinstance(found,dict) or type(found.get('schema')) is not int or type(found.get('protocol')) is not int or found!=expected(root,worker):
        raise ValueError('Native worker source, SDK, protocol or binary identity mismatch')

def self_test(root):
    with tempfile.TemporaryDirectory() as folder:
        worker=Path(folder)/'worker.exe';metadata=Path(folder)/'metadata.json'
        data=bytearray(128);data[:2]=b'MZ';struct.pack_into('<I',data,0x3c,64);data[64:68]=b'PE\0\0';struct.pack_into('<H',data,68,0x8664)
        worker.write_bytes(data);good=expected(root,worker);metadata.write_text(json.dumps(good),encoding='utf-8');verify(root,worker,metadata)
        for field,value in [('sourceCommit','0'*40),('protocol',3),('protocol',True),('maxStateBytes',1048576),('sdkCommit','0'*40),('workerSourceSha256','0'*64),('workerSha256','0'*64)]:
            bad={**good,field:value};metadata.write_text(json.dumps(bad),encoding='utf-8')
            try:verify(root,worker,metadata)
            except ValueError:pass
            else:raise AssertionError('Accepted mismatched '+field)
        metadata.write_text(json.dumps(good),encoding='utf-8');struct.pack_into('<H',data,68,0x14c);worker.write_bytes(data)
        try:verify(root,worker,metadata)
        except ValueError:pass
        else:raise AssertionError('Accepted 32-bit worker')
    print('PASS native worker provenance and architecture rejection cases')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--worker',type=Path);p.add_argument('--metadata',type=Path);p.add_argument('--write',action='store_true');p.add_argument('--self-test',action='store_true');a=p.parse_args()
    root=Path(__file__).resolve().parents[1]
    if a.self_test:self_test(root);return
    if not a.worker or not a.metadata:p.error('--worker and --metadata are required')
    if a.write:
        with a.metadata.open('x',encoding='utf-8') as stream:json.dump(expected(root,a.worker),stream,indent=2)
    verify(root,a.worker,a.metadata);print('Verified native worker source, SDK, protocol and x64 binary')

if __name__=='__main__':main()

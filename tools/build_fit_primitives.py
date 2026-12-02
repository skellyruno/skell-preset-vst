"""Build an audited fixed-parameter primitive worker; not a native VST3 build."""
import argparse, hashlib, shutil, subprocess
from pathlib import Path
PINS={'Source/chain/BasicDSP.h':'c0632756d476b7103222c0c312a85a54f481c11c','Source/PluginProcessor.cpp':'128825d92c0f2ccd9887321aff60dce81a151f86'}
def blob(path):
    b=path.read_bytes();return hashlib.sha1(f'blob {len(b)}\0'.encode()+b).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--compiler',default='g++');a=p.parse_args();root=Path(__file__).resolve().parents[1];out=a.output.resolve()
    for path,sha in PINS.items():
        if blob(root/path)!=sha:raise ValueError('Re-audit primitive mappings: '+path)
    if out.exists():raise FileExistsError(out)
    compiler=shutil.which(a.compiler)
    if not compiler:raise ValueError('C++17 compiler unavailable')
    subprocess.run([compiler,'-std=c++17','-O3','-Wall','-Wextra','-Werror','-fPIC','-shared','-I'+str(root/'Source/chain'),str(root/'tools/fit_primitives.cpp'),'-o',str(out)],check=True,timeout=120)
    print(hashlib.sha256(out.read_bytes()).hexdigest())
if __name__=='__main__':main()

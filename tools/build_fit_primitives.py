"""Build an audited fixed-parameter primitive worker; not a native VST3 build."""
import argparse, hashlib, json, os, shutil, subprocess, tempfile
from pathlib import Path
PINS=json.loads(Path(__file__).with_name('intelligence_sources.json').read_text(encoding='utf-8'))
def blob(path):
    b=path.read_bytes().replace(b'\r\n',b'\n');return hashlib.sha1(f'blob {len(b)}\0'.encode()+b).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--compiler',default='cl' if os.name=='nt' else 'g++');a=p.parse_args();root=Path(__file__).resolve().parents[1];out=a.output.resolve()
    for path,sha in PINS.items():
        if blob(root/path)!=sha:raise ValueError('Re-audit primitive mappings: '+path)
    if out.exists():raise FileExistsError(out)
    compiler=shutil.which(a.compiler)
    if not compiler:raise ValueError('C++17 compiler unavailable')
    with tempfile.TemporaryDirectory(prefix='skell-fit-build-',dir=out.parent) as folder:
        binary=Path(folder)/('fit.dll' if os.name=='nt' else 'fit.so')
        if Path(compiler).name.lower() in ('cl','cl.exe'):
            command=[compiler,'/nologo','/std:c++17','/O2','/W4','/WX','/fp:strict','/EHsc','/utf-8','/MD','/LD',
                     '/I'+str(root/'Source/chain'),str(root/'tools/fit_primitives.cpp'),'/Fo'+str(Path(folder)/'fit.obj'),
                     '/link','/OUT:'+str(binary),'/IMPLIB:'+str(Path(folder)/'fit.lib'),'/EXPORT:skell_fit_render']
        else:
            command=[compiler,'-std=c++17','-O3','-Wall','-Wextra','-Werror','-fPIC','-shared','-I'+str(root/'Source/chain'),str(root/'tools/fit_primitives.cpp'),'-o',str(binary)]
        subprocess.run(command,check=True,timeout=120)
        # Windows rename refuses an existing destination. POSIX rename would
        # overwrite it, so use a no-overwrite hard link on that platform.
        if os.name=='nt':os.rename(binary,out)
        else:os.link(binary,out)
    print(hashlib.sha256(out.read_bytes()).hexdigest())
if __name__=='__main__':main()

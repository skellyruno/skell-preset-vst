"""Native experiment import/render gate, using only generated non-private PCM."""
import argparse
import hashlib
import json
import math
import struct
import subprocess
import tempfile
import wave
import zipfile
from pathlib import Path
from intelligence_export import export


def seed(gain_db, trim_db):
    p = [round(math.log(1000/40)/math.log(300), 3), .5 + gain_db/24, .1, 0.] + [.5]*12
    chain = [dict(slotId=0, type=1, enabled=True, wet=1., params=p)]
    chain += [dict(slotId=i, type=0, enabled=False, wet=1., params=[.5]*16) for i in range(1,16)]
    return dict(approval='experimental-unrendered', requiresMeasuredRender=True,
                document=dict(schemaVersion=2, name='Intelligence native smoke (experimental)', author='Skell Audio', bank='Intelligence Experiments', activeSlotCount=10,
                              globals=dict(mode=1, inputDb=0., outputDb=trim_db, mix=1., macros=[.5]*8), chain=chain))


def input_wav(path, rate):
    # Exactly 2 s, separate left/right amplitudes, no private source recordings.
    with wave.open(str(path),'wb') as w:
        w.setparams((2,2,rate,0,'NONE','not compressed'))
        data=bytearray()
        for i in range(2*rate):
            s=math.sin(2*math.pi*1000*i/rate)
            data.extend(struct.pack('<hh',round(.08*32767*s),round(.04*32767*s)))
        w.writeframes(data)


def read_float_wav(path, rate):
    data=path.read_bytes()
    if len(data)>4*1024*1024 or len(data)<44 or data[:4]!=b'RIFF' or data[8:12]!=b'WAVE':raise ValueError('Invalid RIFF')
    if struct.unpack_from('<I',data,4)[0]+8!=len(data):raise ValueError('Incorrect RIFF size')
    chunks={};pos=12
    while pos+8<=len(data):
        tag,size=struct.unpack_from('<4sI',data,pos);pos+=8
        if pos+size>len(data):raise ValueError('Truncated WAV chunk')
        if tag in (b'fmt ',b'data'):
            if tag in chunks:raise ValueError('Duplicate required WAV chunk')
            chunks[tag]=data[pos:pos+size]
        pos+=size+(size&1)
    fmt=chunks.get(b'fmt ',b'');payload=chunks.get(b'data',b'')
    if pos!=len(data) or len(fmt)<16:raise ValueError('Missing or malformed WAV format')
    code,ch,sr,byte_rate,align,bits=struct.unpack_from('<HHIIHH',fmt)
    if code==0xfffe:
        if len(fmt)<40 or fmt[24:40]!=bytes.fromhex('0300000000001000800000aa00389b71'):raise ValueError('Expected extensible IEEE float')
        code=3
    if (code,ch,sr,byte_rate,align,bits)!=(3,2,rate,rate*8,8,32) or len(payload)!=rate*2*8:raise ValueError('Wrong output geometry or format')
    samples=list(struct.iter_unpack('<ff',payload));peak=0.;energy=[0.,0.]
    for i,(l,r) in enumerate(samples):
        if not math.isfinite(l) or not math.isfinite(r):raise ValueError('Nonfinite output')
        peak=max(peak,abs(l),abs(r))
        if i>=rate:energy[0]+=l*l;energy[1]+=r*r
    if peak>=10**(-1/20) or min(energy)<=1e-10:raise ValueError('Unsafe or silent output')
    return dict(peak_db=20*math.log10(peak),left_db=10*math.log10(energy[0]/rate),right_db=10*math.log10(energy[1]/rate),frames=len(samples))


def require_delta(a,b,expected,tolerance=.25):
    for key in ('left_db','right_db'):
        delta=b[key]-a[key]
        if abs(delta-expected)>tolerance:raise ValueError(f'{key} measured {delta:.3f} dB, expected {expected:.3f} dB')


def run(renderer):
    renderer=Path(renderer).resolve(strict=True)
    report={'schema':'skell.intelligence.native-smoke.v1','renderer_sha256':hashlib.sha256(renderer.read_bytes()).hexdigest(),'rates':[]}
    with tempfile.TemporaryDirectory(prefix='skell-intelligence-') as tmp:
        root=Path(tmp)
        for rate in (44100,48000):
            folder=root/str(rate);folder.mkdir();source=folder/'dry.wav';input_wav(source,rate)
            results={}
            for name,gain,trim in [('flat',0,-12),('boost',6,-12),('trim',6,-18)]:
                preset=folder/(name+'.skellpreset');output=folder/(name+'.wav');export(seed(gain,trim),preset)
                args=[str(renderer),'--intelligence-package',str(preset),str(source),str(output)]
                subprocess.run(args,check=True,timeout=90)
                results[name]=read_float_wav(output,rate)
                if name=='flat':
                    previous=hashlib.sha256(output.read_bytes()).digest()
                    rejected=subprocess.run(args,timeout=30)
                    if rejected.returncode==0 or hashlib.sha256(output.read_bytes()).digest()!=previous:raise ValueError('Overwrite rejection failed')
            require_delta(results['flat'],results['boost'],6.)
            require_delta(results['boost'],results['trim'],-6.)
            for result in results.values():
                if abs(result['left_db']-result['right_db']-20*math.log10(2))>.1:raise ValueError('Stereo balance changed')
            report['rates'].append({'rate':rate,'renders':results})
    report['native_render_smoke_passed']=True
    report['fl_studio_verified']=False
    print(json.dumps(report,indent=2,allow_nan=False))
    return report


def self_test():
    rate=16000
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp);a=p/'dry.wav';input_wav(a,rate)
        with wave.open(str(a)) as w:assert (w.getnchannels(),w.getframerate(),w.getnframes())==(2,rate,rate*2)
        export(seed(6,-12),p/'seed.skellpreset')
        with zipfile.ZipFile(p/'seed.skellpreset') as z:doc=json.loads(z.read('preset.json'))
        assert doc['chain'][0]['params'][1]==.75 and doc['globals']['outputDb']==-12
        def fixture(name,scale,corrupt=False):
            payload=struct.pack('<ff',float('nan') if corrupt else .08*scale,.04*scale)*(2*rate)
            fmt=struct.pack('<HHIIHH',3,2,rate,rate*8,8,32)
            body=b'WAVEfmt '+struct.pack('<I',len(fmt))+fmt+b'data'+struct.pack('<I',len(payload))+payload
            f=p/name;f.write_bytes(b'RIFF'+struct.pack('<I',len(body))+body);return f
        flat=read_float_wav(fixture('flat.wav',1),rate);boost=read_float_wav(fixture('boost.wav',10**(.3)),rate)
        require_delta(flat,boost,6)
        for bad in (fixture('bad.wav',1,True),fixture('hot.wav',20)):
            try:read_float_wav(bad,rate)
            except ValueError:pass
            else:raise AssertionError('Invalid output accepted')
        try:require_delta(flat,boost,-6)
        except ValueError:pass
        else:raise AssertionError('Wrong gain delta accepted')
    print('PASS fixture generation, real package exporter, RIFF float parsing, gain comparison, nonfinite/peak/delta rejection (no native renderer invoked)')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--renderer',type=Path);p.add_argument('--self-test',action='store_true');a=p.parse_args()
    if a.self_test and not a.renderer:self_test()
    elif a.renderer and not a.self_test:run(a.renderer)
    else:p.error('Choose exactly one mode')

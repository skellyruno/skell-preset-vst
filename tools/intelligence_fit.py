"""Local experimental EQ/compressor fitting; not a JUCE render or listening approval."""
import argparse, ctypes, hashlib, json, math
from pathlib import Path
import numpy as np
import soundfile as sf
from intelligence_training import segment_alignment
from intelligence_measure import peak, db
from intelligence_export import export as export_seed


def read(path):
    i=sf.info(path)
    if not 16000<=i.samplerate<=192000 or i.channels not in (1,2) or not 4*i.samplerate<=i.frames<=30*i.samplerate:
        raise ValueError('Expected 4–30 seconds of mono/stereo PCM, 16–192 kHz')
    x,r=sf.read(path,dtype='float32',always_2d=True)
    if not np.isfinite(x).all() or np.max(np.abs(x))>32:raise ValueError('Invalid audio')
    return np.ascontiguousarray(np.repeat(x,2,axis=1) if i.channels==1 else x),r


def renderer(path,expected):
    path=Path(path).resolve()
    if hashlib.sha256(path.read_bytes()).hexdigest()!=expected:raise ValueError('Renderer hash mismatch')
    fn=ctypes.CDLL(str(path)).skell_fit_render
    ptr=np.ctypeslib.ndpointer(dtype=np.float32,flags='C_CONTIGUOUS')
    fn.argtypes=[ptr,ptr,ctypes.c_size_t,ctypes.c_int,ptr,ctypes.c_int,ctypes.c_int,ctypes.c_float]
    fn.restype=ctypes.c_int
    def render(x,rate,params,eq,comp,trim):
        x=np.ascontiguousarray(x,dtype=np.float32);y=np.empty_like(x)
        p=np.ascontiguousarray(params,dtype=np.float32)
        if x.ndim!=2 or x.shape[1]!=2 or p.shape!=(9,) or not fn(x,y,len(x),rate,p,int(eq),int(comp),trim):raise ValueError('Primitive render failed')
        return y
    return render


def norm(f,g,q,thr,ratio):
    return np.round([math.log(f/40)/math.log(300),.5+g/24,(q-.3)/7,0,(thr+48)/42,(ratio-1)/11,13/98,100/480,.5],3).astype(np.float32)


def err(a,b):
    a=a.astype(np.float64);b=b.astype(np.float64)
    return float(np.sqrt(np.sum((a-b)**2)/max(np.sum(a*a),1e-12)))


def optimize(dry,reference,rate,render,*,confirmed=False):
    if not confirmed:raise ValueError('Explicit same-take and stage confirmation required')
    if dry.shape!=reference.shape or dry.ndim!=2 or dry.shape[1]!=2 or not 4*rate<=len(dry)<=30*rate or not np.isfinite(dry).all() or not np.isfinite(reference).all():raise ValueError('Invalid pair')
    n=len(dry)//2; x=dry[:n];target=reference[:n]
    segment_alignment(target,x,rate)
    if db(peak(target))>-1:raise ValueError("Training reference exceeds headroom gate")
    baseline=err(target,x);best=None;count=0
    # Entire search is training-only. Fit constrained trim to target amplitude.
    def score(p,eq,comp):
        nonlocal count,best
        y=render(x,rate,p,eq,comp,0);count+=1
        num=float(np.sum(target.astype(np.float64)*y));den=float(np.sum(y.astype(np.float64)**2))
        trim=round(float(np.clip(20*np.log10(max(num/max(den,1e-12),1e-12)),-24,0)),3)
        trim=min(trim,math.floor((-1-db(peak(y)))*1000)/1000)
        if trim < -24:return
        z=y*10**(trim/20);loss=err(target,z)
        if best is None or loss<best[0]:best=(loss,p.copy(),eq,comp,trim)
    # Search small interpretable stages, then coordinate-refine the best. No holdout tuning.
    score(norm(1000,0,1,-18,2),False,False)
    for f in [250,800,2500,5000]:
        for g in [-6,-3,3,6]:score(norm(f,g,1,-18,2),True,False)
    for thr in [-30,-24,-18,-12]:
        for ratio in [2,4]:score(norm(1000,0,1,thr,ratio),False,True)
    if best is None:raise ValueError("No safe training candidate")
    p=best[1].copy();eq=best[2]
    for thr in [-30,-24,-18,-12]:
        for ratio in [2,4]:
            q=p.copy();q[4:6]=norm(1000,0,1,thr,ratio)[4:6];score(q,eq,True)
    p=best[1].copy();comp=best[3]
    for f in [250,800,2500,5000]:
        for g in [-6,-3,3,6]:
            q=p.copy();q[:4]=norm(f,g,1,-18,2)[:4];score(q,True,comp)
    for step in [.04,.015]:
        for i in [0,1,2,4,5,6,7]:
            p=best[1].copy();eq,comp=best[2:4]
            if (i<4 and not eq) or (i>=4 and not comp):continue
            for sign in [-1,1]:
                q=p.copy();q[i]=np.round(np.clip(q[i]+sign*step,0,1),3);score(q,eq,comp)
    loss,p,eq,comp,trim=best
    # Freeze parameters, render full take once, then inspect the holdout.
    y=render(dry,rate,p,eq,comp,trim)
    segment_alignment(reference[n:],y[n:],rate)
    held=err(reference[n:],y[n:]);heldbase=err(reference[n:],dry[n:]);pk=db(peak(y))
    report={'schema':'skell.intelligence.primitive-fit.v1','training_candidates':count,'training_baseline_nrmse':baseline,'training_nrmse':loss,'holdout_baseline_nrmse':heldbase,'holdout_nrmse':held,'estimated_peak_db':pk,'params':p.tolist(),'eq':eq,'compressor':comp,'trimDb':trim,'eligible_for_listening':held<heldbase and loss<baseline and pk<=-1 and db(peak(reference[n:]))<=-1 and (eq or comp),'native_verified':False,'renderer_scope':'fixed EQ/compressor primitives; no JUCE smoothing/PDC/host validation','requires_listening':True}
    return report,y


def export(report,path):
    if not report['eligible_for_listening']:raise ValueError('Holdout or peak gate did not pass')
    chain=[]
    for active,t,params in [(report['eq'],1,report['params'][:4]),(report['compressor'],2,report['params'][4:])]:
        if active:chain.append(dict(slotId=len(chain),type=t,enabled=True,wet=1,params=[round(p,3) for p in params]+[.5]*(16-len(params))))
    while len(chain)<16:chain.append(dict(slotId=len(chain),type=0,enabled=False,wet=1,params=[.5]*16))
    doc=dict(schemaVersion=2,name='Intelligence Primitive Fit (Experimental)',author='Skell Audio',bank='Intelligence Experiments',activeSlotCount=10,globals=dict(mode=1,inputDb=0,outputDb=report['trimDb'],mix=1,macros=[.5]*8),chain=chain)
    path=Path(path)
    if path.suffix!='.skellpreset':raise ValueError('Expected .skellpreset')
    return export_seed({'approval':'experimental-unrendered','requiresMeasuredRender':True,'document':doc},path)


def main():
    a=argparse.ArgumentParser(description=__doc__)
    for n in ['dry','reference','renderer','output']:a.add_argument(n,type=Path)
    a.add_argument('--renderer-sha256',required=True);a.add_argument('--confirmed-pair',action='store_true',required=True);args=a.parse_args()
    x,r=read(args.dry);ref,s=read(args.reference)
    if r!=s:raise ValueError('Sample rate mismatch')
    render=renderer(args.renderer,args.renderer_sha256);report,y=optimize(x,ref,r,render,confirmed=args.confirmed_pair)
    report['provenance']={k+'_sha256':hashlib.sha256(getattr(args,k).read_bytes()).hexdigest() for k in ('dry','reference','renderer')}
    args.output.mkdir(parents=True,exist_ok=False)
    (args.output/'report.json').write_text(json.dumps(report,indent=2,allow_nan=False))
    if report['eligible_for_listening']:
        export(report,args.output/'experimental.skellpreset');sf.write(args.output/'render.wav',y,r,subtype='FLOAT')
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()

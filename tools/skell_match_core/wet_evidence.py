"""Training-only sparse stereo echo proposals for the existing native core.

The fit is evidence for delayed coherent residuals, not vendor identification.
A separate native render and full qualification are always required.
"""
import numpy as np
from scipy import signal

RATE=44100

def propose_echo(candidate, reference, *, max_taps=3):
    y,t=(np.asarray(v,dtype=np.float64) for v in (candidate,reference))
    if y.shape!=t.shape or y.ndim!=2 or y.shape[1]!=2 or len(y)<3*RATE or not all(np.isfinite(v).all() for v in (y,t)) or type(max_taps) is not int or not 1<=max_taps<=5:
        raise ValueError('expected finite aligned stereo training pair')
    cut=2*len(y)//3
    py,pt=(np.mean(v[:cut]**2) for v in (y,t))
    if min(py,pt)<1e-12:raise ValueError('inactive training pair')
    t=t*np.sqrt(py/pt); residual=t-y
    k=np.tan(np.pi*3500/RATE);b=k/(1+k);a=(k-1)/(k+1)
    basis=np.column_stack((y,signal.lfilter([b,b],[1,a],y,axis=0)))
    lo=int(.045*RATE);hi=min(int(1.8*RATE),cut//3)
    if hi<=lo:return None
    # Compute correlations once for the fit fold. All channels and lowpass
    # basis participate; suppress neighbouring peaks of the same echo.
    r=residual[:cut];s=basis[:cut];power=np.sum(s*s,axis=0)
    score=np.zeros(hi-lo+1)
    for i in range(4):
        if power[i]<1e-10:continue
        for j in range(2):
            cc=signal.correlate(r[:,j],s[:,i],method='fft')[cut-1+lo:cut+hi]
            score+=cc*cc/(power[i]*max(np.dot(r[:,j],r[:,j]),1e-12))
    peaks=signal.find_peaks(score,distance=int(.035*RATE))[0]
    peaks=sorted(peaks,key=lambda i:(-score[i],i))[:12]
    if not peaks:return None
    # Subsample only the fit rows for bounded regression. Full-resolution
    # held-out fold measures residual energy, never searches coefficients.
    idx=np.arange(hi,cut,4);check=np.arange(cut,len(y),4)
    if len(idx)<1000 or len(check)<1000:return None
    base=float(np.mean(residual[check]**2));fitbase=float(np.mean(residual[idx]**2))
    if min(base,fitbase)<1e-12:return None
    selected=[];best=None
    # Candidate lag order is exclusively fit-fold correlation. The inner
    # held-out fold is a veto, not a second optimizer. No alternate after veto.
    for p in peaks[:max_taps]:selected.append(int(p)+lo)
    X=np.column_stack([basis[idx-l] for l in selected]);Z=np.column_stack([basis[check-l] for l in selected]);Y=residual[idx]
    cov=X.T@X;cross=X.T@Y;ridge=.03*max(np.trace(cov)/len(cov),1e-10)
    coeff=np.clip(np.linalg.solve(cov+ridge*np.eye(len(cov)),cross),-.5,.5)
    fit_error=float(np.mean((Y-X@coeff)**2));check_error=float(np.mean((residual[check]-Z@coeff)**2))
    if fit_error>=fitbase*.98 or check_error>=base*.99:return None
    return {'lags':[0,*selected],'matrix':np.vstack((np.zeros((4,2)),coeff)).tolist(),'fit_residual_ratio':fit_error/fitbase,'check_residual_ratio':check_error/base}


def native_echo_state(evidence, strength=1.):
    """Build the native v4 state for an identity-input, residual-only echo node.

    Caller appends this to an empty final rack slot before final output gain.
    The dry input of that module must be the exact candidate used by the fit.
    This is a parameter proposal, not an offline-rendered replacement.
    """
    import base64
    import struct
    if type(strength) not in (float,int) or not np.isfinite(strength) or not 0<strength<=1:
        raise ValueError('invalid echo strength')
    lags=evidence['lags'];matrix=np.asarray(evidence['matrix'],dtype=np.float64)
    if (not isinstance(lags,list) or not 2<=len(lags)<=6 or lags[0]!=0
            or any(type(x) is not int or not 0<=x<=97020 for x in lags)
            or len(set(lags))!=len(lags) or matrix.shape!=(len(lags)*4,2)
            or not np.isfinite(matrix).all() or np.max(abs(matrix))>.5
            or np.any(matrix[:4]!=0)):
        raise ValueError('invalid residual-only echo evidence')
    root=dict(kind=0,lead=0,taps=1,rate=RATE,coefficients_f32le=base64.b64encode(struct.pack('<4f',1,1,1,-1)).decode('ascii'),output_db=0.,side_db=0.,slope=0.,threshold=-25.,limit_db=0.,release_ms=25.,finish=dict(post_enabled=False,pre_eq=[],post_eq=[],weights=[0.]*13,strength=0.,side_db=0.,clip=0.,output_db=0.,limit_db=0.,release_ms=25.))
    node=dict(kind='echo_tail',a=0,trim_db=0.,limit_db=0.,side_db=0.,eq=[0.]*7,lags=list(lags),matrix=(matrix*strength).tolist(),duck=0.)
    return dict(schema='skell.native-vocal-cascade.v4',recipe=dict(root=root,nodes=[node]))

"""Bounded offline vocal/reference/instrumental analysis, not a live mixer."""
import argparse
import json
import numpy as np
import soundfile as sf

BANDS = ((80,250),(250,800),(800,2000),(2000,5000),(5000,10000))

def db(value):
    return float(10*np.log10(max(float(value),1e-20)))

def read(path, seconds=30):
    info=sf.info(path)
    if not 16000<=info.samplerate<=192000 or info.channels not in (1,2):
        raise ValueError('Expected mono/stereo 16-192 kHz audio')
    x,rate=sf.read(path,frames=min(info.frames,int(info.samplerate*seconds)),dtype='float32',always_2d=True)
    if x.shape[1]==1:x=np.repeat(x,2,axis=1)
    return x,rate

def frames(x,rate):
    x=np.asarray(x,dtype=np.float64)
    if x.ndim!=2 or x.shape[1]!=2 or not 16000<=rate<=192000 or not rate<=len(x)<=30*rate or not np.isfinite(x).all() or np.max(np.abs(x))>32:
        raise ValueError('Invalid or too short/long audio')
    n=int(rate*.04);hop=n//2;window=np.hanning(n);freq=np.fft.rfftfreq(n,1/rate)
    masks=[(freq>=lo)&(freq<min(hi,rate/2)) for lo,hi in BANDS]
    powers=[];levels=[];peaks=[];sides=[];corr=[]
    for start in range(0,len(x)-n+1,hop):
        a=x[start:start+n];energy=np.mean(a*a)
        levels.append(energy);peaks.append(np.max(np.abs(a)))
        spec=np.abs(np.fft.rfft(a*window[:,None],axis=0))**2
        powers.append([float(spec[m].sum()) for m in masks])
        sides.append(np.mean(((a[:,0]-a[:,1])*.5)**2)/max(energy,1e-20))
        corr.append(float(np.mean(a[:,0]*a[:,1])/max(np.sqrt(np.mean(a[:,0]**2)*np.mean(a[:,1]**2)),1e-20)))
    levels=np.array(levels);active=levels>=max(1e-7,float(levels.max())*.00316227766)
    if active.sum()<5:raise ValueError('Insufficient active signal')
    return dict(level=levels,active=active,band=np.array(powers),peak=np.array(peaks),side=np.array(sides),corr=np.array(corr))

def summarize(f):
    active=f['active'];p=f['band'][active];levels=f['level'][active]
    shares=p.sum(axis=0)/max(p.sum(),1e-20)
    high=p[:,4]/np.maximum(p[:,2]+p[:,3],1e-20)
    return dict(active_frames=int(active.sum()),active_rms_db=db(np.mean(levels)),sample_peak_db=db(np.max(f['peak'])**2),
        active_dynamic_range_db=db(np.percentile(levels,95))-db(np.percentile(levels,10)),
        crest_db=db(np.max(f['peak'][active])**2)-db(np.mean(levels)),
        band_shares=[float(v) for v in shares],sibilance_band_proxy_p90_db=db(np.percentile(high,90)),
        side_energy_fraction=float(np.average(f['side'][active],weights=levels)),
        mean_stereo_correlation=float(np.average(f['corr'][active],weights=levels)))

def analyze(vocal,rate,reference=None,instrumental=None,aligned=False):
    vf=frames(vocal,rate);v=summarize(vf)
    advice=[]
    if v['sample_peak_db']>=-1:advice.append('Reduce input headroom before boosting or inserting dynamics.')
    if v['active_dynamic_range_db']>14:advice.append('Audition gentle compression; use measured active level as a threshold starting point.')
    if v['sibilance_band_proxy_p90_db']>-4:advice.append('Inspect sibilant consonants before increasing brightness; audition de-essing.')
    if v['mean_stereo_correlation']<0:advice.append('Check mono compatibility before widening.')
    result={'schema':'skell.intelligence.vocal-analysis.v1','rate':rate,'frames':len(vocal),'bands_hz':BANDS,'vocal':v,'advice':advice,
            'compressor_seed_threshold_db':float(np.clip(v['active_rms_db']+3,-42,-10)),
            'approval':'diagnostic-only','requires_listening':True}
    if reference is not None:
        ref=summarize(frames(reference,rate));result['reference']=ref
        result['reference_band_delta_db']=[db(b)-db(a) for a,b in zip(v['band_shares'],ref['band_shares'])]
        result['reference_note']='Different-take profile comparison only; use confirmed paired native optimizer for fitting.'
    if instrumental is not None:
        if not aligned or vocal.shape!=instrumental.shape:raise ValueError('Instrumental requires confirmed aligned same-length audio')
        bf=frames(instrumental,rate);b=summarize(bf);joint=vf['active']&bf['active']
        if joint.sum()<5:raise ValueError('Insufficient simultaneous activity')
        vp,bp=vf['band'][joint],bf['band'][joint]
        vs=vp/np.maximum(vp.sum(axis=1,keepdims=True),1e-20);bs=bp/np.maximum(bp.sum(axis=1,keepdims=True),1e-20)
        overlap=np.mean(np.minimum(vs,bs),axis=0)
        ratios=10*np.log10(np.maximum(bp,1e-20)/np.maximum(vp,1e-20))
        result['instrumental']=b
        result['simultaneous_band_overlap']=[float(v) for v in overlap]
        result['instrumental_over_vocal_band_db']=[float(v) for v in np.median(ratios,axis=0)]
        result['simultaneous_active_frames']=int(joint.sum())
        result['highest_overlap_band_hz']=BANDS[int(np.argmax(overlap))]
        result['delay_wet_seed']=.08 if np.sum(overlap)>.55 else .12
        advice.append('Audition frequency-selective instrumental ducking in the highest-overlap band; do not boost the entire vocal automatically.')
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('vocal');p.add_argument('--reference');p.add_argument('--instrumental');p.add_argument('--confirmed-aligned',action='store_true');a=p.parse_args()
    v,r=read(a.vocal)
    def load(path):
        if not path:return None
        x,sr=read(path)
        if sr!=r:raise ValueError('Sample rate mismatch; no silent resampling')
        return x
    print(json.dumps(analyze(v,r,load(a.reference),load(a.instrumental),a.confirmed_aligned),indent=2,allow_nan=False))
if __name__=='__main__':main()

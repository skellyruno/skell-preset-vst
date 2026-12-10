#!/usr/bin/env python3
"""Offline fixed-trim recommendations. No dynamic gain riding or preset writes."""
import argparse
import json
import math

import numpy as np
import pyloudnorm as pyln
import soundfile as sf
from scipy.signal import resample_poly


def measure(audio, rate):
    x = np.asarray(audio, dtype=np.float64)
    if x.ndim == 1:
        x = x[:, None]
    if x.ndim != 2 or x.shape[1] not in (1, 2) or len(x) < rate * .4 or not np.isfinite(x).all():
        raise ValueError('Require finite mono/stereo audio, at least 400 ms')
    block = max(1, round(rate * .05))
    power = np.mean(x[:len(x)//block*block].reshape(-1, block, x.shape[1])**2, axis=(1, 2))
    # Gate against the robust active level; do not let silence drive gain.
    strong = np.percentile(power, 95)
    active = power > max(1e-6, strong * .01)
    if not np.any(active):
        raise ValueError('No sufficiently active vocal')
    loudness = float(pyln.Meter(rate).integrated_loudness(x))
    if not math.isfinite(loudness):
        raise ValueError('Unmeasurable loudness')
    return dict(active_dbfs=float(10*np.log10(np.mean(power[active]))), lufs=loudness,
                true_peak_estimate=float(20*np.log10(np.max(np.abs(resample_poly(x, 4, 1, axis=0))))),
                active_fraction=float(np.mean(active)))


def recommend(measured_level, target_level, peak, ceiling=-1.2, limit=6.):
    if not all(math.isfinite(v) for v in (measured_level, target_level, peak, ceiling, limit)) or limit <= 0:
        raise ValueError('Invalid calibration values')
    requested = target_level - measured_level
    allowed = ceiling - peak
    # Do not hide an unsafe recording behind the normal trim range.
    if allowed < -limit:
        return dict(trim_db=None, requested_db=requested, status='requires_upstream_attenuation',
                    minimum_attenuation_db=-allowed)
    trim = min(max(requested, -limit), limit, allowed)
    return dict(trim_db=trim, requested_db=requested, predicted_level=measured_level+trim,
                predicted_peak=peak+trim, status='headroom_limited' if allowed < min(max(requested,-limit),limit) else 'bounded' if abs(requested)>limit else 'target')


def same_take_diagnostic(a, b, rate):
    # Coarse envelope agreement, not identity proof. Check both timing and activity.
    block=max(1,round(rate*.01))
    def envelope(x):
        x=np.asarray(x)
        if x.ndim==1: x=x[:,None]
        p=np.mean(x[:len(x)//block*block].reshape(-1,block,x.shape[1])**2,axis=(1,2))
        return 10*np.log10(np.maximum(p,1e-9))
    x,y=envelope(a),envelope(b)
    n=min(len(x),len(y));x,y=x[:n],y[:n]
    maxlag=min(round(.25*rate/block),n//4)
    if n<40: raise ValueError('Insufficient alignment evidence')
    scores=[]
    for lag in range(-maxlag,maxlag+1):
        u=x[max(0,-lag):n-max(0,lag)];v=y[max(0,lag):n-max(0,-lag)]
        if np.std(u)<1e-8 or np.std(v)<1e-8: continue
        scores.append((float(np.corrcoef(u,v)[0,1]),lag))
    if not scores: raise ValueError('No variable envelope')
    score,lag=max(scores)
    return dict(envelope_correlation=score, lag_ms=1000*lag*block/rate,
                same_length=len(a)==len(b), plausible=bool(score>=.8 and abs(lag*block/rate)<=.02 and len(a)==len(b)))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('audio');p.add_argument('--reference');p.add_argument('--target-active',type=float)
    p.add_argument('--target-lufs',type=float);p.add_argument('--ceiling',type=float,default=-1.2)
    args=p.parse_args();x,rate=sf.read(args.audio,always_2d=True);m=measure(x,rate);result={'measurement':m}
    if args.target_active is not None: result['input']=recommend(m['active_dbfs'],args.target_active,m['true_peak_estimate'],-3.)
    if args.target_lufs is not None: result['output']=recommend(m['lufs'],args.target_lufs,m['true_peak_estimate'],args.ceiling)
    if args.reference:
        y,rr=sf.read(args.reference,always_2d=True)
        if rr!=rate: raise ValueError('Reference rate differs; align first')
        result['reference']=measure(y,rr);result['alignment']=same_take_diagnostic(x,y,rate)
        if result['alignment']['plausible']:
            result['paired_output']=recommend(m['lufs'],result['reference']['lufs'],m['true_peak_estimate'],args.ceiling)
    print(json.dumps(result,indent=2,allow_nan=False))


if __name__=='__main__': main()

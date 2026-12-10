"""Strict training-only ranking and single-winner holdout measurements."""
import numpy as np
from intelligence_measure import db, rms, peak, features, lag_diagnostic


def metrics(ref, candidate, rate):
    r,c=features(ref,rate),features(candidate,rate)
    return {'level_error_db':abs(r['rms_db']-c['rms_db']),
            'crest_error_db':abs(r['crest_db']-c['crest_db']),
            'band_mae_db':float(np.mean(np.abs(np.array(r['bands_db'])-c['bands_db']))),
            'side_ratio_error':abs(r['side_ratio']-c['side_ratio'])}


def check_pair(a,b,rate):
    if a.shape!=b.shape or a.ndim!=2 or a.shape[1]!=2 or not 8000<=rate<=192000 or not rate*2<=len(a)<=rate*180:
        raise ValueError('Invalid paired geometry')


def segment_alignment(a,b,rate):
    if not np.isfinite(a).all() or not np.isfinite(b).all():raise ValueError('Nonfinite comparison segment')
    q=lag_diagnostic(a,b,rate)
    if abs(q['lag_samples'])>2 or q['zero_lag_correlation']<.2:
        raise ValueError('Alignment diagnostic failed; verify export provenance')
    return q


def fit_training(a,b,rate,output_db,*,confirmed_pair=False):
    if not confirmed_pair:raise ValueError('Explicit same-take/stage confirmation required')
    check_pair(a,b,rate)
    if not np.isfinite(output_db) or not -24<=output_db<=0:raise ValueError('Invalid output trim')
    # Do not inspect holdout alignment, activity, peaks, or scoring here.
    n=len(a)//2;a,b=a[:n],b[:n]
    alignment=segment_alignment(a,b,rate)
    desired=float(np.clip(db(rms(a))-db(rms(b)),-12,12))
    upper=min(-output_db,-1-db(peak(b)))
    lower=-24-output_db
    if upper<lower:raise ValueError('Insufficient trim to satisfy training peak gate')
    gain=float(np.clip(desired,lower,upper))
    adjusted=b*10**(gain/20)
    return {'gain_db':gain,'requested_gain_db':desired,'train':metrics(a,adjusted,rate),
            'alignment':alignment,'training_estimated_peak_db':db(peak(adjusted)),
            'training_frames':n,'holdout_inspected':False}


def inspect_holdout(a,b,rate,*,confirmed_pair=False):
    if not confirmed_pair:raise ValueError('Explicit same-take/stage confirmation required')
    check_pair(a,b,rate)
    n=len(a)//2;a,b=a[n:],b[n:]
    return {'alignment':segment_alignment(a,b,rate),'metrics':metrics(a,b,rate),
            'estimated_peak_db':db(peak(b)),'holdout_frames':len(a)}

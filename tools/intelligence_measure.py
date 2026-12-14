"""Offline real-WAV scoring; only compare independently confirmed paired exports."""
import argparse
import json
from pathlib import Path
import numpy as np
import soundfile as sf
from scipy import signal


def read_audio(path):
    info = sf.info(path)
    if not 8000 <= info.samplerate <= 192000 or info.channels not in (1, 2) or not 1 <= info.frames <= 180 * info.samplerate:
        raise ValueError('Unsupported audio geometry')
    x, rate = sf.read(path, dtype='float64', always_2d=True)
    if not np.isfinite(x).all():
        raise ValueError('Nonfinite audio')
    return (np.repeat(x, 2, axis=1) if x.shape[1] == 1 else x), rate


def db(x):
    return float(20 * np.log10(max(float(x), 1e-12)))


def rms(x):
    return float(np.sqrt(np.mean(x*x)))


def peak(x):
    # Overlap each chunk beyond the polyphase filter support, so long files
    # never require a 4x oversampled full recording in memory.
    maximum = float(np.max(np.abs(x)))
    for start in range(0, len(x), 65536):
        end = min(len(x), start + 65536)
        lo, hi = max(0, start-64), min(len(x), end+64)
        up = signal.resample_poly(x[lo:hi], 4, 1, axis=0)
        maximum = max(maximum, float(np.max(np.abs(up[(start-lo)*4:(end-lo)*4]))))
    return maximum


def lag_diagnostic(a, b, rate):
    # Diagnostic only: never silently align or treat correlation as provenance.
    n = min(len(a), rate * 8)
    x, y = a[:n].mean(axis=1), b[:n].mean(axis=1)
    x, y = x - x.mean(), y - y.mean()
    if rms(x) < 1e-6 or rms(y) < 1e-6:
        raise ValueError('Silent mono alignment signal')
    c = signal.correlate(x, y, mode='full', method='fft')
    center = n - 1
    span = min(rate // 20, n - 1)
    region = c[center-span:center+span+1]
    offset = int(np.argmax(np.abs(region)) - span)
    norm = np.sqrt(np.dot(x,x)*np.dot(y,y))
    return {'lag_samples': offset, 'zero_lag_correlation': float(np.clip(c[center]/norm,-1,1)),
            'best_lag_correlation': float(np.clip(c[center+offset]/norm,-1,1))}


def features(x, rate):
    if rms(x) < 1e-5:
        raise ValueError('Silent comparison segment')
    mid, side = x.mean(axis=1), (x[:,0]-x[:,1])*.5
    f, p = signal.welch(x, fs=rate, nperseg=min(4096, len(x)), axis=0)
    p = p.mean(axis=1)
    bands = []
    for lo, hi in zip((60,150,400,1000,2500,5000), (150,400,1000,2500,5000,10000)):
        mask = (f >= lo) & (f < min(hi, rate/2))
        if mask.any():
            bands.append(10*np.log10(max(float(p[mask].sum()/max(p.sum(),1e-20)),1e-12)))
    return {'rms_db':db(rms(x)), 'crest_db':db(np.max(np.abs(x)))-db(rms(x)), 'side_ratio':float(np.sum(side*side)/max(np.sum(mid*mid+side*side),1e-20)), 'bands_db':bands}


def compare(a, b, rate, *, confirmed_pair=False):
    if not confirmed_pair:
        raise ValueError('Explicit same-take/stage confirmation required')
    if a.shape != b.shape or a.ndim != 2 or a.shape[1] != 2 or len(a) < rate*2 or not np.isfinite(a).all() or not np.isfinite(b).all():
        raise ValueError('Unpaired or invalid audio')
    alignment = lag_diagnostic(a,b,rate)
    if abs(alignment['lag_samples']) > 2 or alignment['zero_lag_correlation'] < .2:
        raise ValueError('Alignment diagnostic failed; inspect export provenance')
    split = len(a)//2
    train_a, train_b = a[:split], b[:split]
    hold_a, hold_b = a[split:], b[split:]
    # Fit gain on training only, enforce headroom using training and holdout
    # separately: reject unsafe holdout rather than retuning on it.
    fitted = float(np.clip(db(rms(train_a))-db(rms(train_b)), -12, 12))
    gain_db = min(fitted, -1-db(peak(train_b)))
    if gain_db < -24:
        raise ValueError('Excessive gain reduction')
    g = 10**(gain_db/20)
    def metrics(ref, candidate):
        r,c=features(ref,rate),features(candidate,rate)
        return {'level_error_db':abs(r['rms_db']-c['rms_db']), 'crest_error_db':abs(r['crest_db']-c['crest_db']), 'band_mae_db':float(np.mean(np.abs(np.array(r['bands_db'])-c['bands_db']))), 'side_ratio_error':abs(r['side_ratio']-c['side_ratio'])}
    before, after = metrics(hold_a,hold_b),metrics(hold_a,hold_b*g)
    raw_peak, adjusted_peak = db(peak(b)), db(peak(b*g))
    return {'alignment':alignment,'gain_db':gain_db,'train':metrics(train_a,train_b*g),'holdout_before':before,'holdout_after':after,'raw_estimated_peak_db':raw_peak,'adjusted_estimated_peak_db':adjusted_peak,'peak_gate':raw_peak<=-1 and adjusted_peak<=-1,'gain_improved_holdout':after['level_error_db']<before['level_error_db'],'approval':'diagnostic-only','requires_listening':True}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference',type=Path);p.add_argument('candidate',type=Path)
    p.add_argument('--confirmed-pair',action='store_true')
    a=p.parse_args();ref,sr=read_audio(a.reference);cand,sr2=read_audio(a.candidate)
    if sr!=sr2:raise ValueError('Sample rate mismatch')
    print(json.dumps(compare(ref,cand,sr,confirmed_pair=a.confirmed_pair),indent=2,allow_nan=False))

if __name__=='__main__':main()

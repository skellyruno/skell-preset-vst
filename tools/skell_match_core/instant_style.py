"""Reference-only vocal style retrieval. Offline analysis, never an audio callback.

A separated vocal stem is required; a full mix is not an identifiable vocal
chain. Scores rank known production characters, not perceptual percentages.
"""
from dataclasses import dataclass
from math import gcd
import numpy as np
from scipy import signal, fft

RATE = 32000
N = 1280
H = 320
EDGES = np.array([0, 160, 320, 640, 1280, 2560, 5120, 10240, 16001])
GROUPS = ('tone', 'dynamics', 'spatial', 'attack')
# Fixed feature groups use dB-valued descriptors.
WEIGHTS = np.array([1., .6, .55, .35])

@dataclass(frozen=True)
class Profile:
    tone: tuple
    dynamics: tuple
    spatial: tuple
    attack: tuple
    rms_dbfs: float
    peak_dbfs: float
    duration: float

@dataclass(frozen=True)
class Example:
    style: str
    recording: str
    profile: Profile


def _db(x):
    return 10 * np.log10(np.maximum(x, 1e-20))


def describe(audio, rate, *, input_kind):
    """Analyze at most 12 seconds of an isolated mono/stereo vocal excerpt.

    Caller declares the provenance; this is not a vocal separator or a
    reliable contamination detector. Absolute level is reported separately.
    """
    if input_kind != 'vocal_stem':
        raise ValueError('Provide a separated vocal stem, not a full song mix')
    if type(rate) is not int or not RATE <= rate <= 192000:
        raise ValueError('Invalid sample rate')
    x = np.asarray(audio)
    if (np.iscomplexobj(x) or x.ndim not in (1, 2) or
            (x.ndim == 2 and x.shape[1] not in (1, 2)) or
            len(x) < 2 * rate or len(x) > 12 * rate or
            not np.isfinite(x).all()):
        raise ValueError('Expected 2–12 seconds of finite mono/stereo audio')
    x = x.astype(np.float64).reshape(len(x), -1)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    if np.max(abs(x)) > 16 or np.mean(x*x) < 1e-12:
        raise ValueError('Invalid level or insufficient signal')
    rms, peak = float(_db(np.mean(x*x))), float(20*np.log10(np.max(abs(x))))
    # Normalize only the analysis signal; preserve absolute level separately.
    # This also makes numerical floors independent of file gain.
    x *= 10**(-rms/20)
    # Use a common bandwidth across supported source rates.
    if rate != RATE:
        g = gcd(rate, RATE)
        x = signal.resample_poly(x, RATE//g, rate//g, axis=0)
    ms = np.column_stack((x.mean(axis=1), (x[:,0]-x[:,1])*.5))
    frames = np.lib.stride_tricks.sliding_window_view(ms, N, axis=0)[::H]
    z = fft.rfft(frames * signal.windows.hann(N, sym=False), axis=-1)
    p = abs(z)**2 / N**2
    bins = np.searchsorted(EDGES, fft.rfftfreq(N, 1/RATE), side='right')-1
    bands = np.stack([p[:,:,bins==k].sum(-1) for k in range(len(EDGES)-1)], axis=-1)
    e = bands.sum(axis=(1,2)); level = _db(e)
    active = level > max(-90., np.percentile(level,90)-35.)
    if active.sum() < 80:
        raise ValueError('Insufficient active vocal evidence')
    b = bands[active]; lev = level[active]
    rel = _db((b[:,0]+1e-20)/(b[:,0].sum(1,keepdims=True)+1e-20))
    rel = np.maximum(rel,-65.)
    # Median plus loud/quiet tone contrast, avoiding direct pitch alignment.
    q = np.quantile(lev,[.33,.67]); quiet=rel[lev<=q[0]]; loud=rel[lev>=q[1]]
    tone = np.r_[np.median(rel,axis=0), .4*(np.median(loud,axis=0)-np.median(quiet,axis=0))]
    # Relative envelope distribution over 40, 80, 230 ms effective windows.
    dynamics=[]
    for length in (1,5,20):
        smooth=signal.convolve(e,np.ones(length)/length,mode='same')
        v=_db(smooth[active]); dynamics.extend(np.quantile(v-np.median(v),[.1,.25,.75,.9]))
    # Bound floors for mono or nearly mono signals, where fine width is
    # otherwise numerically meaningless.
    ratio=lambda a,b: np.clip(_db((a+1e-20)/(b+1e-20)),-60,20)
    width=ratio(b[:,1].sum(1),b[:,0].sum(1))
    power=b.sum(axis=(0,1)); floor=max(float(power.sum())*1e-8,1e-20)
    spatial=np.r_[np.quantile(width,[.1,.5,.9]),ratio(b[:,1].sum(0)+floor,b[:,0].sum(0)+floor)]
    # 10-ms relative level changes and per-frame crest; level invariant.
    adj=active[1:] & active[:-1]; delta=np.diff(level)[adj]
    crest=20*np.log10(np.maximum(np.max(abs(frames[active,0]),axis=1),1e-10)/np.maximum(np.sqrt(np.mean(frames[active,0]**2,axis=1)),1e-10))
    attack=np.r_[np.quantile(delta,[.1,.5,.9]) if len(delta) else [0.,0.,0.],np.quantile(crest,[.1,.5,.9])]
    return Profile(tuple(map(float,tone)),tuple(map(float,dynamics)),tuple(map(float,spatial)),tuple(map(float,attack)),rms,peak,len(audio)/rate)


def errors(a,b):
    """Shape errors and absolute level, kept separately from paired scores."""
    out={}
    for k,n in zip(GROUPS,(16,12,11,6)):
        x,y=(np.asarray(getattr(v,k),dtype=float) for v in (a,b))
        if x.shape!=(n,) or y.shape!=(n,) or not np.isfinite(x).all() or not np.isfinite(y).all():
            raise ValueError('Invalid profile feature geometry')
        out[k]=float(np.mean(abs(x-y)))
    for k in ('rms_dbfs','peak_dbfs'):
        value=abs(float(getattr(a,k))-float(getattr(b,k)))
        if not np.isfinite(value):
            raise ValueError('Invalid absolute level')
        out[k]=value
    return out


def distance(a,b,*,tone_only=False):
    """Independent descriptor distances, not the paired composite error."""
    e=errors(a,b)
    return float(e['tone'] if tone_only else np.dot([e[k] for k in GROUPS],WEIGHTS)/WEIGHTS.sum())


def rank(query, examples, *, exclude_recording=None, tone_only=False):
    """Median distance per known style, grouped by recording."""
    grouped={}
    for e in examples:
        if not e.style or not e.recording:
            raise ValueError('Each example needs style and recording identity')
        if e.recording == exclude_recording:
            continue
        grouped.setdefault(e.style,{}).setdefault(e.recording,[]).append(distance(query,e.profile,tone_only=tone_only))
    if len(grouped)<2:
        raise ValueError('Need at least two candidate styles')
    results=[dict(style=k,distance=float(np.median([np.median(v) for v in rows.values()])),recordings=len(rows)) for k,rows in grouped.items()]
    return sorted(results,key=lambda r:(r['distance'],r['style']))


def qualifies(base, trial, target, *, base_peak, trial_peak, stress_peak,
              tolerance=.15, level_tolerance=.25):
    """Gate a rendered challenger on a separate diagnostic excerpt.

    Peak arguments are measured full-render dBTP, including an actual +6 dB
    input stress render. Callers are responsible for provenance and render
    identity. Absolute RMS error and transient shape must not regress.
    """
    if not np.isfinite([base_peak,trial_peak,stress_peak,tolerance,level_tolerance]).all():
        raise ValueError('Nonfinite safety or tolerance input')
    if tolerance<0 or level_tolerance<0:
        raise ValueError('Invalid tolerance')
    a,b=errors(base,target),errors(trial,target)
    return bool(trial_peak<=-1 and stress_peak<=-1 and
                distance(trial,target)<distance(base,target)-.01 and
                all(b[k]<=a[k]+tolerance for k in GROUPS) and
                b['rms_dbfs']<=a['rms_dbfs']+level_tolerance)

"""Digest-pinned offline adapter for Core's causal stereo finish."""
import ctypes
import hashlib
import math
from pathlib import Path
import numpy as np


class NativeStereoFinish:
    def __init__(self, library, *, sha256):
        path=Path(library).resolve(strict=True)
        if hashlib.sha256(path.read_bytes()).hexdigest()!=sha256:
            raise ValueError('Stereo finish library checksum differs')
        self._lib=ctypes.CDLL(str(path))
        ptr=np.ctypeslib.ndpointer(dtype=np.float32,ndim=2,flags='C_CONTIGUOUS')
        self._render=self._lib.skell_stereo_finish
        self._render.argtypes=[ptr,ptr,ctypes.c_size_t,ctypes.c_int,ctypes.c_double,ctypes.c_double]
        self._render.restype=ctypes.c_int

    def render(self, audio, rate, *, low, high):
        if type(rate) is not int or not 32000<=rate<=192000:
            raise ValueError('Invalid sample rate')
        if any(type(v) not in (int,float) or not math.isfinite(v) or not .1<=v<=4 for v in (low,high)):
            raise ValueError('Invalid side gain')
        if np.iscomplexobj(audio):
            raise ValueError('Complex audio')
        a=np.ascontiguousarray(audio,dtype=np.float32)
        if a.ndim!=2 or a.shape[1]!=2 or not len(a) or not np.isfinite(a).all() or np.max(np.abs(a))>16:
            raise ValueError('Expected bounded finite stereo PCM')
        z=np.empty_like(a)
        if self._render(a,z,len(a),rate,low,high)!=1 or not np.isfinite(z).all():
            raise ValueError('Native stereo finish failed')
        return z

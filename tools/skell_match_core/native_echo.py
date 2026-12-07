"""Digest-pinned offline adapter for Core's native sparse echo renderer."""
import ctypes
import hashlib
from pathlib import Path
import numpy as np


class NativeSparseEcho:
    def __init__(self, library, *, sha256):
        path=Path(library).resolve(strict=True)
        if hashlib.sha256(path.read_bytes()).hexdigest()!=sha256:
            raise ValueError('Sparse echo library checksum differs')
        self._lib=ctypes.CDLL(str(path))
        ptr=np.ctypeslib.ndpointer(dtype=np.float32,ndim=2,flags='C_CONTIGUOUS')
        ints=np.ctypeslib.ndpointer(dtype=np.int32,ndim=1,flags='C_CONTIGUOUS')
        mat=np.ctypeslib.ndpointer(dtype=np.float64,ndim=2,flags='C_CONTIGUOUS')
        self._render=self._lib.skell_sparse_echo
        self._render.argtypes=[ptr,ptr,ctypes.c_size_t,ctypes.c_int,ctypes.c_int,ints,ctypes.c_size_t,mat]
        self._render.restype=ctypes.c_int

    def render(self, audio, rate, *, recipe_rate, lags, matrix):
        """New renderer state per call; output trim is a separate control."""
        if any(type(r) is not int or not 32000<=r<=192000 for r in (rate,recipe_rate)):
            raise ValueError('Invalid sample rate')
        if not isinstance(lags,(tuple,list)) or not 1<=len(lags)<=6 or lags[0]!=0 or any(type(k) is not int or not 0<=k<=2.2*recipe_rate for k in lags) or len(set(lags))!=len(lags):
            raise ValueError('Invalid delay taps')
        if np.iscomplexobj(audio) or np.iscomplexobj(matrix):
            raise ValueError('Complex audio or matrix')
        a=np.ascontiguousarray(audio,dtype=np.float32);m=np.ascontiguousarray(matrix,dtype=np.float64)
        if a.ndim!=2 or a.shape[1]!=2 or not len(a) or not np.isfinite(a).all() or np.max(np.abs(a))>16:
            raise ValueError('Expected bounded finite stereo PCM')
        if m.shape!=(4*len(lags),2) or not np.isfinite(m).all() or np.max(np.abs(m))>8:
            raise ValueError('Invalid echo matrix')
        z=np.empty_like(a);k=np.array(lags,dtype=np.int32)
        if self._render(a,z,len(a),rate,recipe_rate,k,len(k),m)!=1 or not np.isfinite(z).all():
            raise ValueError('Native sparse echo render failed')
        return z

"""Explicit offline binding to Core's native cumulative error-budget policy."""
import ctypes
import hashlib
import math
from pathlib import Path


class NativeQualityGate:
    def __init__(self, library, *, sha256):
        path = Path(library).resolve(strict=True)
        if hashlib.sha256(path.read_bytes()).hexdigest() != sha256:
            raise ValueError('Quality-gate library checksum differs')
        self._lib = ctypes.CDLL(str(path))
        self._lib.skell_match_quality_abi.argtypes = []
        self._lib.skell_match_quality_abi.restype = ctypes.c_int
        if self._lib.skell_match_quality_abi() != 1:
            raise ValueError('Unsupported quality-gate ABI')
        fn = self._lib.skell_match_quality_regressions
        p = ctypes.POINTER(ctypes.c_double)
        fn.argtypes = [p, p, p, ctypes.c_size_t]
        fn.restype = ctypes.c_uint32
        self._compare = fn

    def regressions(self, anchor, trial, budgets):
        """Compare named nonnegative errors against an immutable anchor.

        The metrics and budgets are caller defined; no conversion of paired
        scores into cross-performance or perceptual scores is implied.
        """
        keys = tuple(budgets)
        if not 1 <= len(keys) <= 16 or set(anchor) != set(keys) or set(trial) != set(keys):
            raise ValueError('Invalid component coverage')
        values = [[row[k] for k in keys] for row in (anchor, trial, budgets)]
        if any(type(v) not in (int, float) or not math.isfinite(v) or v < 0 for row in values for v in row):
            raise ValueError('Invalid error or tolerance')
        array = ctypes.c_double * len(keys)
        mask = self._compare(*(array(*row) for row in values), len(keys))
        if mask & 0x80000000:
            raise ValueError('Invalid native quality evidence')
        return tuple(key for i, key in enumerate(keys) if mask & (1 << i))

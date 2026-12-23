#!/usr/bin/env python3
"""D-59 section 2, hypothesis 3: how much side signal a stereo file has, and what each width makes of it. Independent of the app's code.
    material.py FILE...     (a table a file; needs NumPy and SciPy)"""
import sys, warnings
import numpy as np
from scipy.io import wavfile
WIDTHS = (0, 25, 50, 100, 150, 200)
db = lambda x: 20 * np.log10(x) if x > 1e-9 else -np.inf
rms = lambda x: float(np.sqrt(np.mean(x ** 2)))
def load(p):
    with warnings.catch_warnings():
        warnings.simplefilter("ignore"); rate, x = wavfile.read(p)
    x = x.astype(np.float64) / (1 if x.dtype.kind == "f" else 128 if x.dtype == np.uint8 else 2.0 ** (8 * x.dtype.itemsize - 1)) - (1 if x.dtype == np.uint8 else 0)
    return rate, x if x.ndim == 2 else x[:, None]
def figures(l, r):
    m, s = (l + r) / 2, (l - r) / 2; e = rms(l) * rms(r)
    return dict(mid=db(rms(m)), side=db(rms(s)), ratio=db(rms(s) / rms(m)) if rms(m) else np.inf, corr=float(np.mean(l * r) / e) if e else np.nan, diff=db(rms(l - r)), peak=db(np.max(np.abs(np.r_[l, r]))))
def widths(x):
    m, s = (x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2
    return {w: figures(m + w / 100 * s, m - w / 100 * s) for w in WIDTHS}
if __name__ == "__main__":
    for p in sys.argv[1:]:
        rate, x = load(p); print(f"\n{p.rsplit('/', 1)[-1]}: {rate} Hz, {x.shape[1]} channel(s), {len(x) / rate:.2f} s")
        if x.shape[1] != 2: print("  not two channels: no side"); continue
        if np.array_equal(x[:, 0], x[:, 1]): print("  both channels are the same, sample for sample: no side, width changes nothing"); continue
        base = widths(x)[100]; print("  width   side dB   side/mid dB   correlation   L-R dB   level change of L+R power dB   peak dBFS")
        for w, f in widths(x).items():
            p2 = lambda g: 10 * np.log10(10 ** (g["mid"] / 10) + 10 ** (g["side"] / 10)); print(f"  {w:4d} %  {f['side']:7.1f}   {f['ratio']:9.1f}   {f['corr']:10.3f}   {f['diff']:7.1f}   {p2(f) - p2(base):+9.2f}   {f['peak']:20.1f}")

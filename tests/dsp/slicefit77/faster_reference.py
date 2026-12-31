#!/usr/bin/env python3
"""The handover 3/5 a second time, frame by frame, from FASTER-PREREGISTRATION.md section 1 and not from faster.py; and what it must do on any sound and markers.
  faster_reference.py [SEED]"""
import math
import random
import sys
from fractions import Fraction
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2"), str(HERE.parent / "slicefit")]
from slicefit_reference import place, rhe

import faster


def w(u): return 0.0 if u <= 0 else 1.0 if u >= 1 else 0.5 - 0.5 * math.cos(math.pi * u)


def fit(x, starts, ratio, rate, loop):
    N = len(x); s = list(starts) + [N]; o = [place(v, ratio) for v in s]
    if ratio == 1: return list(x)
    three, five, ten = (rhe(Fraction(rate * t, 1000)) for t in (3, 5, 10))
    y = []
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        k = min(1.0, max(0, d - ten) / (three + three)) if three else 1.0
        e, f, q = int(three * k), int(three * k), int(five * k)
        for t in range(d):
            v = x[s[i] + t] if t < m else 0.0
            if d < m:
                left = d - e - 1 - t                                   # frames of the old sound still to come
                v = 0.0 if left < 0 and e else v * w(left / f) if f and left < f else v
                j = d - 1 - t                                          # frames until the marker
                if j < q and (loop or i + 1 < len(starts)): v += x[s[i + 1] - 1 - j] * (1 - w(j / q))
            y.append(v)
    return y


def main():
    seed = int(sys.argv[1]) if len(sys.argv) > 1 else 977500
    rnd, rng = random.Random(seed), np.random.default_rng(seed)
    f, worst, n, refused_shapes = faster.METHODS["handover 3/5"], 0.0, 0, 0
    for c in range(200):
        rate = rnd.choice([8000, 11025, 22050, 44100]); N = int(rate * rnd.uniform(0.2, 0.5)); ratio = 1.0 if c % 10 == 0 else rnd.choice([0.5, 0.8, 0.9, 0.95, rnd.uniform(0.5, 1), float(np.nextafter(1.0, 0))])
        least = int(13 * rate / 1000 / ratio) + 2
        starts = [0]
        while starts[-1] + 2 * least < N: starts.append(starts[-1] + rnd.randrange(least, 6 * least))
        starts = [v for v in starts if N - v >= least]
        x = rng.uniform(-1, 1, (2, N)) * rnd.choice([1.0, 1e-300, 1e-3]); loop = bool(c % 2)
        y = f(x, starts, ratio, rate, loop); z = np.array([fit(ch.tolist(), starts, ratio, rate, loop) for ch in x])
        assert y.shape == z.shape and np.isfinite(y).all()
        worst = max(worst, np.abs(y - z).max()); n += 1
        if ratio == 1: assert np.array_equal(x, y)
        assert np.abs(y).max() <= np.abs(x).max() * (1 + 1e-12)
        s, o = starts + [N], [round(v * ratio) for v in starts + [N]]
        for i, a in enumerate(starts):                                 # from the marker on the source, bit for bit, for at least 10 ms
            k = min(rhe(Fraction(rate * 10, 1000)), o[i + 1] - o[i])
            assert np.array_equal(y[:, o[i]:o[i] + k], x[:, a:a + k]), (c, i)
    print(f"seed {seed}: {n} renders, largest difference between the two versions {worst:.1e} (limit 1e-12): {'PASS' if worst < 1e-12 else 'FAIL'}; first 10 ms bit for bit, never louder than the source, finite, identity: PASS")
    return worst >= 1e-12


if __name__ == "__main__": sys.exit(main())

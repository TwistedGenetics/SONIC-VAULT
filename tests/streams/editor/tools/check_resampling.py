#!/usr/bin/env python3
"""Independent re-measurement of the repitch stage's outputs (DSP-SPECIFICATIONS.md §6), with NumPy and
SciPy only, from the raw float64 files test_resampling.cpp writes when SV_RESAMPLE_DUMP=<dir> is set.

Different methods from the C++ test on purpose:
  - THD+N: scipy.optimize.curve_fit of A sin(2 pi f n / fs + phi) + C (Levenberg-Marquardt), started
    from the FFT peak (Hann window, parabolic interpolation), over the middle 80 %;
  - impulse position: the window around the largest sample upsampled 256x with scipy.signal.resample
    (FFT interpolation, exact for a band-limited periodic window), then the largest upsampled sample.
The expected impulse position is 20000 / ratio (ratio from the file name); the source tone is -1 dBFS,
1 kHz at 44.1 kHz.

Usage: SV_RESAMPLE_DUMP=/tmp/d build/local/tests/sv_tests_editor "[resampling]"
       python3 -I tests/streams/editor/tools/check_resampling.py /tmp/d
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

import numpy as np
from scipy.optimize import curve_fit
from scipy.signal import resample

RATE = 44100


def ratio(st: int, ct: int) -> float:
    return 2.0 ** ((st + ct / 100.0) / 12.0)


def thdn(y: np.ndarray) -> tuple[float, float]:
    a, b = len(y) // 10, len(y) - len(y) // 10
    x = y[a:b]
    n = np.arange(a, b, dtype=np.float64)
    w = np.hanning(len(x))
    spec = np.abs(np.fft.rfft(x * w))
    k = int(np.argmax(spec[1:])) + 1
    al, be, ga = np.log(spec[k - 1] + 1e-300), np.log(spec[k] + 1e-300), np.log(spec[k + 1] + 1e-300)
    f0 = (k + 0.5 * (al - ga) / (al - 2 * be + ga)) * RATE / len(x)
    model = lambda t, A, f, phi, C: A * np.sin(2 * np.pi * f * t / RATE + phi) + C
    p0 = [np.sqrt(2) * np.std(x), f0, 0.0, 0.0]
    best = None
    for phi0 in np.linspace(0, 2 * np.pi, 8, endpoint=False):   # phase start values; keep the best fit
        p0[2] = phi0
        try:
            p, _ = curve_fit(model, n, x, p0=p0, xtol=1e-15, ftol=1e-15, gtol=1e-15, maxfev=20000)
        except RuntimeError:
            continue
        r = x - model(n, *p)
        rms = float(np.sqrt(np.mean(r * r)))
        if best is None or rms < best[0]:
            best = (rms, p)
    rms, p = best
    return 20 * np.log10(rms / (abs(p[0]) / np.sqrt(2))), float(p[1])


def impulse_peak(y: np.ndarray) -> float:
    i = int(np.argmax(np.abs(y)))
    half = 128
    seg = y[i - half:i + half]
    up = resample(seg, len(seg) * 256)
    j = int(np.argmax(np.abs(up)))
    return i - half + j / 256.0


def main() -> int:
    d = Path(sys.argv[1])
    rows = []
    floor = np.fromfile(d / "floor_1000Hz.f64")
    rows.append(("analysis floor (float32 source)", "", f"{thdn(floor)[0]:.2f} dB"))
    for f in sorted(d.glob("thdn_*.f64")):
        st, ct = map(int, re.match(r"thdn_(-?\d+)st(-?\d+)ct_1000Hz", f.stem).groups())
        t, freq = thdn(np.fromfile(f))
        cents = 1200 * np.log2(freq / (1000.0 * ratio(st, ct)))
        rows.append((f"{st} st {ct} ct, 1 kHz", f"freq error {cents:.2e} ct", f"THD+N {t:.2f} dB"))
    for f in sorted(d.glob("impulse_*.f64")):
        st, ct = map(int, re.match(r"impulse_(-?\d+)st(-?\d+)ct", f.stem).groups())
        peak = impulse_peak(np.fromfile(f))
        rows.append((f"{st} st {ct} ct, impulse", f"peak {peak:.4f}", f"offset {peak - 20000 / ratio(st, ct):+.4f} samples"))
    for r in rows:
        print(" | ".join(r))
    return 0


if __name__ == "__main__":
    sys.exit(main())

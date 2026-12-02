#!/usr/bin/env python3
"""Independent re-measurement of the repitch stage's outputs (DSP-SPECIFICATIONS.md §6), with NumPy and
SciPy only, from the raw float64 files test_resampling.cpp writes when SV_RESAMPLE_DUMP=<dir> is set.
Each file has a row in measures.tsv: name, kind, rate, semitones, cents, input Hz, amplitude, and the
C++ test's own value. This script measures every file again, by other methods, and prints both.

Different methods from the C++ test on purpose:
  - level and THD+N: scipy.optimize.curve_fit of A sin(2 pi f n / fs + phi) + C (Levenberg-Marquardt),
    started from the FFT peak (Hann window, parabolic interpolation), over the middle 80 %;
    level = 20 log10(A / amplitude); THD+N = residual RMS against the fitted tone's RMS;
  - residual (tones pushed above Nyquist): RMS of the middle 80 % against the input tone's RMS;
  - impulse: the window around the largest sample upsampled 256x with scipy.signal.resample (FFT
    interpolation), the largest upsampled sample, minus 20000 / ratio.

Usage: SV_RESAMPLE_DUMP=/tmp/d build/local/tests/sv_tests_editor "[resampling]"
       python3 -I tests/streams/editor/tools/check_resampling.py /tmp/d
"""
from __future__ import annotations

import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
from scipy.optimize import curve_fit
from scipy.signal import resample


def ratio(st: float, ct: float) -> float:
    return 2.0 ** ((st + ct / 100.0) / 12.0)


def sine_fit(y: np.ndarray, rate: int) -> tuple[float, float]:
    """(amplitude, residual RMS) of the best four-parameter sine fit over the middle 80 %."""
    a, b = len(y) // 10, len(y) - len(y) // 10
    x = y[a:b]
    n = np.arange(a, b, dtype=np.float64)
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    k = int(np.argmax(spec[1:-1])) + 1
    al, be, ga = (np.log(spec[i] + 1e-300) for i in (k - 1, k, k + 1))
    f0 = (k + 0.5 * (al - ga) / (al - 2 * be + ga)) * rate / len(x)
    model = lambda t, A, f, phi, C: A * np.sin(2 * np.pi * f * t / rate + phi) + C
    best = None
    for phi0 in np.linspace(0, 2 * np.pi, 8, endpoint=False):
        try:
            p, _ = curve_fit(model, n, x, p0=[np.sqrt(2) * np.std(x), f0, phi0, 0.0], xtol=1e-15, ftol=1e-15, gtol=1e-15, maxfev=20000)
        except RuntimeError:
            continue
        r = x - model(n, *p)
        rms = float(np.sqrt(np.mean(r * r)))
        if best is None or rms < best[1]:
            best = (abs(float(p[0])), rms)
    return best


def measure(kind: str, y: np.ndarray, rate: int, st: float, ct: float, amplitude: float) -> float:
    if kind == "level":
        return 20 * np.log10(sine_fit(y, rate)[0] / amplitude)
    if kind == "thdn":
        amp, rms = sine_fit(y, rate)
        return 20 * np.log10(rms / (amp / np.sqrt(2)))
    if kind == "residual":
        a, b = len(y) // 10, len(y) - len(y) // 10
        return 10 * np.log10(np.mean(y[a:b] ** 2) + 1e-300) - 20 * np.log10(amplitude / np.sqrt(2))
    if kind == "impulse":
        i = int(np.argmax(np.abs(y)))
        seg = y[i - 128:i + 128]
        up = resample(seg, len(seg) * 256)
        return i - 128 + int(np.argmax(np.abs(up))) / 256.0 - 20000 / ratio(st, ct)
    raise ValueError(kind)


def main() -> int:
    d = Path(sys.argv[1])
    worst = defaultdict(float)
    extremes = defaultdict(lambda: [np.inf, -np.inf])
    for line in (d / "measures.tsv").read_text().splitlines():
        name, kind, rate, st, ct, hz, amplitude, cpp = line.split("\t")
        rate, st, ct, amplitude, cpp = int(rate), float(st), float(ct), float(amplitude), float(cpp)
        ours = measure(kind, np.fromfile(d / f"{name}.f64"), rate, st, ct, amplitude)
        diff = ours - cpp
        worst[kind] = max(worst[kind], abs(diff)) if kind != "impulse" else max(worst[kind], abs(ours))
        extremes[kind][0], extremes[kind][1] = min(extremes[kind][0], ours), max(extremes[kind][1], ours)
        print(f"{name}\t{kind}\tSciPy {ours:.6g}\tC++ {cpp:.6g}\tdiff {diff:+.2e}")
    print()
    for kind in sorted(worst):
        lo, hi = extremes[kind]
        if kind == "impulse":
            print(f"impulse: SciPy offsets {lo:+.4f} .. {hi:+.4f} samples (largest |offset| {worst[kind]:.4f}); the C++ values are its parabolic estimate")
        else:
            print(f"{kind}: SciPy range {lo:.4f} .. {hi:.4f} dB; largest |SciPy - C++| {worst[kind]:.2e} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())

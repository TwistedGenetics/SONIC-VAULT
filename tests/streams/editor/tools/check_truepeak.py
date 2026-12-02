#!/usr/bin/env python3
"""Independent high-accuracy true-peak reference (Review 02, E-115) for tg.truepeak/1 (sv_dsp/TruePeak.h),
written separately from the production code: ideal band-limited reconstruction of the signal taken as
zero outside its samples, by FFT zero-padding (64x) of the zero-extended signal (a margin of at least
8,192 zeros on each side so the circular wrap is negligible), then parabolic refinement around the
largest oversampled value. Reads the signals test_measure.cpp writes with SV_TP_DUMP=<dir>
(truepeak.tsv: name, rate, tg.truepeak/1, libebur128, sample peak; linear) and prints each meter's error
against the reference in dB.

Usage: SV_TP_DUMP=/tmp/d build/local/tests/sv_tests_editor "true peak: EBU*"
       python3 -I tests/streams/editor/tools/check_truepeak.py /tmp/d
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

FACTOR = 64


def reference(x: np.ndarray) -> float:
    n = 1 << int(math.ceil(math.log2(len(x) + 16384)))
    padded = np.zeros(n)
    start = (n - len(x)) // 2
    padded[start:start + len(x)] = x
    spec = np.fft.rfft(padded)
    m = n * FACTOR
    big = np.zeros(m // 2 + 1, dtype=complex)
    big[: len(spec)] = spec
    if n % 2 == 0:
        big[n // 2] *= 0.5   # split the Nyquist bin between +fs/2 and -fs/2, as real interpolation needs
    y = np.fft.irfft(big, m) * FACTOR
    i = int(np.argmax(np.abs(y)))
    a, b, c = abs(y[i - 1]), abs(y[i]), abs(y[i + 1])
    den = a - 2 * b + c
    off = 0.5 * (a - c) / den if den != 0 else 0.0
    return float(b - 0.25 * (a - c) * off)


def db(v: float) -> float:
    return 20 * math.log10(v)


def main() -> int:
    d = Path(sys.argv[1])
    print(f"{'signal':28s} {'reference':>10s} {'tg.truepeak/1':>14s} {'libebur128':>11s} {'sample peak':>12s}   (dBTP; meters as error vs reference)")
    for line in (d / "truepeak.tsv").read_text().splitlines():
        name, rate, ours, theirs, sp = line.split("\t")
        x = np.fromfile(d / f"{name}.f64")
        ref = reference(x)
        print(f"{name:28s} {db(ref):10.4f} {db(float(ours)) - db(ref):+14.4f} {db(float(theirs)) - db(ref):+11.4f} {db(float(sp)) - db(ref):+12.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

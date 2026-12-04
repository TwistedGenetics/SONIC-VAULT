#!/usr/bin/env python3
"""Independent re-measurement of the eq stage (tg.eq.biquad/1, DSP-SPECIFICATIONS.md §10) with SciPy, from
the float64 tone outputs test_effects.cpp writes when SV_EQ_DUMP=<dir> is set (eq.tsv: name, kind, fs,
f0, gain_db, q, f, the C++ level in dB, the C++ phase error in rad).

Different methods from the C++ test: the analog prototypes are evaluated with scipy.signal.freqs at the
bilinear-warped frequency tan(pi f / fs) / tan(pi f0 / fs); each output is fitted with
scipy.optimize.curve_fit (frequency free, time centred) over its second half.

Usage: SV_EQ_DUMP=/tmp/d build/local/tests/sv_tests_editor "[eq]"
       python3 -I tests/streams/editor/tools/check_eq.py /tmp/d
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np
from scipy.optimize import curve_fit
from scipy.signal import freqs


def prototype(kind: str, gain_db: float, q: float):
    a_ = 10 ** (gain_db / 40)
    sa = math.sqrt(a_)
    return {
        "lowpass": ([1.0], [1.0, 1 / q, 1.0]),
        "highpass": ([1.0, 0.0, 0.0], [1.0, 1 / q, 1.0]),
        "peak": ([1.0, a_ / q, 1.0], [1.0, 1 / (a_ * q), 1.0]),
        "low_shelf": ([a_ * 1.0, a_ * sa / q, a_ * a_], [a_, sa / q, 1.0]),
        "high_shelf": ([a_ * a_, a_ * sa / q, a_ * 1.0], [1.0, sa / q, a_]),
    }[kind]


def main() -> int:
    d = Path(sys.argv[1])
    worst_level = worst_phase = worst_vs_cpp = 0.0
    rows = 0
    for line in (d / "eq.tsv").read_text().splitlines():
        name, kind, fs, f0, gain, q, f, cpp_level, cpp_phase = line.split("\t")
        fs, f0, gain, q, f, cpp_level = float(fs), float(f0), float(gain), float(q), float(f), float(cpp_level)
        y = np.fromfile(d / f"{name}.f64")
        b, a = prototype(kind, gain, q)
        _, h = freqs(b, a, worN=[math.tan(math.pi * f / fs) / math.tan(math.pi * f0 / fs)])
        h = complex(h[0])
        start = int(0.3 * fs)
        x = y[start:]
        mid = 0.5 * (start + len(y) - 1)
        t = np.arange(start, len(y), dtype=np.float64) - mid
        w0 = 2 * math.pi * f / fs
        model = lambda tt, amp, w, th, c: amp * np.sin(w * tt + th) + c
        best = None
        for th0 in np.linspace(-math.pi, math.pi, 8, endpoint=False):
            try:
                p, _ = curve_fit(model, t, x, p0=[0.5 * abs(h), w0, th0, 0.0], xtol=1e-15, ftol=1e-15, gtol=1e-15, maxfev=20000)
            except RuntimeError:
                continue
            rms = float(np.sqrt(np.mean((x - model(t, *p)) ** 2)))
            if best is None or rms < best[2]:
                best = (abs(p[0]), float(p[2]) + (math.pi if p[0] < 0 else 0.0), rms)
        amp, theta, _ = best
        level = 20 * math.log10(amp / 0.5)
        cycles = f * mid / fs
        phase = (theta - 2 * math.pi * (cycles - math.floor(cycles)) - np.angle(h) + math.pi) % (2 * math.pi) - math.pi
        worst_level = max(worst_level, abs(level - 20 * math.log10(abs(h))))
        worst_phase = max(worst_phase, abs(phase))
        worst_vs_cpp = max(worst_vs_cpp, abs(level - cpp_level))
        rows += 1
        print(f"{name}: SciPy level {level:+.9f} dB, prototype {20 * math.log10(abs(h)):+.9f} dB, C++ {cpp_level:+.9f} dB; phase error {phase:+.2e} rad")
    print(f"{rows} outputs: largest |SciPy level - prototype| {worst_level:.2e} dB, |phase - prototype| {worst_phase:.2e} rad, |SciPy - C++ level| {worst_vs_cpp:.2e} dB")
    return 0 if worst_level <= 1e-4 and worst_phase <= 1e-6 else 1


if __name__ == "__main__":
    sys.exit(main())

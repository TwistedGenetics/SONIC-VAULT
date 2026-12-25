#!/usr/bin/env python3
"""Independent computation of the S-5 log-spectral distance tg.eval.lsd/1 (eval/LsdInstrument.h) with
SciPy, from the raw float64 signals test_stretch_eval.cpp writes when SV_S5_DUMP=<dir> is set.

Power spectrum: scipy.signal.welch (window 'hann', which SciPy makes periodic for spectral analysis;
nperseg 16384, noverlap 8192, no detrending, full segments only, mean over segments). Bands: the
one-third-octave bands of the definition, summed with NumPy. Compares each distance and band count
with the C++ instrument's (lsd_measures.tsv).

Usage: SV_S5_DUMP=/tmp/d build/local/tests/sv_tests_editor "[s5]"
       python3 -I tests/streams/editor/tools/check_lsd.py /tmp/d
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from scipy.signal import welch

RATE = 44100
N = 16384


def band_levels(x: np.ndarray) -> np.ndarray:
    f, p = welch(x, fs=RATE, window="hann", nperseg=N, noverlap=N // 2, detrend=False,
                 return_onesided=True, scaling="spectrum", average="mean")
    out = []
    for m in range(-13, 13):
        fc = 1000.0 * 10 ** (m / 10)
        lo, hi = fc * 10 ** (-1 / 20), fc * 10 ** (1 / 20)
        s = p[(f >= lo) & (f < hi)].sum()
        out.append(10 * np.log10(s) if s > 0 else -np.inf)
    return np.array(out)


def main() -> int:
    d = Path(sys.argv[1])
    li = band_levels(np.fromfile(d / "lsd_in.f64"))
    worst = 0.0
    for line in (d / "lsd_measures.tsv").read_text().splitlines():
        name, cpp, cpp_bands = line.split("\t")
        lo = band_levels(np.fromfile(d / name))
        use = li >= li.max() - 60.0
        lsd = float(np.mean(np.abs(lo[use] - li[use])))
        worst = max(worst, abs(lsd - float(cpp)))
        print(f"{name}: SciPy {lsd:.10f} dB over {int(use.sum())} bands | C++ {float(cpp):.10f} dB over {cpp_bands} bands | diff {lsd - float(cpp):+.2e} dB")
    print(f"largest difference {worst:.2e} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Independent re-measurement of tg.vintage/1's aliasing outputs (DSP-SPECIFICATIONS 12, Vd and Ve) with SciPy.

The editor suite writes the outputs with SV_VINTAGE_DUMP=<dir> (test_vintage.cpp): raw float64 samples
(<name>.f64) and a text file (<name>.txt) with the rate, the input frequency, the alias frequency, the input
amplitude and, for the filtered outputs, the expected attenuation. This script fits the alias component with
scipy.optimize.curve_fit (frequency free) over the middle 80 % and prints:
  - each output's alias level in dB re the input amplitude (Vd, Ve without the filter);
  - for each anti-alias pair, the measured attenuation against the analog Butterworth magnitude from
    scipy.signal.butter (analog prototype) and scipy.signal.freqs at the bilinear-warped frequency (Ve).
It only measures and tabulates; the targets are checked in the C++ test.

  python3 -I tests/streams/editor/tools/check_vintage.py <dump dir>
"""
import math
import os
import sys

import numpy as np
from scipy import optimize, signal


def read(dirname, name):
    y = np.fromfile(os.path.join(dirname, name + ".f64"), dtype="<f8")
    meta = {}
    with open(os.path.join(dirname, name + ".txt"), encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2:
                meta[parts[0]] = float(parts[1])
    return y, meta


def alias_amplitude(y, fs, f0):
    a, b = len(y) // 10, len(y) - len(y) // 10
    t = (np.arange(a, b) - 0.5 * (a + b - 1)) / fs
    seg = y[a:b]
    # start from the least-squares fit at the nominal frequency, then let the frequency move
    m = np.column_stack([np.cos(2 * np.pi * f0 * t), np.sin(2 * np.pi * f0 * t), np.ones_like(t)])
    c, *_ = np.linalg.lstsq(m, seg, rcond=None)

    def model(tt, A, B, C, f):
        return A * np.cos(2 * np.pi * f * tt) + B * np.sin(2 * np.pi * f * tt) + C

    p, _ = optimize.curve_fit(model, t, seg, p0=[c[0], c[1], c[2], f0])
    return math.hypot(p[0], p[1]), p[3]


def butterworth_db(fs, fc, f):
    b, a = signal.butter(4, 1.0, btype="low", analog=True)
    w = math.tan(math.pi * f / fs) / math.tan(math.pi * fc / fs)
    _, h = signal.freqs(b, a, worN=[w])
    return 20 * math.log10(abs(h[0]))


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    d = sys.argv[1]
    names = sorted(n[:-4] for n in os.listdir(d) if n.endswith(".f64"))
    if not names:
        print("ERROR: no dumped outputs in " + d)
        return 1
    levels = {}
    for n in names:
        y, meta = read(d, n)
        fs = meta["rate"]
        amp, f = alias_amplitude(y, fs, meta["alias"])
        levels[n] = 20 * math.log10(amp / meta["amp"])
        print(f"{n}: alias at {f:.4f} Hz (nominal {meta['alias']:.0f}), {levels[n]:.4f} dB re the input")
    for style, rate in (("mpc60", 40000.0), ("s1000", 44100.0)):
        a, b = "ve-" + style + "-without", "ve-" + style + "-with"
        if a in levels and b in levels:
            _, meta = read(d, b)
            expected = butterworth_db(meta["rate"], 0.45 * rate, meta["in"])
            measured = levels[b] - levels[a]
            print(f"{style}: anti-alias attenuation {measured:.4f} dB; analog Butterworth (scipy.signal.freqs) {expected:.4f} dB; "
                  f"difference {measured - expected:+.5f} dB")
    print("SciPy " + __import__("scipy").__version__ + ", NumPy " + np.__version__)
    return 0


if __name__ == "__main__":
    sys.exit(main())

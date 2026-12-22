#!/usr/bin/env python3
"""Independent check of tg.channels/1 (DSP-SPECIFICATIONS 2.1, Cg) on the outputs test_channels.cpp dumps.

With SV_CHANNELS_DUMP=<dir>, the editor suite writes each case's inputs (<name>.in.f64, channels one after the
other, float64) and outputs (<name>.out.f64) and a text file. This script:
  - recomputes the outputs with NumPy from the dumped inputs, in the same order of operations as
    section 2 states them, and compares them bit for bit:
    - ca-*: mid (L + R) / 2, side (L - R) / 2, mono_sum ((0 + L) + R) / 2;
    - cb-*: mono_sum, mid, side;
    - cc-*: mono_sum;
    - cd-*: the four-channel mean;
  - measures with scipy.optimize.curve_fit (frequency free, middle 80 %) the level of each cb-* output against
    |cos(phi/2)| (mono_sum, mid) and |sin(phi/2)| (side), and of cc-orthogonal's two tones against 1/2.
It only measures and tabulates; the targets are checked in the C++ test.

  python3 -I tests/streams/editor/tools/check_channels.py <dump dir>
"""
import math
import os
import sys
import warnings

import numpy as np
from scipy import optimize


def read(d, name):
    meta = {}
    with open(os.path.join(d, name + ".txt"), encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if len(parts) >= 2:
                meta[parts[0]] = parts[1:]
    n = int(meta["frames"][0])
    cin = np.fromfile(os.path.join(d, name + ".in.f64"), dtype="<f8").reshape(int(meta["channels_in"][0]), n)
    cout = np.fromfile(os.path.join(d, name + ".out.f64"), dtype="<f8").reshape(int(meta["channels_out"][0]), n)
    return cin, cout, meta


FIT_WARNINGS = []


def fit_amplitude(y, fs, f0, label=""):
    a, b = len(y) // 10, len(y) - len(y) // 10
    t = (np.arange(a, b) - 0.5 * (a + b - 1)) / fs
    seg = y[a:b]
    m = np.column_stack([np.cos(2 * np.pi * f0 * t), np.sin(2 * np.pi * f0 * t), np.ones_like(t)])
    c, *_ = np.linalg.lstsq(m, seg, rcond=None)

    def model(tt, A, B, C, f):
        return A * np.cos(2 * np.pi * f * tt) + B * np.sin(2 * np.pi * f * tt) + C

    # SciPy's warnings are caught and attributed to the fit that raised them (which case, which signal), so
    # that none is anonymous; the covariance (the second return value) is not used by this tool
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        p, _ = optimize.curve_fit(model, t, seg, p0=[c[0], c[1], c[2], f0])
    for w in caught:
        FIT_WARNINGS.append((label, type(w.message).__name__, str(w.message), float(np.max(np.abs(seg))), float(np.sqrt(np.mean((seg - model(t, *p)) ** 2)))))
    return math.hypot(p[0], p[1])


def same_bits(a, b):
    return np.array_equal(a.view(np.uint64), b.view(np.uint64))


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    d = sys.argv[1]
    names = sorted(n[:-4] for n in os.listdir(d) if n.endswith(".txt"))
    if not names:
        print("ERROR: no dumped cases in " + d)
        return 1
    worst = 0.0
    exact = 0
    for name in names:
        cin, cout, meta = read(d, name)
        if name.startswith("ca-"):
            L, R = cin
            want = [(L + R) / 2.0, (L - R) / 2.0, ((0.0 + L) + R) / 2.0]
        elif name.startswith("cb-"):
            L, R = cin
            want = [((0.0 + L) + R) / 2.0, (L + R) / 2.0, (L - R) / 2.0]
        elif name.startswith("cc-"):
            L, R = cin
            want = [((0.0 + L) + R) / 2.0]
        else:
            acc = np.zeros_like(cin[0])
            for c in cin:
                acc = acc + c
            want = [acc / float(len(cin))]
        ok = all(same_bits(np.asarray(w, dtype="<f8"), o) for w, o in zip(want, cout))
        exact += 1 if ok else 0
        line = f"{name}: NumPy recomputation {'identical, bit for bit' if ok else 'DIFFERS'}"
        if name.startswith("cb-"):
            fs = int(meta["rate"][0])
            phi = float(meta["phi"][0])
            ain = fit_amplitude(cin[0], fs, 1000.0, name + " input L")
            levels = [20 * math.log10(fit_amplitude(o, fs, 1000.0, name + " output " + ("mono_sum", "mid", "side")[k]) / ain) if phi > 0 or k < 2 else None for k, o in enumerate(cout)]
            expect = [20 * math.log10(abs(math.cos(phi / 2)))] * 2 + [20 * math.log10(abs(math.sin(phi / 2))) if phi > 0 else None]
            for got, want_db in zip(levels, expect):
                if got is not None and want_db is not None:
                    worst = max(worst, abs(got - want_db))
            line += "; levels (mono_sum, mid, side) " + ", ".join("-" if g is None else f"{g:.6f}" for g in levels) + " dB"
        if name == "cc-orthogonal":
            a440 = 20 * math.log10(fit_amplitude(cout[0], 44100, 440.0, name + " output 440 Hz") / fit_amplitude(cin[0], 44100, 440.0, name + " input L 440 Hz"))
            a3k = 20 * math.log10(fit_amplitude(cout[0], 44100, 3000.0, name + " output 3 kHz") / fit_amplitude(cin[1], 44100, 3000.0, name + " input R 3 kHz"))
            worst = max(worst, abs(a440 - 20 * math.log10(0.5)), abs(a3k - 20 * math.log10(0.5)))
            line += f"; 440 Hz {a440:.6f} dB, 3 kHz {a3k:.6f} dB"
        print(line)
    print(f"{exact} of {len(names)} cases identical to the NumPy recomputation; largest level difference from the analytic value {worst:.2g} dB")
    print(f"{len(FIT_WARNINGS)} SciPy warning(s) from the fits")
    for label, kind, text, peak, resid in FIT_WARNINGS:
        print(f"  {kind} in the fit of [{label}]: {text} (signal peak {peak:.3g}, fit residual RMS {resid:.3g})")
    print("SciPy " + __import__("scipy").__version__ + ", NumPy " + np.__version__)
    return 0 if exact == len(names) else 1


if __name__ == "__main__":
    sys.exit(main())

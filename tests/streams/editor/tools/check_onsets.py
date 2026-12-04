#!/usr/bin/env python3
"""Independent computation of the S-5 onset measures with tg.eval.onset/1 (eval/OnsetInstrument.h), in
NumPy, from the raw float64 transient outputs test_stretch_eval.cpp writes when SV_S5_DUMP=<dir> is set.

Written from the definition in docs/research/editor/S5-EVALUATION-PLAN.md §7, not from the C++ code:
frame powers from a strided window view and NumPy's mean (pairwise summation), the local-maximum rule
by shifted arrays. The expected onset times come from the material's definition (bursts starting at
sample floor((0.125 + 0.25 k) fs), k = 0..6, scaled by the stretch ratio). Compares the onset lists (exactly, in
samples) and recall, median and 95th-percentile timing error with the C++ values (onset_measures.tsv).

Usage: SV_S5_DUMP=/tmp/d build/local/tests/sv_tests_editor "[s5]"
       python3 -I tests/streams/editor/tools/check_onsets.py /tmp/d
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view


def detect(x: np.ndarray, fs: float) -> list[int]:
    hop = max(1, int(math.floor(0.0015 * fs + 0.5)))
    w = 4 * hop
    if len(x) < w:
        return []
    power = sliding_window_view(x * x, w)[::hop].mean(axis=1)
    level = 10.0 * np.log10(power + 1e-12)
    frames = len(level)
    if frames <= 4:
        return []
    rise = np.full(frames, -np.inf)
    rise[4:] = level[4:] - level[:-4]
    ok = (np.arange(frames) >= 4) & (rise >= 10.0) & (level >= level.max() - 50.0)
    for s in range(1, 5):
        earlier = np.full(frames, -np.inf)
        earlier[s:] = rise[:-s]          # frames below 4 carry -inf, so they never block
        later = np.full(frames, -np.inf)
        later[:-s] = rise[s:]
        ok &= (rise > earlier) & (rise >= later)
    min_interval = int(math.floor(0.030 * fs + 0.5))
    onsets, last = [], None
    for j in np.flatnonzero(ok):
        start = int(j) * hop
        if last is not None and start - last < min_interval:
            continue
        last = start
        mag = np.abs(x[start:start + w])
        onsets.append(start + int(np.argmax(mag >= 0.1 * mag.max())))
    return onsets


def measures(onsets: list[int], ratio: float, fs: float) -> tuple[float, float, float]:
    # the bursts start at whole samples: floor((0.125 + 0.25 k) fs), scaled by the ratio
    expected = [math.floor((0.125 + 0.25 * k) * fs) * ratio for k in range(7)]
    errors = []
    for e in expected:
        best = min((abs(o - e) for o in onsets), default=1e9)
        if best <= 0.02 * fs:
            errors.append(best * 1000.0 / fs)
    errors.sort()
    recall = len(errors) / len(expected)
    if not errors:
        return recall, 0.0, 0.0
    p95 = errors[min(len(errors) - 1, math.ceil(0.95 * (len(errors) - 1)))]
    return recall, errors[len(errors) // 2], p95


def analytic() -> int:
    """The analytic cases of the C++ instrument test, on this implementation: decaying cosine bursts
    whose first sample is their largest, at 44.1 and 48 kHz, on silence and on a -40 dB noise floor."""
    bad = 0
    for fs in (44100, 48000):
        truth = [5000 + 9973 * k + 17 for k in range(8)]
        n = np.arange(int(0.05 * fs))
        b = 0.7 * np.cos(2 * np.pi * 1000.0 * n / fs) * np.exp(-n / (0.01 * fs))
        x = np.zeros(truth[-1] + fs // 2)
        for a in truth:
            x[a:a + len(b)] += b
        noise = np.random.default_rng(5).uniform(-0.007, 0.007, len(x))
        for name, sig in (("silence", x), ("noise floor", x + noise), ("x 0.01", 0.01 * x)):
            got = detect(sig, fs)
            print(f"analytic {fs} Hz, {name}: {'exact' if got == truth else f'DIFFERS {got}'}")
            bad += got != truth
    return bad


def main() -> int:
    d = Path(sys.argv[1])
    bad = analytic()
    worst = 0.0
    for line in (d / "onset_measures.tsv").read_text().splitlines():
        name, ratio, fs, cpp_onsets, recall, median, p95 = line.split("\t")
        ratio, fs = float(ratio), float(fs)
        x = np.fromfile(d / name)
        mine = detect(x, fs)
        theirs = [int(v) for v in cpp_onsets.split(",") if v]
        r, m, p = measures(mine, ratio, fs)
        same = mine == theirs
        diff = max(abs(r - float(recall)), abs(m - float(median)), abs(p - float(p95)))
        worst = max(worst, diff)
        bad += (not same) or diff > 1e-9
        print(f"{name}: NumPy {len(mine)} onsets, recall {r:.4f}, median {m:.6f} ms, p95 {p:.6f} ms | "
              f"C++ {len(theirs)} onsets, recall {float(recall):.4f}, median {float(median):.6f} ms, p95 {float(p95):.6f} ms | "
              f"onset lists {'identical' if same else 'DIFFER'}")
        if not same:
            print(f"  NumPy {mine}\n  C++   {theirs}")
    print(f"largest measure difference {worst:.2e}; {bad} signal(s) differ")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

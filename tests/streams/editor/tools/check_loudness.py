#!/usr/bin/env python3
"""Independent BS.1770-4 integrated-loudness meter (NumPy/SciPy) for the renderer's tg.loudness/1
(DSP-SPECIFICATIONS.md §4), written from the standard's text, not from the C++ code:
K-weighting with scipy.signal.lfilter, block mean squares from cumulative sums, gating with NumPy masks.

1. Self-check against the published material: BS.1770-4's 48 kHz K-weighting coefficients, the
   calibration (a 997 Hz 0 dBFS sine in one channel reads -3.01 LKFS), and EBU Tech 3341's minimum-
   requirement signals 1-5 (stereo 1 kHz sines), generated here at 48 and 44.1 kHz.
2. With a directory argument: re-measures the float64 signals test_loudness.cpp writes with
   SV_LOUDNESS_DUMP=<dir> (loudness.tsv: name, rate, channels, the C++ value; '-' for no loudness) and
   prints both.

Usage: python3 -I tests/streams/editor/tools/check_loudness.py [dump-dir]
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np
from scipy.signal import lfilter

PUBLISHED_48K = ([1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585],
                 [1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621])


def coefficients(fs: float):
    """Pre-filter (high shelf) and RLB high-pass at fs, from the analog-prototype parameters."""
    f0, gain_db, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / fs)
    vh = 10 ** (gain_db / 20)
    vb = vh ** 0.4996667741545416
    a0 = 1 + k / q + k * k
    b1 = [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0]
    a1 = [1.0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / fs)
    d = 1 + k / q + k * k
    b2, a2 = [1.0, -2.0, 1.0], [1.0, 2 * (k * k - 1) / d, (1 - k / q + k * k) / d]
    return b1, a1, b2, a2


def integrated(channels: list[np.ndarray], fs: float) -> float | None:
    """BS.1770-4 integrated loudness (LKFS) with channel weights 1; None when no block passes -70 LKFS."""
    b1, a1, b2, a2 = coefficients(fs)
    block, hop = int(round(0.4 * fs)), int(round(0.1 * fs))
    n = len(channels[0])
    if n < block:
        return None
    starts = np.arange(0, n - block + 1, hop)
    z = []
    for x in channels:
        y = lfilter(b2, a2, lfilter(b1, a1, np.asarray(x, dtype=np.float64)))
        c = np.concatenate(([0.0], np.cumsum(y * y)))
        z.append((c[starts + block] - c[starts]) / block)
    z = np.array(z)
    with np.errstate(divide="ignore"):
        l = -0.691 + 10 * np.log10(z.sum(axis=0))
    keep = l > -70.0
    if not keep.any():
        return None
    relative = -0.691 + 10 * np.log10(z[:, keep].mean(axis=1).sum()) - 10.0
    gated = keep & (l > relative)
    return float(-0.691 + 10 * np.log10(z[:, gated].mean(axis=1).sum()))


def sine(fs: float, hz: float, dbfs: float, seconds: float) -> np.ndarray:
    n = int(round(seconds * fs))
    return 10 ** (dbfs / 20) * np.sin(2 * np.pi * hz * np.arange(n) / fs)


def ebu3341(fs: float) -> list[tuple[str, list[np.ndarray], float]]:
    def stereo(parts):
        x = np.concatenate([sine(fs, 1000.0, level, seconds) for level, seconds in parts])
        return [x, x.copy()]
    return [
        ("EBU 3341 test 1", stereo([(-23.0, 20)]), -23.0),
        ("EBU 3341 test 2", stereo([(-33.0, 20)]), -33.0),
        ("EBU 3341 test 3", stereo([(-36.0, 10), (-23.0, 60), (-36.0, 10)]), -23.0),
        ("EBU 3341 test 4", stereo([(-72.0, 10), (-36.0, 10), (-23.0, 60), (-36.0, 10), (-72.0, 10)]), -23.0),
        ("EBU 3341 test 5", stereo([(-26.0, 20), (-20.0, 20.1), (-26.0, 20)]), -23.0),
    ]


def self_check() -> int:
    bad = 0
    got = coefficients(48000.0)
    worst = max(abs(g - p) for gs, ps in zip(got, PUBLISHED_48K) for g, p in zip(gs, ps))
    print(f"48 kHz coefficients against BS.1770-4's published values: largest difference {worst:.1e}")
    bad += worst > 1e-12
    for fs in (48000.0, 44100.0):
        cal = sine(fs, 997.0, 0.0, 10)
        mono = integrated([cal], fs)
        left = integrated([cal, np.zeros_like(cal)], fs)
        print(f"{fs:.0f} Hz: 997 Hz 0 dBFS sine, mono {mono:.4f} LKFS, left channel of stereo {left:.4f} LKFS (expected -3.01 +/- 0.01)")
        bad += abs(mono + 3.01) > 0.01 or abs(left + 3.01) > 0.01
        for name, chans, expected in ebu3341(fs):
            value = integrated(chans, fs)
            ok = abs(value - expected) <= 0.1
            bad += not ok
            print(f"{fs:.0f} Hz: {name}: {value:.4f} LUFS (expected {expected:.1f} +/- 0.1) {'ok' if ok else 'FAILS'}")
    return bad


def main() -> int:
    bad = self_check()
    if len(sys.argv) > 1:
        d = Path(sys.argv[1])
        worst = 0.0
        for line in (d / "loudness.tsv").read_text().splitlines():
            name, rate, channels, cpp = line.split("\t")
            rate, channels = float(rate), int(channels)
            data = np.fromfile(d / f"{name}.f64").reshape(-1, channels).T
            ours = integrated(list(data), rate)
            theirs = None if cpp == "-" else float(cpp)
            if (ours is None) != (theirs is None):
                bad += 1
                print(f"{name}: NumPy {ours} | C++ {theirs} | DIFFER")
                continue
            diff = 0.0 if ours is None else abs(ours - theirs)
            worst = max(worst, diff)
            print(f"{name}: NumPy {ours} | C++ {theirs} | diff {diff:.2e} LU")
        print(f"largest |NumPy - C++| {worst:.2e} LU")
        bad += worst > 1e-6
    print("all checks passed" if not bad else f"{bad} check(s) FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

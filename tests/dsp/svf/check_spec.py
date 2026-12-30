#!/usr/bin/env python3
"""A check of the SPECIFICATION docs/research/editor/SPEC-SVF-1.md (package D, D1). It is no product code and no evidence about any: it shows that the
equations written there do what the text says, and how far the criteria are from what those equations can reach.
    check_spec.py        needs NumPy; prints a table, exit 0 when every line holds"""
import math, sys
import numpy as np

QA, QB = 1 / (2 * math.cos(math.pi / 8)), 1 / (2 * math.cos(3 * math.pi / 8))       # Butterworth, order 4
NARROW = math.sqrt(math.sqrt(2) - 1)                                                # two equal band sections as wide as one
MODES = ("low", "high", "band", "notch")

def q_of(r): return 0.5 * 40 ** r
def stages(mode, slope, r):
    q = q_of(r)
    if slope == 12: return [q]
    if mode in ("low", "high"): return [QA, q / QA]
    return [q * NARROW] * 2 if mode == "band" else [q / NARROW] * 2

def coefficients(fc, q, fs):
    g = math.tan(math.pi * fc / fs); k = 1 / q; a1 = 1 / (1 + g * (g + k)); a2 = g * a1
    return g, k, a1, a2, g * a2

FLUSH = 2.0 ** -100
def run(x, mode, fc, qs, fs):
    """The recursion of section 3, frame by frame."""
    for q in qs:
        _, k, a1, a2, a3 = coefficients(fc, q, fs); s1 = s2 = 0.0; y = np.empty(len(x)); m = MODES.index(mode)
        for n, v0 in enumerate(x.tolist()):
            v3 = v0 - s2; v1 = a1 * s1 + a2 * v3; v2 = s2 + a2 * s1 + a3 * v3
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2
            if abs(s1) < FLUSH: s1 = 0.0
            if abs(s2) < FLUSH: s2 = 0.0
            o = v2 if m == 0 else (v0 - k * v1) - v2 if m == 1 else k * v1 if m == 2 else v0 - k * v1; y[n] = o if abs(o) >= FLUSH else 0.0
        x = y
    return x

def analytic(f, mode, fc, qs, fs):
    """Section 4: the analogue prototype at the warped frequency. Shares nothing with run()."""
    s = 1j * np.tan(np.pi * f / fs) / math.tan(math.pi * fc / fs); h = np.ones(len(f), complex)
    for q in qs: h = h * {"low": 1, "high": s * s, "band": s / q, "notch": s * s + 1}[mode] / (s * s + s / q + 1)
    return h

def realised(f, mode, fc, qs, fs):
    """The transfer function of the recursion itself, from its state equations: exact, without a cut impulse response."""
    z = np.exp(2j * np.pi * f / fs); h = np.ones(len(f), complex)
    for q in qs:
        _, k, a1, a2, a3 = coefficients(fc, q, fs)
        A = np.array([[2 * a1 - 1, -2 * a2], [2 * a2, 1 - 2 * a3]]); B = np.array([2 * a2, 2 * a3])
        v1 = (np.array([a1, -a2]), a2); v2 = (np.array([a2, 1 - a3]), a3)
        c, d = {"low": v2, "high": (-k * v1[0] - v2[0], 1 - k * v1[1] - v2[1]), "band": (k * v1[0], k * v1[1]), "notch": (-k * v1[0], 1 - k * v1[1])}[mode]
        det = (z - A[0, 0]) * (z - A[1, 1]) - A[0, 1] * A[1, 0]
        h = h * ((c[0] * ((z - A[1, 1]) * B[0] + A[0, 1] * B[1]) + c[1] * (A[1, 0] * B[0] + (z - A[0, 0]) * B[1])) / det + d)
    return h

bad = 0
def say(ok, text):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", text)
db = lambda x: 20 * np.log10(np.abs(x) + 1e-300)
RATES = (8000, 44100, 48000, 96000, 192000)
def cutoffs(fs): return [f for f in (20, 100, 1000, 8000) if f < 0.45 * fs] + [min(30000, 0.45 * fs)]

# 1. the recursion against the analytic response, every mode, slope, rate
worst = small = 0.0; cases = 0
for fs in RATES:
    for fc in cutoffs(fs):
        f = np.unique(np.r_[np.geomspace(20, 0.4 * fs, 400), min(fc, 0.4 * fs) * np.array([0.999, 1, 1.001])])
        for mode in MODES:
            for slope in (12, 24):
                for r in (0, 0.0939520, 0.5, 1):
                    qs = stages(mode, slope, r); a, h = analytic(f, mode, fc, qs, fs), realised(f, mode, fc, qs, fs); up = np.abs(a) >= 1e-3; cases += 1
                    if up.any(): worst = max(worst, float(np.max(np.abs(db(h[up]) - db(a[up])))))
                    if (~up).any(): small = max(small, float(np.max(np.abs(h[~up] - a[~up]))))
say(worst < 1e-5 and small < 1e-9, f"{cases} cases: at or above -60 dB the recursion is within {worst:.1e} dB of the analytic response; below, within {small:.1e} of full scale")

# 2. frame by frame, with double's rounding: the steady level of tones; and a longer word as reference for the noise
for fs, fc, mode, slope, r, f in ((44100, 1000, "low", 24, 1, 1000), (44100, 20, "high", 24, 0.5, 40), (192000, 20, "low", 12, 1, 25), (48000, 21600, "low", 24, 0.5, 15000), (44100, 100, "notch", 24, 0, 100), (44100, 19845, "band", 24, 1, 17000)):
    qs = stages(mode, slope, r); settle = int(fs * 8 * max(qs) / fc) + fs // 2; n = np.arange(settle + fs)
    x = 0.01 * np.sin(2 * np.pi * f * n / fs); y = run(x, mode, fc, qs, fs)[settle:]
    basis = np.c_[np.cos(2 * np.pi * f * n[settle:] / fs), np.sin(2 * np.pi * f * n[settle:] / fs)]; c = np.linalg.lstsq(basis, y, rcond=None)[0]
    a = abs(analytic(np.array([float(f)]), mode, fc, qs, fs)[0]); got = math.hypot(*c) / 0.01
    ok = abs(db(got) - db(a)) < 0.01 if a >= 1e-3 else abs(got - a) < 1.15e-6
    say(bool(ok), f"tone {f} Hz, {mode} {slope} dB, cut-off {fc} Hz, r {r}, {fs} Hz: {db(got):+.6f} dB, analytic {db(a):+.6f} dB" if a >= 1e-3 else f"tone {f} Hz in the notch, {slope} dB: level {got:.1e} of full scale")
rng = np.random.default_rng(1)
for fs, fc, mode, slope, r in ((192000, 10, "low", 24, 1), (44100, 19845, "high", 24, 1), (44100, 200, "band", 12, 1)):
    x = rng.uniform(-1, 1, 40000); a = run(x, mode, fc, stages(mode, slope, r), fs)
    y = [np.longdouble(v) for v in x]
    for q in stages(mode, slope, r):
        _, k, a1, a2, a3 = (np.longdouble(v) for v in coefficients(fc, q, fs)); s1 = s2 = np.longdouble(0); o = []
        for v0 in y:
            v3 = v0 - s2; v1 = a1 * s1 + a2 * v3; v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2
            o.append(v2 if mode == "low" else v0 - k * v1 - v2 if mode == "high" else k * v1)
        y = o
    e = float(np.max(np.abs(a - np.array(y, np.longdouble)))); say(e < 1e-11, f"rounding noise, {mode} {slope} dB, {fc} Hz at {fs} Hz, r 1: largest {e:.1e} against an 80-bit run ({db(e):.0f} dBFS)")

# 3. what the numbers of the text claim
f = np.geomspace(1, 21000, 400001); fs, fc = 44100, 1000.0
for r in (0, 0.0939520, 0.5, 1):
    for slope in (12, 24):
        q = q_of(r); at = db(analytic(np.array([fc]), "low", fc, stages("low", slope, r), fs))[0]; at2 = db(analytic(np.array([fc]), "high", fc, stages("high", slope, r), fs))[0]
        top = np.max(db(analytic(f, "low", fc, stages("low", slope, r), fs)))
        say(abs(at - db(q)) < 1e-9 and abs(at2 - db(q)) < 1e-9, f"r {r:.4f}, {slope} dB: level at the cut-off is Q = {q:.4f} ({at:+.3f} dB) for low and high; highest {top:+.3f} dB; stage Q {[round(v, 4) for v in stages('low', slope, r)]}")
        for mode in ("band", "notch"):
            omega = np.tan(np.pi * f / fs) / math.tan(math.pi * fc / fs); h = db(analytic(f, mode, fc, stages(mode, slope, r), fs)); inside = omega[(h > -3.0103) if mode == "band" else (h < -3.0103)]
            width = inside[-1] - inside[0]; say(abs(width * q - 1) < 1e-3, f"r {r:.4f}, {slope} dB, {mode}: -3 dB width x Q = {width * q:.5f} (1 is what the text says)")
for slope in (12, 24):
    lo, hi = (db(analytic(np.array([a, 2 * a]), m, 1000.0, stages(m, slope, 0.094), 192000)) for m, a in (("low", 8000.0), ("high", 30.0)))
    b = db(analytic(np.array([30.0, 60.0]), "band", 1000.0, stages("band", slope, 0.5), 192000))
    print(f"      label {slope}: low {lo[1] - lo[0]:.2f} dB from 8 to 16 kHz, high {hi[1] - hi[0]:.2f} dB from 30 to 60 Hz, band {b[1] - b[0]:.2f} dB from 30 to 60 Hz")

# 4. highest possible growth: the sum of |h| over the impulse response
for mode in MODES:
    for slope in (12, 24):
        x = np.zeros(60000); x[0] = 1; h = run(x, mode, 1000, stages(mode, slope, 1), 44100); m = np.max(db(analytic(f, mode, fc, stages(mode, slope, 1), fs)))
        say(np.sum(np.abs(h)) < 200, f"r 1, {mode} {slope} dB: a tone grows by at most {m:+.2f} dB, any input by at most {db(np.sum(np.abs(h))):+.2f} dB")

# 5. silence after sound: nothing denormal is left, and the states reach zero
x = np.r_[rng.uniform(-1, 1, 1000), np.zeros(150000)]
for mode in MODES:
    y = run(x, mode, 1000, stages(mode, 24, 0.5), 44100); tiny = np.sum((y != 0) & (np.abs(y) < 2.0 ** -126)); say(y[-1] == 0 and tiny == 0, f"{mode}: exact silence {np.flatnonzero(y)[-1] - 999} frames after the sound; {tiny} values too small for a normal float")
print(f"{bad} FAIL"); sys.exit(bad > 0)

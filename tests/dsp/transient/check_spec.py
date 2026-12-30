#!/usr/bin/env python3
"""A check of the SPECIFICATION docs/research/editor/SPEC-TRANSIENT-1.md (package D, D2). No product code, and no evidence about any.
    check_spec.py     needs NumPy; prints what the text claims, exit 0 when every line holds"""
import math, sys
import numpy as np

FLOOR, DEAD, FULL, BOUND = 1e-3, 2.0, 8.0, 12.0     # -60 dBFS; dB; dB; dB
FA, FR, SA, SR, GS, AHEAD = 0.5, 50.0, 20.0, 400.0, 0.5, 1.0   # ms at speed 0.5
db = lambda x: 20 * math.log10(x)

def gains(x, fs, attack, sustain, speed=0.5, trace=False):
    """x: channels x frames. The gain in dB for each frame, by section 3."""
    m = 4 ** (0.5 - speed); c = [1 - math.exp(-1000 / (t * m * fs)) for t in (FA, FR, SA, SR)]; cg = 1 - math.exp(-1000 / (GS * fs))
    f = a = s = g = 0.0; L = round(AHEAD * fs / 1000); d = np.r_[np.max(np.abs(x), axis=0), np.zeros(L)].tolist(); out = []; tr = []
    for v in d:
        f += (c[0] if v > f else c[1]) * (v - f); a = a + c[2] * (f - a) if f > a else f; s = f if f > s else s + c[3] * (f - s)
        if f < 2.0 ** -100: f = 0.0
        if a < 2.0 ** -100: a = 0.0
        if s < 2.0 ** -100: s = 0.0
        F = max(f, FLOOR); up = db(F / max(a, FLOOR)); down = db(max(s, FLOOR) / F); amount = lambda r: min(max(r - DEAD, 0) / (FULL - DEAD), 1.0)
        t = attack * amount(up) + sustain * amount(down) * min(db(F / FLOOR) / 12, 1.0)
        t = min(max(t, -BOUND), BOUND); g += cg * (t - g)
        if t == 0 and abs(g) < 1e-6: g = 0.0
        out.append(g); tr.append((up, down))
    return (np.array(out[L:]), np.array(tr[L:])) if trace else np.array(out[L:])
def shape(x, fs, *a):
    g = gains(x, fs, *a); return np.where(g == 0, x, x * 10 ** (g / 20))

def burst(fs, tone, decay_ms, rise_ms=0.2, level=0.5, at=0.1, length=0.8):
    t = np.arange(int(length * fs)) / fs - at; e = np.where(t < 0, 0, np.minimum(1, np.maximum(t, 0) * 1000 / rise_ms) * np.exp(-np.maximum(t, 0) * 1000 / decay_ms)); return level * e * np.sin(2 * np.pi * tone * t + 1.2)

def level(z, fs, a, b): return 10 * math.log10(np.mean(z[0, int(a * fs / 1000):int(b * fs / 1000)] ** 2) + 1e-15)

bad = 0
def say(ok, text):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", text)

if __name__ == "__main__":
    RATES = (44100, 48000, 96000); fs = 44100; t = np.arange(3 * fs) / fs
    for sp in (0, 0.5, 1):
        r = {f0: gains(0.5 * np.sin(2 * np.pi * f0 * t)[None], fs, 12, 12, sp, True) for f0 in (30, 40, 55, 110, 440, 5000)}; late = slice(2 * fs, -100)
        say(all(np.all(g[late] == 0) for g, _ in r.values()), f"speed {sp}: steady tones of 30 Hz to 5 kHz are left alone, gain exactly 0 dB; largest ratio {max(v[late].max() for _, v in r.values()):.2f} dB (the dead zone is {DEAD})")
    noise = np.random.default_rng(2).normal(0, .1, 3 * fs)
    for sp in (0, 0.5, 1):
        g = gains(noise[None], fs, 12, 12, sp)[fs:]; say(np.abs(g).max() < 0.1, f"speed {sp}: steady white noise: gain at most {np.abs(g).max():.3f} dB")
    for tone, dec in ((60, 120), (200, 60), (3000, 30), (8000, 10)):
        x = burst(fs, tone, dec)[None]; b = 100
        y = {k: shape(x, fs, *k) for k in ((12, 0), (-12, 0), (0, 12), (0, -12))}; d = lambda k, p, q: level(y[k], fs, b + p, b + q) - level(x, fs, b + p, b + q)
        say(d((12, 0), 0, 10) > 11 and d((-12, 0), 0, 10) < -11 and all(abs(d((v, 0), 60, 200)) < 0.1 for v in (12, -12)), f"{tone} Hz, decay {dec} ms: attack +12 / -12 changes 0-1 ms by {d((12, 0), 0, 1):+.1f} / {d((-12, 0), 0, 1):+.1f} dB, 0-10 ms by {d((12, 0), 0, 10):+.1f} / {d((-12, 0), 0, 10):+.1f}, 60-200 ms by {d((12, 0), 60, 200):+.2f} / {d((-12, 0), 60, 200):+.2f}")
        say(d((0, 12), 60, 200) > 6 and d((0, -12), 60, 200) < -6 and all(abs(d((0, v), 0, 10)) < 0.1 for v in (12, -12)), f"{tone} Hz, decay {dec} ms: sustain +12 / -12 changes 0-10 ms by {d((0, 12), 0, 10):+.2f} / {d((0, -12), 0, 10):+.2f} dB, 20-60 ms by {d((0, 12), 20, 60):+.1f} / {d((0, -12), 20, 60):+.1f}, 60-200 ms by {d((0, 12), 60, 200):+.1f} / {d((0, -12), 60, 200):+.1f}")
    one = burst(fs, 200, 40, at=0, length=0.088); hits = np.concatenate([one] * 12)[None]; i = 8 * len(one) * 1000 / fs
    y = shape(hits, fs, 12, 0); v = level(y, fs, i, i + 5) - level(hits, fs, i, i + 5); say(v > 9, f"the ninth of twelve hits 88 ms apart (sixteenths at 170 BPM): attack +12 changes its first 5 ms by {v:+.1f} dB")
    got = []
    for r_ in RATES:
        x = burst(r_, 200, 60)[None]; got.append([level(shape(x, r_, 12, -12), r_, 100 + p, 100 + q) - level(x, r_, 100 + p, 100 + q) for p, q in ((0, 10), (20, 60), (60, 200))])
    say(np.ptp(np.array(got), axis=0).max() < 0.1, f"44.1, 48 and 96 kHz: the same change within {np.ptp(np.array(got), axis=0).max():.3f} dB")
    x = np.array([burst(fs, 200, 60), 0.1 * noise[: int(.8 * fs)]]); g = gains(x, fs, 12, -12)
    say(np.array_equal(shape(x, fs, 12, -12)[1], np.where(g == 0, x[1], x[1] * 10 ** (g / 20))), "both channels have one gain")
    say(np.array_equal(shape(x, fs, 0, 0), x), "attack 0 and sustain 0: every sample as it was")
    loud = np.where((np.arange(3 * fs) // 2000) % 2, 1.0, 1e-4)[None]; g = gains(loud, fs, 12, 12, 1); say(np.abs(g).max() <= 12, f"level jumps of 80 dB: gain at most {np.abs(g).max():.3f} dB"); say(np.abs(np.diff(g)).max() < 0.6, f"the gain never moves by more than {np.abs(np.diff(g)).max():.2f} dB between two frames")
    quiet = 0.0005 * noise[None] / np.abs(noise).max(); say(np.all(gains(quiet, fs, 12, 12) == 0), "a sound that stays under the floor (-60 dBFS) is left alone")
    x = np.r_[burst(fs, 200, 20), np.zeros(4 * fs)][None]; g = gains(x, fs, 12, 12); say(g[-1] == 0 and np.all(shape(x, fs, 12, 12)[0, int(.8 * fs):] == 0), f"silence stays silence; the gain is 0 again {(np.flatnonzero(g)[-1] - .1 * fs) / fs:.2f} s after the hit")
    print(f"{bad} FAIL"); sys.exit(bad > 0)

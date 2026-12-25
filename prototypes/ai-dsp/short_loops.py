"""SV-BETA-007 (D-57, 22 December 2026): material for a tempo method that can answer on loops shorter than 2 s.

Two sets, generated, deterministic, sharing no drum pattern, kit, tempo or seed:
  dev12    development material: may be used freely while the method is written;
  fresh12  the untouched set (rule 13): committed and hashed BEFORE any method code, run ONCE on a frozen method.
           run_short_loops.py refuses to run a method on it until a freeze file exists, and refuses a second run.

What a record expects:
  loop      the written tempo of a drum loop trimmed to whole bars (1, 2, 4, 8 or 16);
  excerpt   a loop NOT cut to whole bars: its written tempo, or undetermined; its length says nothing;
  none      not a loop: one-shots, noises, irregular hits, some exactly as long as a bar at a common tempo. No tempo.

Generated drums (this repository's designs; no recording copied): never real-world accuracy.
Usage: python3 -I short_loops.py manifest          writes short_loops_manifest.json (hashes only; runs no method)
"""
from __future__ import annotations

import hashlib
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from svproto import signals as S   # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
MANIFEST = os.path.join(HERE, "short_loops_manifest.json")

# name: (kick steps, snare steps, ghost snares, hats, swing in 16ths) per 16-step bar; a pair alternates bar A, bar B
DEV_PATTERNS = {
    "dv_break1": (((0, 2, 10), (4, 12), (7, 9), tuple(range(0, 16, 2)), 0.0), ((0, 3, 10), (4, 12), (14,), tuple(range(0, 16, 2)), 0.0)),
    "dv_break2": (((0, 6, 10), (4, 13), (15,), tuple(range(0, 16, 2)), 0.05), ((0, 10, 11), (4, 12), (7,), tuple(range(0, 16, 2)), 0.05)),
    "dv_step": (((0, 10), (4, 12), (), tuple(range(0, 16, 2)), 0.0),) * 2,
    "dv_house": (((0, 4, 8, 12), (4, 12), (), (2, 6, 10, 14), 0.0),) * 2,
    "dv_2step": (((0, 10), (4, 12), (7,), (2, 5, 7, 10, 13, 15), 0.22), ((0, 7, 10), (4, 12), (), (2, 6, 9, 14), 0.22)),
    "dv_half": (((0, 6), (8,), (), tuple(range(0, 16, 2)), 0.0), ((0, 3, 10), (8,), (14,), tuple(range(0, 16, 2)), 0.0)),
    "dv_hop": (((0, 7, 10), (4, 12), (), tuple(range(0, 16, 2)), 0.12), ((0, 2, 9), (4, 12), (15,), tuple(range(0, 16, 2)), 0.12)),
}
FRESH_PATTERNS = {
    "fr_break1": (((0, 10, 13), (4, 12), (6, 9), tuple(range(0, 16, 2)), 0.0), ((0, 2, 11), (4, 12), (7, 15), tuple(range(0, 16, 2)), 0.0)),
    "fr_break2": (((0, 3, 8, 10), (4, 12), (7, 14), tuple(range(16)), 0.0), ((0, 6, 11), (4, 12), (9, 15), tuple(range(16)), 0.0)),
    "fr_chop": (((0, 4, 9), (2, 6, 12), (11, 14), tuple(range(0, 16, 2)), 0.04), ((0, 5, 10), (4, 8, 13), (15,), tuple(range(0, 16, 2)), 0.04)),
    "fr_step": (((0, 9), (4, 12), (), tuple(range(0, 16, 2)), 0.0), ((0, 10, 14), (4, 12), (), tuple(range(0, 16, 2)), 0.0)),
    "fr_house": (((0, 4, 8, 12), (4, 12), (), (2, 3, 6, 10, 11, 14), 0.0),) * 2,
    "fr_techno": (((0, 4, 8, 12), (), (), (2, 6, 10, 14), 0.0),) * 2,
    "fr_2step": (((0, 11), (4, 12), (9,), (2, 6, 7, 10, 14, 15), 0.28), ((0, 6, 10), (4, 12), (15,), (2, 5, 9, 14), 0.28)),
    "fr_half": (((0, 10), (8,), (6,), tuple(range(0, 16, 2)), 0.0), ((0, 5), (8,), (15,), tuple(range(0, 16, 2)), 0.0)),
    "fr_halfsparse": (((0,), (8,), (), (4, 12), 0.0),) * 2,
    "fr_hop": (((0, 5, 10), (4, 12), (), tuple(range(0, 16, 2)), 0.16), ((0, 8, 11), (4, 12), (7,), tuple(range(0, 16, 2)), 0.16)),
}
DEV_KITS = ({"kick": (165.0, 50.0, 0.18), "snare": (195.0, 0.06), "hat": 0.015, "bass": None, "hum": 0.0},
            {"kick": (120.0, 45.0, 0.30), "snare": (170.0, 0.10), "hat": 0.030, "bass": 43.65, "hum": 2.0},
            {"kick": (200.0, 60.0, 0.12), "snare": (240.0, 0.04), "hat": 0.010, "bass": None, "hum": 4.0})
FRESH_KITS = ({"kick": (150.0, 47.0, 0.22), "snare": (182.0, 0.075), "hat": 0.020, "bass": None, "hum": 1.0},
              {"kick": (185.0, 56.0, 0.14), "snare": (221.0, 0.050), "hat": 0.012, "bass": 48.99, "hum": 3.0},
              {"kick": (110.0, 41.0, 0.34), "snare": (158.0, 0.120), "hat": 0.036, "bass": None, "hum": 5.0})
# (genre, pattern, written tempo). "half" patterns are written at the producer's tempo; the backbeat falls at half of it.
DEV_ROWS = (("jungle", "dv_break1", 161.0), ("jungle", "dv_break2", 165.0), ("jungle", "dv_break1", 171.0), ("dnb", "dv_step", 175.0),
            ("dnb", "dv_break2", 176.0), ("dnb-fast", "dv_step", 182.0), ("garage", "dv_2step", 131.0), ("garage", "dv_house", 135.0),
            ("house", "dv_house", 124.0), ("techno", "dv_house", 141.0), ("halftime-dnb", "dv_half", 171.0), ("dubstep", "dv_half", 141.0),
            ("hiphop", "dv_hop", 91.0), ("hiphop-slow", "dv_hop", 83.0))
FRESH_ROWS = (("jungle", "fr_break1", 160.0), ("jungle", "fr_break2", 166.0), ("jungle", "fr_break1", 172.0), ("jungle-chopped", "fr_chop", 168.0),
              ("dnb", "fr_step", 174.0), ("dnb", "fr_break2", 173.0), ("dnb-fast", "fr_step", 180.0), ("garage", "fr_2step", 130.0),
              ("garage", "fr_2step", 133.0), ("speed-garage", "fr_house", 138.0), ("house", "fr_house", 125.0), ("techno", "fr_techno", 134.0),
              ("techno", "fr_techno", 146.0), ("halftime-dnb", "fr_half", 172.0), ("dubstep", "fr_half", 140.0), ("halftime-sparse", "fr_halfsparse", 170.0),
              ("breaks", "fr_break1", 128.0), ("hiphop", "fr_hop", 93.0), ("hiphop-slow", "fr_hop", 85.0))


def loop(patterns, name, bpm, bars, kit, sr, seed):
    step = 15.0 / bpm
    n = int(round(bars * 16 * step * sr))
    out = np.zeros(n + 2 * sr)
    rng = np.random.default_rng(seed)
    k, sn, h = kit["kick"], kit["snare"], kit["hat"]
    v = {"kick": S.kick(sr, f_start=k[0], f_end=k[1], decay=k[2], seed=seed + 1), "snare": S.snare(sr, tone_hz=sn[0], noise_decay=sn[1], seed=seed + 2),
         "hat": S.hat(sr, decay=h, seed=seed + 3)}
    for bar in range(bars):
        kicks, snares, ghosts, hats, swing = patterns[name][bar % 2]
        for voice, steps, gain in (("kick", kicks, 1.0), ("snare", snares, 0.85), ("snare", ghosts, 0.18), ("hat", hats, 0.3)):
            for s in steps:
                t = (bar * 16 + s + (swing if s % 2 else 0.0)) * step + (rng.normal(0.0, kit["hum"] / 1000.0) if kit["hum"] else 0.0)
                i = max(0, int(round(t * sr)))
                g = gain * (1.0 if voice != "hat" or s % 4 == 0 else 0.65)
                out[i:i + len(v[voice])] += g * v[voice][: len(out) - i]
    if kit["bass"]:
        t = np.arange(n) / sr
        out[:n] += 0.22 * np.sin(2 * np.pi * kit["bass"] * t)
    return S.normalise(out[:n], 0.9)


def none_items(fresh: bool, sr: int, seed: int):
    """Not loops. Lengths: arbitrary ones, and exact bars at 170-odd, 140 and 126 BPM."""
    rng = np.random.default_rng(seed)
    lengths = (1.3793, 1.7143, 1.9048, 1.53) if fresh else (1.4035, 1.7021, 1.9355, 1.61)
    for li, d in enumerate(lengths):
        n = int(round(d * sr))
        t = np.arange(n) / sr
        nz = lambda: rng.standard_normal(n)                                              # noqa: E731
        def put(times, gains, make):
            x = np.zeros(n + sr)
            for a, g in zip(times, gains):
                i = int(a * sr); w = make(); x[i:i + len(w)] += g * w[: len(x) - i]
            return x[:n]
        sn = lambda: S.snare(sr, seed=int(rng.integers(1 << 30)))                        # noqa: E731
        kk = lambda: S.kick(sr, seed=int(rng.integers(1 << 30)))                         # noqa: E731
        yield f"kick-{li}", put([0.0], [1.0], kk) + 1e-4 * nz()
        yield f"snare-long-tail-{li}", put([0.0], [1.0], sn) + 0.3 * nz() * np.exp(-t / 0.35)
        yield f"crash-{li}", nz() * np.exp(-t / (0.7 if fresh else 0.5))
        yield f"riser-{li}", nz() * (t / d) ** 2
        yield f"noise-{li}", 0.4 * nz()
        yield f"flam-{li}", put([0.0, 0.031, 0.068], [0.5, 0.7, 1.0], sn)
        yield f"three-hits-{li}", put([0.0, 0.31 * d, 0.7 * d], [1.0, 0.8, 0.9], sn)
        yield f"crackle-{li}", np.where(rng.random(n) < 12.0 / sr, rng.uniform(-1, 1, n), 0.0) + 0.002 * nz()
        k = 9 if fresh else 7
        for j in range(2):
            yield f"random-hits-{li}{j}", put(np.sort(rng.uniform(0, d - 0.06, k)), rng.uniform(0.4, 1.0, k), sn if j else kk)
        g = np.cumsum((0.22 if fresh else 0.26) * 0.82 ** np.arange(9)); g = np.concatenate([[0.0], g[g < d - 0.05]])
        yield f"bouncing-{li}", put(g, np.linspace(1.0, 0.3, len(g)), kk)
        yield f"tone-tremolo-{li}", np.sin(2 * np.pi * 110.0 * t) * (0.6 + 0.4 * np.sin(2 * np.pi * (5.3 if fresh else 6.1) * t))
        yield f"tone-{li}", S.normalise(np.sin(2 * np.pi * (98.0 if fresh else 131.0) * t) * np.exp(-t / 0.8))


def stimuli(which: str):
    """(id, kind, group, bars, written tempo or None, sample rate, samples)."""
    fresh = which == "fresh12"
    if which not in ("dev12", "fresh12"):
        raise ValueError(which)
    pats, kits, rows, seed = (FRESH_PATTERNS, FRESH_KITS, FRESH_ROWS, 120000) if fresh else (DEV_PATTERNS, DEV_KITS, DEV_ROWS, 910000)
    tag = "F12" if fresh else "D12"
    for genre, pat, bpm in rows:
        for bars in (1, 2, 4, 8, 16):
            for ki, kit in enumerate(kits if bars <= 2 else kits[:1]):
                seed += 10
                sr = 48000 if (seed // 10) % 2 else 44100
                yield f"{tag}-LOOP-{genre}-{pat}-{bpm:g}-{bars}bar-kit{ki}", "loop", genre, bars, bpm, sr, loop(pats, pat, bpm, bars, kit, sr, seed)
    for genre, pat, bpm in rows:
        for d, off in ((1.45, 0.137), (1.83, 0.412)) if fresh else ((1.51, 0.221), (1.77, 0.333)):
            seed += 10
            x = loop(pats, pat, bpm, 4, kits[0], 44100, seed)
            bar = 240.0 / bpm
            if min(abs(d / (bar / 4) - k) for k in range(1, 12)) < 0.06:      # by chance a whole number of beats: not an excerpt
                continue
            i = int(off * 44100)
            yield f"{tag}-EXCERPT-{genre}-{bpm:g}-{d:g}s", "excerpt", genre, 0, bpm, 44100, x[i:i + int(d * 44100)]
    for sr in (44100, 48000):
        for name, x in none_items(fresh, sr, seed + sr):
            yield f"{tag}-NONE-{name}-{sr}", "none", name.rsplit("-", 1)[0], 0, None, sr, S.normalise(np.asarray(x, dtype=float), 0.9)


def fingerprint(which: str) -> dict:
    h, n, kinds = hashlib.sha256(), 0, {}
    for sid, kind, _, bars, bpm, sr, x in stimuli(which):
        # rounded to 24-bit integers: the last bits of sin and exp differ between math libraries
        h.update(f"{sid}|{kind}|{bars}|{bpm}|{sr}|{len(x)}|".encode())
        h.update(np.round(np.asarray(x) * (1 << 23)).astype("<i4").tobytes())
        n += 1
        k = f"{kind}{'-' + str(bars) + 'bar' if kind == 'loop' else ''}"
        kinds[k] = kinds.get(k, 0) + 1
    return {"sha256": h.hexdigest(), "records": n, "kinds": kinds}


if __name__ == "__main__":
    if sys.argv[1:] != ["manifest"]:
        sys.exit(__doc__)
    m = {w: fingerprint(w) for w in ("dev12", "fresh12")}
    m["note"] = "Hashes of the generated material only. No method was run to make this file."
    json.dump(m, open(MANIFEST, "w"), indent=1)
    print(json.dumps(m, indent=1))

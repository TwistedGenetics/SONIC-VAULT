#!/usr/bin/env python3
"""What the 15 ms fade of tg.slicefit/2 (never more than half a slice) takes from attacks and tails (Review 11, section 4). A measurement, no gate. Development sounds only.
  attenuation.py TOOL WORK_DIR"""
import subprocess
import sys
from pathlib import Path

import numpy as np

import judge      # the one beside this file; it adds ../onset2 to the path, which has a judge.py of its own


def db(a, b): return 10 * np.log10(((a * a).sum() + 1e-12) / ((b * b).sum() + 1e-12))


def render(tool, work, version, tail, ratio, rate, x, starts):
    x = np.atleast_2d(x)
    x.astype("<f8").tofile(work / "a.f64")
    (work / "a.txt").write_text(f"{version} {tail} {ratio!r} {rate} {len(x)} {x.shape[1]} {work}/a.f64 {work}/b.f64 {','.join(map(str, starts))}\n")
    subprocess.run([tool, "render", str(work / "a.txt")], check=True, stdout=subprocess.DEVNULL)
    return np.fromfile(work / "b.f64").reshape(len(x), -1)


def main():
    tool, work = sys.argv[1], Path(sys.argv[2])
    work.mkdir(parents=True, exist_ok=True)
    rate = 48000
    print("1. One slice of each length, 48 kHz, ratio 1.25. Loss in dB of the slice's own frames against the source: first 10 ms (attack), the whole slice, its last 30 ms (or all of it if shorter).\n")
    print(f"{'slice':>8} {'fade':>8} {'untouched':>10} | {'tail':6} | {'steady noise':^22} | {'hit, falls 20 dB in 50 ms':^26} | {'hit, falls 20 dB in 400 ms':^26}")
    rng = np.random.default_rng(1)
    for ms in (2, 4, 8, 10, 15, 20, 25, 30, 40, 59, 60, 90, 120, 250):
        m = rate * ms // 1000
        for version, tail in ((2, "gap"), (2, "repeat"), (1, "gap")):
            X = 720 if version == 2 else 144
            cells = []
            for fall in (None, 0.050, 0.400):
                t = np.arange(m) / rate
                noise = rng.standard_normal((40, m)) * (1 if fall is None else 10 ** (-t / fall))
                got = [[], [], []]
                for v in noise:
                    y = render(tool, work, version, tail, 1.25, rate, np.concatenate([v, v]), [0, m])[0][:m]
                    for g, (a, b) in zip(got, ((0, 480), (0, m), (max(0, m - 1440), m))): g.append(db(v[a:b], y[a:b]))
                cells.append(" ".join(f"{np.median(g):7.2f}" for g in got))
            f = min(X, m // 2)
            print(f"{ms:>5} ms {1000 * f / rate:>5.1f} ms {1000 * (m - f) / rate:>7.1f} ms | /{version} {tail:6} | {cells[0]} | {cells[1]} | {cells[2]}")
    print("\n2. Development breaks, slices at the hits, by the length of the slice. Loss in dB: median / 95th percentile / worst.\n")
    sets = {"natural " + n: b for n, b in judge.load_natural(960000, 960100, "development")}
    sets.update({"stress " + n: b for n, b in judge.load_stress(tool, work, "910000", "920000", "0.0")})
    for version, tail in ((2, "gap"), (2, "repeat"), (1, "gap")):
        for name, breaks in sets.items():
            for ratio in (1.1, 1.25, 2.0, 0.8, 0.5):
                found = {}
                for b in breaks:
                    y = render(tool, work, version, tail, ratio, b["rate"], b["x"], [0] + [h for h in b["hits"] if h > 0])
                    r = b["rate"]
                    for a, e in zip(b["hits"], b["hits"][1:] + [b["x"].shape[1]]):
                        o, oe, m = round(a * ratio), round(e * ratio), e - a
                        n = min(m, oe - o, r // 100)
                        whole, w = b["x"][:, a:e], y[:, o:o + min(m, oe - o)]
                        k = 1000 * m / r
                        found.setdefault("under 40 ms" if k < 40 else "40 to 80 ms" if k < 80 else "80 to 160 ms" if k < 160 else "over 160 ms", []).append(
                            (db(whole[:, :n], w[:, :n]), db(whole, w) if ratio > 1 else np.nan, db(whole[:, -r * 30 // 1000:], w[:, -r * 30 // 1000:]) if ratio > 1 else np.nan))
                for length in ("under 40 ms", "40 to 80 ms", "80 to 160 ms", "over 160 ms"):
                    if length not in found: continue
                    v = np.array(found[length])
                    show = lambda c: "cut on purpose" if np.isnan(c).any() else f"{np.median(c):.2f} / {np.percentile(c, 95):.2f} / {c.max():.2f}"
                    print(f"/{version} {tail:6} {name:17} x{ratio:<4} {length:12} {len(v):4} slices | first 10 ms {show(v[:, 0])} | whole {show(v[:, 1])} | last 30 ms {show(v[:, 2])}")


if __name__ == "__main__": main()

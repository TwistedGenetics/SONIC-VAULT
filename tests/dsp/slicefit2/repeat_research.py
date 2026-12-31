#!/usr/bin/env python3
"""Research on the repeated tail of tg.slicefit/2 (Review 12, ruling 3): why onsets are heard near its first turn, and why it fails at large ratios. DEVELOPMENT sounds only, no gate, no verdict, no
held-out sound. `repeat` stays refused as a recipe value. Everything is rendered here, in Python, from SLICEFIT2-SPEC.md, so that one thing at a time can be changed; `as specified` is compared with the product first.
  repeat_research.py TOOL EVENTS WORK_DIR"""
import subprocess
import sys
from pathlib import Path

import numpy as np

import judge
from attenuation import render
from baseline import NEAR, Slots, left_over
from onset2 import EDGES, WINDOW, detect

VARIANTS = {
    "as specified": {},
    "turns keep the power, not the sum": {"power": True},
    "first leg forwards, not backwards": {"first": "forward"},
    "no fall in level": {"fall": 0.0},
    "falls 0.8 dB a millisecond": {"fall": 0.8},
    "first leg starts 3 dB lower": {"start": -3.0},
    "first leg starts 6 dB lower": {"start": -6.0},
    "turns of 22 ms": {"turn": 1.5},
    "the last slice of the sound: a gap": {"last": False},
}


def w(u): return np.sin(np.pi / 2 * np.clip(u, 0, 1)) ** 2


def fit(x, g, rate, *, power=False, first="backward", fall=0.4, start=0.0, turn=1.0, last=True):
    """The whole output; g: the slots of tail repeat. Only turned slots differ between variants. `start`: the level of the legs against the slice."""
    y = np.zeros((len(x), g.o[-1]))
    for i in range(len(g.m)):
        m, d, a, o = g.m[i], g.d[i], g.s[i], g.o[i]
        n, src = min(m, d), x[:, a:a + m]
        v = np.zeros((len(x), d))
        v[:, :n] = src[:, :n]
        T, X = g.T[i], int(g.X * turn)
        if g.turned[i] and T >= 2 * X and d - m >= g.X and (last or i + 1 < len(g.m)):
            H = m - X
            shape = (lambda c: np.sqrt(c)) if power else (lambda c: c)
            up = w((np.arange(X) + 1) / (X + 1))
            v[:, H:m] *= shape(1 - up)
            back = first == "backward"
            for q, at in enumerate(range(H, d, T - X)):
                t = np.arange(min(T, d - at))
                gain = np.ones(T)
                gain[:X] = shape(up)
                gain[T - X:] = shape(1 - up)
                read = m - 1 - t if (q % 2 == 0) == back else m - T + t
                v[:, at:at + len(t)] += src[:, read] * gain[t] * 10 ** (start / 20)
            v[:, H:] *= 10 ** (-fall * 1000 / 20 * np.arange(d - H) / rate)
            f, end = g.X, d
        else: f, end = (0 if d == m else (min(g.X, m // 2) if d > m else min(round(rate * 3 / 1000), d // 2))), n
        if f: v[:, end - f:end] *= w(np.arange(f)[::-1] / f)
        y[:, o:o + d] = v
    return y


def energies(x, rate, at):
    """ln energy in the instrument's 14 bands, in the 10 ms after frame `at`."""
    n = int(round(WINDOW * rate)); size = int(2 ** np.ceil(np.log2(2 * n))); win = np.hanning(n + 2)[1:-1]
    seg = np.zeros(n); part = x[max(0, at):at + n]; seg[:len(part)] = part
    p = np.abs(np.fft.rfft(seg * win, size)) ** 2 * 2 / size / (win @ win); f = np.fft.rfftfreq(size, 1 / rate)
    return np.log(np.array([p[(f >= a) & (f < b)].sum() for a, b in zip(EDGES[:-1], EDGES[1:])]) + 1e-9)


def main():
    tool, events, work = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    work.mkdir(parents=True, exist_ok=True)
    sets = {"natural": list(judge.load_natural(960000, 960100, "development"))[0][1], "stress": list(judge.load_stress(tool, work, "910000", "920000", "0.0"))[0][1]}
    cuts = [[int(v.split(":")[0]) for v in line.split(",")] for line in subprocess.run([events, "910000", "0.0"], check=True, capture_output=True, text=True).stdout.splitlines()]
    worst = 0.0
    for b in sets["natural"][:4]:
        s = [0] + [h for h in b["hits"] if h > 0]
        g = Slots(s, b["x"].shape[1], 1.5, b["rate"], "repeat", 2)
        worst = max(worst, np.abs(fit(b["x"], g, b["rate"]) - render(tool, work, 2, "repeat", 1.5, b["rate"], b["x"], s)).max())
    print(f"'as specified' against the product: at most {worst:.1e}\n")
    if worst > 1e-12: raise SystemExit("ERROR: this file is not the method")
    for name, breaks in sets.items():
        for b in breaks: b["base"] = [t * b["rate"] for t in left_over(b["hits"], detect(b["x"].mean(0), b["rate"]), b["rate"])[1]]
        for ratio in (1.25, 1.5, 2.0):
            print(f"{name}, dense, x{ratio}: onsets that the tail has and `gap` has not")
            gaps = []
            for b in breaks:
                b["starts"] = [0] + [h for h in b["hits"] if h > 0]
                y = render(tool, work, 2, "gap", ratio, b["rate"], b["x"], b["starts"])
                gaps.append(left_over([round(h * ratio) for h in b["hits"]], detect(y.mean(0), b["rate"]), b["rate"])[1])
            for label, change in VARIANTS.items():
                near = {1: 0, 2: 0, 3: 0, 0: 0}
                rows, tails, with_event, hits_with, hits_without, in_last = [], 0, 0, 0, 0, 0
                for i, b in enumerate(breaks):
                    rate, g = b["rate"], Slots(b["starts"], b["x"].shape[1], ratio, b["rate"], "repeat", 2)
                    y = fit(b["x"], g, rate, **change).mean(0)
                    extra = left_over([round(h * ratio) for h in b["hits"]], detect(y, rate), rate)[1]
                    only = [u for u in extra if not any(abs(u - v) <= NEAR + 1e-9 for v in gaps[i])]
                    source = b["base"] + (cuts[i] if name == "stress" else [])
                    # does the part of the slice that the tail reads again hold an event of the unprocessed break?
                    holds = [any(g.m[k] - g.T[k] <= t - g.s[k] < g.m[k] for t in source) for k in range(len(g.m))]
                    at = {}
                    for u in only: at.setdefault(g.slot(u * rate), []).append(u)
                    in_last += len(at.get(len(g.m) - 1, []))
                    for k in range(len(g.m)):
                        if not g.turned[k]: continue
                        tails += 1; with_event += holds[k]
                        if holds[k]: hits_with += len(at.get(k, []))
                        else: hits_without += len(at.get(k, []))
                    for k, us in at.items():
                        for u in us:
                            turns = g.turns(k)
                            q = min(range(len(turns)), key=lambda j: abs(u * rate - turns[j])) if turns else 0
                            near[min(3, q + 1) if turns and abs(u * rate - turns[q]) <= NEAR * rate + 1 else 0] += 1
                            if label == "as specified" and not holds[k] and turns and q == 0 and abs(u * rate - turns[0]) <= NEAR * rate + 1:
                                n, c = int(WINDOW * rate), int(u * rate)
                                H = g.o[k] + g.m[k] - g.X
                                before, after, slice_ = energies(y, rate, c - n), energies(y, rate, c), energies(y, rate, H - n)
                                z = (after - before) * np.sqrt(np.maximum(1, np.diff(EDGES) * WINDOW)) / 2
                                band = z > 1.5
                                if band.any(): rows.append(((c - H) / rate * 1000, EDGES[:-1][band].min(), band.sum(), 4.34 * np.mean((before - slice_)[band]), 4.34 * np.mean((after - slice_)[band])))
                total = sum(near.values())
                print(f"  {label:36} {total:4}: near the 1st turn {near[1]}, 2nd {near[2]}, later {near[3]}, none {near[0]} | in the last slice of a break {in_last} | {tails} tails, {with_event} read an event of the break again: {hits_with} onsets there ({hits_with / max(1, with_event):.2f} a tail), "
                      f"{hits_without} in the other {tails - with_event} ({hits_without / max(1, tails - with_event):.2f} a tail)")
                if rows:
                    r = np.array(rows)
                    print(f"      first turn, no event read again, {len(r)} onsets: median {np.median(r[:, 0]):.0f} ms after the turn begins, lowest band {np.median(r[:, 1]):.0f} Hz, {np.median(r[:, 2]):.0f} of 14 bands rise; in those bands, against the slice's own last 10 ms: "
                          f"before the onset {np.median(r[:, 3]):+.1f} dB, after it {np.median(r[:, 4]):+.1f} dB; it first fell under the slice by 3 dB or more in {(r[:, 3] <= -3).sum()}, ended above it by 3 dB or more in {(r[:, 4] >= 3).sum()}")
            print()


if __name__ == "__main__": main()

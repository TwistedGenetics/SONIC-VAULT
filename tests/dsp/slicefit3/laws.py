#!/usr/bin/env python3
"""What tg.slicefit/3 must do on any sound and any markers: G1, G2, G3, G5, G7, G8, G10 and the noise part of G6 (RULES.md). The limits are worked out here from the specification, not taken from slicefit3.py.
  laws.py TOOL WORK_DIR [SEED]       TOOL: tests/dsp/slicefit2/build.sh, for /2
Exit code 0 when every gate holds, 1 when not."""
import sys
from fractions import Fraction
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "slicefit2"))
import slicefit3
import slicefit3_reference as reference
from attenuation import db, render as render2
from slicefit_reference import lcg

RATES = (8000, 11025, 22050, 44100, 48000, 88200, 96000, 192000)
near = lambda v, to: float(np.nextafter(v, to))
ENDS = (0.5, near(0.5, 1), 0.8, near(1.0, 0), 1.0, near(1.0, 2), 1.0001, 1.02, 1.1, 1.25, near(2.0, 0), 2.0)


def rhe(rate, t): return reference.rhe(Fraction(rate * t, 1000))


def sound(kind, frames, rate, channels, rng):
    t = np.arange(frames) / rate
    rows = []
    for _ in range(channels):
        v = np.sin(2 * np.pi * (rng.random() + (20 + 200 * rng.random()) * t))
        rows.append({0: np.ones(frames), 1: v, 2: np.where(np.arange(frames) & 1, -1.0, 1.0), 3: rng.uniform(-0.9, 0.9, frames), 4: np.where(v >= 0, 1.0, -1.0)}[kind])
    return np.array(rows)


def same(a, b): return a.shape == b.shape and np.array_equal(a, b) and np.array_equal(np.signbit(a), np.signbit(b))


class Seen:
    def __init__(self): self.ok, self.bad, self.refused, self.accepted, self.used, self.louder, self.steps = {k: 0 for k in "G1 G2 G3 G5 G7 G8 same_as_2".split()}, {k: 0 for k in "G1 G2 G3 G5 G7 G8 same_as_2".split()}, 0, 0, 0.0, 0.0, 0

    def say(self, gate, holds):
        if holds: self.ok[gate] += 1
        else: self.bad[gate] += 1


def look(seen, x, starts, ratio, rate, tool=None, work=None):
    frames = x.shape[1]
    s, o = starts + [frames], [reference.place(v, ratio) for v in starts + [frames]]
    short = []
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        if ratio == 1 or m == d: continue
        f = min(rhe(rate, 15), max(1, m // 3)) if d > m else min(rhe(rate, 3), d // 2)
        if (d > m and Fraction(m, rate) < Fraction(25, 1000)) or min(m, d) - f < rhe(rate, 10): short.append(i + 1)
    seen.say("G7", slicefit3.refused(starts, frames, ratio, rate) == short)
    if short: seen.refused += 1; return
    seen.accepted += 1
    before = x.copy()
    y = slicefit3.render(x, starts, ratio, rate)
    if not np.array_equal(before, x): raise SystemExit("ERROR: the source was changed")
    if ratio == 1: seen.say("G8", same(x, y)); return
    if ratio < 1 and tool: seen.say("same_as_2", np.abs(y - render2(tool, work, 2, "gap", ratio, rate, x, starts)).max() < 1e-12)      # the product's cosine differs in the last binary digit
    if y.shape[1] != o[-1]: raise SystemExit("ERROR: the length is not the specification's")
    pad = np.concatenate([np.zeros((len(x), 1)), x], 1)               # pad[:, k + 1] = x[:, k]
    step = lambda k: np.abs(pad[:, k + 1] - pad[:, k])                 # |x[k] - x[k-1]|
    most = lambda k: np.maximum(np.abs(pad[:, k + 1]), np.abs(pad[:, k]))
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        n = min(m, d)
        f = 0 if m == d else min(rhe(rate, 15), max(1, m // 3)) if d > m else min(rhe(rate, 3), d // 2)
        q = min(rhe(rate, 5), f) if d > m and i + 1 < len(starts) else 0
        slot, src = y[:, o[i]:o[i + 1]], x[:, s[i]:s[i + 1]]
        P = rhe(rate, 10)
        seen.say("G5", same(slot[:, :min(P, n)], src[:, :min(P, n)]) and np.array_equal(slot[:, :n - f], src[:, :n - f]) and d - q >= n - f)
        if f: seen.say("G2", not slot[:, max(n - 1, 0):d - q].any() and not np.signbit(slot[:, n - 1:d - q]).any() if d > m else not slot[:, n - 1].any())
        if i: seen.say("G3", same(slot[:, :1], src[:, :1]))
        # G1: every step from the first faded frame to the marker behind it. What may move there: the fade (its own length), the run-up (its own length), or both added
        if not f: continue
        k = np.arange(max(1, n - f), d)
        limit = np.full((len(x), len(k)), 1e-15)
        a = k < n
        limit[:, a] += step(s[i] + k[a]) + np.pi / (2 * f) * most(s[i] + k[a])
        b = k >= d - q
        at = s[i + 1] - d + k[b]
        if q: limit[:, b] += step(at) + np.pi / (2 * q) * most(at)
        got = np.abs(slot[:, k] - slot[:, k - 1])
        if q:                                                          # and the step onto the marker itself is the source's own
            got = np.concatenate([got, np.abs(y[:, [o[i + 1]]] - y[:, [o[i + 1] - 1]])], 1)
            limit = np.concatenate([limit, step(np.array([s[i + 1]])) + 1e-15], 1)
        seen.used = max(seen.used, float((got / limit).max())); seen.steps += got.size
        seen.say("G1", (got <= limit).all())
        seen.louder = max(seen.louder, float(np.abs(slot).max() / max(1e-30, np.abs(src).max())))


def main() -> int:
    tool, work = sys.argv[1], Path(sys.argv[2])
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 960310
    work.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(seed)
    print(f"tg.slicefit/3, laws on any sound, seed {seed}\n")
    worst = 0.0
    for c in range(60):                                               # two versions written apart
        rate, ratio = int(rng.choice([1000, 8000, 11025, 22050])), float(rng.choice(ENDS)) if c % 2 else float(rng.uniform(0.5, 2))
        frames = int(rate * 0.4)
        starts = [0] + sorted(rng.choice(np.arange(8, frames - 8), 6, replace=False).tolist())
        if min(np.diff(starts + [frames])) < 5: continue
        x = [v / 32768 for v in lcg(frames, 100 + c)]
        o, y = reference.fit(x, starts, ratio, rate)
        if not 0.5 < np.abs(y).max() <= 1: raise SystemExit("ERROR: the reference is silent")
        worst = max(worst, float(np.abs(np.array(y) - slicefit3.render(x, starts, ratio, rate)[0]).max()))
    agree = worst < 1e-12
    print(f"frame-by-frame reference against the fast version: largest difference {worst:.2e} (limit 1e-12) {'PASS' if agree else 'FAIL'}")
    every, border, person = Seen(), Seen(), Seen()
    for rate in RATES:                                                 # rates, the ends of the range, mono and stereo
        t = lambda v: rate * v // 1000
        for ratio in ENDS:
            for kind in range(5):
                for starts in ([0, t(27), t(60), t(150)], [0, t(40), t(52), t(57), t(120)]):
                    two = sound(kind, t(260), rate, 2, rng)
                    look(every, two, starts, ratio, rate, tool if kind == 3 else None, work)
                    if not slicefit3.refused(starts, t(260), ratio, rate): every.say("G5", same(slicefit3.render(two, starts, ratio, rate)[1], slicefit3.render(two[1], starts, ratio, rate)[0]))
        least = (25 * rate + 999) // 1000
        for m in (least - 1, least, least + 1):
            for ratio in (1.1, 1.25, 2.0):
                for starts in ([0, m], [0, 4 * least, 4 * least + m], [0, 9 * least - m]):
                    if bool(slicefit3.refused(starts, 9 * least, ratio, rate)) != (m < least): border.bad["G7"] += 1
                    look(border, sound(3, 9 * least, rate, 1, rng), starts, ratio, rate)
    for c in range(3000):                                              # markers as a person sets them
        rate = int(rng.choice([8000, 11025, 16000])); frames = rate + int(rng.integers(rate))
        starts = [0] + rng.integers(1, frames, int(rng.integers(2, 60 if c % 4 == 0 else 10))).tolist()
        if c % 5 == 1: starts.append(min(frames - 1, starts[-1] + 1 + int(rng.integers(rate // 40))))
        if c % 5 == 2: starts = [v - v % (rate // 8) for v in starts]
        starts = sorted(set(starts))
        if len(starts) < 2 or min(np.diff(starts + [frames])) < 5: continue
        look(person, sound(c % 5, frames, rate, 1 + c % 2, rng), starts, 1.0 if c % 7 == 0 else float(rng.uniform(0.5, 2)), rate)
    gates = {k: True for k in "G1 G2 G3 G5 G7 G8 G10".split()}
    for name, v in (("rates and ends", every), ("the 25 ms border", border), ("a person's markers", person)):
        print(f"{name}: {v.accepted} accepted, {v.refused} refused; G1 uses {v.used:.4f} of its limit in {v.steps} steps; loudest frame of a slot against its slice {v.louder:.6f}; same as /2 at a faster tempo: {v.ok['same_as_2']} of {v.ok['same_as_2'] + v.bad['same_as_2']}")
        print("   broken:", ", ".join(f"{k} {n}" for k, n in v.bad.items()))
        for k in gates:
            if k != "G10": gates[k] &= v.bad[k] == 0
        gates["G1"] &= v.used <= 1
        if v.bad["same_as_2"] or v.louder > 1 + 1e-12: raise SystemExit("ERROR: not the method that is specified")
        if not v.accepted or not v.refused: raise SystemExit("ERROR: a part looked at nothing")
    gates["G10"] = not any(person.bad.values()) and person.accepted > 300 and person.refused > 300
    print("\nsteady noise, the most and the average that a whole slice loses (dB). Gate: 48 kHz, 40 noises a length, as in GAP-FADE-RULES.md; from 25 ms on")
    def loss(rate, m, n):                                              # the slice alone: at x2 the run-up of the next one lies clear of it
        return np.array([db(v, slicefit3.render(np.concatenate([v, v]), [0, m], 2.0, rate)[0][:m]) for v in rng.standard_normal((n, m))])
    lengths, g6 = (25, 30, 40, 59, 60, 90, 120, 250), True
    got = {t: loss(48000, 48 * t, 40) for t in lengths}
    print("   " + ", ".join(f"{t} ms {v.max():.2f} ({v.mean():.2f})" for t, v in got.items()))
    for t, v in got.items(): g6 &= v.max() <= (2.0 if t < 60 else 1.0)
    print("beside it, no gate: every rate, 400 noises a length")
    for rate in RATES:
        row = {t: loss(rate, -(-rate * t // 1000), 400) for t in (25, 30, 45, 60)}
        print(f"   {rate:6}: " + ", ".join(f"{t} ms {v.max():.2f} ({v.mean():.2f}){' OVER in ' + str((v > (2 if t < 60 else 1)).sum()) if v.max() > (2 if t < 60 else 1) else ''}" for t, v in row.items()))
    print()
    for k, v in gates.items(): print(k, "PASS" if v else "FAIL")
    print("G6, noise", "PASS" if g6 else "FAIL")
    return 0 if agree and g6 and all(gates.values()) else 1


if __name__ == "__main__": sys.exit(main())

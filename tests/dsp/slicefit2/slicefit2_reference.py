#!/usr/bin/env python3
"""Independent reference for tg.slicefit/2, written from docs/research/editor/SLICEFIT2-SPEC.md and not from the C++ code. Frame by frame, math.cos and powers of ten.
Writes tests/streams/editor/data/slicefit2_reference.json (compared by test_slicefit2.cpp)."""
import json
import math
import random
import sys
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tests" / "dsp" / "slicefit"))
from slicefit_reference import lcg, place, rhe, w      # number helpers of the /1 reference; none of its rules


def fit(x, starts, ratio, rate, tail):
    n, F, X, fifty = len(x), rhe(Fraction(rate * 3, 1000)), rhe(Fraction(rate * 15, 1000)), rhe(Fraction(rate * 50, 1000))
    s = starts + [n]
    o = [place(v, ratio) for v in s]
    y, tails = [0.0] * o[-1], 0
    for i in range(len(starts)):
        m, d, body = s[i + 1] - s[i], o[i + 1] - o[i], x[s[i]:s[i + 1]]
        T = min(fifty, m // 2)

        def value(k):                                   # slot frame k
            if d == m: return body[k]
            if d < m: return body[k] * (w((d - 1 - k) / f) if d - 1 - k < f else 1)
            if not turns: return 0.0 if k >= m else body[k] * (w((m - 1 - k) / f) if m - 1 - k < f else 1)
            H = m - X
            if k < H: return body[k]
            c = lambda t: w((t + 1) / (X + 1))
            v = body[k] * (1 - c(k - H)) if k < m else 0.0
            for q in range((k - H) // (T - X) + 1):     # every leg that has begun
                t = k - H - q * (T - X)
                if t < T: v += body[m - 1 - t if q % 2 == 0 else m - T + t] * (c(t) if t < X else 1 - c(t - (T - X)) if t >= T - X else 1)
            v *= 10 ** (-20 * (k - H) / rate)
            return v * (w((d - 1 - k) / X) if d - 1 - k < X else 1)

        turns = tail == "repeat" and T >= 2 * X and d - m >= X
        tails += turns
        f = min(F, d // 2) if d < m else min(X, m // 2)
        for k in range(d): y[o[i] + k] = value(k)
    return o, tails, y


def main() -> None:
    rnd, renders = random.Random(20261230), []
    for rate, ratio, tail, n, count in ((8000, 0.8, "gap", 3000, 7), (8000, 1.25, "gap", 3000, 7), (8000, 1.25, "repeat", 9000, 6), (8000, 2.0, "repeat", 7000, 5), (11025, 1.1, "repeat", 24000, 5),
                                        (8000, 0.5, "repeat", 4000, 9), (22050, 1.9, "repeat", 16000, 4), (1000, 1.37, "repeat", 1400, 5), (44100, 1.25, "repeat", 24000, 3), (44100, 1.1, "gap", 9000, 4)):
        starts = sorted({0} | {rnd.randrange(8, n - 8) for _ in range(count - 1)})
        starts = [v for i, v in enumerate(starts) if i == 0 or v - starts[i - 1] > 4]
        seed = rnd.randrange(1, 10**6)
        o, tails, y = fit([v / 32768 for v in lcg(n, seed)], starts, ratio, rate, tail)
        renders.append({"rate": rate, "ratio": repr(ratio), "tail": tail, "frames": n, "seed": seed, "starts": starts, "out": o, "tails": tails, "samples": [[k, repr(y[k])] for k in range(0, len(y), 23)]})
    text = json.dumps({"generator": "tests/dsp/slicefit2/slicefit2_reference.py", "renders": renders}, separators=(",", ":"))
    (ROOT / "tests/streams/editor/data/slicefit2_reference.json").write_text(text + "\n", encoding="utf-8")
    print(len(renders), "renders,", sum(r["tails"] for r in renders), "repeated tails,", len(text), "bytes")


if __name__ == "__main__": main()

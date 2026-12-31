#!/usr/bin/env python3
"""Independent reference for tg.slicefit/3, written from docs/research/editor/SLICEFIT3-SPEC.md, not from slicefit3.py. Frame by frame: for every output frame, what sounds there. math.cos, plain lists.
  slicefit3_reference.py      writes reference.json beside this file, for a later product version"""
import json
import math
import random
import sys
from fractions import Fraction
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "slicefit"))
from slicefit_reference import lcg, place, rhe, w      # number helpers of the /1 reference; none of its rules


def fit(x, starts, ratio, rate):
    n, s = len(x), starts + [len(x)]
    if ratio == 1: return s, list(x)
    o = [place(v, ratio) for v in s]
    three, five, fifteen = (rhe(Fraction(rate * t, 1000)) for t in (3, 5, 15))

    def fade(i):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        return 0 if m == d else min(fifteen, max(1, m // 3)) if d > m else min(three, d // 2)

    y = []
    for i in range(len(starts)):
        m, d, f = s[i + 1] - s[i], o[i + 1] - o[i], fade(i)
        heard, q = min(m, d), min(five, f) if d > m and i + 1 < len(starts) else 0
        for k in range(d):
            v = 0.0
            if k < heard:
                left = heard - 1 - k                       # frames of this slice still to come
                v = x[s[i] + k] if left >= f else 0.0 if left == 0 else x[s[i] + k] * w(left / f)
            j = d - 1 - k                                  # frames until the next marker
            if j < q: v += x[s[i + 1] - 1 - j] * (1 - w(j / q))
            y.append(v)
    return o, y


def main() -> None:
    rnd, renders = random.Random(20261231074), []
    for rate, ratio, n, count in ((8000, 1.25, 6000, 6), (8000, 2.0, 5000, 7), (8000, 0.8, 5000, 6), (11025, 1.1, 9000, 7), (22050, 1.02, 16000, 6), (44100, 1.37, 24000, 6), (48000, 1.25, 24000, 5), (96000, 1.005, 40000, 5), (1000, 1.5, 700, 5)):
        least = (25 * rate + 999) // 1000
        while True:
            starts = [0] + sorted(rnd.randrange(least, n - least) for _ in range(count - 1))
            if all(b - a >= least for a, b in zip(starts, starts[1:])): break
        seed = rnd.randrange(1, 10**6)
        o, y = fit([v / 32768 for v in lcg(n, seed)], starts, ratio, rate)
        renders.append({"rate": rate, "ratio": repr(ratio), "frames": n, "seed": seed, "starts": starts, "out": o, "samples": [[k, repr(y[k])] for k in range(0, len(y), 23)]})
    (HERE / "reference.json").write_text(json.dumps({"generator": "tests/dsp/slicefit3/slicefit3_reference.py", "renders": renders}, separators=(",", ":")) + "\n", encoding="utf-8")
    print(len(renders), "renders")


if __name__ == "__main__": main()

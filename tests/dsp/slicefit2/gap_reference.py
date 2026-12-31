#!/usr/bin/env python3
"""More renders of tg.slicefit/2 with the tail gap from the independent reference (slicefit2_reference.py, unchanged), where no fade reaches into the first 10 ms of a slice: what the
renderer accepts since Review 12. Also, for the older renders of slicefit2_reference.json, which slices the rule of GAP-FADE-RULES.md section 2 refuses, worked out here from that text.
Writes tests/streams/editor/data/slicefit2_gap_reference.json (compared by test_slice_render.cpp)."""
import json
import random
from fractions import Fraction

from slicefit2_reference import ROOT, fit, lcg, rhe


def touched(starts, out, frames, rate):
    """1-based numbers of the slices that the rule refuses."""
    s, bad = starts + [frames], []
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], out[i + 1] - out[i]
        if m == d: continue
        f = min(rhe(Fraction(rate * 15, 1000)), m // 2) if d > m else min(rhe(Fraction(rate * 3, 1000)), d // 2)
        if (d > m and 1000 * m < 25 * rate) or min(m, d) - f < rhe(Fraction(rate * 10, 1000)): bad.append(i + 1)      # 25 ms before a gap: section 6 (Review 13)
    return bad


def main() -> None:
    rnd, renders = random.Random(20261231), []
    for rate, ratio, n, count in ((8000, 1.25, 5000, 6), (8000, 0.8, 5000, 6), (8000, 2.0, 5000, 7), (8000, 0.5, 5000, 5), (11025, 1.1, 9000, 7), (44100, 1.37, 24000, 6), (48000, 0.9, 24000, 5), (96000, 1.02, 30000, 5)):
        short = rate * 27 // 1000                      # over 13 ms also at x0.5
        while True:
            starts = [0] + sorted(rnd.randrange(short, n - short) for _ in range(count - 1))
            if all(b - a >= short for a, b in zip(starts, starts[1:])): break
        seed = rnd.randrange(1, 10**6)
        o, _, y = fit([v / 32768 for v in lcg(n, seed)], starts, ratio, rate, "gap")
        assert not touched(starts, o, n, rate)
        renders.append({"rate": rate, "ratio": repr(ratio), "frames": n, "seed": seed, "starts": starts, "out": o, "samples": [[k, repr(y[k])] for k in range(0, len(y), 23)]})
    old = [{"touched": touched(r["starts"], r["out"], r["frames"], r["rate"])} for r in json.loads((ROOT / "tests/streams/editor/data/slicefit2_reference.json").read_text())["renders"] if r["tail"] == "gap"]
    text = json.dumps({"generator": "tests/dsp/slicefit2/gap_reference.py", "renders": renders, "older": old}, separators=(",", ":"))
    (ROOT / "tests/streams/editor/data/slicefit2_gap_reference.json").write_text(text + "\n", encoding="utf-8")
    print(len(renders), "renders; older ones refused:", old)


if __name__ == "__main__": main()

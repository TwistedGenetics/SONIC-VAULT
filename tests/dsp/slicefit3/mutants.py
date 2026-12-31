#!/usr/bin/env python3
"""Do the laws notice a wrong method? tg.slicefit/3 with one fault each; laws.look must object to every one, and to none of the right method.
  mutants.py"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "slicefit2"))
import laws
import slicefit3
from slicefit3 import fade_of, ms, places, raised, refused, run_up


def broken(kind):
    right = slicefit3.render

    def render(x, starts, ratio, rate):
        y = right(x, starts, ratio, rate)
        if ratio <= 1 and kind != "a slice one frame late": return y
        o, s = places(starts, x.shape[1], ratio), starts + [x.shape[1]]
        for i in range(1, len(starts)):
            m, d = s[i] - s[i - 1], o[i] - o[i - 1]
            q, f, end = run_up(m, d, rate), fade_of(m, d, rate), o[i - 1] + m
            if not q: continue
            if kind == "no run-up, sound from the marker less one frame": y[:, o[i] - q:o[i] - 1] = 0
            if kind == "run-up without a fade": y[:, o[i] - q:o[i]] = x[:, s[i] - q:s[i]]
            if kind == "run-up 5 % too loud": y[:, o[i] - q:o[i]] *= 1.05
            if kind == "the attack is faded too": y[:, o[i]:o[i] + q] *= raised(np.arange(1, q + 1) / q)
            if kind == "a slice one frame late": y[:, o[i] + 1:o[i + 1]] = y[:, o[i]:o[i + 1] - 1].copy()
            if kind == "the gap is not silent" and end < o[i] - q: y[:, end] = 1e-9
            if kind == "the fade stops short": y[:, end - 1] += 0.02
            if kind == "a hard cut instead of the fade": y[:, end - f:end - 1] = x[:, s[i] - f:s[i] - 1]
        return y
    return render


def main() -> int:
    rate, right, missed = 44100, slicefit3.render, 0
    for kind in ("nothing", "no run-up, sound from the marker less one frame", "run-up without a fade", "run-up 5 % too loud", "the attack is faded too", "a slice one frame late", "the gap is not silent", "the fade stops short", "a hard cut instead of the fade"):
        rng, seen = np.random.default_rng(1), laws.Seen()
        slicefit3.render = broken(kind)
        for k in range(5): laws.look(seen, laws.sound(k, 40000, rate, 2, rng), [0, 6000, 15000, 17000, 30000], 1.25, rate)
        slicefit3.render = right
        found = [f"{g} {n}" for g, n in seen.bad.items() if n]
        ok = bool(found) != (kind == "nothing")
        missed += not ok
        print(f"{'ok' if ok else 'MISSED'}  {kind}: {', '.join(found) or 'no objection'}")
    return missed > 0


if __name__ == "__main__": sys.exit(main())

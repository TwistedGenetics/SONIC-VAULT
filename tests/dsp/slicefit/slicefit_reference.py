#!/usr/bin/env python3
"""Independent reference for tg.slicefit/1, written from docs/research/editor/SLICEFIT-SPEC.md and not from the C++ code:
positions by the one binary64 product of its section 1, rounded half to even, output frame by frame from the definitions, curves by math.cos.
Writes tests/streams/editor/data/slicefit_reference.json (compared by test_slicefit.cpp)."""
import json
import math
import random
from fractions import Fraction
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "streams" / "editor" / "data" / "slicefit_reference.json"


def rhe(x: Fraction) -> int:
    return round(x)                      # Python rounds a Fraction half to even, exactly


def place(v: int, ratio: float) -> int:
    """rhe (v x r) with the product as binary64 rounds it (section 1): Python's float product and round() (half to even)."""
    return round(float(v) * ratio)


def w(u: float) -> float:
    return 0.0 if u <= 0 else 1.0 if u >= 1 else (1 - math.cos(math.pi * u)) / 2


def lcg(frames: int, seed: int) -> list[int]:
    """EditorTestSupport.h, integerSignal "lcg", one channel."""
    x, out = seed, []
    for _ in range(frames):
        x = (1103515245 * x + 12345) % 2**31
        out.append(max(-32767, min(32767, (x >> 15) - 32768)))
    return out


def fit(x, starts, ratio, rate, tail):
    n = len(x)
    F = rhe(Fraction(rate * 3, 1000))
    s = starts + [n]
    o = [place(v, ratio) for v in s]
    y, fades = [], []
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        body = x[s[i]:s[i + 1]]

        def faded(part, f):              # the frame k from the end is multiplied by w (k / f); the last one is 0
            return [v * w((len(part) - 1 - p) / f) if len(part) - 1 - p < f else v for p, v in enumerate(part)]

        if d == m:
            slot, f = body, 0
        elif d < m:
            f = min(F, d // 2)
            slot = faded(body[:d], f)
        else:
            g, L = d - m, min(rhe(Fraction(rate * 50, 1000)), m // 4) - 1
            if tail == "repeat" and L >= F + 1 and g >= F + 1:
                e = g - (g % L) if g > L and 0 < g % L <= F else g
                more = []
                for k in range(1, e + 1):
                    q, j = divmod(k, L)
                    at = m - 1 - j if q % 2 == 0 else m - 1 - L + j
                    more.append(body[at] * 2.0**-q * (1 - w((j - 1) / (L - 2)) / 2))
                f = F
                slot = faded(body + more, f)
            else:
                f = min(F, m // 2)
                slot = faded(body, f)
        fades.append([len(slot), f])     # sounding length, fade
        y += slot + [0.0] * (d - len(slot))
    assert len(y) == o[-1]
    return o, fades, y


def main() -> None:
    rnd = random.Random(20261229)
    # B1 and B2: positions at real rates and lengths
    positions, counted = [], [0, 0]
    ratios = [0.5, 0.8, 0.9, 1.0, 1.1, 1.25, 2.0, 136 / 170, 170 / 136, 174 / 165, 137.5 / 171.3, 160 / 174, 100 / 199.9]
    for rate in (44100, 48000, 96000):
        for ratio in ratios:
            for bars in (1, 3):
                n = rnd.randrange(rate * bars, 2 * rate * bars)
                starts = sorted({0} | {rnd.randrange(1, n) for _ in range(24)})
                positions.append({"rate": rate, "ratio": repr(ratio), "frames": n, "starts": starts,
                                  "out": [place(v, ratio) for v in starts + [n]]})
                for v in starts + [n]:   # how often the product with the exact value of the double would round otherwise
                    counted[0] += 1
                    if rhe(v * Fraction(ratio)) != place(v, ratio):
                        counted[1] += 1
                        assert abs(rhe(v * Fraction(ratio)) - place(v, ratio)) == 1 and float(v) * ratio % 1 == 0.5
    # whole output: low rates keep the file small; the rules only depend on the rate through F and T
    renders = []
    for rate, ratio, tail, n, count in ((8000, 0.8, "gap", 3000, 7), (8000, 1.25, "gap", 3000, 7), (8000, 1.25, "repeat", 6000, 6), (8000, 2.0, "repeat", 7000, 5),
                                        (11025, 1.1, "repeat", 9000, 5), (8000, 0.5, "repeat", 4000, 9), (22050, 1.9, "repeat", 12000, 4), (1000, 1.37, "repeat", 900, 5),
                                        (44100, 1.25, "repeat", 9000, 3), (44100, 0.9, "gap", 9000, 4)):
        starts = sorted({0} | {rnd.randrange(8, n - 8) for _ in range(count - 1)})
        starts = [v for i, v in enumerate(starts) if i == 0 or v - starts[i - 1] > 4]
        seed = rnd.randrange(1, 10**6)
        x = [v / 32768 for v in lcg(n, seed)]
        o, fades, y = fit(x, starts, ratio, rate, tail)
        renders.append({"rate": rate, "ratio": repr(ratio), "tail": tail, "frames": n, "seed": seed, "starts": starts, "out": o, "slices": fades,
                        "samples": [[k, repr(y[k])] for k in range(0, len(y), 23)]})
    text = json.dumps({"generator": "tests/dsp/slicefit/slicefit_reference.py", "positions": positions, "renders": renders}, separators=(",", ":"))
    OUT.write_text(text + "\n", encoding="utf-8")
    print("positions:", counted[0], "of which the exact fraction of the double rounds otherwise:", counted[1], "(all where the product is a tie, by 1 frame)")
    print(len(positions), "position cases,", len(renders), "renders,", len(text), "bytes")


if __name__ == "__main__":
    main()

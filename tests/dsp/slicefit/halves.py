#!/usr/bin/env python3
"""Exact half cases of tg.slicefit/1's positions (Review 09 section 4, B1). Whole numbers only: no float product, no round(), nothing from slicefit_reference.py or the C++ code.
The rule (SLICEFIT-SPEC.md section 1): one binary64 product of frames and ratio, then half to even. Here a double is taken apart into mantissa x 2^exponent, the product is rounded to 53 bits by hand,
and then to a whole number by hand. Writes tests/streams/editor/data/slicefit_halves.json, compared by test_slicefit.cpp."""
import json
import struct
from pathlib import Path


def half_even(num: int, den: int) -> int:
    q, r = divmod(num, den)
    return q + (1 if 2 * r > den or (2 * r == den and q & 1) else 0)


def parts(x: float) -> tuple[int, int]:
    bits = struct.unpack("<Q", struct.pack("<d", x))[0]
    return (bits & (2**52 - 1)) | 2**52, ((bits >> 52) & 0x7FF) - 1075            # x = m x 2^e, x normal and positive


def by_the_rule(frames: int, ratio: float) -> tuple[int, bool]:
    """The position, and whether the binary64 product is an exact half."""
    m, e = parts(ratio)
    p = m * frames                                                                # exact
    drop = max(0, p.bit_length() - 53)
    p, e = half_even(p, 2**drop), e + drop                                        # what binary64 keeps of it
    if e >= 0: return p * 2**e, False
    return half_even(p, 2**-e), (2 * p) % 2**-e == 0 and p % 2**-e != 0


def main() -> None:
    cases, exact, decimal, differ = [], 0, 0, []
    ratios = [(a, b) for a, b in ((1, 2), (3, 4), (5, 4), (3, 2), (5, 8), (13, 8), (4, 5), (9, 10), (11, 10), (6, 5), (13, 10), (17, 10), (136, 170), (170, 136), (165, 150), (174, 160))]
    for a, b in ratios:
        ratio = a / b
        # every frame count up to 6,000 and around long places whose true position a x frames / b is an exact half
        halves = [f for start in (1, 44_100, 480_000, 5_760_000, 40_000_000) for f in range(start, start + 1500) if (2 * a * f) % b == 0 and (a * f) % b]
        for f in halves[:: max(1, len(halves) // 120)]:
            want, is_half = by_the_rule(f, ratio)
            decimal += 1
            exact += is_half
            true = half_even(a * f, b)
            if true != want: differ.append((a, b, f, true, want))
            assert abs(want - true) <= 1
            cases.append([repr(ratio), f, want])
    out = Path(__file__).resolve().parents[2] / "streams" / "editor" / "data" / "slicefit_halves.json"
    out.write_text(json.dumps({"generator": "tests/dsp/slicefit/halves.py", "cases": cases}, separators=(",", ":")) + "\n", encoding="utf-8")
    print(f"{decimal} places whose true position is an exact half; the binary64 product is that half in {exact}")
    print(f"the rule gives another frame than exact arithmetic with the true ratio in {len(differ)}, always by 1; the first: {differ[:4]}")


if __name__ == "__main__":
    main()

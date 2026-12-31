#!/usr/bin/env python3
"""Reference for the exact numbers of the break workflow (criteria T1, G1, P1), written from
docs/research/editor/BREAK-WORKFLOW-SPEC.md with Python's fractions, not from the C++ code.
Each line of the input: a kind, its inputs, "=", what the C++ code gave. Exit 0 only when every line agrees."""
import sys
from collections import Counter
from fractions import Fraction as F


def half_up(x):
    return (2 * x.numerator + x.denominator) // (2 * x.denominator)


def half_even(x):
    q, r = divmod(x.numerator, x.denominator)
    return q + (1 if 2 * r > x.denominator or (2 * r == x.denominator and q % 2) else 0)


def bars(a):                    # rate frames bars = bpm frames-per-beat
    rate, frames, n = map(int, a)
    return [F(240 * n * rate, frames), F(frames, 4 * n)]


def grid(a):                    # start end rate bpm parts-per-beat*4 (1 = bar) = every line up to the end
    start, end, rate = map(int, a[:3])
    step = F(60 * rate) / F(a[3]) * 4 / int(a[4])
    out, k = [], 0
    while start + half_up(k * step) <= end:
        out.append(start + half_up(k * step))
        k += 1
    return out


def place(a):                   # source-bpm target-bpm length s0 s1 ... = ratio new-length t0 t1 ...
    ratio = F(a[0]) / F(a[1])
    return [ratio] + [half_even(int(s) * ratio) for s in a[2:]]


KINDS = {'bars': bars, 'grid': grid, 'place': place}


def main():
    seen, wrong = Counter(), 0
    with open(sys.argv[1], encoding='ascii') as f:
        for number, line in enumerate(f, 1):
            left, right = line.split('=')
            kind, *args = left.split()
            seen[kind] += 1
            want, got = [F(v) for v in KINDS[kind](args)], [F(v) for v in right.split()]
            if want != got:
                wrong += 1
                if wrong <= 5:
                    print(f'line {number}: {left.strip()}: expected {want[:8]}, got {got[:8]}')
    for want in sys.argv[2:]:
        kind, count = want.split(':')
        if seen[kind] < int(count):
            print(f'only {seen[kind]} lines of {kind}, expected {count}')
            wrong += 1
    print(f'{dict(seen)}: {wrong} wrong')
    return 1 if wrong or not seen else 0


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""tg.eval.slicefit3.g2/1 (G2-RULES.md): the G2 of /3, looked at from outside. The method gives sound for sound; its own fade and run-up lengths are not used.
  g2.py any    TOOL WORK_DIR [SEED]                                          any sound, any markers
  g2.py breaks TOOL WORK_DIR natural|stress SEED_DENSE SEED_SEPARATED LAST   breaks, as judge3.py
  g2.py mutants                                                              does it notice a wrong method?
Exit code 0 when a to g all hold, 1 when not."""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
import judge
import slicefit3

CLAUSES = "abcdefg"


def rhe(rate, ms): return round(rate * ms / 1000)


class Seen:
    def __init__(self):
        self.bad, self.gaps, self.short, self.loose, self.renders = dict.fromkeys(CLAUSES, 0), 0, 0, 0, 0
        self.twice, self.loud, self.left, self.left2 = [], [], [], []

    def say(self, k, ok): self.bad[k] += not ok


def look(seen, x, starts, ratio, rate, render=None):
    render = render or slicefit3.render
    N = x.shape[1]
    s, o, Q, P = list(starts) + [N], [round(v * ratio) for v in starts] + [round(N * ratio)], rhe(rate, 5), rhe(rate, 10)
    y = render(x, starts, ratio, rate)
    seen.renders += 1
    seen.say("g", np.isfinite(y).all())
    seen.say("f", y.shape[1] == o[-1])
    if y.shape[1] != o[-1]: return
    near = np.zeros(N, bool)                                           # the source frames that a run-up may use
    for b in starts[1:]: near[max(0, b - Q):b] = True
    other, ones = x.copy(), np.zeros_like(x)
    other[:, ~near] = np.where(other[:, ~near] > 0, -0.37, 0.81)       # b: all other sound is changed
    ones[:, near] = 1.0
    y_other, gain = render(other, starts, ratio, rate), render(ones, starts, ratio, rate)
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        n = min(m, d)
        seen.say("d", np.array_equal(y[:, o[i]:o[i] + min(P, n - n // 3)], x[:, s[i]:s[i] + min(P, n - n // 3)]))
        whole = n - (min(rhe(rate, 15), max(1, m // 3)) if d != m else 0)
        seen.say("f", np.array_equal(y[:, o[i]:o[i] + whole], x[:, s[i]:s[i] + whole]))
        if d <= m: continue
        last = i + 1 == len(starts)
        g, from_ = d - m, max(o[i] + m, o[i + 1] - (0 if last else Q))
        silent = y[:, o[i] + m:from_]
        solo = render(x[:, s[i]:s[i + 1]], [0], ratio if round(m * ratio) > m else 2.0, rate)[:, :m]
        seen.say("a", not silent.any() and not np.signbit(silent).any() and not solo[:, -1].any())
        if last: continue
        seen.gaps += 1; seen.short += g < Q
        q = o[i + 1] - from_
        part, src, w = y[:, from_:o[i + 1]], x[:, s[i + 1] - q:s[i + 1]], gain[:, from_:o[i + 1]]
        seen.say("b", np.array_equal(part, y_other[:, from_:o[i + 1]]) and np.abs(part - src * w).max() < 1e-12 and w.min() >= 0 and w.max() <= 1 and (np.diff(w, axis=1) >= 0).all() and np.array_equal(w, np.tile(w[:1], (len(w), 1))))
        before = y[:, o[i]:o[i] + m]
        early = max(0, m - max(0, Q - g))                              # slice frame before which even a run-up of 5 ms cannot reach
        seen.say("c", np.array_equal(before[:, :early], solo[:, :early]))
        same = np.array_equal(before, solo)
        seen.say("e", same)
        fade = min(rhe(rate, 15), max(1, m // 3))
        seen.loose += not np.array_equal(before[:, :m - fade], solo[:, :m - fade])
        sounding = np.flatnonzero(w[0] > 0)
        length = (q - sounding[0] if len(sounding) else 0) + (0 if same else m - int(np.flatnonzero((before != solo).any(0))[0]))
        seen.twice.append(1000 * length / rate); seen.left.append(1000 * max(0, g - length) / rate); seen.left2.append(1000 * g / rate)
        peak = np.abs(x[:, s[i + 1]:s[i + 2]]).max()
        if peak > 0: seen.loud.append(np.abs(part).max() / peak)


def say(name, v, breaks=False):
    print(f"{name}: {v.renders} renders, {v.gaps} gaps, {v.short} of them under 5 ms")
    print("   broken: " + ", ".join(f"{k} {n}" for k, n in v.bad.items()) + f"; read loosely (the faded end counts as gap), e is broken {v.loose} times")
    if v.twice: print(f"   heard twice: median {np.median(v.twice):.2f}, most {max(v.twice):.2f} ms a hit" + (f"; the second hearing's peak against the hit's: median {np.median(v.loud):.3f}, 95 % {np.percentile(v.loud, 95):.3f}, most {max(v.loud):.3f}" if breaks else ""))
    if v.left: print(f"   silence left in a gap: median {np.median(v.left):.1f} ms where /2 has {np.median(v.left2):.1f}; none left in {sum(k < 1e-9 for k in v.left)} of {len(v.left)}")


def verdict(*all_):
    bad = {k: sum(v.bad[k] for v in all_) for k in CLAUSES}
    print("\nG2 of /3 (tg.eval.slicefit3.g2/1): " + ", ".join(f"{k} {'FAIL' if n else 'PASS'}" for k, n in bad.items()) + f": {'NOT MET' if any(bad.values()) else 'MET'}")
    return int(any(bad.values()))


def any_sound(seed):
    rng = np.random.default_rng(seed)
    long, short = Seen(), Seen()                                       # gaps of 5 ms and more only; every gap
    kinds = (lambda n: rng.uniform(-1, 1, n), lambda n: np.ones(n), lambda n: rng.choice([-1.0, 1.0], n), lambda n: rng.uniform(-1, 1, n) * 1e-300, lambda n: rng.choice([5e-324, -5e-324], n), lambda n: np.zeros(n))
    for rate in (8000, 11025, 22050, 44100, 48000, 96000, 192000):
        for ratio in (1.0001, 1.01, 1.02, 1.1, 1.25, 1.5, float(np.nextafter(2.0, 0)), 2.0):
            for kind in kinds:
                N = rate * int(rng.integers(300, 600)) // 1000
                starts = [0]
                while N - starts[-1] > 2 * rhe(rate, 26): starts.append(starts[-1] + int(rng.integers(rhe(rate, 25) + 1, rhe(rate, 120))))
                starts = [v for v in starts if N - v > rhe(rate, 25)]
                x = kind((1 + int(rng.integers(2)), N))
                gaps = np.diff([round(v * ratio) for v in starts]) - np.diff(starts)
                look(long if len(gaps) and gaps.min() >= rhe(rate, 5) else short, x, starts, ratio, rate)
    print(f"any sound, seed {seed}\n")
    say("every gap 5 ms or longer", long); say("with shorter gaps", short)
    return verdict(long, short)


def seam(b, starts, ratio, render):
    y, x, rate = render(b["x"], starts, ratio, b["rate"]), b["x"], b["rate"]
    peak = np.abs(x[:, starts[0]:(starts + [x.shape[1]])[1]]).max()
    quiet = np.flatnonzero(np.abs(y).max(0) > 0)
    return np.abs(y[:, 0] - y[:, -1]).max() / max(peak, 1e-3), 1000 * (y.shape[1] - 1 - quiet[-1]) / rate


def breaks_(tool, work, kind, *args):
    sets = judge.load_natural(int(args[0]), int(args[1]), args[2]) if kind == "natural" else judge.load_stress(tool, work, *args)
    all_ = []
    for name, breaks in sets:
        for ratio in (1.1, 1.25):
            v = Seen()
            seams = []
            for b in breaks:
                starts = [0] + [h for h in b["hits"] if h > 0]
                look(v, b["x"], starts, ratio, b["rate"])
                seams.append(seam(b, starts, ratio, slicefit3.render))
            say(f"{kind} {name} x{ratio}", v, True)
            print(f"   the loop's seam, played round: step against the first slice's peak median {np.median([k for k, _ in seams]):.3f}, most {max(k for k, _ in seams):.3f}; silence before it median {np.median([k for _, k in seams]):.0f} ms (no run-up there; these breaks begin with 50 ms of room before the first hit)")
            all_.append(v)
    return verdict(*all_)


def mutants():
    right = slicefit3.render
    def late(x, s, r, rate): return np.concatenate([np.zeros((len(x), 1)), right(x, s, r, rate)[:, :-1]], 1)
    def longer(x, s, r, rate):
        y = right(x, s, r, rate); q = rhe(rate, 6)
        for b in s[1:]: y[:, round(b * r) - q] += 0.01 * x[:, b - q]
        return y
    def noisy(x, s, r, rate):
        y = right(x, s, r, rate)
        for b in s[1:]: y[:, round(b * r) - 1] += 1e-6
        return y
    def from_elsewhere(x, s, r, rate):
        y = right(x, s, r, rate); q = rhe(rate, 5)
        for a, b in zip(s, s[1:]): y[:, round(b * r) - q:round(b * r)] = x[:, a:a + q] * np.linspace(0, 1, q)
        return y
    def one_side(x, s, r, rate):
        y = right(x, s, r, rate)
        for b in s[1:]: y[-1, round(b * r) - rhe(rate, 5):round(b * r)] *= 0.5
        return y
    def infinite(x, s, r, rate): y = right(x, s, r, rate); y[0, 5] = np.nan; return y
    def shorter(x, s, r, rate): return right(x, s, r, rate)[:, :-1]
    missed = 0
    for name, f in (("the right method", right), ("everything one frame late", late), ("a run-up of 6 ms", longer), ("something added", noisy), ("the wrong part of the source", from_elsewhere), ("one channel quieter", one_side), ("not a number", infinite), ("one frame short", shorter)):
        v = Seen()
        look(v, np.random.default_rng(1).uniform(-1, 1, (2, 40000)), [0, 6000, 15000, 21000, 30000], 1.25, 44100, f)
        found = [k for k, n in v.bad.items() if n]
        ok = bool(found) != (f is right); missed += not ok
        print(f"{'ok' if ok else 'MISSED'}  {name}: {', '.join(found) or 'no objection'}")
    return int(missed > 0)


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["any"]: sys.exit(any_sound(int(a[3]) if len(a) > 3 else 977100))
    if a[:1] == ["breaks"]: sys.exit(breaks_(a[1], Path(a[2]), *a[3:]))
    if a == ["mutants"]: sys.exit(mutants())
    raise SystemExit(__doc__)

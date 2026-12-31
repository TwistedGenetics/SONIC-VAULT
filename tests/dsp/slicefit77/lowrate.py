#!/usr/bin/env python3
"""Why do slices of 60 ms of steady noise lose more than 1.0 dB at 8000 and 11025 Hz (D74-B.md, section 3)? A measurement, no gate; the old reports stay.
  lowrate.py                       the noise
  lowrate.py breaks TOOLS WORK     what a shorter fade does to breaks: known sounds (development, D-74), /3 with a third and with a fifth"""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
from slicefit3 import ms, raised

RATES, N = (8000, 11025, 22050, 44100, 48000, 96000), 4000


def gain(m, f):
    w = np.ones(m)
    if f: w[m - f:] = raised(np.arange(f)[::-1] / f); w[-1] = 0
    return w


def losses(v, w): return 10 * np.log10((v * v).sum(1) / ((v * w) ** 2).sum(1))


def expected(w): return -10 * np.log10((w * w).mean())


def row(name, make, fade, t=60):
    out = []
    for rate in RATES:
        m = -(-rate * t // 1000); w = gain(m, fade(m, rate)); d = losses(make(m, rate), w)
        out.append(f"{rate}: {expected(w):.2f} / {d.std():.3f} / {np.percentile(d, 99.75):.2f} / {d.max():.2f}, over 1.0 in {(d > 1).sum()}")
    print(f"{name}\n   " + "\n   ".join(out))


def breaks_(tools, work):
    import attribution
    import judge3
    import slicefit3
    from baseline import left_over
    from onset2 import attack, detect
    right = slicefit3.fade_of
    print("Known breaks, x1.1 and x1.25: extra onsets / recall / loss of a slice before a gap, 95 % and worst; slices of 25 to 75 ms, where the two differ")
    for kind, *args in (("natural", "960000", "960100", "development"), ("natural", "874100001", "874100101", str(HERE.parent / "slicefit3" / "heldout-d74.json")), ("clean", "910000", "920000", "0.0")):
        for name, breaks, _ in attribution.load(tools, work, kind, *args):
            for part in (3, 5):
                slicefit3.fade_of = right if part == 3 else lambda m, d, rate: 0 if m == d else min(ms(rate, 15), max(1, m // 5)) if d > m else min(ms(rate, 3), d // 2)
                for ratio in (1.1, 1.25):
                    hits = heard = extra = differ = 0; tails = []
                    for b in breaks:
                        starts, rate, frames = judge3.cuts(b["hits"], b["rate"], kind), b["rate"], b["x"].shape[1]
                        at = judge3.lies(b["hits"], starts, frames, ratio)
                        y = slicefit3.render(b["x"], starts, ratio, rate)
                        pairs, more = left_over(at, detect(y.mean(0), rate), rate)
                        hits += len(at); heard += len(pairs); extra += len(more)
                        for a, e, p in zip(b["hits"], b["hits"][1:] + [frames], at): tails.append(10 * np.log10(((b["x"][:, a:e] ** 2).sum() + 1e-9) / ((y[:, p:p + e - a] ** 2).sum() + 1e-9))); differ += 1000 * (e - a) < 75 * rate
                    print(f"   {kind} {name}, {args[0]}, x{ratio}, a {'third' if part == 3 else 'fifth'}: extra {extra} (limit {hits / 7:.1f}); recall {heard / hits:.4f}; {np.percentile(tails, 95):.2f}, {max(tails):.2f} dB; {differ} of {hits} slices are under 75 ms")
    slicefit3.fade_of = right


if sys.argv[1:2] == ["breaks"]: breaks_(Path(sys.argv[2]), Path(sys.argv[3])); sys.exit(0)
rng = np.random.default_rng(977300)
white = lambda m, rate: rng.standard_normal((N, m))


def dull(m, rate):
    """Noise with nothing above 3.5 kHz, at any rate."""
    n = 4 * m
    s = np.fft.rfft(rng.standard_normal((N, n)), axis=1); s[:, np.fft.rfftfreq(n, 1 / rate) > 3500] = 0
    return np.fft.irfft(s, n, axis=1)[:, m:2 * m]


fade = lambda x, part: (lambda m, rate: min(ms(rate, x), max(1, m // part)))
print(f"{N} noises of 60 ms. By rate: expected loss (from the fade alone) / standard deviation / 99.75th percentile (1 in 400) / worst, in dB\n")
row("/3 as it is (15 ms), noise over the whole band", white, fade(15, 3))
row("/3 as it is, noise up to 3.5 kHz at every rate", dull, fade(15, 3))
for x in (14, 13, 12, 10, 8): row(f"a fade of {x} ms", white, fade(x, 3))
row("a fade of at most a fifth of the slice (12 ms at 60, 15 ms from 75 ms on)", white, fade(15, 5))
print("\nThe same rule of a fifth at other lengths, 8000 Hz: expected / 1 in 400 / worst; and /3 as it is")
for t in (25, 30, 45, 60, 65, 70, 75, 90):
    m = 8 * t
    for name, part in (("a fifth", 5), ("/3", 3)):
        d = losses(white(m, 8000), w := gain(m, min(120, max(1, m // part))))
        print(f"   {t} ms, {name:8} {expected(w):.2f} / {np.percentile(d, 99.75):.2f} / {d.max():.2f}; over the limit {(d > (2 if t < 60 else 1)).sum()}; fade {1000 * min(120, m // part) / 8000:.1f} ms")

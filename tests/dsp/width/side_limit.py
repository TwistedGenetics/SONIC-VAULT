#!/usr/bin/env python3
"""D-63 (owner decision R06-07): the side against the middle for the project's sounds and for generated cases, by the definition in sv/dsp/SideLevel.h and without
the app's code; what 200 % can do at each value; and which text the limit gives.   side_limit.py [FILE...]     (files are added to the table)
"loudest place": the highest side against middle in any 50 ms not more than 40 dB below the loudest 50 ms. It is NOT part of the measure: it shows what the
measure, which is about the part as a whole, leaves out."""
import sys
import numpy as np
from make_width_audio import drums, pad, t, R
from make_retest_sound import parts
from material import load
LIMIT = -31.0
def row(name, l, r, rate):
    if np.array_equal(l, r): print(f"| {name} | {'nothing in it' if not np.any(l - l.mean()) else 'no side'} | | | | {'none' if not np.any(l - l.mean()) else 'mono'} |"); return
    m, s = (l + r) / 2, (l - r) / 2; m, s = m - m.mean(), s - s.mean(); q = lambda x: 10 * np.log10(np.mean(x ** 2)) if np.any(np.abs(x) > 1e-12) else -np.inf; d = q(s) - q(m)
    n = int(rate * .05); k = len(m) // n; M, S = ((x[:k * n].reshape(k, n) ** 2).mean(1) for x in (m, s)); g = M + S > (M + S).max() * 1e-4; loud = 10 * np.log10(np.max((S[g] + 1e-20) / (M[g] + 1e-20)))
    a = 10 ** (d / 20); ild = f"{20 * np.log10((1 + 2 * a) / (1 - 2 * a)):.2f} dB" if a < .5 else "any"; c = f"{(1 - 4 * a * a) / (1 + 4 * a * a):.4f}" if np.isfinite(a) else "-1"
    print(f"| {name} | {d:+.1f} dB | {loud:+.1f} dB | {ild} | {c} | {'very little' if d <= LIMIT else 'none'} |")
if __name__ == "__main__":
    print("| Sound | Side against middle | Loudest place | At 200 %, side in step: channels differ by | At 200 %, side unrelated: channels alike to | Text |\n|---|---:|---:|---:|---:|---|")
    a, b = 0.3 * np.sin(2 * np.pi * 441 * t(2)), 0.3 * np.sin(2 * np.pi * 1050 * t(2)); z = np.zeros_like(a)
    row("Width Test (independent left and right)", *parts(), 48000); row("Wide pad", .4 * pad(1, (110, 165, 220), 1.5), .4 * pad(2, (110, 165, 220), 1.5), R)
    for db in (-6, -12, -18, -24, -30, -31, -32, -36, -40): m, s = drums(db); row(f"Break, side set to {db} dB", m + s, m - s, R)
    m, _ = drums(-24); row("Break, both channels the same", m, m, R); g = np.random.default_rng(1)
    row("The same as 16 bit with dither of its own in each channel", *(np.round(m * 32767 + g.uniform(-.5, .5, len(m)) + g.uniform(-.5, .5, len(m))) / 32768 for _ in (0, 1)), R)
    row("One silent channel", a, z, R); row("Opposite channels", a, -a, R); row("Silence", z, z, R); row("Tones at -80 dBFS, side as loud as the middle", 1e-4 * (a + b), 1e-4 * (a - b), R)
    row("A mono sound a little to the left (1 dB between the channels)", a, a * 10 ** (-1 / 20), R); row("A constant offset on one channel only", a + .1, a, R)
    for f in sys.argv[1:]: rate, x = load(f); x.shape[1] == 2 and row(f.rsplit("/", 1)[-1], x[:, 0], x[:, 1], rate)

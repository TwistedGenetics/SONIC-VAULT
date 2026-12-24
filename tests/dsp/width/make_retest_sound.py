#!/usr/bin/env python3
"""D-63 (Review 06, finding 1): the truly wide sound: left and right are two different parts that share nothing. For the app's self-test and, the same
file, for the owner's retest of SV-BETA-002. Made here from sines and seeded noise; no recording and no foreign material.
    make_retest_sound.py DIR        writes "SONIC-VAULT Width Test.wav" (48 kHz, 24 bit, 4 s) and "SONIC-VAULT Width Test - read me.txt"; checks what it wrote
At 200 % a channel becomes 1.5 of itself less 0.5 of the other one, so a peak of 0.45 stays under 0.9 whatever the two parts do."""
import struct, sys
from pathlib import Path
import numpy as np
R, SECONDS, PEAK = 48000, 4.0, 0.45
NAME = "SONIC-VAULT Width Test"
NOTE = """SONIC-VAULT Width Test

What it is
A low plucked part on the LEFT and a different, high plucked part on the RIGHT.
Nothing is in the middle.

Before you start
Use headphones. On the Mac: System Settings > Accessibility > Audio,
"Play stereo audio as mono" must be off.

What to do
1. Add the file to SONIC-VAULT and open it in the sample editor.
2. Turn Repeat on, add the effect Stereo width, press Play in the editor.
3. Set Width to 0, then 100, then 200.

What you should hear
  0 %    Both parts sit in the middle of your head. Left and right are the same.
100 %    As the file is: the low part only in the left ear, the high part only in the right.
200 %    Wider and louder. Each part is stronger on its own side, and a quieter
         copy of it appears in the other ear.

Then drag Width slowly from 200 to 0 while it plays: the two parts move
together into the middle.

If 0 % and 100 % sound the same, please write down which output you use and
send the report from Help > Export Health and Engineering Report.
"""
def pluck(hz, s, seed, bright):
    g, u = np.random.default_rng(seed), np.arange(int(s * R)) / R
    x = sum(np.sin(2 * np.pi * (hz * k * u + g.random())) / k ** bright * np.exp(-u * (3 + 1.5 * k)) for k in range(1, 9))
    x += 0.35 * g.uniform(-1, 1, len(u)) * np.exp(-u * 90)                       # the pick: noise, another one for every note
    n = int(0.002 * R); x[:n] *= np.linspace(0, 1, n); x[-960:] *= np.linspace(1, 0, 960); return x
def part(notes, steps, seed, bright, long):
    x = np.zeros(int(SECONDS * R) + R)
    for i, (at, hz) in enumerate(zip(steps, notes)):
        y = pluck(hz, long, seed + i, bright); a = int(at * R / 4); x[a:a + len(y)] += y       # a step is a quarter of a second
    x = x[:int(SECONDS * R)]; n = int(0.02 * R); x[-n:] *= np.linspace(1, 0, n); return PEAK * x / np.max(np.abs(x))
def parts():
    left = part([110, 110, 164.81, 130.81, 110, 98, 130.81, 146.83], [0, 2, 4, 6, 8, 10, 12, 14], 630, 1.2, 0.48)
    right = part([880, 1318.5, 1046.5, 1174.7, 880, 1568, 1318.5, 1046.5, 987.77], [1, 3, 4, 5, 7, 9, 11, 13, 15], 6300, 1.8, 0.24)
    return left, right
def write(p, l, r):
    q = np.round(np.stack([l, r], 1) * 8388607).astype("<i4"); d = q.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    b = b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, R, R * 6, 6, 24) + b"data" + struct.pack("<I", len(d)) + d
    p.write_bytes(b"RIFF" + struct.pack("<I", len(b)) + b)
if __name__ == "__main__":
    d = Path(sys.argv[1]); d.mkdir(parents=True, exist_ok=True); write(d / f"{NAME}.wav", *parts()); (d / f"{NAME} - read me.txt").write_text(NOTE)
    raw = np.frombuffer((d / f"{NAME}.wav").read_bytes()[44:], np.uint8).reshape(-1, 3).astype(np.int32); x = ((raw[:, 0] | raw[:, 1] << 8 | raw[:, 2] << 16) << 8 >> 8).reshape(-1, 2) / 2.0 ** 23
    rms = lambda y: float(np.sqrt(np.mean(y ** 2))); db = lambda y: 20 * np.log10(rms(y)); l, r = x.T; m, s = (l + r) / 2, (l - r) / 2; corr = float(np.corrcoef(l, r)[0, 1])
    print(f"left {db(l):.2f} dBFS, right {db(r):.2f}, middle {db(m):.2f}, side {db(s):.2f}; side against middle {db(s) - db(m):+.2f} dB; correlation of left and right {corr:+.4f}"); bad = 0
    for w in (0, 1, 2): p = float(max(np.max(np.abs(m + w * s)), np.max(np.abs(m - w * s)))); bad += p > 0.9; print(f"{100 * w:3d} %: highest sample {p:.4f} ({20 * np.log10(p):+.2f} dBFS), level of the two channels {db(np.r_[m + w * s, m - w * s]):.2f} dBFS")
    bad += abs(corr) > 0.02 or abs(db(s) - db(m)) > 0.5; print("as wanted" if not bad else "NOT AS WANTED"); sys.exit(1 if bad else 0)

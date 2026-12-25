#!/usr/bin/env python3
"""D-59 section 2: stereo sounds made by us, with a known middle and side. No recording is used.
    make_width_audio.py test DIR        the files the app's width self-test plays (44.1 kHz, 24 bit)
    make_width_audio.py listen DIR      three files for the owner's ears: a strong side, a break with a weak side, identical channels
Middle M = (L + R) / 2, side S = (L - R) / 2; L = M + S, R = M - S."""
import struct, sys
from pathlib import Path
import numpy as np

R = 44100
t = lambda s: np.arange(int(round(s * R))) / R

def wav(p, *ch, rate=R):
    x = np.clip(np.round(np.stack(ch, 1) * 8388607), -8388608, 8388607).astype("<i4")
    d = x.view(np.uint8).reshape(-1, 4)[:, :3].tobytes(); n = len(ch)
    b = b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, n, rate, rate * n * 3, n * 3, 24) + b"data" + struct.pack("<I", len(d)) + d
    p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b"RIFF" + struct.pack("<I", len(b)) + b)

def ends(x, s=0.01):
    n = int(s * R); w = np.ones(len(x)); w[:n] = np.sin(np.linspace(0, np.pi / 2, n)) ** 2; w[-n:] = w[:n][::-1]; return x * w
def pad(seed, notes, s=2.0):
    """Detuned saws of several notes, other phases: one voice of a chorus-like stereo pad."""
    g, x = np.random.default_rng(seed), 0
    for hz in notes:
        for c in (-9, -4, 3, 8):
            f = hz * 2 ** ((c + g.uniform(-2, 2)) / 1200); x = x + sum(np.sin(2 * np.pi * (f * k * t(s) + g.random())) / k for k in range(1, 12))
    return ends(x / np.max(np.abs(x)), 0.05)
def drums(side_db, seed=5, bars=1, bpm=170):
    """A break as most are mixed: kick and snare in the middle; hats and room in the side, side_db below the middle (RMS)."""
    g, step = np.random.default_rng(seed), 15 / bpm; n = int(round(bars * 16 * step * R)); m, s = np.zeros(n + R), np.zeros(n + R)
    def put(x, at, y): i = int(round(at * R)); x[i:i + len(y)] += y
    for b in range(bars):
        for k in (0, 10): u = t(0.25); put(m, (b * 16 + k) * step, 0.9 * np.sin(2 * np.pi * (48 * u + 5 * (1 - np.exp(-u * 35)))) * np.exp(-u * 13))
        for k in (4, 12, 15): u = t(0.2); put(m, (b * 16 + k) * step, (0.5 * g.uniform(-1, 1, len(u)) + 0.3 * np.sin(2 * np.pi * 190 * u)) * np.exp(-u * 18))
        for k in range(0, 16, 2): u = t(0.05); h = g.uniform(-1, 1, len(u)) * np.exp(-u * 70); put(m, (b * 16 + k) * step, 0.15 * h); put(s, (b * 16 + k) * step, 0.2 * (h if k % 4 else -h))
        for k in (4, 12): u = t(0.3); put(s, (b * 16 + k) * step, 0.05 * g.uniform(-1, 1, len(u)) * np.exp(-u * 9))
    m, s = m[:n], s[:n]; s *= np.sqrt(np.mean(m ** 2) / np.mean(s ** 2)) * 10 ** (side_db / 20); k = 0.7 / np.max(np.abs(np.r_[m + s, m - s])); return m * k, s * k

if __name__ == "__main__":
    kind, d = sys.argv[1], Path(sys.argv[2])
    if kind == "test":
        m, s = ends(0.3 * np.sin(2 * np.pi * 441 * t(1.5))), ends(0.15 * np.sin(2 * np.pi * 1050 * t(1.5))); wav(d / "W1 Tones.wav", m + s, m - s)
        l, r = 0.4 * pad(1, (110, 165, 220), 1.5), 0.4 * pad(2, (110, 165, 220), 1.5); wav(d / "W2 Wide Pad.wav", l, r)
        m, s = drums(-24); wav(d / "W3 Narrow Break.wav", m + s, m - s)
        m, _ = drums(-24); wav(d / "W4 Twin Channels.wav", m, m)
        m, s = ends(0.45 * np.sin(2 * np.pi * 220 * t(1.5))), ends(0.5 * np.sin(2 * np.pi * 1500 * t(1.5))); wav(d / "W5 Loud Side.wav", m + s, m - s)
        wav(d / "W6 One Channel.wav", ends(0.3 * np.sin(2 * np.pi * 441 * t(1.0))))
        tones = lambda s: (ends(0.3 * np.sin(2 * np.pi * 441 * t(s))), ends(0.15 * np.sin(2 * np.pi * 1050 * t(s))))
        m, s = tones(10); wav(d / "W8 Long Tone.wav", m + s, m - s)
        m, s = tones(300); wav(d / "W9 Five Minutes.wav", m + s, m - s)
        wav(d / "W7 Long Pad.wav", 0.4 * pad(21, (110, 165), 45.0), 0.4 * pad(22, (110, 165), 45.0))
    else:
        # 1, a strong side: a tone in the middle, and another in the side that comes and goes twice a second.
        on = np.convolve((np.sin(2 * np.pi * 2 * t(4)) > 0).astype(float), np.ones(441) / 441, "same")
        m, s = ends(0.2 * np.sin(2 * np.pi * 220 * t(4))), ends(0.2 * np.sin(2 * np.pi * 880 * t(4)) * on); wav(d / "Width 1 - strong side.wav", m + s, m - s)
        # 2, a break with a weak side, as many breaks have: hats and room 24 dB below the middle.
        m, s = drums(-24, bars=2, bpm=172); wav(d / "Width 2 - break with a weak side.wav", m + s, m - s)
        # 3, two channels that are the same.
        wav(d / "Width 3 - identical channels.wav", m, m)
    print(*(p.name for p in sorted(d.glob("*.wav"))), sep="\n")

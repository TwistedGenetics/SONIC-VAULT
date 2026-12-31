"""Dense jungle breaks as loops: tg.eval.breaks.loop/1 (FASTER-RULES.md, section 4). Generated, no recordings. The sounds are those of ../slicefit2/natural.py; here they ring on round the loop, and the first hit is on frame 0."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "slicefit2"))
import annotate
from natural import LEVEL, ring

METHOD = "tg.eval.breaks.loop/1"
TEMPOS = [132, 138, 145, 151, 157, 161, 166, 172]
DEVELOPMENT = [
    ["K.h.S.hGhGK.S.hG", "KhKhSGhGhKKhSGho"],
    ["K...h...S.G.h.G.h...K...S...h.GG", "K...h...S.G.h.K.K...h...S...SSSS"],
    ["K.rGSGrGKGK.SGrG", "KGrKS.KGrGKSS.GK"],
    ["KKKKS...K.G.S...SSSSS...K.G.S.GG", "K...S.GGK...SSSSK...S...GGGGSSSS"],
]


def make(seed, pattern, bpm, *, rate, length, humanise_ms, room, bits12, floor_db, channels):
    rng = np.random.default_rng([seed, 77])
    fine = len(pattern[0]) == 32
    step, steps = 60 / bpm / (8 if fine else 4), "".join(pattern)
    total = round(len(steps) * step * rate)
    x, stems = np.zeros((channels, total)), []
    for i, c in enumerate(steps):
        if c == ".": continue
        shift = 0 if i == 0 else (humanise_ms * (0.25 if fine else 1)) / 1000 * rng.uniform(-1, 1)      # 1/32 rolls are played tighter
        at = round((i * step + shift) * rate)
        v = ring(c, rate, rng, length) * LEVEL[c] * 10 ** (-rng.uniform(0, 9) / 20)
        stems.append((at, v, 0.0))
        pan = {"h": 0.3, "o": 0.3, "r": -0.3, "T": 0.2}.get(c, 0.0)
        for ch in range(channels): np.add.at(x[ch], (at + np.arange(len(v))) % total, v * (1 if channels == 1 else 1 + pan * (1 if ch else -1)))
    if room:
        n = int(0.09 * rate)
        for ch in range(channels):
            h = rng.standard_normal(n) * np.exp(-np.arange(n) / (0.018 * rate)) * np.minimum(1, np.arange(n) / (0.004 * rate))
            x[ch] += 0.12 * np.fft.irfft(np.fft.rfft(x[ch]) * np.fft.rfft(h / np.sqrt(h @ h), total), total)
    x *= 0.89 / np.abs(x).max()
    x += 10 ** (floor_db / 20) * rng.uniform(-1, 1, x.shape)
    if bits12: x = np.round(x * 2048) / 2048
    return {"x": x, "rate": rate, "hits": annotate.annotate(stems, rate), "loop": True, "name": f"loop, {bpm:g} BPM, {'1/32' if fine else '1/16'}, decay x{length:g}, {rate} Hz, {channels} ch, seed {seed}"}


def series(first_seed, patterns=DEVELOPMENT, tempos=TEMPOS):
    out = []
    for i in range(24):
        bpm = tempos[(i + 3 * (i // 4)) % 8]
        out.append(make(first_seed + i, patterns[i % 4], bpm, rate=(44100, 48000, 44100, 96000)[(i // 4 + i) % 4], length=(0.7, 1.0, 1.4)[i % 3], humanise_ms=0.0 if i % 5 == 0 else 4.0,
                        room=i % 5 == 1, bits12=i % 7 == 4, floor_db=-55.0 if i % 9 == 5 else -80.0, channels=1 if i % 8 == 2 else 2))
    return out

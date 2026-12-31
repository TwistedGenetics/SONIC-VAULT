"""Breaks with natural envelopes, version tg.eval.breaks.natural/1, for criterion B5 of tg.slicefit/2 (RULES.md). Generated, not real recordings.

Apart from the older generators (tests/streams/editor/BreakGenerator.h, tests/dsp/onset2/sounds.py), which stay as they are. The difference that matters: no sound is ever cut off. The decays are those of the older dense breaks, times 0.7, 1 or 1.4. Every sound is made until it is
70 dB under its own peak, and its last 30 ms go to zero softly on top of that. So the only onsets in a break are its hits.

make() gives the break AND each sound alone (the stems). The annotation is made by annotate.py from the stems, not from this file's time table and not by any onset detector."""
import numpy as np

METHOD = "tg.eval.breaks.natural/1"
DOWN = 70.0        # dB: how far a sound has decayed where it ends
SOFT = 0.030       # seconds: the soft end, on top of the decay

# 16 steps a bar, two bars: K kick, S snare, G ghost snare, h hat, o open hat, r ride, T tom, m rim, . nothing. DEVELOPMENT patterns; the held-out ones are in heldout.json, frozen before the run.
DEVELOPMENT = [
    ["K.h.S.hGhGK.S.hG", "K.h.S.hGhKK.S.o."],
    ["K.r.S.rG.GK.S.r.", "KKr.S.rGrG.KS.Gm"],
    ["KhKhSGhGhKKhSGho", "KhhGShKhGhKhSTTT"],
    ["K.SGK.SKG.SGK.SS", "KGS.KGSG.GSKKSSS"],
]


def ring(kind: str, rate: int, rng: np.random.Generator, length: float) -> np.ndarray:
    """One sound at peak 1, until it is DOWN dB down. `length` scales its decay."""
    tau = {"K": 0.180, "S": 0.110, "G": 0.110, "h": 0.022, "o": 0.170, "r": 0.200, "T": 0.120, "m": 0.012}[kind] * length      # of the longest part
    n = int((tau * DOWN / 20 * np.log(10) + SOFT) * rate)
    t = np.arange(n) / rate
    noise = rng.standard_normal(n + 2)
    bright, brighter = np.diff(noise)[1:] * (rate / 44100) ** 0.5, np.diff(noise, 2) * (rate / 44100) ** 0.5
    fall = lambda s: np.exp(-t / (s * length))
    tone = lambda f, drop=0.0, fast=0.03, phase=0.0: np.sin(phase + 2 * np.pi * np.cumsum(f + drop * np.exp(-t / fast)) / rate)
    detune = 1 + 0.06 * (rng.random() - 0.5)
    if kind == "K": v, attack = tone(48 * detune, 95, 0.025) * fall(0.180) + 0.10 * bright * np.exp(-t / 0.0025), 0.0010
    elif kind in "SG": v, attack = 0.5 * tone(188 * detune) * fall(0.070) + 0.3 * tone(331 * detune, phase=1) * fall(0.040) + 0.28 * bright * fall(0.110), 0.0005
    elif kind == "h": v, attack = brighter * fall(0.022), 0.0004
    elif kind == "o": v, attack = brighter * fall(0.170), 0.0006
    elif kind == "r": v, attack = 0.5 * brighter * fall(0.045) + 0.12 * (tone(5230 * detune) + tone(7410 * detune, phase=2)) * fall(0.200), 0.0005
    elif kind == "T": v, attack = tone(118 * detune, 45, 0.05, 1) * fall(0.120) + 0.08 * bright * fall(0.006), 0.0010
    else: v, attack = tone(1720 * detune, phase=1) * fall(0.012) + 0.2 * bright * fall(0.007), 0.0004
    v = v * np.sin(np.pi / 2 * np.minimum(1, (np.arange(n) + 1) / (attack * rate))) ** 2
    v = v * np.sin(np.pi / 2 * np.minimum(1, np.arange(n)[::-1] / (SOFT * rate))) ** 2
    return v / np.abs(v).max()


LEVEL = {"K": 0.90, "S": 0.75, "G": 0.20, "h": 0.28, "o": 0.30, "r": 0.28, "T": 0.70, "m": 0.40}


def make(seed: int, pattern: list[str], bpm: float, *, rate=44100, length=1.0, humanise_ms=4.0, swing=0.0, flams=False, room=False, bits12=False, floor_db=-80.0, channels=2, separated=False) -> dict:
    """separated: every second step only, and short sounds, so each hit has rung out before the next."""
    rng = np.random.default_rng([seed, 70])
    step = 60 / bpm / 4
    hits = []
    for i, c in enumerate("".join(pattern)):
        if c == "." or (separated and i % 2): continue
        at = 0.05 + (i + (swing if i % 2 else 0)) * step + humanise_ms / 1000 * rng.uniform(-1, 1)
        gain = LEVEL[c] * 10 ** (-rng.uniform(0, 9) / 20)
        hits.append((max(0.0, at), c, gain))
        if flams and c == "S" and rng.random() < 0.4: hits.append((at + rng.uniform(0.010, 0.020), c, 0.6 * gain))
    hits.sort()
    total = int((0.05 + 32 * step + 0.4) * rate)          # the last sounds may still ring here: the whole break goes out softly below
    stems = []
    for at, c, gain in hits:
        v = ring(c, rate, rng, length * (0.22 if separated else 1.0)) * gain
        a = int(round(at * rate))
        end = min(total, a + len(v))
        pan = {"h": 0.3, "o": 0.3, "r": -0.3, "T": 0.2}.get(c, 0.0)
        stems.append((a, v[:end - a], pan))
    x = np.zeros((channels, total))
    for a, v, pan in stems:
        for ch in range(channels): x[ch, a:a + len(v)] += v * (1 if channels == 1 else 1 + pan * (1 if ch else -1))
    if room:
        n = int(0.09 * rate)
        for ch in range(channels):
            h = rng.standard_normal(n) * np.exp(-np.arange(n) / (0.018 * rate)) * np.minimum(1, np.arange(n) / (0.004 * rate))
            size = 2 ** int(np.ceil(np.log2(total + n)))
            x[ch] += 0.12 * np.fft.irfft(np.fft.rfft(x[ch], size) * np.fft.rfft(h / np.sqrt(h @ h), size), size)[:total]
    x *= 0.89 / np.abs(x).max()
    x += 10 ** (floor_db / 20) * rng.uniform(-1, 1, x.shape)
    fade = int(0.05 * rate)
    x[:, -fade:] *= np.cos(np.pi / 2 * np.arange(fade) / fade) ** 2
    if bits12: x = np.round(x * 2048) / 2048
    name = f"{'separated' if separated else 'dense'}, {bpm:g} BPM, decay x{length:g}, {rate} Hz, {channels} ch" + "".join(f", {w}" for w, on in (("swing", swing), ("flams", flams), ("room", room), ("12 bit", bits12)) if on) + f", seed {seed}"
    return {"x": x, "rate": rate, "stems": stems, "name": name}


def series(first_seed: int, patterns: list[list[str]], tempos: list[float], separated: bool) -> list[dict]:
    """24 breaks: patterns, tempos, decays and conditions varied one with the other."""
    out = []
    for i in range(24):
        out.append(make(first_seed + i, patterns[i % len(patterns)], tempos[(i + 3 * (i // 4)) % len(tempos)], rate=(44100, 48000, 44100, 96000)[(i // 4 + i) % 4], length=(0.7, 1.0, 1.4)[i % 3],
                        humanise_ms=0.0 if i % 5 == 0 else 4.0, swing=0.12 if i % 4 == 1 else 0.0, flams=i % 6 == 3, room=i % 5 == 1, bits12=i % 7 == 4, floor_db=-55.0 if i % 9 == 5 else -80.0,
                        channels=1 if i % 8 == 2 else 2, separated=separated))
    return out

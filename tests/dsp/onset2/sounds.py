"""Generated breaks with known hits and known faults, for the qualification of tg.eval.onset/2. Written in Python, apart from the C++ generators of B5. Nothing here is a real recording."""
import numpy as np

KINDS = {"kick": 0.45, "snare": 0.30, "ghost": 0.30, "hat": 0.09, "open hat": 0.40, "tom": 0.35, "rim": 0.06}     # seconds


def one(kind: str, rate: int, rng, decay: float, ramp: float = 0.0) -> np.ndarray:
    t = np.arange(int(KINDS[kind] * max(decay, 1) * rate)) / rate
    noise = rng.uniform(-1, 1, len(t) + 2)
    bright, brighter = np.diff(noise)[1:], np.diff(noise, 2)
    noise = noise[2:]
    e = lambda tau: np.exp(-t / (tau * decay))
    if kind == "kick": v = 0.9 * np.sin(2 * np.pi * np.cumsum(45 + 80 * np.exp(-t / 0.03)) / rate) * e(0.18) + 0.25 * noise * np.exp(-t / 0.002)
    elif kind in ("snare", "ghost"): v = (0.45 * np.sin(2 * np.pi * 185 * t) * e(0.07) + 0.35 * bright * e(0.11)) * (0.2 if kind == "ghost" else 1)
    elif kind == "hat": v = 0.18 * brighter * e(0.022)
    elif kind == "open hat": v = 0.16 * brighter * e(0.17)
    elif kind == "tom": v = 0.7 * np.sin(2 * np.pi * np.cumsum(110 + 40 * np.exp(-t / 0.05)) / rate + 1) * e(0.12) + 0.1 * noise * np.exp(-t / 0.004)
    else: v = 0.5 * np.sin(2 * np.pi * 1700 * t + 1) * e(0.010) + 0.2 * bright * e(0.008)
    v = v * np.minimum(1, (t[-1] - t) / 0.02)          # the sound ends softly: cut off, its end would be a click, an onset that no annotation names
    return v * (np.minimum(1, t / ramp) if ramp else np.minimum(1, (t * rate + 1) / (0.0004 * rate)))


def make(seed: int, dense: bool, bpm: float, decay: float, spread_db: float, rate: int = 44100, faults: str = "") -> dict:
    """faults: "" | "removed" | "softened" | "extra", put on about one hit in eight. Returns the audio, the hits that are there, and the changed ones."""
    rng = np.random.default_rng(seed)
    step = 60 / bpm / (4 if dense else 2)
    hits = []
    for s in range(32 if dense else 16):
        if s and rng.random() < 0.2: continue
        kind = ("kick" if rng.random() < 0.6 else "tom") if s % 8 == 0 else "snare" if s % 8 == 4 else str(rng.choice(["hat", "hat", "open hat", "ghost", "kick", "snare", "rim", "tom"]))
        hits.append([0.05 + s * step + rng.uniform(-0.004, 0.004), kind, 10 ** (-spread_db * rng.random() / 20)])
    changed, extra = [], []
    if faults:
        pick = sorted(rng.choice(np.arange(1, len(hits) - 1), max(1, len(hits) // 8), replace=False))
        if faults == "extra":
            extra = [[(hits[i][0] + hits[i + 1][0]) / 2, str(rng.choice(["snare", "hat", "rim"])), hits[i][2] * 0.7] for i in pick]
            changed = [h[0] for h in extra]
        else: changed = [hits[i][0] for i in pick]
    x = np.zeros(int((hits[-1][0] + 0.6) * rate))
    for at, kind, gain in hits + extra:
        if faults == "removed" and at in changed: rng.random(); continue
        v = one(kind, rate, np.random.default_rng([seed, int(at * 1e6)]), decay * (1 if dense else 0.12), 0.030 if faults == "softened" and at in changed else 0.0) * gain
        a = int(round(at * rate))
        v = v[:len(x) - a]
        x[a:a + len(v)] += v
    x = 0.9 * x / np.abs(x).max() + rng.uniform(-1e-4, 1e-4, len(x))
    return {"x": x, "rate": rate, "hits": [h[0] for h in hits if not (faults == "removed" and h[0] in changed)], "changed": changed,
            "name": f"{'dense' if dense else 'separated'}, {bpm:.0f} BPM, decay x{decay:g}, levels 0 to -{spread_db:g} dB, {rate} Hz, seed {seed}" + (f", {faults}" if faults else "")}


def grid(first_seed: int, faults: str = "") -> list[dict]:
    """Spacing, decay and level varied one with the other: 2 x 3 x 3 x 2 = 36 sounds."""
    out = []
    for dense in (True, False):
        for bpm in ((120, 150, 176) if dense else (100, 140, 170)):
            for decay in (0.5, 1.0, 1.6):
                for spread in (0, 12):
                    i = len(out)
                    out.append(make(first_seed + i, dense, bpm + 0.37 * (first_seed % 7), decay, spread, (44100, 48000, 96000)[i % 3], faults))
    return out

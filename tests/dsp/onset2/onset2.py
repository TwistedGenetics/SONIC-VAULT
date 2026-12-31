"""tg.eval.onset/2: the onset instrument for dense breaks (Review 09 section 4). Evaluation only; no product code uses it, and it uses none.
It gets the mono audio and the rate, nothing else. Multi-band log-energy flux, whitened by how much a band's energy varies by chance.

For every millisecond t and each of 14 bands from 30 Hz to 20 kHz: d = ln (energy in the 10 ms after t) - ln (energy in the 10 ms before t), Hann windows, with a floor of -90 dB.
A band of width B holds about n = B x 10 ms independent values, so the energy of steady noise wobbles by 2 / sqrt (n) in d. z = d / that; below 1.5 it counts as nothing, above 6 as 6 (a loud band
cannot drown a quiet one: this is the whitening). Novelty = root of the sum of z squared, smoothed over 3 ms. An onset is the highest point within 15 ms on both sides and
above THRESHOLD. It is local: only the 10 ms before and after count, never a level of the whole sound. Two onsets are at least 30 ms apart (the stronger one stays), as the annotation merges hits closer than that."""
import numpy as np
from scipy.ndimage import maximum_filter1d, uniform_filter1d

METHOD = "tg.eval.onset/2"
EDGES = np.array([30, 90, 150, 250, 400, 650, 1000, 1600, 2500, 4000, 6000, 8500, 12000, 16000, 20000.0])
WINDOW, HOP, FLOOR, CAP, GAP = 0.010, 0.001, 1e-9, 6.0, 0.030
LEAST, THRESHOLD = 1.5, 4.0


def novelty(x: np.ndarray, rate: int) -> np.ndarray:
    n = int(round(WINDOW * rate))
    size = int(2 ** np.ceil(np.log2(2 * n)))
    w = np.hanning(n + 2)[1:-1]
    pad = np.concatenate([np.zeros(n), np.asarray(x, float), np.zeros(n + 1)])
    frames = int(len(x) / (HOP * rate))
    at = np.rint(np.arange(frames) * HOP * rate).astype(int) + n
    f = np.fft.rfftfreq(size, 1 / rate)
    bands = [(f >= a) & (f < b) for a, b in zip(EDGES[:-1], EDGES[1:])]
    bands = [m if m.any() else np.arange(len(f)) == np.argmin(abs(f - (a + b) / 2)) for m, a, b in zip(bands, EDGES[:-1], EDGES[1:])]

    def energy(first: np.ndarray) -> np.ndarray:
        out = np.empty((len(first), len(bands)))
        for s in range(0, len(first), 1000):
            p = np.abs(np.fft.rfft(pad[first[s:s + 1000, None] + np.arange(n)] * w, size)) ** 2 * 2 / size / (w @ w)
            for k, m in enumerate(bands): out[s:s + 1000, k] = p[:, m].sum(1)
        return np.log(out + FLOOR)

    d = energy(at) - energy(at - n)
    z = np.minimum(d * np.sqrt(np.maximum(1, np.diff(EDGES) * WINDOW)) / 2, CAP)
    return uniform_filter1d(np.sqrt((np.where(z > LEAST, z, 0) ** 2).sum(1)), 3)


def pick(nov: np.ndarray, threshold: float = THRESHOLD) -> np.ndarray:
    peaks = np.flatnonzero((nov >= maximum_filter1d(nov, 31)) & (nov > threshold))
    kept: list[int] = []
    for t in peaks[np.argsort(-nov[peaks], kind="stable")]:
        if all(abs(t - o) >= GAP / HOP for o in kept): kept.append(int(t))
    return np.array(sorted(kept)) * HOP


def detect(x: np.ndarray, rate: int) -> np.ndarray:
    """Onsets in seconds."""
    return pick(novelty(x, rate))


def match(hits, found, tolerance: float = 0.020) -> list[tuple[int, int]]:
    """tg.eval.match/2 (MATCHING.md): pairs (number of the hit, number of the detection), one to one, as many as can be."""
    i = k = 0
    pairs = []
    while i < len(hits) and k < len(found):
        if abs(found[k] - hits[i]) <= tolerance + 1e-9: pairs.append((i, k)); i += 1; k += 1
        elif hits[i] < found[k]: i += 1
        else: k += 1
    return pairs


def attack(x: np.ndarray, rate: int, hit: float) -> float:
    """The supplement: energy of the first 10 ms of a hit, in dB. Only compares a hit with itself, never finds one."""
    a = int(round(hit * rate))
    s = np.asarray(x[a:a + int(round(0.010 * rate))], float)
    return 10 * np.log10(np.mean(s * s) + 1e-12) if len(s) else -120.0

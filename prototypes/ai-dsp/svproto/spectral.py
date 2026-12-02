"""Spectral helpers for the Stream D prototypes (NumPy only; float64 throughout)."""
from __future__ import annotations

import math

import numpy as np


def frames(x: np.ndarray, n: int, hop: int) -> np.ndarray:
    """Frames of length n every hop samples (zero-padded at the end so the last samples are covered)."""
    if len(x) < n:
        x = np.pad(x, (0, n - len(x)))
    count = 1 + int(math.ceil((len(x) - n) / hop))
    pad = (count - 1) * hop + n - len(x)
    if pad > 0:
        x = np.pad(x, (0, pad))
    idx = np.arange(n)[None, :] + hop * np.arange(count)[:, None]
    return x[idx]


def stft_mag(x: np.ndarray, n_fft: int, hop: int) -> np.ndarray:
    """|STFT| with a Hann window, shape (frames, n_fft // 2 + 1)."""
    w = np.hanning(n_fft)
    return np.abs(np.fft.rfft(frames(x, n_fft, hop) * w, axis=1))


def rms_db(x: np.ndarray) -> float:
    r = float(np.sqrt(np.mean(x * x))) if x.size else 0.0
    return 20.0 * math.log10(r) if r > 0 else -math.inf


def spectrum(x: np.ndarray, sr: int, n_fft: int | None = None):
    """Hann-windowed magnitude spectrum of a whole segment, zero-padded to n_fft (a power of two >= the
    segment, at least 4x for interpolation). Returns (freqs, mags)."""
    if n_fft is None:
        n_fft = 1 << int(math.ceil(math.log2(max(len(x), 16) * 4)))
    w = np.hanning(len(x))
    mag = np.abs(np.fft.rfft(x * w, n_fft))
    return np.fft.rfftfreq(n_fft, 1.0 / sr), mag


def peaks(freqs: np.ndarray, mags: np.ndarray, floor_db: float = -50.0, fmin: float = 20.0, fmax: float | None = None):
    """Local maxima above floor_db re the largest, with parabolic (log-magnitude) interpolation.
    Returns a list of (frequency Hz, linear magnitude) sorted by frequency."""
    if fmax is None:
        fmax = freqs[-1]
    m = mags
    top = float(np.max(m)) if m.size else 0.0
    if top <= 0:
        return []
    thr = top * 10 ** (floor_db / 20.0)
    i = np.arange(1, len(m) - 1)
    is_peak = (m[i] > m[i - 1]) & (m[i] >= m[i + 1]) & (m[i] >= thr)
    out = []
    df = freqs[1] - freqs[0]
    for k in i[is_peak]:
        a, b, c = (math.log(max(m[k - 1], 1e-300)), math.log(m[k]), math.log(max(m[k + 1], 1e-300)))
        den = a - 2 * b + c
        p = 0.5 * (a - c) / den if den != 0 else 0.0
        p = max(-0.5, min(0.5, p))
        f = freqs[k] + p * df
        if fmin <= f <= fmax:
            out.append((f, math.exp(b - 0.25 * (a - c) * p)))
    return out


def hpss_masks(S: np.ndarray, time_kernel: int = 17, freq_kernel: int = 81):
    """Median-filtering harmonic/percussive separation (Fitzgerald 2010) on a magnitude spectrogram
    (frames x bins): harmonic = median along time, percussive = median along frequency; soft (Wiener)
    masks. Returns (harmonic mask, percussive mask)."""
    from scipy.ndimage import median_filter
    H = median_filter(S, size=(time_kernel, 1), mode="nearest")
    P = median_filter(S, size=(1, freq_kernel), mode="nearest")
    h2, p2 = H * H, P * P
    den = h2 + p2 + 1e-30
    return h2 / den, p2 / den


def chroma_frames(S: np.ndarray, freqs: np.ndarray, tuning_cents: float = 0.0, fmin: float = 55.0,
                  fmax: float = 5000.0, harmonic_weighting: bool = True, max_peaks: int = 80,
                  octave_exempt: bool = False) -> np.ndarray:
    """Per-frame 12-bin pitch-class profiles (C = 0) from spectral peaks of a magnitude spectrogram.
    Each frame's strongest peaks (at most max_peaks, above -60 dB re the frame maximum) add their magnitude
    to the nearest pitch class with a weight cos^2(pi * deviation in semitones), zero half a semitone away.
    With harmonic_weighting, a peak within 15 cents of the h-th harmonic (h = 2..8) of a lower peak that is
    at least as strong counts 1/h: harmonics of one note (a saw's 5th harmonic is its major third) are
    attenuated, while a chord tone that coincides with a harmonic is kept with reduced weight.
    With octave_exempt, harmonics 2, 4 and 8 are not attenuated: they cannot be told apart from octave
    doublings of a chord tone and carry the same pitch class anyway (key/0.2.0-proto, finding F-D1).
    A4 = 440 Hz * 2^(tuning/1200)."""
    ref = 440.0 * 2 ** (tuning_cents / 1200.0)
    out = np.zeros((len(S), 12))
    for t, row in enumerate(S):
        pk = peaks(freqs, row, floor_db=-60.0, fmin=fmin, fmax=fmax)
        if not pk:
            continue
        f = np.array([p[0] for p in pk])
        a = np.array([p[1] for p in pk])
        if len(f) > max_peaks:
            keep = np.sort(np.argsort(-a)[:max_peaks])
            f, a = f[keep], a[keep]
        w = np.ones(len(f))
        if harmonic_weighting:
            for i in range(1, len(f)):
                g, b = f[:i], a[:i]
                h = np.rint(f[i] / g)
                ok = (b >= a[i]) & (h >= 2) & (h <= 8)
                if octave_exempt:
                    ok &= (h != 2) & (h != 4) & (h != 8)
                if np.any(ok):
                    dev = np.abs(1200.0 * np.log2(f[i] / (np.maximum(h, 1) * g)))
                    hit = ok & (dev <= 15.0)
                    if np.any(hit):
                        w[i] = 1.0 / float(np.min(h[hit]))
        midi = 69.0 + 12.0 * np.log2(f / ref)
        nearest = np.rint(midi)
        weight = a * w * np.cos(np.pi * (midi - nearest)) ** 2
        np.add.at(out[t], (nearest.astype(int) % 12), weight)
    return out


def chroma(x: np.ndarray, sr: int, tuning_cents: float = 0.0, fmin: float = 55.0, fmax: float = 5000.0,
           n_fft: int = 8192, hop: int = 2048, harmonic_weighting: bool = True) -> np.ndarray:
    """Summed chroma_frames of a signal (louder frames weigh more); unnormalised."""
    S = stft_mag(x, n_fft, hop)
    freqs = np.fft.rfftfreq(n_fft, 1.0 / sr)
    return chroma_frames(S, freqs, tuning_cents, fmin, fmax, harmonic_weighting).sum(axis=0)


def tuning_offset_from(S: np.ndarray, freqs: np.ndarray, fmin: float = 55.0, fmax: float = 5000.0) -> float:
    """Global tuning deviation from A440 equal temperament in cents (-50..50): the magnitude-weighted
    circular mean of the peaks' deviations from the nearest semitone."""
    z = 0j
    for row in S:
        for f, a in peaks(freqs, row, floor_db=-40.0, fmin=fmin, fmax=fmax):
            dev = (69.0 + 12.0 * math.log2(f / 440.0)) % 1.0
            z += a * complex(math.cos(2 * math.pi * dev), math.sin(2 * math.pi * dev))
    if abs(z) == 0:
        return 0.0
    c = math.atan2(z.imag, z.real) / (2 * math.pi) * 100.0
    return ((c + 50.0) % 100.0) - 50.0


def tuning_offset(x: np.ndarray, sr: int, fmin: float = 55.0, fmax: float = 5000.0, n_fft: int = 8192, hop: int = 2048) -> float:
    S = stft_mag(x, n_fft, hop)
    return tuning_offset_from(S, np.fft.rfftfreq(n_fft, 1.0 / sr), fmin, fmax)

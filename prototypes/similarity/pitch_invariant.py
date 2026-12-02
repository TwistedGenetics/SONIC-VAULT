"""Pitch-invariant summary vector for candidate generation (A-11, B-13), `pitch-invariant-summary/0.1-proto`.

The pitch-variant check (pitch_variants.py) verifies a pair; it needs candidates first. The 66-d summary
vector (`fp-summary/0.1-proto`) is not pitch-invariant and almost never proposes a +/-12 semitone variant
(RESULTS.md section 4). This vector is meant to stay the same when a sound is transposed:

1. Spectral part (128 values). The whole-file power spectrum in log-frequency bands (1/96 octave,
   30 Hz to 11 kHz, dB relative to the file's maximum, clamped at -60 dB, mean removed). Transposing
   a sound translates this curve along the log-frequency axis (its spectral envelope moves with it,
   as it does in a sampler or a basic pitch shifter), and the magnitude of a Fourier transform does
   not change under translation. The magnitudes of coefficients 1 to 128 are kept, so the pattern of
   harmonics and the shape of the envelope count, but not where they sit. Only content that crosses
   the band edges breaks the invariance: a +/-12 semitone shift moves 1/8 of the band out.
2. Envelope part (32 values, weight 0.5). The level envelope (dB, 23 ms frames) from the first frame
   above -30 dB to the last above -40 dB, resampled to 32 points on a normalised time axis, divided
   by 50. Normalising time makes it invariant to the duration change of a varispeed repitch; gain
   cancels. A trim of the end changes it.
The concatenation is scaled to unit length, so the cosine is the similarity, as for embeddings.

What it is not: a fingerprint (it decides nothing) or an embedding. It is a candidate source only, to
be stored, if adopted, as `feature_vectors` mode `pitch_invariant` (migration 11 section 5). The range,
the 128 coefficients and the envelope weight were chosen on the design seeds 498 and 499 only.
"""
from __future__ import annotations

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view

import pitch_variants as pv

METHOD = "pitch-invariant-summary/0.1-proto"
SR = pv.STORE_SR
FMIN, FMAX, STEPS_PER_OCTAVE = 30.0, 11000.0, 96
CLAMP_DB = 60.0
N_COEFFICIENTS = 128
ENV_POINTS, ENV_WEIGHT = 32, 0.5
ENV_FRAME, ENV_HOP = 512, 128
ENV_ONSET_DB, ENV_END_DB, ENV_FLOOR_DB = -30.0, -40.0, -50.0
DIMENSION = N_COEFFICIENTS + ENV_POINTS
MAX_SECONDS = pv.FP.max_seconds + 1.0      # 11 s: only the start of a long file is read, as in pitch_variants.prepare()


def _unit(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return v / n if n > 0 else v


def log_spectrum(y: np.ndarray) -> np.ndarray:
    """Whole-file power in log-frequency bands, dB relative to the maximum band, clamped."""
    y = np.asarray(y, dtype=np.float64)
    n = max(1 << 15, 1 << int(np.ceil(np.log2(max(len(y), 2)))))
    P = np.abs(np.fft.rfft(y * np.hanning(len(y)), n)) ** 2
    f = np.fft.rfftfreq(n, 1.0 / SR)
    C = np.concatenate([[0.0], np.cumsum((P[1:] + P[:-1]) * 0.5 * np.diff(f))])
    k = int(np.floor(np.log2(FMAX / FMIN) * STEPS_PER_OCTAVE)) + 1
    g = FMIN * 2.0 ** (np.arange(k) / STEPS_PER_OCTAVE)
    e = 2.0 ** (0.5 / STEPS_PER_OCTAVE)
    band = (np.interp(g * e, f, C) - np.interp(g / e, f, C)) / (g * e - g / e)
    peak = float(band.max())
    if peak <= 0.0:
        return np.full(k, -CLAMP_DB)
    return np.maximum(10.0 * np.log10(np.maximum(band, peak * 1e-12) / peak), -CLAMP_DB)


def shift_invariant(L: np.ndarray) -> np.ndarray:
    """Magnitudes of Fourier coefficients 1..N_COEFFICIENTS of the mean-removed curve, unit length."""
    return _unit(np.abs(np.fft.rfft(L - L.mean()))[1:N_COEFFICIENTS + 1])


def envelope_shape(y: np.ndarray) -> np.ndarray:
    return envelope_parts(y)[0]


def envelope_parts(y: np.ndarray) -> tuple[np.ndarray, int, int, int]:
    """(shape, onset frame, end frame, frames): the envelope and the discrete choices behind it."""
    y = np.asarray(y, dtype=np.float64)
    y = np.pad(y, (ENV_FRAME // 2, ENV_FRAME // 2))
    if len(y) < ENV_FRAME:
        y = np.pad(y, (0, ENV_FRAME - len(y)))
    fr = sliding_window_view(y, ENV_FRAME)[::ENV_HOP]
    e = 10.0 * np.log10(np.maximum((fr * fr).mean(axis=1), 1e-20))
    e = np.maximum(e - e.max(), ENV_FLOOR_DB)
    on = int(np.argmax(e > ENV_ONSET_DB))
    end = len(e) - 1 - int(np.argmax(e[::-1] > ENV_END_DB))
    seg = e[on:end + 1] if end > on else e
    shape = np.interp(np.linspace(0.0, len(seg) - 1, ENV_POINTS), np.arange(len(seg)), seg) / -ENV_FLOOR_DB
    return shape, on, end, len(e)


def summary(y: np.ndarray) -> np.ndarray:
    """The vector for mono audio at STORE_SR (pitch_variants.Item.y)."""
    return _unit(np.concatenate([shift_invariant(log_spectrum(y)), ENV_WEIGHT * envelope_shape(y)])).astype(np.float32)


def analysis_signal(x: np.ndarray, sr: int) -> np.ndarray:
    """What summary() reads, exactly as pitch_variants.prepare() makes it (so the evaluated vectors and
    this function agree bit for bit): the mono mix-down (mean of the channels), its first MAX_SECONDS
    (rounded to whole frames at the source rate), resampled to SR with SciPy's polyphase resampler at
    Fraction(SR / sr).limit_denominator(4000), stored as float32."""
    y = pv._mono(x)
    y = y[: int(round(MAX_SECONDS * sr))]
    if sr != SR:
        y = pv._resample(y, SR / sr, 4000)
    return y.astype(np.float32)


def summary_from_audio(x: np.ndarray, sr: int) -> np.ndarray:
    return summary(analysis_signal(x, sr))

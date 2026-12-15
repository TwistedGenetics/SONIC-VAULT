"""Prototype audio fingerprints for near-duplicate detection.

Two methods, both own implementations (no third-party fingerprint code):

* `fingerprint/0.1-proto` (kind "fine", the proposed method): signs of the spectral fine structure.
  Mono, 11025 Hz, Hann 512 (46 ms), hop 64 (5.8 ms), centred frames, linear bins 43 Hz - 5 kHz.
  Level in dB relative to the file's loudest cell, clamped at -50 dB; the fine structure is that
  level minus its +/-3-bin moving average across frequency. One sign bit per cell, and a mask bit
  for cells within 35 dB of the file's loudest cell. Harmonic positions and the "speckle" of noise
  survive gain, sample-rate conversion, mild EQ, lossy coding and moderate noise; they differ between
  two different noise renders, so two hats with the same envelope but different noise do not match.

* `fingerprint-philips/0.1-proto` (kind "philips", the measured baseline): one 32-bit word per frame
  from the signs of band-energy differences across frequency and time (Haitsma and Kalker, ISMIR
  2002), with 33 mel bands, Hann 1024, hop 64, a time lag of 2 frames. Patent status of the published
  scheme is "to verify" (docs/research/similarity/LICENCES.md).

Matching (both kinds): bit agreement over the cells unmasked in both items, maximised over every
time offset (trims) at once by FFT cross-correlation of the +/-1 planes. An offset counts only if the
jointly unmasked cells cover at least half of the smaller item and a quarter of the larger one (so a
pure tone is not "contained" in a pad that has the same partial) and at least `min_cells` cells.
Score = 1 - bit error rate; unrelated material scores about 0.5.

Not designed to match: varispeed (pitch and duration changed together), time-stretch, reversal,
heavy processing. Those need embedding candidates plus verification (doc 02, B-13).

Tuning was done on seeds 98 and 99 only; the evaluation (eval_near_duplicates.py) uses other seeds.
"""
from __future__ import annotations

from dataclasses import dataclass, replace
from fractions import Fraction
from functools import lru_cache

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view
from scipy.ndimage import uniform_filter1d
from scipy.signal import fftconvolve, resample_poly

METHOD_FINE = "fingerprint/0.1-proto"
METHOD_PHILIPS = "fingerprint-philips/0.1-proto"
METHOD_SUMMARY = "fp-summary/0.1-proto"     # summary_vector(); since 15 December 2026 also stored by the app (C++ port, feature_vectors 'spectral')


@dataclass(frozen=True)
class FpParams:
    kind: str = "fine"            # "fine" (proposed) or "philips" (baseline)
    sr: int = 11025
    n_fft: int = 512
    hop: int = 64
    fmin: float = 43.0
    fmax: float = 5000.0
    max_seconds: float = 10.0     # only the start of long files is fingerprinted
    # fine
    clamp_db: float = 50.0
    mask_db: float = 35.0
    smooth_bins: int = 3
    # philips
    n_bands: int = 33
    lag: int = 2
    floor_db: float = 50.0

    @property
    def method(self) -> str:
        return METHOD_FINE if self.kind == "fine" else METHOD_PHILIPS


DEFAULT = FpParams()
PHILIPS = FpParams(kind="philips", n_fft=1024, fmin=40.0)


@dataclass
class Fingerprint:
    sign: np.ndarray            # bool [rows, frames]
    mask: np.ndarray            # bool [rows, frames]: cells that may be compared
    params: FpParams
    duration_s: float

    @property
    def method(self) -> str:
        return self.params.method

    @property
    def frames(self) -> int:
        return int(self.sign.shape[1])

    @property
    def packed_bytes(self) -> int:
        """Size as stored without compression: one sign bit and one mask bit per cell (the
        Philips baseline needs one mask bit per frame, not per cell)."""
        rows, n = self.sign.shape
        mask_bits = n if self.params.kind == "philips" else rows * n
        return int((rows * n + 7) // 8 + (mask_bits + 7) // 8)

    @property
    def sparse_bytes(self) -> int:
        """Size if only the signs of unmasked cells were stored, plus the mask: a computed figure
        (not an implemented format), used to size the store from the measured mask density."""
        rows, n = self.sign.shape
        mask_bits = n if self.params.kind == "philips" else rows * n
        return int((int(self.mask.sum()) + 7) // 8 + (mask_bits + 7) // 8)


@dataclass
class Match:
    score: float                # 1 - bit error rate at the best offset; 0.0 when no offset qualifies
    offset_frames: int          # frame j of a lines up with frame j - offset of b
    overlap_cells: int
    comparable: bool


def _mel(f):
    return 2595.0 * np.log10(1.0 + np.asarray(f, dtype=np.float64) / 700.0)


def _imel(m):
    return 700.0 * (10.0 ** (np.asarray(m, dtype=np.float64) / 2595.0) - 1.0)


@lru_cache(maxsize=8)
def _mel_bank(p: FpParams) -> np.ndarray:
    freqs = np.fft.rfftfreq(p.n_fft, 1.0 / p.sr)
    edges = _imel(np.linspace(_mel(p.fmin), _mel(p.fmax), p.n_bands + 2))
    fb = np.zeros((p.n_bands, len(freqs)))
    for b in range(p.n_bands):
        lo, mid, hi = edges[b], edges[b + 1], edges[b + 2]
        fb[b] = np.clip(np.minimum((freqs - lo) / max(mid - lo, 1e-9), (hi - freqs) / max(hi - mid, 1e-9)), 0.0, None)
        if fb[b].sum() == 0.0:
            fb[b, int(np.argmin(np.abs(freqs - mid)))] = 1.0
    return fb


def to_analysis_rate(x: np.ndarray, sr: int, p: FpParams = DEFAULT) -> np.ndarray:
    y = np.asarray(x, dtype=np.float64)
    if y.ndim == 2:
        y = y.mean(axis=1)
    y = y[: int(round(p.max_seconds * sr))]
    if sr != p.sr:
        frac = Fraction(p.sr, int(sr)).limit_denominator(4000)
        y = resample_poly(y, frac.numerator, frac.denominator)
    return y


def power_spectrogram(x: np.ndarray, sr: int, p: FpParams = DEFAULT) -> np.ndarray:
    """|STFT|^2 [frames, bins] of the mono signal at the analysis rate, centred frames."""
    y = to_analysis_rate(x, sr, p)
    half = p.n_fft // 2
    y = np.pad(y, (half, half))
    if len(y) < p.n_fft:
        y = np.pad(y, (0, p.n_fft - len(y)))
    frames = sliding_window_view(y, p.n_fft)[:: p.hop]
    return np.abs(np.fft.rfft(frames * np.hanning(p.n_fft), axis=1)) ** 2


def _fine(P: np.ndarray, p: FpParams):
    lo = int(np.ceil(p.fmin * p.n_fft / p.sr))
    hi = int(np.floor(p.fmax * p.n_fft / p.sr)) + 1
    P = P[:, lo:hi]
    peak = float(P.max()) if P.size else 0.0
    if peak <= 0.0:
        z = np.zeros((P.shape[1], P.shape[0]), dtype=bool)
        return z, z.copy()
    E = np.maximum(10.0 * np.log10(np.maximum(P, peak * 1e-30) / peak), -p.clamp_db)
    R = E - uniform_filter1d(E, size=2 * p.smooth_bins + 1, axis=1, mode="nearest")
    return (R > 0.0).T, (E >= -p.mask_db).T


def _philips(P: np.ndarray, p: FpParams):
    E = P @ _mel_bank(p).T
    peak = float(E.max()) if E.size else 0.0
    if peak <= 0.0 or E.shape[0] <= p.lag:
        z = np.zeros((p.n_bands - 1, max(0, E.shape[0] - p.lag)), dtype=bool)
        return z, z.copy()
    Edb = 10.0 * np.log10(np.maximum(E, peak * 1e-12))
    total = E.sum(axis=1)
    valid = total >= total.max() * 10.0 ** (-p.floor_db / 10.0)
    D = Edb[:, :-1] - Edb[:, 1:]
    F = D[p.lag:] - D[:-p.lag]
    v = valid[p.lag:] & valid[:-p.lag]
    return (F > 0.0).T, np.repeat(v[None, :], p.n_bands - 1, axis=0)


def fingerprint(x: np.ndarray, sr: int, p: FpParams = DEFAULT) -> Fingerprint:
    P = power_spectrogram(x, sr, p)
    sign, mask = _fine(P, p) if p.kind == "fine" else _philips(P, p)
    return Fingerprint(sign, mask, p, min(x.shape[0] / float(sr), p.max_seconds))


def _plane(fp: Fingerprint) -> np.ndarray:
    return np.where(fp.mask, np.where(fp.sign, 1.0, -1.0), 0.0)


def compare(a: Fingerprint, b: Fingerprint, min_cover_small: float = 0.5, min_cover_large: float = 0.25,
            min_cells: int = 64) -> Match:
    if a.params != b.params:
        raise ValueError("fingerprints from different methods or parameters are never compared")
    ta, tb = int(a.mask.sum()), int(b.mask.sum())
    if ta == 0 or tb == 0:
        return Match(0.0, 0, 0, False)
    ma, mb = a.mask.astype(np.float64), b.mask.astype(np.float64)
    corr = fftconvolve(_plane(a), _plane(b)[:, ::-1], axes=1).sum(axis=0)
    ov = np.rint(fftconvolve(ma, mb[:, ::-1], axes=1).sum(axis=0)).astype(np.int64)
    ok = (ov >= max(min_cells, min_cover_small * min(ta, tb))) & (ov >= min_cover_large * max(ta, tb))
    if not ok.any():
        return Match(0.0, 0, int(ov.max()), False)
    agree = np.full(ov.shape, -1.0)
    agree[ok] = 0.5 + corr[ok] / (2.0 * ov[ok])
    k = int(np.argmax(agree))
    return Match(float(agree[k]), k - (b.frames - 1), int(ov[k]), True)


def summary_vector(x: np.ndarray, sr: int, p: FpParams = PHILIPS) -> np.ndarray:
    """A 66-dimensional unit vector (mean and standard deviation over loud frames of 33 mel-band
    levels, gain removed) used only to test candidate generation by nearest neighbours when no
    embedding model is installed. It is not a fingerprint and decides nothing by itself."""
    E = power_spectrogram(x, sr, p) @ _mel_bank(p).T
    if E.size == 0 or E.max() <= 0:
        return np.zeros(2 * p.n_bands)
    Edb = 10.0 * np.log10(np.maximum(E, E.max() * 1e-6))
    total = E.sum(axis=1)
    loud = total >= total.max() * 10.0 ** (-3.0)
    Edb = Edb[loud]
    mu = Edb.mean(axis=0)
    v = np.concatenate([mu - mu.mean(), Edb.std(axis=0)])
    n = np.linalg.norm(v)
    return v / n if n > 0 else v


def with_params(p: FpParams, **kw) -> FpParams:
    return replace(p, **kw)

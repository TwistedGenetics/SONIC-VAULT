"""Pitch-variant verification prototype (B-13), method `pitch-variant/0.1-proto`.

A pitch variant is the same recording played at another pitch: repitched like a sampler (varispeed:
pitch and duration change together) or pitch-shifted with its duration kept. Until the owner decides
whether such pairs belong to the "near duplicate" kind (ARCHITECTURE.md section 13, decision 7), they
are their own kind, KIND = "pitch_variant": a suggestion for a pair, with a score, the estimated shift
and the likely mode. Nothing here forms groups, and nothing writes anywhere.

Method, for a pair (a, b), all own code apart from NumPy and SciPy:
1. Shift candidates. (i) The log-frequency spectra of the two whole files (1/96 octave, 40 Hz to
   10 kHz, in dB) are cross-correlated over +/-12.5 semitones; the highest local maxima at least
   MIN_SHIFT_ST from zero, refined by a parabola, give up to N_SPECTRAL_CANDIDATES ratios. (ii) The
   duration ratio, if it lies between MIN_SHIFT_ST and MAX_SHIFT_ST semitones (the varispeed case).
2. Restoration. For each candidate ratio r (b's pitch over a's), b is read as if its sample rate were
   r times lower, which lowers its pitch by r and lengthens it by r, and resampled to the fingerprint's
   analysis rate with SciPy's polyphase resampler.
3. Timbre gate. A candidate is kept only if the two log spectra, b's shifted by the candidate,
   correlate by at least RHO_MIN (Pearson, over the overlapping band). Repitching moves the whole
   spectrum, so a copy keeps its spectral envelope; two different harmonic sounds a few semitones
   apart do not. Without this gate, any two harmonic sounds line up their harmonics after the shift
   and the fingerprint cannot tell them apart (the L1 limitation, made worse by the shift search).
4. Verification with the near-duplicate fingerprint (`fingerprint/0.1-proto`, unchanged): the
   restored b is compared with a as it is (varispeed hypothesis: the restored b has a's timing), and
   with its frames resampled in time by 1/r (duration-kept hypothesis). Score = the best fingerprint
   score over the kept candidates and both hypotheses.
5. The shift must explain the pair better than no shift: the score counts only if it is higher than
   the unshifted fingerprint score of the same pair. Otherwise the pair is the near-duplicate
   fingerprint's business (a copy, not a repitch), which keeps the two kinds apart. Without this
   rule a pitch-swept kick, whose spectrum moves in time, matches its own unshifted copy at a small
   "shift" offset in time.
6. Likely mode, from the durations: "varispeed" if the duration ratio implies the estimated shift
   (within MODE_TOLERANCE_ST), "keep_duration" if the durations are equal (within the same
   tolerance), otherwise "unknown" (for example a trimmed copy).
Pairs whose best shift is under MIN_SHIFT_ST are not pitch variants here (they are left to the
near-duplicate fingerprint). RHO_MIN was fixed on the design seeds 398 and 399 only; the score
threshold is chosen on a DEV split and reported on a TEST split (eval_pitch_variants.py).
"""
from __future__ import annotations

from dataclasses import dataclass
from fractions import Fraction

import numpy as np
from scipy.signal import resample_poly

import fingerprint as fpm

METHOD = "pitch-variant/0.1-proto"
# pitch-variant/0.2-proto (E-113): identical verification; only "the shift must beat no shift" changes, from
# a strict comparison (decided by rounding when both scores are 1.0, as the C++ port found) to a margin:
# score - unshifted >= TIE_MARGIN_V02. The margin was chosen before any 0.2 DEV or TEST run, on the design
# seeds 398 and 399 only (2 originals per family): the first value, 0.01, dropped 11 of 510 true pitch
# variants (margins 4e-16 to 0.009) and 2 of 10 accepted negatives; 0.001 drops 3 of 510 (margins 4e-16,
# 5e-4, 8e-4) and the one near tie among the negatives (a trimmed copy at 9e-5). It is far above rounding
# (about 1e-16). 0.1 stays frozen.
METHOD_V02 = "pitch-variant/0.2-proto"
TIE_MARGIN_V02 = 0.001
KIND = "pitch_variant"
STORE_SR = 22050                  # each item is kept as mono float32 at this rate for verification
MIN_SHIFT_ST = 0.5
MAX_SHIFT_ST = 12.5
LOG_FMIN, LOG_FMAX, LOG_STEPS_PER_OCTAVE = 40.0, 10000.0, 96
LOG_CLAMP_DB = 60.0
N_SPECTRAL_CANDIDATES = 3
RHO_MIN = 0.9
MODE_TOLERANCE_ST = 0.3
FP = fpm.DEFAULT


@dataclass
class Item:
    y: np.ndarray                 # mono float32 at STORE_SR (at most FP.max_seconds + 1 s)
    duration_s: float             # of the whole file
    fp: fpm.Fingerprint           # fingerprint/0.1-proto of the item itself
    logspec: np.ndarray           # dB, LOG_STEPS_PER_OCTAVE steps per octave from LOG_FMIN


@dataclass
class PitchMatch:
    score: float                  # best fingerprint score after restoration; 0.0 if no candidate is kept
    semitones: float              # estimated shift of b relative to a (positive: b is higher)
    mode: str                     # likely mode from the durations: "varispeed", "keep_duration", "unknown"
    matched_as: str               # the fingerprint hypothesis that scored best
    source: str                   # where the winning ratio came from: "spectrum" or "duration"
    rho: float                    # log-spectrum correlation at the winning shift
    candidates: int               # candidates proposed
    kept: int                     # candidates that passed the timbre gate
    unshifted: float = 0.0        # the plain fingerprint score of the pair, without any shift
    kind: str = KIND

    @property
    def effective(self) -> float:
        """The score as a pitch variant: 0 unless a shift of at least MIN_SHIFT_ST was verified and
        explains the pair better than no shift."""
        return self.score if abs(self.semitones) >= MIN_SHIFT_ST and self.score > self.unshifted else 0.0

    @property
    def effective_v02(self) -> float:
        """pitch-variant/0.2-proto: as `effective`, but the shift must beat no shift by TIE_MARGIN_V02."""
        return effective_v02(self.score, self.semitones, self.unshifted)


def effective_v02(score: float, semitones: float, unshifted: float) -> float:
    """pitch-variant/0.2-proto's score as a pitch variant (the C++ port computes the same expression)."""
    return score if abs(semitones) >= MIN_SHIFT_ST and score - unshifted >= TIE_MARGIN_V02 else 0.0


def relation(effective_score: float, mode: str, threshold: float) -> str:
    """How a verified pair is shown (owner decisions D-43 to D-45): "repitched_copy" when the durations scale
    with the shift (mode varispeed), "same_sound_other_note" otherwise, "none" below the threshold."""
    if effective_score < threshold or effective_score <= 0.0:
        return "none"
    return "repitched_copy" if mode == "varispeed" else "same_sound_other_note"


def _mono(x: np.ndarray) -> np.ndarray:
    x = np.asarray(x, dtype=np.float64)
    return x.mean(axis=1) if x.ndim == 2 else x


def _resample(y: np.ndarray, factor: float, max_den: int = 1000) -> np.ndarray:
    """y resampled by `factor` (output length about factor * input length), polyphase."""
    frac = Fraction(factor).limit_denominator(max_den)
    if frac.numerator == frac.denominator:
        return y
    return resample_poly(y, frac.numerator, frac.denominator)


def _log_grid() -> np.ndarray:
    k = int(np.floor(np.log2(LOG_FMAX / LOG_FMIN) * LOG_STEPS_PER_OCTAVE)) + 1
    return LOG_FMIN * 2.0 ** (np.arange(k) / LOG_STEPS_PER_OCTAVE)


def log_spectrum(y: np.ndarray, sr: int = STORE_SR) -> np.ndarray:
    """Whole-file power spectrum averaged into log-frequency bands, in dB relative to its maximum."""
    n = max(1 << 15, 1 << int(np.ceil(np.log2(max(len(y), 2)))))
    P = np.abs(np.fft.rfft(y * np.hanning(len(y)), n)) ** 2
    f = np.fft.rfftfreq(n, 1.0 / sr)
    C = np.concatenate([[0.0], np.cumsum((P[1:] + P[:-1]) * 0.5 * np.diff(f))])
    g = _log_grid()
    edge = 2.0 ** (0.5 / LOG_STEPS_PER_OCTAVE)
    lo, hi = g / edge, g * edge
    band = (np.interp(hi, f, C) - np.interp(lo, f, C)) / (hi - lo)
    peak = band.max()
    if peak <= 0.0:
        return np.full(g.shape, -LOG_CLAMP_DB)
    return np.maximum(10.0 * np.log10(np.maximum(band, peak * 1e-12) / peak), -LOG_CLAMP_DB)


def _fingerprint_restored(y: np.ndarray, r: float) -> fpm.Fingerprint:
    """Fingerprint of y read at a sample rate r times lower (pitch / r, duration * r)."""
    sig = _resample(y, FP.sr * r / STORE_SR)
    sig = sig[: int(round(FP.max_seconds * FP.sr))]
    return fpm.fingerprint(sig, FP.sr, FP)


def prepare(x: np.ndarray, sr: int) -> Item:
    y = _mono(x)
    duration = y.shape[0] / float(sr)
    y = y[: int(round((FP.max_seconds + 1.0) * sr))]
    if sr != STORE_SR:
        y = _resample(y, STORE_SR / sr, 4000)
    y = y.astype(np.float32)
    return Item(y, duration, _fingerprint_restored(y.astype(np.float64), 1.0), log_spectrum(y.astype(np.float64)))


def shift_candidates(a: Item, b: Item) -> list[tuple[float, str]]:
    """(semitones of b relative to a, source) candidates, strongest spectral ones first."""
    La, Lb = a.logspec, b.logspec
    steps = LOG_STEPS_PER_OCTAVE / 12.0
    smax = int(np.ceil(MAX_SHIFT_ST * steps))
    shifts = np.arange(-smax, smax + 1)
    corr = np.full(shifts.shape, -np.inf)
    n = len(La)
    for i, s in enumerate(shifts):                     # Lb[k + s] ~ La[k]
        lo, hi = max(0, -s), min(n, n - s)
        if hi - lo < 2 * LOG_STEPS_PER_OCTAVE:           # at least two octaves of overlap
            continue
        u, v = La[lo:hi], Lb[lo + s:hi + s]
        su, sv = u.std(), v.std()
        if su > 0 and sv > 0:
            corr[i] = float(np.mean((u - u.mean()) * (v - v.mean())) / (su * sv))
    out: list[tuple[float, str]] = []
    peaks = [i for i in range(1, len(shifts) - 1)
             if np.isfinite(corr[i]) and corr[i] >= corr[i - 1] and corr[i] >= corr[i + 1]]
    peaks.sort(key=lambda i: -corr[i])
    for i in peaks:
        c0, c1, c2 = corr[i - 1], corr[i], corr[i + 1]
        den = c0 - 2 * c1 + c2
        d = 0.5 * (c0 - c2) / den if np.isfinite(den) and den < 0 else 0.0
        st = (shifts[i] + float(np.clip(d, -0.5, 0.5))) / steps
        if MIN_SHIFT_ST <= abs(st) <= MAX_SHIFT_ST:
            out.append((st, "spectrum"))
        if len(out) == N_SPECTRAL_CANDIDATES:
            break
    if b.duration_s > 0:
        st = 12.0 * np.log2(a.duration_s / b.duration_s)
        if MIN_SHIFT_ST <= abs(st) <= MAX_SHIFT_ST:
            out.append((float(st), "duration"))
    return out


def spectral_correlation(a: Item, b: Item, semitones: float) -> float:
    """Pearson correlation of a's log spectrum with b's shifted down by `semitones`, over the overlap."""
    La, Lb = a.logspec, b.logspec
    n = len(La)
    k = np.arange(n, dtype=np.float64)
    kb = k + semitones * LOG_STEPS_PER_OCTAVE / 12.0
    ok = (kb >= 0.0) & (kb <= n - 1)
    if ok.sum() < 2 * LOG_STEPS_PER_OCTAVE:
        return -1.0
    u, v = La[ok], np.interp(kb[ok], k, Lb)
    su, sv = u.std(), v.std()
    return float(np.mean((u - u.mean()) * (v - v.mean())) / (su * sv)) if su > 0 and sv > 0 else -1.0


def likely_mode(a: Item, b: Item, semitones: float) -> str:
    if a.duration_s <= 0 or b.duration_s <= 0:
        return "unknown"
    d = 12.0 * np.log2(a.duration_s / b.duration_s)
    if abs(d - semitones) <= MODE_TOLERANCE_ST:
        return "varispeed"
    if abs(d) <= MODE_TOLERANCE_ST:
        return "keep_duration"
    return "unknown"


def _warp_frames(fp: fpm.Fingerprint, factor: float) -> fpm.Fingerprint:
    """The fingerprint with its time axis shrunk by `factor` (nearest frame)."""
    m = int(np.floor((fp.frames - 1) / factor)) + 1
    idx = np.minimum(np.rint(np.arange(m) * factor).astype(np.int64), fp.frames - 1)
    return fpm.Fingerprint(fp.sign[:, idx], fp.mask[:, idx], fp.params, fp.duration_s / factor)


def verify(a: Item, b: Item) -> PitchMatch:
    cands = shift_candidates(a, b)
    best = PitchMatch(0.0, 0.0, "unknown", "", "", -1.0, len(cands), 0)
    kept = 0
    for st, src in cands:
        rho = spectral_correlation(a, b, st)
        if rho < RHO_MIN:
            continue
        kept += 1
        r = 2.0 ** (st / 12.0)
        fb = _fingerprint_restored(b.y.astype(np.float64), r)
        for hyp, f in (("varispeed", fb), ("keep_duration", _warp_frames(fb, r))):
            m = fpm.compare(a.fp, f)
            if m.comparable and m.score > best.score:
                best = PitchMatch(m.score, st, likely_mode(a, b, st), hyp, src, rho, len(cands), 0)
    best.kept = kept
    best.unshifted = fpm.compare(a.fp, b.fp).score
    return best


def suggestion(a_name: str, b_name: str, m: PitchMatch, threshold: float) -> dict | None:
    """A pair suggestion for review, or None. Never a group: pitch variants are not grouped."""
    if m.effective < threshold:
        return None
    return {"kind": KIND, "method": METHOD, "a": a_name, "b": b_name, "score": round(m.score, 4),
            "semitones": round(m.semitones, 2), "mode": m.mode, "threshold": threshold, "automatic_action": None}

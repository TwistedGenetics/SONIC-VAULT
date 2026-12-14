"""Pitch, octave-error and root-note prototypes (Stream D).

Method versions:
    pitch-track/0.1.0-proto   pYIN-style probabilistic YIN with Viterbi smoothing. An independent
                              implementation from the published description (Mauch & Dixon 2014); not
                              compared with the reference implementation.
    polyphony/0.1.0-proto     single pitch versus chord or inharmonic sound, from spectral peaks and the
                              harmonic series of the estimated f0 (answers SV-R04's false tonal chord).
    octave-check/0.1.0-proto  evidence that a given f0 (from any source) is an octave too high or too low,
                              or that the octave is undetermined (octave-stacked partials).
    root-note/0.1.0-proto     settled pitch after glides (808 drops), main pitch, root MIDI note and cents,
                              with gates; uses the three methods above.

Conventions: MIDI 69 = A4 = 440 Hz; stored values are MIDI numbers, never note names (D-12). Scores are raw
and uncalibrated. Thresholds are provisional, chosen on generated development material.

Versions (0.1.0-proto stays selectable and unchanged; 0.2.0-proto is the default):
    pitch-track/0.2.0-proto   search floor 25 Hz instead of 30 Hz (finding F-D6: a 30 Hz sine was refused).
    polyphony/0.2.0-proto     a missing harmonic 1 with every partial on a multiple of 2 or 3 of f0 and none
                              on 5 or 7 is a fifth dyad (finding F-D5: C3 + G3 read as C2), 'chord_suspected'.
    octave-check/0.2.0-proto  a partial one octave below f0 at -30 to -10 dB re the strongest harmonic is
                              'weak_fundamental' (finding F-D4: a sub 20 dB under its 2nd harmonic read an
                              octave up and was called consistent). Which octave is the root is an open owner
                              question, so the root-note method reports the pitch class and no octave.
    root-note/0.2.0-proto     uses the three above, and refines the settled f0 from the energy-weighted
                              harmonic partials of the settled segment at the input rate (finding F-D3: a +5
                              cent bias near 1 kHz from YIN lag interpolation at 22.05 kHz).

Version 0.3.0-proto (the default; 0.1.0-proto and 0.2.0-proto stay selectable and unchanged):
    root-note/0.3.0-proto     uses pitch-track, polyphony and octave-check 0.2.0-proto. The settled run is no
                              longer simply the last stable run: a later run whose pitch is within 30 cents of
                              an integer multiple k >= 2 of the dominant run's pitch (the run with the most
                              energy) and that carries less energy than it is a harmonic lock of the tracker,
                              not a new pitch, and is skipped (finding F-D15: a low-passed wide Reese at MIDI
                              24 read as MIDI 58, its 7th harmonic, from a 70 ms lock in the release tail). The
                              skipped runs are reported in RootResult.harmonic_locks.

Version 0.4.0-proto (the default; 0.1.0-proto to 0.3.0-proto stay selectable and unchanged):
    root-note/0.4.0-proto     0.3.0 plus the Review 02 policy "preserve alternative octave candidates for
                              weak-fundamental and Reese basses" (D-35, E-115). Whenever a pitch is found (gate
                              'ok' or 'octave_ambiguous'), RootResult.octave_candidates lists the reported note and
                              the notes one octave below and above it, each with its evidence from the settled
                              segment's partials: the share of partial energy on that note's harmonics
                              (explained, which can only grow towards lower octaves) and the level of the partial
                              at that note's frequency in dB re the strongest partial (None when there is none).
                              The chosen root, the gates and every other field are those of 0.3.0.

Version 0.5.0-proto (the default; 0.1.0-proto to 0.4.0-proto stay selectable and unchanged):
    root-note/0.5.0-proto     0.4.0 plus octave candidates when the note is refused (finding F-D27: wide Reese basses
                              refused as 'atonal', where the tracker finds no voiced run, or as 'not_single_pitch',
                              where the detuning reads as inharmonic, had no candidates). On those two gates only, the
                              candidates of 0.4.0 are given around the centre of the detuned cluster at the lowest strong
                              partial (within 20 dB of the strongest, from 25 Hz; energy-weighted mean log-frequency of the
                              partials within 120 cents above it), when the material is one detuned harmonic series: the
                              partials within 60 cents of that centre's harmonics carry at least 0.95 of the partial
                              energy, and the spectrum is not noise-like (flatness, 20 Hz to 5 kHz, below 0.05). The gate,
                              the root (none) and every other field are those of 0.4.0: the candidates are evidence, not a
                              decision. Development (wide Reese, 7 to 13 saws, +/-26 to +/-45 cents, plain and low-passed):
                              explained 0.997 or more on the cluster centre; chords, detuned chords and dyads 0.874 at most;
                              white noise flatness 0.56. Development material only; never fresh10.

Version 0.6.0-proto (the default; 0.1.0-proto to 0.5.0-proto stay selectable and unchanged):
    root-note/0.6.0-proto     0.5.0 plus a harmonic-of-the-series check (finding F-D29: fresh10's wide Reese at MIDI 37,
                              12 saws +/-40 cents, was reported as MIDI 56, its third harmonic, with gate ok: the tracker
                              locked onto h = 3 of a smeared fundamental; its only voiced run was 0.06 s of the release).
                              When a pitch is measured (gate ok or octave_ambiguous), and the whole analysed sound (the
                              first MAX_SECONDS, as on the atonal gate) is one detuned harmonic series (as in 0.5.0: the centre of
                              the detuned cluster at the lowest strong partial explains at least 0.95 within 60 cents, the
                              flatness is below 0.05), and the measured pitch lies within 50 cents of h times that centre
                              (h = 2 to 5) while explaining at least SERIES_HARMONIC_GAP (0.2) less, the measured pitch is a
                              harmonic of the series and the candidates are those of the centre: for h = 3 or 5 the gate
                              becomes 'series_harmonic' (no root, no pitch class); for h = 2 or 4 (an octave of the centre)
                              it becomes 'octave_ambiguous' (no root; the pitch class, which is the centre's, stays). Development (fresh10 wide Reese, development material
                              since 14 December): the failing case has ratio 2.98, explained 0.218 against 0.999; every case
                              read correctly has ratio 1.00 and equal shares. Development material only; never fresh11.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np
from scipy.signal import resample_poly

from . import spectral

TRACK_V010, TRACK_V020 = "pitch-track/0.1.0-proto", "pitch-track/0.2.0-proto"
POLY_V010, POLY_V020 = "polyphony/0.1.0-proto", "polyphony/0.2.0-proto"
OCT_V010, OCT_V020 = "octave-check/0.1.0-proto", "octave-check/0.2.0-proto"
ROOT_V010, ROOT_V020, ROOT_V030 = "root-note/0.1.0-proto", "root-note/0.2.0-proto", "root-note/0.3.0-proto"
ROOT_V040 = "root-note/0.4.0-proto"
ROOT_V050 = "root-note/0.5.0-proto"
ROOT_V060 = "root-note/0.6.0-proto"
TRACK_VERSION, POLYPHONY_VERSION, OCTAVE_VERSION, ROOT_VERSION = TRACK_V020, POLY_V020, OCT_V020, ROOT_V060
# root-note version -> the versions of the methods it uses
ROOT_USES = {ROOT_V010: (TRACK_V010, POLY_V010, OCT_V010), ROOT_V020: (TRACK_V020, POLY_V020, OCT_V020),
             ROOT_V030: (TRACK_V020, POLY_V020, OCT_V020), ROOT_V040: (TRACK_V020, POLY_V020, OCT_V020),
             ROOT_V050: (TRACK_V020, POLY_V020, OCT_V020), ROOT_V060: (TRACK_V020, POLY_V020, OCT_V020)}
TRACK_FMIN = {TRACK_V010: 30.0, TRACK_V020: 25.0}


def _check(version, allowed):
    if version not in allowed:
        raise ValueError(f"unknown method version {version}")

ANALYSIS_SR = 22050
FMIN, FMAX = 30.0, 2000.0
W = 1024                 # YIN integration window (46 ms at 22.05 kHz)
HOP = 256                # 11.6 ms
N_THRESHOLDS = 100
BETA_A, BETA_B = 2.0, 18.0     # pYIN threshold prior, mean 0.1
ABSOLUTE_MIN_PROB = 0.01
SWITCH_PROB = 0.01
MAX_JUMP_CENTS = 500.0
JUMP_FLOOR = 1e-8

# ---- pitch track ---------------------------------------------------------------------------------------


def _resample(x: np.ndarray, sr: int):
    if sr == ANALYSIS_SR:
        return x
    g = math.gcd(int(sr), ANALYSIS_SR)
    return resample_poly(x, ANALYSIS_SR // g, int(sr) // g)


def cmndf_frames(x: np.ndarray, sr: int = ANALYSIS_SR, fmin: float = FMIN):
    """Cumulative-mean-normalised difference (YIN, de Cheveigne & Kawahara 2002) for frames of x every HOP
    samples, lags up to sr / fmin. Returns (d' of shape (frames, max_lag + 1), frame start indices, max_lag)."""
    max_lag = int(math.ceil(sr / fmin))
    n = W + max_lag
    if len(x) < n:
        x = np.pad(x, (0, n - len(x)))
    starts = np.arange(0, len(x) - n + 1, HOP)
    F = x[starts[:, None] + np.arange(n)[None, :]]
    m = 1 << int(math.ceil(math.log2(n + W)))
    A = np.fft.rfft(F[:, :W], m, axis=1)
    B = np.fft.rfft(F, m, axis=1)
    r = np.fft.irfft(np.conj(A) * B, m, axis=1)[:, : max_lag + 1]
    sq = np.concatenate([np.zeros((len(F), 1)), np.cumsum(F * F, axis=1)], axis=1)
    e0 = sq[:, W][:, None]
    lags = np.arange(max_lag + 1)
    et = sq[:, lags + W] - sq[:, lags]
    d = np.maximum(e0 + et - 2.0 * r, 0.0)
    d[:, 0] = 0.0
    cs = np.cumsum(d[:, 1:], axis=1)
    dn = np.ones_like(d)
    with np.errstate(divide="ignore", invalid="ignore"):
        dn[:, 1:] = np.where(cs > 0, d[:, 1:] * lags[1:] / cs, 1.0)
    return dn, starts, max_lag


def _threshold_prior():
    s = np.arange(1, N_THRESHOLDS + 1) / N_THRESHOLDS
    p = s ** (BETA_A - 1) * (1 - s + 1e-12) ** (BETA_B - 1)
    return s, p / p.sum()


def frame_candidates(dn_row: np.ndarray, sr: int = ANALYSIS_SR):
    """pYIN-style candidates for one frame: [(f0 Hz, probability), ...]. Each threshold s of the prior
    gives its mass to the first trough below s; when no trough is below s, ABSOLUTE_MIN_PROB of its mass
    goes to the deepest trough."""
    min_lag = max(2, int(math.floor(sr / FMAX)))
    max_lag = len(dn_row) - 2
    v = dn_row
    i = np.arange(min_lag, max_lag)
    trough = i[(v[i] < v[i - 1]) & (v[i] <= v[i + 1])]
    if len(trough) == 0:
        return []
    s, p = _threshold_prior()
    probs = np.zeros(len(trough))
    vals = v[trough]
    running_min = np.minimum.accumulate(vals)
    prev_min = np.concatenate([[np.inf], running_min[:-1]])
    for k in range(len(trough)):
        if vals[k] < prev_min[k]:
            hi = min(prev_min[k], 1.0)
            probs[k] += p[(s > vals[k]) & (s <= hi)].sum()
    deepest = int(np.argmin(vals))
    probs[deepest] += ABSOLUTE_MIN_PROB * p[s <= vals.min()].sum()
    out = []
    for k in np.nonzero(probs > 1e-6)[0]:
        t = int(trough[k])
        y0, y1, y2 = v[t - 1], v[t], v[t + 1]
        den = y0 - 2 * y1 + y2
        tt = t + (0.5 * (y0 - y2) / den if abs(den) > 1e-12 else 0.0)
        out.append((sr / tt, float(probs[k])))
    return out


@dataclass
class Track:
    method: str
    times: np.ndarray          # frame centre times (s)
    f0: np.ndarray             # Hz, NaN when unvoiced
    voiced_prob: np.ndarray    # total candidate probability per frame
    rms_db: np.ndarray         # frame RMS (dBFS) of the analysed signal


def track(x: np.ndarray, sr: int, version: str = TRACK_VERSION) -> Track:
    """pYIN-style f0 track: per-frame candidates, then Viterbi over (candidates + one unvoiced state) with
    voicing switches of probability SWITCH_PROB and pitch jumps weighted by a triangle of half-width
    MAX_JUMP_CENTS (larger jumps, octave jumps included, get JUMP_FLOOR)."""
    _check(version, TRACK_FMIN)
    y = _resample(np.asarray(x, dtype=float), sr)
    dn, starts, max_lag = cmndf_frames(y, fmin=TRACK_FMIN[version])
    cands = [frame_candidates(row) for row in dn]
    centre = starts + (W + max_lag) / 2.0
    times = centre / ANALYSIS_SR
    rms = np.array([spectral.rms_db(y[s:s + W + max_lag]) for s in starts])
    T = len(cands)
    log_stay, log_switch = math.log(1 - SWITCH_PROB), math.log(SWITCH_PROB)
    # states per frame: candidates, then the unvoiced state (last)
    prev_score = None
    back = []
    for t in range(T):
        c = cands[t]
        pv = sum(p for _, p in c)
        emis = [math.log(max(p, 1e-12)) for _, p in c] + [math.log(max(1.0 - pv, 1e-3))]
        if prev_score is None:
            score = np.array(emis)
            back.append(np.full(len(emis), -1))
        else:
            pc = cands[t - 1]
            nprev = len(pc)
            score = np.empty(len(emis))
            bp = np.empty(len(emis), dtype=int)
            for j in range(len(emis)):
                if j < len(c):                      # to a voiced candidate
                    f = c[j][0]
                    best, arg = prev_score[nprev] + log_switch, nprev
                    for i in range(nprev):
                        dc = abs(1200.0 * math.log2(f / pc[i][0]))
                        w = max(1.0 - dc / MAX_JUMP_CENTS, JUMP_FLOOR)
                        sc = prev_score[i] + log_stay + math.log(w)
                        if sc > best:
                            best, arg = sc, i
                else:                               # to unvoiced
                    best, arg = prev_score[nprev] + log_stay, nprev
                    for i in range(nprev):
                        sc = prev_score[i] + log_switch
                        if sc > best:
                            best, arg = sc, i
                score[j] = best + emis[j]
                bp[j] = arg
            back.append(bp)
        prev_score = score
    f0 = np.full(T, np.nan)
    if T:
        j = int(np.argmax(prev_score))
        for t in range(T - 1, -1, -1):
            if j < len(cands[t]):
                f0[t] = cands[t][j][0]
            j = back[t][j]
    vp = np.array([sum(p for _, p in c) for c in cands])
    return Track(version, times, f0, vp, rms)


# ---- spectral evidence ---------------------------------------------------------------------------------

@dataclass
class Partials:
    freqs: np.ndarray
    mags: np.ndarray           # linear, normalised to the strongest = 1
    resolution_hz: float


def partials(seg: np.ndarray, sr: int, floor_db: float = -40.0, fmax: float = 5000.0) -> Partials:
    n_fft = max(1 << 15, 1 << int(math.ceil(math.log2(len(seg) * 4))))
    freqs, mags = spectral.spectrum(seg, sr, n_fft)
    pk = spectral.peaks(freqs, mags, floor_db=floor_db, fmin=20.0, fmax=min(fmax, 0.45 * sr))
    if not pk:
        return Partials(np.array([]), np.array([]), sr / len(seg))
    f = np.array([p[0] for p in pk])
    a = np.array([p[1] for p in pk])
    return Partials(f, a / a.max(), 2.0 * sr / len(seg))


def _near(P: Partials, target: float, cents_tol: float = 30.0) -> float:
    """Magnitude of the strongest partial within cents_tol (or 1.5 analysis bins) of target; 0 if none."""
    if target <= 0 or not len(P.freqs):
        return 0.0
    tol_hz = max(target * (2 ** (cents_tol / 1200.0) - 1.0), 0.75 * P.resolution_hz)
    m = np.abs(P.freqs - target) <= tol_hz
    return float(P.mags[m].max()) if np.any(m) else 0.0


def explained(P: Partials, f0: float, cents_tol: float = 30.0) -> float:
    """Fraction of partial energy within cents_tol (or 1.5 bins) of a harmonic of f0 (h >= 1)."""
    if not len(P.freqs) or f0 <= 0:
        return 0.0
    h = np.maximum(np.rint(P.freqs / f0), 1)
    tol = np.maximum(h * f0 * (2 ** (cents_tol / 1200.0) - 1.0), 0.75 * P.resolution_hz)
    ok = np.abs(P.freqs - h * f0) <= tol
    e = P.mags ** 2
    return float(e[ok].sum() / e.sum())


@dataclass
class PolyphonyResult:
    method: str
    verdict: str                     # 'single_pitch' | 'chord_suspected' | 'inharmonic' | 'no_partials'
    explained: float = 0.0
    lowest_strong_harmonic: int | None = None


def polyphony(seg: np.ndarray, sr: int, f0: float, version: str = POLYPHONY_VERSION) -> PolyphonyResult:
    """single_pitch when the harmonics of f0 explain >= 80 % of the partial energy and a strong partial
    (>= -20 dB) sits on harmonic 1 or 2. A chord's partials are often all harmonics of a low common
    subharmonic (C-E-G = harmonics 4, 5, 6 of C two octaves down), so a lowest strong harmonic of 3 or more
    is 'chord_suspected'; explained < 80 % is 'inharmonic' (or a chord whose ratios are not simple).
    0.2.0-proto adds the fifth dyad: harmonic 1 absent (below -30 dB), every partial above -40 dB on a
    multiple of 2 or 3 of f0, and nothing on harmonics 5 and 7 although they are in range: two notes a fifth
    apart (C3 + G3 = harmonics 2 and 3 of C2), 'chord_suspected'. A missing-fundamental tone keeps its
    5th harmonic and stays a single pitch."""
    _check(version, (POLY_V010, POLY_V020))
    P = partials(seg, sr)
    if not len(P.freqs):
        return PolyphonyResult(version, "no_partials")
    ex = explained(P, f0)
    h = np.maximum(np.rint(P.freqs / f0), 1).astype(int)
    tol = np.maximum(h * f0 * (2 ** (30 / 1200.0) - 1.0), 0.75 * P.resolution_hz)
    on = np.abs(P.freqs - h * f0) <= tol
    strong = on & (P.mags >= 0.1)
    lowest = int(h[strong].min()) if np.any(strong) else None
    if ex < 0.8:
        v = "inharmonic"
    elif lowest is None or lowest >= 3:
        v = "chord_suspected"
    elif version != POLY_V010 and _fifth_dyad(P, f0, h, on):
        v = "chord_suspected"
    else:
        v = "single_pitch"
    return PolyphonyResult(version, v, ex, lowest)


def _fifth_dyad(P: Partials, f0: float, h: np.ndarray, on: np.ndarray) -> bool:
    fmax = min(5000.0, float(P.freqs.max()) * 1.05)
    if 7 * f0 > fmax:
        return False                                   # harmonics 5 and 7 not observable
    if _near(P, f0) >= 10 ** (-30 / 20):
        return False                                   # harmonic 1 present
    present = on & (P.mags >= 10 ** (-40 / 20))
    hs = set(int(k) for k in h[present])
    if not hs or any(k % 2 and k % 3 for k in hs):
        return False                                   # a partial off the 2-or-3 lattice (5, 7, 11, ...)
    return 5 not in hs and 7 not in hs


@dataclass
class OctaveCheck:
    method: str
    verdict: str        # 'consistent' | 'suspect_high' | 'suspect_low' | 'ambiguous' | 'inconsistent' | 'no_partials'
    shift_semitones: int | None = None       # suggested correction: -12, 0, +12, or None
    sub_ratio: float | None = None           # energy at odd multiples of f/2 re multiples of f
    odd_ratio: float | None = None           # energy at odd multiples of f re all multiples of f
    explained: float | None = None
    evidence: dict = field(default_factory=dict)


SUB_RATIO_MIN = 0.1
ODD_RATIO_MAX = 0.05
WEAK_FUNDAMENTAL_DB = -30.0      # 0.2.0-proto; above -10 dB the sub_ratio rule (suspect_high) applies first


def octave_check(seg: np.ndarray, sr: int, f0: float, version: str = OCTAVE_VERSION) -> OctaveCheck:
    """Is f0 (from any source: a detector, a name, sampler metadata) the fundamental, or an octave off?

    suspect_high  f0 is likely an octave too high: partials at odd multiples of f0/2 (sub_ratio >= 0.1)
                  and f0/2 explains >= 90 % of the partial energy.
    suspect_low   f0 is likely an octave too low: almost no energy at odd multiples of f0 (odd_ratio <=
                  0.05) and 2 f0 explains >= 80 %.
    ambiguous     the partials are an octave stack (all strong partials at f_low 2^j, at least 3 of them,
                  the lowest not the strongest): the pitch class is defined, the octave is not.
    inconsistent  f0's harmonics explain < 80 % of the partial energy (wrong pitch class, chord, inharmonic).
    weak_fundamental  (0.2.0-proto) a partial one octave below f0 at -30 to -10 dB re the strongest harmonic
                  of f0, with f0/2 explaining >= 90 %: the physical fundamental is weak; which octave is the
                  root is undetermined (owner question), so no shift is suggested.
    Order of the tests: ambiguous, suspect_high, inconsistent, suspect_low, weak_fundamental (0.2.0),
    consistent (an f0 an octave too high explains only the even harmonics, so suspect_high is tested before
    inconsistent).
    """
    _check(version, (OCT_V010, OCT_V020))
    P = partials(seg, sr)
    if not len(P.freqs):
        return OctaveCheck(version, "no_partials")
    fmax = min(5000.0, 0.45 * sr)
    K = max(1, min(16, int(fmax / f0)))
    on = np.array([_near(P, k * f0) for k in range(1, K + 1)])
    half = np.array([_near(P, (k - 0.5) * f0) for k in range(1, K + 1)])
    e_on = float(np.sum(on ** 2))
    sub = float(np.sum(half ** 2) / e_on) if e_on > 0 else math.inf
    odd = float(np.sum(on[0::2] ** 2) / e_on) if e_on > 0 else 0.0
    ex = explained(P, f0)
    ex_half, ex_double = explained(P, f0 / 2.0), explained(P, 2.0 * f0)
    strong = P.mags >= 10 ** (-30 / 20)
    fs, ms = P.freqs[strong], P.mags[strong]
    stack = False
    if len(fs) >= 3:
        flow = fs.min()
        j = np.log2(fs / flow)
        stack = bool(np.all(np.abs(j - np.rint(j)) * 1200.0 <= 30.0)) and ms[np.argmin(fs)] < ms.max() * 0.5
    ev = {"explained_half": ex_half, "explained_double": ex_double, "octave_stack": stack, "partials": int(len(P.freqs))}
    res = OctaveCheck(version, "consistent", 0, sub, odd, ex, ev)
    half_db = 20 * math.log10(half[0] / on.max()) if half[0] > 0 and on.max() > 0 else -math.inf
    if version != OCT_V010:
        ev["sub_octave_db"] = half_db
    if stack:
        res.verdict, res.shift_semitones = "ambiguous", None
    elif sub >= SUB_RATIO_MIN and ex_half >= 0.9 and f0 / 2.0 >= FMIN * 0.5:
        res.verdict, res.shift_semitones = "suspect_high", -12
    elif ex < 0.8:
        res.verdict, res.shift_semitones = "inconsistent", None
    elif odd <= ODD_RATIO_MAX and ex_double >= 0.8:
        res.verdict, res.shift_semitones = "suspect_low", 12
    elif version != OCT_V010 and WEAK_FUNDAMENTAL_DB <= half_db and ex_half >= 0.9:
        res.verdict, res.shift_semitones = "weak_fundamental", None
    return res


# ---- root note -----------------------------------------------------------------------------------------

STABLE_STEP_CENTS = 20.0     # frame-to-frame change inside a stable run
MIN_RUN_SECONDS = 0.05
ACTIVE_DB = -40.0            # frames within 40 dB of the loudest frame
MAX_SECONDS = 4.0
HARMONIC_LOCK_CENTS = 30.0   # root-note/0.3.0-proto: a later, weaker run this close to k x the dominant run's pitch
FRAME_SECONDS = (W + math.ceil(ANALYSIS_SR / FMIN)) / ANALYSIS_SR   # one analysis frame, 79.8 ms


@dataclass
class RootResult:
    method: str
    gate: str                                 # ok | too_short | silent | atonal | not_single_pitch | octave_ambiguous
                                              # | series_harmonic (0.6.0)
    root_midi: int | None = None
    cents: float | None = None                # settled pitch re the root note
    settled_hz: float | None = None
    main_hz: float | None = None              # longest stable run
    attack_hz: float | None = None            # first voiced active frame (one 80 ms frame: an average)
    glide_cents: float | None = None          # attack re settled
    octave: OctaveCheck | None = None
    octave_corrected: int = 0                 # semitones applied from the octave check
    poly: PolyphonyResult | None = None
    pitch_class: int | None = None
    score: float | None = None                # mean voiced probability over the settled run (raw)
    runs: list = field(default_factory=list)  # [(start s, end s, median Hz), ...]
    harmonic_locks: list = field(default_factory=list)  # 0.3.0: indices of runs skipped as harmonic locks
    octave_candidates: list = field(default_factory=list)  # 0.4.0: [(MIDI, explained, partial dB or None), ...], low to high
    series_hz: float | None = None           # 0.5.0, refused gates: centre of the detuned cluster at the lowest strong partial
    series_explained: float | None = None    # 0.5.0, refused gates: partial energy within 60 cents of its harmonics
    spectral_flatness: float | None = None   # 0.5.0, refused gates: of the analysed segment, 20 Hz to 5 kHz


def _runs(tr: Track, active: np.ndarray):
    runs, cur = [], []
    for t in range(len(tr.f0)):
        ok = active[t] and not math.isnan(tr.f0[t])
        if ok and cur and abs(1200.0 * math.log2(tr.f0[t] / tr.f0[cur[-1]])) <= STABLE_STEP_CENTS:
            cur.append(t)
        else:
            if len(cur):
                runs.append(cur)
            cur = [t] if ok else []
    if cur:
        runs.append(cur)
    hop_s = HOP / ANALYSIS_SR
    return [r for r in runs if len(r) * hop_s >= MIN_RUN_SECONDS]


def _settled_index(runs, med, energy, version):
    """Index of the settled run. 0.1.0 and 0.2.0: the last stable run. 0.3.0: the last stable run that is not
    a harmonic lock of the dominant run (see the module docstring), with the skipped indices."""
    last = len(runs) - 1
    if version in (ROOT_V010, ROOT_V020):
        return last, []
    d = int(np.argmax(energy))
    skipped = []
    for i in range(last, d, -1):
        ratio = med[i] / med[d]
        k = int(round(ratio))
        if k >= 2 and abs(1200.0 * math.log2(ratio / k)) <= HARMONIC_LOCK_CENTS and energy[i] < energy[d]:
            skipped.append(i)
            continue
        return i, skipped
    return d, skipped


def refine_f0(seg: np.ndarray, sr: int, f0: float, max_harmonic: int = 10, floor_db: float = -30.0) -> float:
    """root-note/0.2.0-proto: least-squares f0 from the harmonic partials of the segment at the input rate.
    For each harmonic h <= max_harmonic (below 5 kHz), the energy-weighted mean frequency f_h of the partials
    within 30 cents (or 1.5 bins) and above floor_db; f0 = sum(w h f_h) / sum(w h^2) with w = energy. The
    weighted mean keeps detuned layers (Reese) centred. The estimate is used only within 30 cents of f0."""
    P = partials(seg, sr)
    if not len(P.freqs):
        return f0
    floor = 10 ** (floor_db / 20)
    num = den = 0.0
    top = min(5000.0, float(P.freqs.max()) * 1.05)
    for h in range(1, max_harmonic + 1):
        target = h * f0
        if target > top:
            break
        tol = max(target * (2 ** (30 / 1200.0) - 1.0), 0.75 * P.resolution_hz)
        m = (np.abs(P.freqs - target) <= tol) & (P.mags >= floor)
        if not np.any(m):
            continue
        e = P.mags[m] ** 2
        fh = float(np.sum(e * P.freqs[m]) / np.sum(e))
        w = float(np.sum(e))
        num += w * h * fh
        den += w * h * h
    if den <= 0:
        return f0
    fr = num / den
    return fr if abs(1200.0 * math.log2(fr / f0)) <= 30.0 else f0


def root_note(x: np.ndarray, sr: int, correct_octave: bool = True, version: str = ROOT_VERSION) -> RootResult:
    _check(version, ROOT_USES)
    track_v, poly_v, oct_v = ROOT_USES[version]
    frame_seconds = (W + math.ceil(ANALYSIS_SR / TRACK_FMIN[track_v])) / ANALYSIS_SR
    x = np.asarray(x, dtype=float)
    if not len(x) or float(np.max(np.abs(x))) < 1e-4:
        return RootResult(version, "silent")
    x = x[: int(MAX_SECONDS * sr)]
    if len(x) < frame_seconds * sr:
        return RootResult(version, "too_short")
    tr = track(x, sr, track_v)
    if not len(tr.f0):
        return RootResult(version, "too_short")
    active = tr.rms_db >= (np.max(tr.rms_db) + ACTIVE_DB)
    runs = _runs(tr, active)
    if not runs:
        res = RootResult(version, "atonal")
        if version in (ROOT_V050, ROOT_V060):          # F-D27: candidates of one detuned series, as evidence
            _refused_candidates(res, x, sr)
        return res
    med = [float(np.median(tr.f0[r])) for r in runs]
    energy = [float(np.sum(10.0 ** (tr.rms_db[r] / 10.0))) for r in runs]
    settled_i, locks = _settled_index(runs, med, energy, version)
    longest_i = int(np.argmax([len(r) for r in runs]))
    settled = med[settled_i]
    voiced = [t for t in range(len(tr.f0)) if active[t] and not math.isnan(tr.f0[t])]
    attack = float(tr.f0[voiced[0]])
    res = RootResult(version, "ok", settled_hz=settled, main_hz=med[longest_i], attack_hz=attack,
                     glide_cents=1200.0 * math.log2(attack / settled),
                     score=float(np.mean(tr.voiced_prob[runs[settled_i]])),
                     runs=[(float(tr.times[r[0]]), float(tr.times[r[-1]]), m) for r, m in zip(runs, med)],
                     harmonic_locks=locks)
    # Spectral checks on the settled run's audio (at the input rate).
    a = max(0, int((tr.times[runs[settled_i][0]] - 0.5 * (W + HOP) / ANALYSIS_SR) * sr))
    b = min(len(x), int((tr.times[runs[settled_i][-1]] + 0.5 * (W + HOP) / ANALYSIS_SR) * sr))
    seg = x[a:b]
    res.poly = polyphony(seg, sr, settled, poly_v)
    if res.poly.verdict != "single_pitch":
        res.gate = "not_single_pitch"
        if version in (ROOT_V050, ROOT_V060):          # F-D27: candidates of one detuned series, as evidence
            _refused_candidates(res, seg, sr)
        return res
    res.octave = octave_check(seg, sr, settled, oct_v)
    f = settled
    if res.octave.verdict in ("ambiguous", "weak_fundamental"):
        res.gate = "octave_ambiguous"
    elif correct_octave and res.octave.verdict in ("suspect_high", "suspect_low"):
        res.octave_corrected = int(res.octave.shift_semitones)
        f = settled * 2.0 ** (res.octave_corrected / 12.0)
        res.settled_hz = f
    if version != ROOT_V010:
        f = refine_f0(seg, sr, f)
        res.settled_hz = f
    midi = 69.0 + 12.0 * math.log2(f / 440.0)
    res.pitch_class = int(round(midi)) % 12
    if res.gate == "ok":
        res.root_midi = int(round(midi))
        res.cents = 100.0 * (midi - res.root_midi)
    if version in (ROOT_V040, ROOT_V050, ROOT_V060):
        res.octave_candidates = octave_candidates(seg, sr, f)
    if version == ROOT_V060:          # F-D29: a measured pitch that is a harmonic of one detuned series
        _series_harmonic(res, x, sr, f)
    return res


SERIES_FLOOR_DB = -20.0          # 0.5.0: the lowest strong partial is within 20 dB of the strongest ...
SERIES_FMIN = 25.0               # ... and at 25 Hz or above
SERIES_CLUSTER_CENTS = 120.0     # 0.5.0: the detuned cluster: partials up to 120 cents above the lowest strong one
SERIES_EXPLAINED_CENTS = 60.0    # 0.5.0: harmonics of the centre, within 60 cents (wider than the detunes seen)
SERIES_MIN_EXPLAINED = 0.95
SERIES_MAX_FLATNESS = 0.05       # 0.5.0: not noise-like
SERIES_HARMONIC_CENTS = 50.0     # 0.6.0: the measured pitch within 50 cents of h times the series centre (h = 2..5) ...
SERIES_HARMONIC_GAP = 0.2        # ... and explaining at least this much less than the centre


def series_centre(P: Partials) -> float | None:
    """root-note/0.5.0-proto: the energy-weighted mean log-frequency of the partials from the lowest strong partial to
    SERIES_CLUSTER_CENTS above it; None without a strong partial."""
    if not len(P.freqs):
        return None
    top = float(P.mags.max())
    strong = (P.freqs >= SERIES_FMIN) & (P.mags >= top * 10.0 ** (SERIES_FLOOR_DB / 20.0))
    if not np.any(strong):
        return None
    lo = float(P.freqs[strong].min())
    cl = (P.freqs >= lo) & (P.freqs <= lo * 2.0 ** (SERIES_CLUSTER_CENTS / 1200.0))
    w = P.mags[cl] ** 2
    return float(np.exp(np.sum(w * np.log(P.freqs[cl])) / np.sum(w)))


def spectral_flatness(seg: np.ndarray, sr: int) -> float:
    """Geometric over arithmetic mean of the power spectrum from 20 Hz to min(5 kHz, 0.45 sr), on the spectrum that
    partials() uses."""
    n_fft = max(1 << 15, 1 << int(math.ceil(math.log2(len(seg) * 4))))
    freqs, mags = spectral.spectrum(seg, sr, n_fft)
    p = mags[(freqs >= 20.0) & (freqs <= min(5000.0, 0.45 * sr))] ** 2 + 1e-30
    return float(np.exp(np.mean(np.log(p))) / np.mean(p))


def _series_harmonic(res: RootResult, seg: np.ndarray, sr: int, f: float) -> bool:
    """root-note/0.6.0-proto (F-D29): when the measured pitch f is a harmonic (h = 2..5) of the centre of one detuned
    harmonic series over the whole analysed sound (seg: the first MAX_SECONDS, as on the atonal gate; the settled run
    alone can be a short release in which the third harmonic dominates) and explains much less than it, f is not the
    root: gate 'series_harmonic', no root and no pitch class, and the candidates of the centre. Returns True when it
    applies."""
    if res.gate not in ("ok", "octave_ambiguous"):
        return False
    P = partials(seg, sr)
    fc = series_centre(P)
    if fc is None or fc <= 0:
        return False
    h = int(round(f / fc))
    if h < 2 or h > 5 or abs(1200.0 * math.log2(f / (h * fc))) > SERIES_HARMONIC_CENTS:
        return False
    ex_c, ex_f = explained(P, fc, SERIES_EXPLAINED_CENTS), explained(P, f, SERIES_EXPLAINED_CENTS)
    flat = spectral_flatness(seg, sr)
    if ex_c >= SERIES_MIN_EXPLAINED and flat < SERIES_MAX_FLATNESS and ex_f <= ex_c - SERIES_HARMONIC_GAP:
        res.series_hz, res.series_explained, res.spectral_flatness = fc, ex_c, flat
        res.octave_candidates = octave_candidates(seg, sr, fc)
        if h in (2, 4):     # an octave of the centre: the pitch class stands, the octave does not
            res.gate, res.root_midi, res.cents = "octave_ambiguous", None, None
        else:               # the third or fifth harmonic: neither the note nor its pitch class is the root's
            res.gate, res.root_midi, res.cents, res.pitch_class = "series_harmonic", None, None, None
        return True
    return False


def _refused_candidates(res: RootResult, seg: np.ndarray, sr: int) -> bool:
    """root-note/0.5.0-proto (F-D27): on a refused gate, the octave candidates of the detuned series' centre when the
    material is one detuned harmonic series. Evidence only: the gate stays, no root is reported."""
    P = partials(seg, sr)
    fc = series_centre(P)
    if fc is None:
        return False
    res.series_hz = fc
    res.series_explained = explained(P, fc, SERIES_EXPLAINED_CENTS)
    res.spectral_flatness = spectral_flatness(seg, sr)
    if res.series_explained >= SERIES_MIN_EXPLAINED and res.spectral_flatness < SERIES_MAX_FLATNESS:
        res.octave_candidates = octave_candidates(seg, sr, fc)
        return True
    return False


def octave_candidates(seg: np.ndarray, sr: int, f: float) -> list:
    """root-note/0.4.0-proto: the note of f and the notes an octave below and above it, low to high, each as
    (MIDI, explained share of partial energy, level of the partial at its frequency in dB re the strongest or
    None). Evidence only: no candidate is chosen here."""
    P = partials(seg, sr)
    m0 = int(round(69.0 + 12.0 * math.log2(f / 440.0)))
    out = []
    for k in (-1, 0, 1):
        fc = f * 2.0 ** k
        lvl = _near(P, fc)
        out.append((m0 + 12 * k, round(explained(P, fc), 4), round(20.0 * math.log10(lvl), 2) if lvl > 0 else None))
    return out


# ---- written-note comparison (SV-R41, KI-64) -----------------------------------------------------------

def written_note_midi(pitch_class: int, octave: int, c3_is_middle_c: bool = True) -> int:
    """MIDI number of a written note in a convention: C3 = 60 (default, D-12) or C4 = 60."""
    return pitch_class + 12 * (octave + (2 if c3_is_middle_c else 1))


WRITTEN_V010 = "written-compare/0.1.0-proto"   # the decision table below
WRITTEN_V020 = "written-compare/0.2.0-proto"   # 0.1.0 plus the octave candidates of root-note/0.4.0-proto (KI-64)
WRITTEN_SUPPORT_DB = -30.0                     # a candidate's partial at least this loud (dB re the strongest) supports it


def compare_with_written(measured_midi: float, octave: OctaveCheck | None, written_pc: int,
                         written_octave: int | None, c3_is_middle_c: bool = True, candidates: list | None = None) -> dict:
    """Relates a measured root to a note written in a name (prototype of the decision SV-R41 left as
    KI-64). Relations:
        agree, pitch_class_agrees (no written octave)            no conflict
        other_convention          the measurement equals the other convention's reading AND the octave
                                  check found the measured octave consistent: an explained difference
        measurement_octave_error  the octave check suggests a shift that moves the measurement onto the
                                  written note in the user's convention: the measurement is the suspect
        octave_undetermined       an octave difference (convention or not) while the octave check is
                                  ambiguous, weak_fundamental or inconsistent: flag for review, do not choose
        octave_conflict           an octave difference with a consistent measurement, not the other
                                  convention
        pitch_class_conflict      different pitch classes
    written-compare/0.2.0-proto (KI-64 refinement, used when `candidates`, root-note/0.4.0-proto's
    octave_candidates, is given): where 0.1.0 says octave_undetermined because the octave check is ambiguous or
    weak_fundamental, the written note in the user's convention is
        written_octave_supported  one of the candidates, with a partial at its own frequency within
                                  WRITTEN_SUPPORT_DB of the strongest: the written octave is physically present,
                                  so the name is consistent with the sound (no conflict; the evidence is returned)
    and otherwise stays octave_undetermined. The other convention's reading is never chosen this way.
    """
    r = int(round(measured_midi))
    if (r - written_pc) % 12 != 0:
        return {"relation": "pitch_class_conflict", "measured": r}
    if written_octave is None:
        return {"relation": "pitch_class_agrees", "measured": r}
    mine = written_note_midi(written_pc, written_octave, c3_is_middle_c)
    other = written_note_midi(written_pc, written_octave, not c3_is_middle_c)
    out = {"measured": r, "written_mine": mine, "written_other": other,
           "method": WRITTEN_V020 if candidates is not None else WRITTEN_V010}
    verdict = octave.verdict if octave else None
    shift = octave.shift_semitones if octave else None
    if r == mine:
        out["relation"] = "agree"
    elif shift and r + shift == mine:
        out["relation"] = "measurement_octave_error"
    elif verdict in ("ambiguous", "weak_fundamental", "inconsistent", None, "no_partials") or shift:
        out["relation"] = "octave_undetermined"
        if candidates is not None and verdict in ("ambiguous", "weak_fundamental"):
            level = {int(c[0]): c[2] for c in candidates}
            if level.get(mine) is not None and level[mine] >= WRITTEN_SUPPORT_DB:
                out["relation"], out["evidence_db"] = "written_octave_supported", level[mine]
    elif r == other:
        out["relation"] = "other_convention"
    else:
        out["relation"] = "octave_conflict"
    return out

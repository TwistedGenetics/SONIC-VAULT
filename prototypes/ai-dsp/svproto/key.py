"""Key detection prototype, method versions key/0.1.0-proto to key/0.3.0-proto (Stream D).

Method: resampling to 22.05 kHz (scipy resample_poly); magnitude STFT (8192-point Hann, hop 1024); median-filtering harmonic/percussive separation
(Fitzgerald 2010) and its harmonic part only; tuning estimate (circular mean of peak deviations);
peak-based chroma with harmonic weighting (a peak at the h-th harmonic of a stronger lower peak counts 1/h);
Pearson correlation with the 24 rotations of a major and a minor key profile (Krumhansl-Kessler 1982
probe-tone ratings by default; Temperley 2007 Kostka-Payne weights as an alternative).

Gates (a key is reported only when the gate is 'ok'; candidates are always kept as evidence):
    too_short        under 2.0 s
    silent           RMS below -60 dBFS
    percussive       harmonic part below 85 % of the energy: drums and noise carry no key. On the
                     development material drum loops measured 0.50-0.81 and tonal material 0.94-0.98, so
                     full loops that mix drums with tonal parts are also refused (conservative: no key
                     rather than a wrong key; see the survey for source separation)
    atonal           flat chroma (normalised entropy >= 0.985) or best correlation < 0.5
    static_harmony   the harmony never changes (chroma of every 0.5 s segment within cosine distance 0.15
                     of every other): one chord or one note does not establish a key (a C major triad fits
                     C, F and G major and A and E minor)
    ambiguous        best minus second-best correlation < 0.02

score and margin are raw correlation values, NOT calibrated probabilities (no calibration exists yet). When
key/0.3.0-proto reports a relative minor from the opening bass, score is that key's correlation and margin is
the relative pair's lead over every other key.

Versions:
  key/0.1.0-proto  harmonic weighting attenuates every harmonic h = 2..8 of a stronger lower peak by 1/h.
  key/0.2.0-proto  harmonics 2, 4 and 8 are exempt (finding F-D1: the weighting also attenuated octave
                   doublings of the bass, so a square-wave C major progression read as G major). Chosen on
                   development material (22.05 kHz, saw/triangle/square, 0.75 s chords): 96/96 correct and
                   minimum margin 0.064, against 95/96 and 0.008 for 0.1.0.
  key/0.3.0-proto  two changes on top of 0.2.0, chosen on the drum-and-bass development matrix:
                   - Opening bass (finding F-D11: natural-minor i-VI-III-VII progressions read as their
                     relative major, 12/12). When the best key is major and the lowest strong note of the
                     opening (the first frame within 10 dB of the loudest) is the tonic of its relative minor,
                     and that minor key correlates at least MIN_CORRELATION, the relative minor is reported
                     (tonic_evidence 'opening_bass'). Relative keys share one scale, so the profiles cannot
                     separate them when the chords are diatonic and equally long; a loop's first downbeat is
                     the usual place of its tonic. Only major-to-minor: electronic dance music is mostly in
                     minor keys (Faraldo et al. 2016), and a minor key established by its leading tone is
                     never moved. A major-key loop that starts on its vi chord is reported in the relative
                     minor: a policy question, reported as characterisation.
                   - Single harmonic series (finding F-D12: a sustained 5-saw Reese note got the key F
                     major, because a note's 3rd and 5th harmonics are its major triad and beating between
                     detuned voices moves the chroma past the static-harmony distance). The harmony is also
                     static when every loud segment is one harmonic series: at least 90 % of the energy of
                     its partials (above -40 dB, from 25 Hz) within 30 cents of a multiple of its lowest
                     partial within 20 dB of the strongest, that lowest partial being the same (within 50
                     cents) in every segment (gate 'static_harmony', single_series True).
All thresholds are provisional, chosen on generated development material; see the validation report.
The profile values below are as reproduced in the MIR literature and must be checked against the original
publications before any production use (docs/research/ai-dsp/SURVEY.md, key detection).
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np
from scipy.signal import resample_poly

from . import spectral

V010 = "key/0.1.0-proto"
V020 = "key/0.2.0-proto"
V030 = "key/0.3.0-proto"
VERSIONS = (V010, V020, V030)
METHOD_VERSION = V030          # the latest; 0.1.0-proto and 0.2.0-proto stay selectable and unchanged

PITCH_CLASS_NAMES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

PROFILES = {
    # Krumhansl & Kessler (1982), probe-tone ratings, tonic first.
    "krumhansl": (
        (6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88),
        (6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17),
    ),
    # Temperley (2007), Kostka-Payne corpus weights, tonic first.
    "temperley": (
        (0.748, 0.060, 0.488, 0.082, 0.670, 0.460, 0.096, 0.715, 0.104, 0.366, 0.057, 0.400),
        (0.712, 0.084, 0.474, 0.618, 0.049, 0.460, 0.105, 0.747, 0.404, 0.067, 0.133, 0.330),
    ),
}

MIN_SECONDS = 2.0
SILENCE_DB = -60.0
MIN_HARMONIC_RATIO = 0.85
ENTROPY_ATONAL = 0.985
MIN_CORRELATION = 0.5
STATIC_DISTANCE = 0.15
SEGMENT_SECONDS = 0.5
AMBIGUOUS_MARGIN = 0.02
N_FFT = 8192
HOP = 1024
ANALYSIS_SR = 22050
# key/0.3.0-proto
OPENING_DB = -10.0             # the opening frame: the first within 10 dB of the loudest frame
SERIES_FMIN = 25.0
SERIES_FLOOR_DB = -40.0
SERIES_STRONG_DB = -20.0
SERIES_TOL_CENTS = 30.0
SERIES_EXPLAINED = 0.9
SERIES_SAME_CENTS = 50.0


@dataclass
class KeyResult:
    method: str
    gate: str
    tonic: int | None = None          # pitch class, C = 0
    mode: str | None = None           # 'major' | 'minor'
    score: float | None = None        # best Pearson correlation (raw, uncalibrated)
    margin: float | None = None       # best minus second best (raw)
    tuning_cents: float | None = None
    harmonic_ratio: float | None = None
    harmonic_change: float | None = None  # largest cosine distance between segment chromas
    chroma: list = field(default_factory=list)
    candidates: list = field(default_factory=list)   # [(tonic, mode, r), ...] best first
    opening_bass: int | None = None   # 0.3.0: pitch class of the opening's lowest strong note
    tonic_evidence: str | None = None # 0.3.0: 'profile' or 'opening_bass'
    single_series: bool | None = None # 0.3.0: every loud segment is one harmonic series on one lowest partial

    @property
    def name(self) -> str | None:
        if self.tonic is None:
            return None
        return f"{PITCH_CLASS_NAMES[self.tonic]} {self.mode}"


def _pearson(a: np.ndarray, b: np.ndarray) -> float:
    a = a - a.mean()
    b = b - b.mean()
    den = math.sqrt(float(np.dot(a, a)) * float(np.dot(b, b)))
    return float(np.dot(a, b)) / den if den > 0 else 0.0


def correlate_profiles(c: np.ndarray, profile: str = "krumhansl"):
    major, minor = (np.asarray(p, dtype=float) for p in PROFILES[profile])
    out = []
    for tonic in range(12):
        out.append((tonic, "major", _pearson(c, np.roll(major, tonic))))
        out.append((tonic, "minor", _pearson(c, np.roll(minor, tonic))))
    out.sort(key=lambda t: -t[2])
    return out


def _lowest_strong(freqs: np.ndarray, row: np.ndarray):
    """(lowest partial within SERIES_STRONG_DB of the strongest, the partials) of a magnitude spectrum."""
    pk = spectral.peaks(freqs, row, floor_db=SERIES_FLOOR_DB, fmin=SERIES_FMIN)
    if not pk:
        return None, []
    top = max(a for _, a in pk)
    strong = [f for f, a in pk if a >= top * 10 ** (SERIES_STRONG_DB / 20.0)]
    return min(strong), pk


def _one_series(freqs: np.ndarray, row: np.ndarray):
    """Lowest strong partial f and whether >= SERIES_EXPLAINED of the partials' energy lies within
    SERIES_TOL_CENTS of multiples of f."""
    f, pk = _lowest_strong(freqs, row)
    if f is None:
        return None, False
    tot = on = 0.0
    for g, a in pk:
        e = a * a
        tot += e
        k = max(1, int(round(g / f)))
        if g >= 0.5 * f and abs(1200.0 * math.log2(g / (k * f))) <= SERIES_TOL_CENTS:
            on += e
    return f, tot > 0 and on / tot >= SERIES_EXPLAINED


def detect_key(x: np.ndarray, sr: int, profile: str = "krumhansl", harmonic_weighting: bool = True,
               version: str = METHOD_VERSION) -> KeyResult:
    if version not in VERSIONS:
        raise ValueError(f"unknown method version {version}")
    METHOD = version
    if len(x) < MIN_SECONDS * sr:
        return KeyResult(METHOD, "too_short")
    if spectral.rms_db(x) < SILENCE_DB:
        return KeyResult(METHOD, "silent")
    if sr != ANALYSIS_SR:
        g = math.gcd(int(sr), ANALYSIS_SR)
        x = resample_poly(x, ANALYSIS_SR // g, int(sr) // g)
        sr = ANALYSIS_SR
    S = spectral.stft_mag(x, N_FFT, HOP)
    freqs = np.fft.rfftfreq(N_FFT, 1.0 / sr)
    hmask, _ = spectral.hpss_masks(S)
    SH = S * hmask
    harmonic_ratio = float(np.sum(SH * SH) / max(np.sum(S * S), 1e-30))
    tuning = spectral.tuning_offset_from(SH, freqs)
    cf = spectral.chroma_frames(SH, freqs, tuning_cents=tuning, harmonic_weighting=harmonic_weighting,
                                octave_exempt=(version != V010))
    c = cf.sum(axis=0)
    total = float(c.sum())
    if total <= 0:
        return KeyResult(METHOD, "atonal", tuning_cents=tuning, harmonic_ratio=harmonic_ratio)
    p = c / total
    nz = p[p > 0]
    entropy = float(-(nz * np.log(nz)).sum() / math.log(12))

    # Harmonic change: chroma of 0.5 s segments carrying at least 10 % of the loudest segment's chroma.
    per = max(1, int(round(SEGMENT_SECONDS * sr / HOP)))
    segs = [cf[i:i + per].sum(axis=0) for i in range(0, len(cf), per)]
    mags = np.array([np.linalg.norm(v) for v in segs])
    loud = [i for i, m in enumerate(mags) if m >= 0.1 * mags.max()]
    segs = [segs[i] / mags[i] for i in loud]
    change = 0.0
    for i in range(len(segs)):
        for j in range(i + 1, len(segs)):
            change = max(change, 1.0 - float(np.dot(segs[i], segs[j])))

    cands = correlate_profiles(c, profile)
    best, second = cands[0], cands[1]
    res = KeyResult(METHOD, "ok", tonic=best[0], mode=best[1], score=best[2], margin=best[2] - second[2],
                    tuning_cents=tuning, harmonic_ratio=harmonic_ratio, harmonic_change=change,
                    chroma=[float(v) for v in c / c.max()],
                    candidates=[(t, m, round(r, 4)) for t, m, r in cands[:5]])
    static = change < STATIC_DISTANCE
    if version == V030:
        res.tonic_evidence = "profile"
        # Single harmonic series in every loud segment, on one lowest partial (F-D12).
        lows, all_series = [], True
        for i in loud:
            f, one = _one_series(freqs, SH[i * per:(i + 1) * per].mean(axis=0))
            all_series &= one
            if f is not None:
                lows.append(f)
        res.single_series = bool(lows) and all_series and \
            1200.0 * math.log2(max(lows) / min(lows)) <= SERIES_SAME_CENTS
        static = static or res.single_series
        # Opening bass (F-D11): the lowest strong note of the first frame within OPENING_DB of the loudest.
        e = (SH * SH).sum(axis=1)
        first = int(np.argmax(e >= e.max() * 10 ** (OPENING_DB / 10.0)))
        f, _ = _lowest_strong(freqs, SH[first])
        if f is not None:
            ref = 440.0 * 2 ** (tuning / 1200.0)
            res.opening_bass = int(round(69.0 + 12.0 * math.log2(f / ref))) % 12
        if best[1] == "major" and res.opening_bass == (best[0] + 9) % 12:
            rel = next(c for c in cands if c[0] == (best[0] + 9) % 12 and c[1] == "minor")
            if rel[2] >= MIN_CORRELATION:
                # The opening bass chooses within the relative pair; the margin is the pair's lead over
                # every other key (the best key's correlation minus the best outside the pair).
                others = max(c[2] for c in cands if c is not rel and c is not best)
                res.tonic, res.mode, res.score, res.margin = rel[0], "minor", rel[2], best[2] - others
                res.tonic_evidence = "opening_bass"
    if harmonic_ratio < MIN_HARMONIC_RATIO:
        res.gate = "percussive"
    elif entropy >= ENTROPY_ATONAL or best[2] < MIN_CORRELATION:
        res.gate = "atonal"
    elif static:
        res.gate = "static_harmony"
    elif res.margin < AMBIGUOUS_MARGIN:
        res.gate = "ambiguous"
    if res.gate != "ok":
        res.tonic, res.mode = None, None
    return res


def mirex_score(truth_tonic: int, truth_mode: str, tonic: int | None, mode: str | None) -> float:
    """MIREX key-estimation weighting: same key 1.0; a perfect fifth either way with the same mode 0.5;
    relative major/minor 0.3; parallel major/minor 0.2; otherwise (or no key) 0.0."""
    if tonic is None:
        return 0.0
    if tonic == truth_tonic and mode == truth_mode:
        return 1.0
    if mode == truth_mode and (tonic - truth_tonic) % 12 in (5, 7):
        return 0.5
    if truth_mode == "major" and mode == "minor" and tonic == (truth_tonic + 9) % 12:
        return 0.3
    if truth_mode == "minor" and mode == "major" and tonic == (truth_tonic + 3) % 12:
        return 0.3
    if tonic == truth_tonic and mode != truth_mode:
        return 0.2
    return 0.0

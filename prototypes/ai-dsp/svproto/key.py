"""Key detection prototype, method versions key/0.1.0-proto to key/0.6.0-proto (Stream D).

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
    relative_ambiguous  (0.4.0) the best key and its relative major/minor lead every other key, and nothing
                     decides between them: both are reported in relative_pair, no single key
    scale_ambiguous  (0.6.0) the pitch classes used fit the scales of two or more relative pairs: no key; the pairs
                     in scale_pairs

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
  key/0.4.0-proto  Review 02 policies (D-35, E-115): "do not assume that the first chord establishes the key" and
                   "distinguish relative major and minor ambiguity". 0.2.0 plus the single-series rule of 0.3.0; the
                   opening-bass rule of 0.3.0 is removed (the first chord no longer chooses anything). The relative
                   pair of the best key (its relative major or minor, when that correlates at least MIN_CORRELATION)
                   is decided by evidence from the whole file, never by the profile correlations alone (the
                   profiles cannot separate relative keys whose chords are diatonic: on the development
                   natural-minor loops the relative major led by 0.11-0.24):
                   - leading tone: the minor key's raised 7th carries at least LEADING_TONE_MIN of the strongest
                     chroma value -> the minor key (tonic_evidence 'leading_tone');
                   - bass: bass_chroma counts the lowest strong note (within 20 dB of the strongest partial) of every
                     frame within 20 dB of the loudest frame; when one tonic of the pair is the lowest note at least
                     PAIR_BASS_RATIO (3) times as often as the other, that key (tonic_evidence 'bass');
                   - otherwise gate 'relative_ambiguous': no single key, both keys in relative_pair.
                   The margin is the pair's lead over the best key outside it, and the gate 'ambiguous' applies to
                   it as before. Thresholds chosen on development material (never fresh7): on fresh3's loops the
                   largest raised-7th share in natural-minor and major loops was 0.053 and the median in
                   harmonic-minor loops 0.29 (smallest 0.042). The bass ratio was first 2, from a study on dnb
                   (natural-minor loops 1.16-1.75); the first development run on fresh3 then gave 6 new wrong keys,
                   all square-wave loops with 0.6 s chords, at ratios 2.0-2.14: the 0.37 s analysis window straddles
                   chord changes and the lower bass note of the two wins the straddling frames, so a low bass gains
                   frames on both sides. The ratio is 3 for that reason (development material only). Counts in the
                   validation report.
  key/0.5.0-proto  0.4.0 plus two corrections (engineering checkpoint of 2 December; fresh9 judges them):
                   - F-D12 (single notes and chords got a key): the harmonic-change and single-series tests compare only
                     full 0.5 s segments. The last, partial segment of a file holds the release and a few frames; on the
                     development cases it alone broke the single series (C++ fixture MIDI 29: five full segments one
                     series, the 3-frame tail not) and raised the harmonic change (fresh3 6-saw Reese ±35 cents: 0.24
                     with the tail, 0.08 without; a detuned A major chord: 0.21 and 0.06).
                   - F-D24 and F-D25 (keys outside the relative pair, from chords held longer): before the profile
                     chooses, the keys are narrowed to those whose scale holds the most chroma energy (the least share
                     outside the scale: the major scale for a major key; the natural minor scale plus its raised 7th for
                     a minor key), with their relative keys. The relative pair of the best of them (by the profile) is
                     then decided as in 0.4.0 (leading tone, bass, else relative_ambiguous), whatever the relative's own
                     correlation (it fits the scale), and the margin is
                     that pair's lead over the best key outside it among the narrowed keys (1.0 when there is none). On
                     the fresh8 evidence (development material from the checkpoint on) this took the wrong answers
                     from 151 to 36 of 432, all 36 one ambiguous vamp (i-VII-i-VII).
  key/0.6.0-proto  0.5.0 plus a scale-ambiguity gate (findings F-D24 and F-D12; fresh10 judged set 0.6.0 and is development
                   material from 14 December). The scale fit of 0.5.0 keeps only the relative pair with the least chroma
                   share outside its scale, but loops whose chords use five or six pitch classes fit two pairs' scales,
                   and the least share was then decided by harmonics and leakage: fresh10's III-III-VII-i in C minor
                   (no bass) had shares 0.0157 (G minor) and 0.0257 (C minor) and read G minor, 36 of 36; I-V-I-V read
                   its dominant, 36 of 36. One chord likewise fits several scales (a major triad: its own, its
                   dominant's and its subdominant's), and beating of detuned voices kept three of fresh10's four
                   detuned chords above the static-harmony distance. Two rules:
                   - Scale ambiguity: a pitch class is used when, in at least one loud full segment, it reaches
                     SCALE_USED_LEVEL (0.2) of that segment's strongest pitch class (a chord tone is strong where its
                     chord sounds; a harmonic or leakage stays weak everywhere). When the used pitch classes lie in the
                     scales of two or more relative pairs (the 8-note minor scale of 0.5.0, which holds its relative
                     major's), gate 'scale_ambiguous': no key; the pairs, with the strongest presence outside each
                     one's scale, in scale_pairs. Deciding between the pairs from the profile or the opening chord
                     would be the first-chord assumption that D-35 rules out. On fresh10 (three styles, tonic 3) the
                     strongest presence outside the second pair was 0.02-0.15 for the loops whose chords use five or
                     six pitch classes and 0.14-0.94 for those that use seven; a triangle loop's weak chord third (the
                     fifth harmonic of its bass, weighted 1/5) is the overlap, refused rather than guessed.
                   - One chord: the harmony is also static when every used pitch class (as above) stays, in every loud
                     full segment, at CHORD_STAY_RATIO (0.2) or more of its own largest share (beating of detuned voices
                     moves the chord tones between about 0.25 and 1 of the strongest, past the static-harmony distance,
                     but none of them leaves: fresh10's detuned maj7, min and sus4 chords, smallest ratio 0.23; in a
                     chord change or a melody a tone falls to its harmonics' level, or to nothing, where it does not
                     sound). A first draft held only the tones reaching 0.5 to an absolute 0.2 and called the scale
                     melodies over a drone of the original and fresh matrices one chord (their melody notes stay below
                     0.5 of the drone): rejected. A two-chord vamp whose segments all hold both chords, or
                     whose one chord's tones are strong harmonics of the other's (a square-wave I-V: the dominant's
                     fifth is the third harmonic of the tonic chord's fifth), can pass it too: a refusal either way.
                   The cost, measured on every key record of the development matrices (original, fresh, dnb, fresh3,
                   fresh7 to fresh10: 2,514 records; study4 of 14 December 2026): 210 wrong keys or wrong relative pairs
                   become refusals (every wrong key of fresh10's loops; 0.16 instead of 0.2 would leave one of them,
                   0.12 sixteen) and 216 right keys become refusals, most of them loops that use five or six pitch
                   classes, some seven-note progressions whose dominant third and fifth are weak (the chroma weights a
                   peak on a stronger bass note's harmonic 1/h). Two exact-key records of the fresh matrix move from PASS
                   to FAIL that way (KEYF-PROG G# major square, G major saw: I-IV-V-I with seeded voice levels). No key
                   is reported where 0.5.0 reported none. The policy chosen is the method's own: no key rather than a
                   wrong key.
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
V040 = "key/0.4.0-proto"
V050 = "key/0.5.0-proto"
V060 = "key/0.6.0-proto"
VERSIONS = (V010, V020, V030, V040, V050, V060)
METHOD_VERSION = V060          # the latest; 0.1.0-proto to 0.5.0-proto stay selectable and unchanged
V04X = (V040, V050, V060)
V05X = (V050, V060)
MAJOR_SCALE = (0, 2, 4, 5, 7, 9, 11)
MINOR_SCALE = (0, 2, 3, 5, 7, 8, 10, 11)   # natural minor plus the raised 7th (0.5.0 scale fit)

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
# key/0.4.0-proto
BASS_FRAME_DB = -20.0          # frames within 20 dB of the loudest frame count for bass_chroma
LEADING_TONE_MIN = 0.15        # raised 7th of the minor key, share of the strongest chroma value
PAIR_BASS_RATIO = 3.0          # one tonic of the pair is the lowest note at least 3 times as often as the other
# key/0.6.0-proto
SCALE_USED_LEVEL = 0.2         # a pitch class is used when it reaches this share of a loud segment's strongest
CHORD_STAY_RATIO = 0.2         # one chord: every used pitch class stays at this ratio of its largest share in every segment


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
    relative_pair: list = field(default_factory=list)  # 0.4.0: [(tonic, 'major', r), (tonic, 'minor', r)] when ambiguous
    bass_chroma: list = field(default_factory=list)    # 0.4.0: share of frames whose lowest strong note has each pitch class
    scale_pairs: list = field(default_factory=list)    # 0.6.0: [(major tonic, minor tonic, strongest presence outside), ...]
    one_chord: bool | None = None                      # 0.6.0: the chord tones sound in every loud segment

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
    starts = [i for i in range(0, len(cf), per) if version not in V05X or i + per <= len(cf)]   # 0.5.0: full segments only
    if not starts:
        starts = [0]
    segs = [cf[i:i + per].sum(axis=0) for i in starts]
    mags = np.array([np.linalg.norm(v) for v in segs])
    loud = [i for i, m in enumerate(mags) if m >= 0.1 * mags.max()]
    rel_segs = [segs[i] / segs[i].max() for i in loud if segs[i].max() > 0]     # 0.6.0: each loud segment re its strongest
    segs = [segs[i] / mags[i] for i in loud]
    change = 0.0
    for i in range(len(segs)):
        for j in range(i + 1, len(segs)):
            change = max(change, 1.0 - float(np.dot(segs[i], segs[j])))

    cands = correlate_profiles(c, profile)
    pool = cands
    scale_pairs = []
    if version in V05X:
        # Scale fit (F-D24, F-D25): the keys whose scale leaves the least chroma energy outside it.
        def outside(t, mode):
            scale = {(t + d) % 12 for d in (MAJOR_SCALE if mode == "major" else MINOR_SCALE)}
            return float(sum(v for k, v in enumerate(c) if k not in scale)) / total
        outs = {(t, m): outside(t, m) for t, m, _ in cands}
        least = min(outs.values())
        fit = {(x[0], x[1]) for x in cands if outs[(x[0], x[1])] <= least}
        # with their relative keys: the 8-note minor scale always holds its relative major's 7, so the pair, not
        # the scale, decides between relative keys (as in 0.4.0)
        fit |= {((t + 9) % 12, "minor") if m == "major" else ((t + 3) % 12, "major") for t, m in fit}
        pool = [x for x in cands if (x[0], x[1]) in fit]
        if version == V060 and rel_segs:    # F-D24, F-D12: the relative pairs whose scale holds every used pitch class
            presence = np.max(np.array(rel_segs), axis=0)
            for M in range(12):
                scale = {((M + 9) % 12 + d) % 12 for d in MINOR_SCALE}      # holds the relative major's scale
                out = max(float(v) for k, v in enumerate(presence) if k not in scale)
                if out < SCALE_USED_LEVEL:
                    scale_pairs.append((M, (M + 9) % 12, out))
            scale_pairs.sort(key=lambda q: q[2])
    best = pool[0]
    if version in V05X:     # the margin among the scale-fit keys (1.0 when one key alone fits best)
        second_r = pool[1][2] if len(pool) > 1 else best[2] - 1.0
    else:
        second_r = cands[1][2]
    res = KeyResult(METHOD, "ok", tonic=best[0], mode=best[1], score=best[2], margin=best[2] - second_r,
                    tuning_cents=tuning, harmonic_ratio=harmonic_ratio, harmonic_change=change,
                    chroma=[float(v) for v in c / c.max()],
                    candidates=[(t, m, round(r, 4)) for t, m, r in cands[:5]])
    static = change < STATIC_DISTANCE
    pair_ambiguous = False
    if version in (V030,) + V04X:
        res.tonic_evidence = "profile"
        # Single harmonic series in every loud segment, on one lowest partial (F-D12).
        lows, all_series = [], True
        for i in loud:
            f, one = _one_series(freqs, SH[starts[i]:starts[i] + per].mean(axis=0))
            all_series &= one
            if f is not None:
                lows.append(f)
        res.single_series = bool(lows) and all_series and \
            1200.0 * math.log2(max(lows) / min(lows)) <= SERIES_SAME_CENTS
        static = static or res.single_series
    if version == V060:     # F-D12: one chord, whose beating moves the chroma but none of its tones leaves
        R = np.array(rel_segs) if rel_segs else np.zeros((0, 12))
        if len(R) >= 2:
            hi, lo = R.max(axis=0), R.min(axis=0)
            used = hi >= SCALE_USED_LEVEL
            res.one_chord = bool(np.all(lo[used] >= CHORD_STAY_RATIO * hi[used]))
        else:
            res.one_chord = False
        static = static or res.one_chord
    if version in V04X:
        ref = 440.0 * 2 ** (tuning / 1200.0)
        e = (SH * SH).sum(axis=1)
        bass = np.zeros(12)
        for i in np.nonzero(e >= e.max() * 10 ** (BASS_FRAME_DB / 10.0))[0]:
            f, _ = _lowest_strong(freqs, SH[i])
            if f is not None:
                bass[int(round(69.0 + 12.0 * math.log2(f / ref))) % 12] += 1
        if bass.sum() > 0:
            bass /= bass.sum()
        res.bass_chroma = [round(float(v), 4) for v in bass]
        if best[1] == "major":
            major, minor = best, next(c for c in cands if c[0] == (best[0] + 9) % 12 and c[1] == "minor")
        else:
            minor, major = best, next(c for c in cands if c[0] == (best[0] + 3) % 12 and c[1] == "major")
        rel = minor if best is major else major
        # 0.5.0: the relative key belongs to the scale-fit keys, so the pair is decided whatever its correlation
        if rel[2] >= MIN_CORRELATION or version in V05X:
            m, M = minor[0], major[0]
            if version in V05X:     # the pair's lead over the best other key among the scale-fit keys
                others = max((x[2] for x in pool if (x[0], x[1]) not in ((m, "minor"), (M, "major"))), default=best[2] - 1.0)
            else:
                others = max(c[2] for c in cands if c is not rel and c is not best)
            res.margin = best[2] - others          # the pair's lead over every other key
            cn = c / c.max()
            if cn[(m + 11) % 12] >= LEADING_TONE_MIN:
                chosen, res.tonic_evidence = minor, "leading_tone"
            elif bass[m] > 0 and bass[m] >= PAIR_BASS_RATIO * bass[M]:
                chosen, res.tonic_evidence = minor, "bass"
            elif bass[M] > 0 and bass[M] >= PAIR_BASS_RATIO * bass[m]:
                chosen, res.tonic_evidence = major, "bass"
            else:
                chosen, pair_ambiguous = None, True
                res.relative_pair = [(major[0], "major", round(major[2], 4)), (minor[0], "minor", round(minor[2], 4))]
            if chosen is not None:
                res.tonic, res.mode, res.score = chosen[0], chosen[1], chosen[2]
    if version == V030:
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
    elif len(scale_pairs) > 1:
        res.gate = "scale_ambiguous"
    elif res.margin < AMBIGUOUS_MARGIN:
        res.gate = "ambiguous"
    elif pair_ambiguous:
        res.gate = "relative_ambiguous"
    if res.gate != "relative_ambiguous":
        res.relative_pair = []
    if version == V060:
        res.scale_pairs = scale_pairs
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

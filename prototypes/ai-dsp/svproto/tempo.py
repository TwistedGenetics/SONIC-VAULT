"""Tempo (BPM) prototype, method versions tempo/0.1.0-proto to tempo/0.7.0-proto (Stream D).

Method:
  1. Resample to 22.05 kHz; prepend N_FFT zeros; magnitude STFT (1024-point Hann, hop 128: 172.3 frames per
     second).
  2. Onset strength: half-wave rectified time difference of log(1 + 1000 |X|), summed over bins, minus its
     0.4 s moving average, half-wave rectified (spectral flux; Bello et al. 2005).
  3. Autocorrelation of the mean-removed onset strength (biased, i.e. divided by the full length, so long
     lags with few overlapping frames are damped; normalised to 1 at lag 0), linearly interpolated.
  4. Tempo salience S(T) = mean over k = 1..8 of ACF(k L(T)), L(T) = 60 fps / T, using only the multiples
     with k L <= 0.7 of the envelope length (at least 2). It is evaluated on a 0.05 BPM grid over ONE preferred octave
     [lo, 2 lo) (default lo = 88 BPM) and refined by parabolic interpolation. The metrical level is
     therefore a policy: a 170 BPM break reads 170, an 85 BPM hip-hop loop also reads 170, and its half and
     double are kept as candidates with their salience (sample_features.bpm_candidates). The default range is
     an owner decision (docs/research/ai-dsp/SURVEY.md, BPM).
  5. Loop snapping: when the estimate is within 1.5 % of 60 n / duration for a whole number of beats
     n in {8, 16, 32, 64} (2 to 16 bars of 4/4) AND the file loops seamlessly at that length (played twice,
     the onset strength across the seam correlates >= 0.7 with the onset strength across the bar line one
     bar earlier), the BPM is snapped to 60 n / duration (exact for a trimmed loop) and n is reported.
     One-bar loops are not snapped (no internal bar line to compare with).

Gates: too_short (< 2.0 s), silent (< -60 dBFS RMS), not_rhythmic (fewer than 4 onsets, or salience < 0.2).
score is the salience at the chosen tempo: raw and uncalibrated.

Versions:
  tempo/0.1.0-proto  not_rhythmic when the salience AT THE CHOSEN TEMPO is < 0.2.
  tempo/0.2.0-proto  with at least 8 onsets, not_rhythmic only when the best salience over the metrical family
                     {T/2, T, 2T} is < 0.2 (finding F-D2: a swung break had 0.196 at 174 BPM and 0.277 at 87 BPM;
                     the rhythm exists, only the level is in question). With fewer onsets the 0.1.0 rule applies
                     (a four-chord pad must not pass on its chord changes alone). The chosen tempo and its
                     candidates are unchanged.
  tempo/0.3.0-proto  two changes on top of 0.2.0, chosen on the original, fresh and dnb matrices (never on fresh4):
                     - Short material (finding F-D7: a 2.98 s excerpt of a break at 96 BPM read 128, 4:3). When
                       fewer than 4 beat multiples of the slowest preferred tempo fit in the analysed lags, the tempo
                       is chosen by the mean of the beat salience and the half-beat salience (mean ACF over k L / 2,
                       k = 1 .. 16): more multiples, and the half-beat (an 8th-note grid) counts for the true beat and
                       against a beat that is not a whole number of half-beats (128 BPM over a 96 BPM 8th-note
                       grid). The half-beat salience alone was tried first and rejected: with strong swing it made a
                       4:3 error of its own (dnb TEMPOD-EXCERPT-02). On 100 development excerpts (68 short; the fresh
                       and dnb excerpts plus 60 generated for this, seeds 50000-51029) the mean gave 100 right
                       (Accuracy 1), the half-beat salience 99, the beat salience (0.2.0) 94.
                     - Loop-length evidence (finding F-D14: a 2-bar half-time break at 174 BPM read 99.4 from a
                       7-sixteenth kick periodicity). When the estimate does not snap, every whole-beat loop length
                       60 n / duration (n in 8, 16, 32, 64) inside the preferred octave is tried: it is reported,
                       snapped, when the file loops seamlessly at it (seam correlation >= 0.7) and its metrical
                       family salience (best of T/2, T, 2T) is at least that of the estimate (loop_evidence True).
                     The score, the candidates and the rhythm gate keep the full-beat salience of 0.2.0: 0.3.0 changes
                     which tempo is chosen, not whether the material is rhythmic.
                     On the development matrices (original, fresh, dnb: 571 tempo records) the short-material rule
                     fixes F-D7 (TEMPOF-EXCERPT-05) and F-D14 (both TEMPOD-BREAK-174-halftime-2bar records); the
                     loop-length rule fires once, on TEMPOD-PITCHED-160x1.1 (F-D17: true tempo 175.9996, the ACF
                     estimate at the range edge read 88.0), which it reports as 175.9996 inside the unchanged
                     88-176 range. No other verdict moves; the pad expectation (F-D8) is unchanged.
  tempo/0.3.1-proto  the rhythm gate only (finding F-D20, lead decision E-108). In 0.3.0 the gate was evaluated on the
                     full-beat family salience at the tempo chosen by the short-material rule, so a borderline loop
                     could be refused that 0.2.0 accepted (fresh4 TEMPO4-HT2-ht_off_b-175-44100: 0.1983 at 175.14
                     against 0.2002 at 175.17). In 0.3.1 the gate is evaluated on the full-beat family at the
                     estimate made before the short-material and loop-length rules (0.2.0's estimate, gate_bpm): the
                     rules may change which tempo is reported, never whether the material is called rhythmic.
                     Development (original, fresh, dnb and fresh4), 0.3.0 versus 0.3.1: two verdicts move, both on
                     fresh4 and both FAIL to PASS (TEMPO4-HT2-ht_off_b-175-44100, TEMPO4-EXC-21); no other tempo
                     measurement changes.
  tempo/0.4.0-proto  0.3.1 plus two changes (lead decisions after findings F-D22 and F-D23):
                     - Sparse loops (F-D22: half-time loops with kick and snare and few or no hats were called not
                       rhythmic, family salience 0.06-0.18). When the salience gate refuses, material with at least
                       8 onsets whose duration is a whole number n of beats (8, 16, 32 or 64) at a tempo b inside
                       the preferred octave is called rhythmic, and reported as b (snapped, sparse_loop True), when
                       both hold: the onsets lie on the 16th-note grid of b (best phase, within 15 ms) for at least
                       SPARSE_MIN_ALIGNMENT of them, and the onset envelope repeats every bar (circular
                       autocorrelation of the loop's onset envelope at one bar >= SPARSE_MIN_BAR_REPEAT). Both
                       thresholds are the 99th percentiles of these features on 495 null cases (random drum hits,
                       8-40 per file, and white noise, 2.2-7.5 s; seeds 4242, 9000-9059), on which the rule accepts
                       none. Pads, one-shots and three hits have fewer than 8 onsets and are never tested.
                     - The low-onset gate (F-D23, aligned with lead decision E-108): with fewer than 8 onsets the
                       gate uses the salience at gate_bpm (0.2.0's estimate), not at the reported tempo.
                     Development (original, fresh, dnb, fresh4, fresh5), 0.3.1 versus 0.4.0: seven verdicts move, all
                     on fresh5 sparse loops and all FAIL to PASS (5 of the 16 2-bar ht5_c/ht5_d loops and both
                     4-bar ht5_d loops); no other verdict or measurement changes; every counter-case stays refused
                     and the pad expectation (F-D8) is unchanged. The F-D23 change moves no record.
  tempo/0.4.1-proto  0.4.0 plus the Review 02 policy "no stable BPM from three equally spaced hits alone" (D-35,
                     E-115; finding F-D21). Material with fewer than MIN_ONSETS (4) hits (onsets that are attacks,
                     count_hits) is not rhythmic. Cause of F-D21: three kicks cut at their spacing and followed by silence give a
                     fourth onset at the cut (an offset: the energy falls by 5.6 dB across it), which reached
                     MIN_ONSETS, so the hits passed the low-onset gate at 149.8 BPM. An attack is told from an
                     offset by count_hits: the mean square rises across the onset, or the median absolute first
                     difference more than doubles (a snare or hat over a kick's tail can lower the mean square:
                     the first rule alone left 2-bar sparse development loops at exactly 4 hits). hits is
                     reported. The window lengths and the ratio were set before any measurement of them. On the
                     development matrices (original, fresh, dnb, fresh4, fresh5, fresh6), with 0.4.0's results:
                     every loop and excerpt that receives a tempo has at least 6 hits; the two pads that receive
                     one (F-D8) have 4, so this rule does not refuse them; the two three-hit files have 3. Also from 0.4.1, the
                     candidates of a tempo snapped to the loop length are those of the snapped tempo (below).
  tempo/0.4.2-proto  0.4.1 with the sparse-loop test's grid alignment computed over the hits only (finding F-D22: the
                     refused sparse loops had onsets that are not attacks, the ends of decaying samples, about 0.6 of a
                     16th off the grid; fresh6 ks_b at 174 BPM: 11 onsets, 5 hits, alignment 0.55 over the onsets and
                     1.0 over the hits). The threshold stays 0.75: on a new null set (500 files: random drum hits, 8-40
                     per file, 2.2-7.5 s, seeds 30000-30099, and white noise, seeds 30100-30119; 437 with 8 or more
                     onsets and a loop candidate) the 99th percentile of the alignment is 0.75 over the onsets and over
                     the hits alike, the bar repetition's is 0.229, and neither rule accepts any file. Developed on the
                     development matrices only (original, fresh, dnb, fresh4 to fresh7; never fresh8).
  tempo/0.5.0-proto  0.4.2 plus two corrections (engineering checkpoint of 2 December; fresh9 judges them):
                     - F-D8 (pads got a tempo; E-116: pads get no confident tempo). With fewer than 8 onsets (the
                       low-onset path, where every development pad that got a tempo was: 4 or 5 onsets), material whose
                       percussive share is below MIN_PERCUSSIVE is not rhythmic. The percussive share is the energy of
                       the percussive part of a median-filtering HPSS (2048-point Hann, hop 512, at 22.05 kHz; kernels 17
                       frames and 81 bins) over the total. Development (fresh4 to fresh8): pads and sustained chords
                       0.0003-0.0055; every file that gets a tempo 0.10 or more (220 loops and excerpts, and 33
                       low-onset rhythmic files, among them four, five and six equal hits, which keep their tempo
                       under E-116). The threshold 0.02 lies between the two.
                     - F-D22 (a sparse 2-bar loop whose two bars differ: fresh8 ksg8_a at 168.5 BPM had alignment 1.0
                       over its 7 hits but bar repetition 0.15). The sparse-loop test also accepts a loop length whose
                       alignment over the hits is at least SPARSE_STRONG_ALIGNMENT (0.95) with at least 6 hits,
                       whatever its bar repetition. On the null set (437 eligible files) the largest alignment over
                       the hits is 0.90; none reaches 0.95.
  tempo/0.6.0-proto  0.5.0 plus a phrase-level seam test (session of 14 December 2026; F-D22's remaining cases, found on
                     fresh9 once it was development material: 2- and 4-bar loops whose two bars differ got a tempo within
                     0.04-0.29 BPM but were not snapped, because the seam was compared with the bar line one bar earlier,
                     whose content differs). When that bar-level seam correlation is below 0.7, a loop of at least two
                     phrases (16 or more beats; a phrase is PHRASE_BARS = 2 bars) is still snapped when its seam
                     correlates at least PHRASE_MIN_CORRELATION = 0.98 with the boundary one phrase earlier
                     (seam_correlation(..., bars_back=2)): the phrase boundary repeats exactly. The loop-length evidence
                     rule (0.3.0) accepts that phrase seam too. Threshold, on development material: loops whose content
                     repeats 0.98 or more (fresh9's six 4-bar loops 0.98-1.00); excerpts of looped patterns cut to within
                     0.05-1.5 % of a whole number of beats (a new null of 200, seeds 67100-67299) 0.971 at most. A first
                     draft with 0.7 and a grid rule for one-phrase (8-beat) loops added 17 wrong exact tempos on that
                     null; at 0.98 without the grid rule it adds none (loops exact 101 -> 104 of 120). A loop that is
                     exactly one phrase has no earlier phrase boundary, and its measured tempo (within 0.17 % on
                     fresh9) cannot tell it from an excerpt cut 0.2 % long, so it stays as in 0.5.0 (F-D22 open there).
                     Development material only (original, fresh, dnb, fresh3 to fresh9, generated sets); never fresh10.
  tempo/0.7.0-proto  0.6.0 plus a grid-phase check on every snap (finding F-D28: the bar-level seam test of every version
                     snapped excerpts cut within 0.05-1.5 % of a whole number of beats to the exact loop-length tempo, 63 of
                     200 on the stress null, seeds 67100-67299). A file trimmed as a loop starts on its grid, so its hits lie
                     on the 16th-note grid of the loop tempo counted from the file's start; an excerpt cut at an arbitrary
                     point does not. A tempo b is snapped (by the loop-length snap, the loop-length evidence rule or the
                     sparse-loop test) only when the grid phase of the hits after the first PHASE_SKIP_SECONDS (the
                     circular mean of their sub-frame times, parabolic peaks of the onset envelope, modulo the 16th-note
                     step 15 / b) lies within PHASE_TOLERANCE of PHASE_REFERENCE, the onset envelope's latency (a hit at
                     time t peaks at frame time t + PHASE_REFERENCE). Fewer than PHASE_MIN_HITS such hits: no check (as
                     0.6.0). An excerpt that starts on the grid (one cut at a beat and a little long or short at its end)
                     still snaps: F-D28 stays open there, and a one-phrase loop still cannot be told from such an excerpt
                     (F-D22). Thresholds, on development material (every tempo section of the original, fresh, dnb and
                     fresh4 to fresh10 matrices, the stress null and its 120 loops; study3 of 14 December 2026): over
                     700 exact snaps the phase of the hits lay between -26.3 and -1.6 ms (median -15.3; the widest are
                     swung breaks, 0.2 swing, and sparse 2-bar loops with 6 hits), so PHASE_REFERENCE is -15 ms and
                     PHASE_TOLERANCE 20 ms (6.6 ms beyond the latest, 8.7 ms beyond the earliest). Of the null's 63
                     wrong exact snaps, those of excerpts cut at a random point have phases spread over the whole step
                     and those cut at a beat lie within 10 ms; 24 lie outside the window. A wrong exact snap is only
                     ever removed: no snap is added. Development material only; never fresh11.
Policies kept by every version (Review 02, recorded per version in docs/research/ai-dsp/VALIDATION.md):
  - half-time and double-time alternatives: candidates always holds T/2, T and 2T with their salience (for the
    estimate when the gate refuses). Up to 0.4.0, a tempo snapped to the loop length kept the candidates of the
    unsnapped estimate (83.02, 166.04, 332.08 for a loop reported at 166.0002); from 0.4.1 they are those of the
    reported tempo;
  - no confident tempo without rhythmic evidence: the gates above; score is raw and uncalibrated.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np
from scipy.signal import find_peaks, resample_poly

from . import spectral

V010 = "tempo/0.1.0-proto"
V020 = "tempo/0.2.0-proto"
V030 = "tempo/0.3.0-proto"
V031 = "tempo/0.3.1-proto"
V040 = "tempo/0.4.0-proto"
V041 = "tempo/0.4.1-proto"
V042 = "tempo/0.4.2-proto"
V050 = "tempo/0.5.0-proto"
V060 = "tempo/0.6.0-proto"
V070 = "tempo/0.7.0-proto"
VERSIONS = (V010, V020, V030, V031, V040, V041, V042, V050, V060, V070)
METHOD_VERSION = V070          # the latest; 0.1.0 to 0.6.0 stay selectable and unchanged
V04X = (V040, V041, V042, V050, V060, V070)   # the 0.4 rules (sparse loops, the low-onset gate at gate_bpm)
V041X = (V041, V042, V050, V060, V070)        # the 0.4.1 rules (hits; alternatives of the snapped tempo)
V042X = (V042, V050, V060, V070)              # the 0.4.2 rule (alignment over the hits)
V050X = (V050, V060, V070)                    # the 0.5.0 rules (percussive share; strong alignment)
V060X = (V060, V070)                          # the 0.6.0 rule (phrase seam)

ANALYSIS_SR = 22050
N_FFT = 1024
HOP = 128
MIN_SECONDS = 2.0
SILENCE_DB = -60.0
GRID_STEP = 0.05
K_MULTIPLES = 8
MAX_LAG_FRACTION = 0.7
PREFERRED_LO = 88.0
SNAP_TOLERANCE = 0.015
LOOP_BEATS = (8, 16, 32, 64)
SEAM_MIN_CORRELATION = 0.7
MIN_ONSETS = 4
MIN_PERIODICITY = 0.2
FAMILY_MIN_ONSETS = 8           # 0.2.0-proto: the family gate needs at least this many onsets
SPARSE_MIN_ALIGNMENT = 0.75     # 0.4.0-proto: share of onsets on the 16th-note grid of the loop tempo (best phase)
SPARSE_GRID_TOLERANCE = 0.015   # seconds
SPARSE_MIN_BAR_REPEAT = 0.17    # circular autocorrelation of the loop's onset envelope at one bar
SHORT_MULTIPLES = 4             # 0.3.0-proto: fewer beat multiples of the slowest preferred tempo -> half-beat salience
HIT_PRE_SECONDS = 0.03          # 0.4.1-proto: an onset is a hit when the RMS after it exceeds the RMS before it
HIT_POST_SECONDS = 0.05
HIT_HF_RATIO = 2.0
MIN_PERCUSSIVE = 0.02           # 0.5.0-proto: low-onset material needs at least this percussive energy share (F-D8)
SPARSE_STRONG_ALIGNMENT = 0.95  # 0.5.0-proto: alignment over the hits that needs no bar repetition (F-D22)
SPARSE_STRONG_MIN_HITS = 6
PHRASE_BARS = 2                 # 0.6.0-proto: a phrase is two bars (F-D22: loops whose two bars differ)
PHRASE_MIN_CORRELATION = 0.98   # 0.6.0-proto: the seam against the boundary one phrase earlier (16 beats or more)
PHASE_REFERENCE = -0.015   # 0.7.0-proto: the onset envelope's latency (s): a hit at t peaks at frame time t + this
PHASE_TOLERANCE = 0.020   # 0.7.0-proto: the hits' grid phase within this of PHASE_REFERENCE (s) for a snap
PHASE_SKIP_SECONDS = 0.03       # 0.7.0-proto: hits this close to the start are left out (a cut file's own first onset)
PHASE_MIN_HITS = 4              # 0.7.0-proto: hits needed for the check


@dataclass
class TempoResult:
    method: str
    gate: str
    bpm: float | None = None
    score: float | None = None               # normalised ACF at the chosen period (raw)
    unsnapped_bpm: float | None = None       # the estimate before loop snapping
    snapped: bool = False
    loop_beats: int | None = None
    candidates: list = field(default_factory=list)   # [(bpm, salience), ...]
    onsets: int = 0
    seam_correlation: float | None = None    # loop-seam check for the snapping candidate
    family_score: float | None = None        # best salience over {T/2, T, 2T} (gate of 0.2.0-proto)
    half_beat: bool = False                  # 0.3.0: short material, half-beat salience used
    gate_bpm: float | None = None            # 0.3.1: the estimate the rhythm gate is evaluated at (0.2.0's)
    sparse_loop: bool = False                # 0.4.0: called rhythmic by the sparse-loop test
    grid_alignment: float | None = None      # 0.4.0: evidence of the sparse-loop test
    bar_repeat: float | None = None          # 0.4.0: evidence of the sparse-loop test
    loop_evidence: bool = False              # 0.3.0: the BPM comes from a seamless loop length, not the ACF peak
    hits: int | None = None                  # 0.4.1: onsets that are attacks (energy rises across them)
    percussive_share: float | None = None    # 0.5.0: computed on the low-onset path (fewer than 8 onsets)
    phrase_evidence: str | None = None       # 0.6.0: "phrase_seam" when the snap rests on it
    phrase_seam: float | None = None         # 0.6.0: seam correlation one phrase earlier (16 beats or more)
    grid_phase: float | None = None          # 0.7.0: the hits' grid phase (s) re PHASE_REFERENCE, for the last snap tested
    snap_vetoed: bool = False                # 0.7.0: a snap was refused because the hits are off its grid


def onset_strength(x: np.ndarray, sr: int):
    """Returns (onset envelope, frames per second). N_FFT zeros are prepended so a hit at t = 0 gives an
    onset; frame j is centred at time frame_time(j)."""
    if sr != ANALYSIS_SR:
        g = math.gcd(int(sr), ANALYSIS_SR)
        x = resample_poly(x, ANALYSIS_SR // g, int(sr) // g)
    x = np.concatenate([np.zeros(N_FFT), x])
    S = spectral.stft_mag(x, N_FFT, HOP)
    L = np.log1p(1000.0 * S)
    flux = np.concatenate([[0.0], np.maximum(0.0, np.diff(L, axis=0)).sum(axis=1)])
    fps = ANALYSIS_SR / HOP
    w = max(1, int(round(0.4 * fps)))
    local = np.convolve(flux, np.ones(w) / w, mode="same")
    return np.maximum(0.0, flux - local), fps


def frame_time(j: float) -> float:
    """Centre time (s, re the start of the file) of onset-envelope frame j."""
    return (j * HOP - N_FFT / 2) / ANALYSIS_SR


def time_frame(t: float) -> float:
    return (t * ANALYSIS_SR + N_FFT / 2) / HOP


def seam_correlation(x: np.ndarray, sr: int, bpm: float, n_beats: int, bars_back: int = 1) -> float:
    """Pearson correlation between the onset strength across the seam of the file played twice and across
    the bar line bars_back bars earlier (window: half a beat before to one beat after). A trimmed loop scores
    close to 1. Needs at least two bars. bars_back = 2 (0.6.0-proto) compares with the boundary one phrase earlier."""
    duration = len(x) / sr
    bar = 4 * 60.0 / bpm
    if n_beats < 8:
        return math.nan
    env, _ = onset_strength(np.concatenate([x, x]), sr)
    beat = 60.0 / bpm
    a = time_frame(duration - 0.5 * beat)
    b = time_frame(duration + beat)
    seam = np.array([_interp(env, j) for j in np.arange(a, b, 1.0)])
    prev = np.array([_interp(env, j - bars_back * bar * ANALYSIS_SR / HOP) for j in np.arange(a, b, 1.0)])
    if seam.std() == 0 or prev.std() == 0:
        return 0.0
    return float(np.corrcoef(seam, prev)[0, 1])


def _acf(env: np.ndarray) -> np.ndarray:
    n = len(env)
    e = env - env.mean()
    nfft = 1 << int(math.ceil(math.log2(2 * n)))
    F = np.fft.rfft(e, nfft)
    r = np.fft.irfft(F * np.conj(F), nfft)[:n]   # biased: no division by the overlap count
    return r / r[0] if r[0] > 0 else r


def _interp(r: np.ndarray, lag: float) -> float:
    if lag < 0 or lag >= len(r) - 1:
        return 0.0
    i = int(lag)
    f = lag - i
    return float(r[i] * (1 - f) + r[i + 1] * f)


def salience(r: np.ndarray, fps: float, bpm: float) -> float:
    """Mean ACF over the first K_MULTIPLES multiples of the beat period within MAX_LAG_FRACTION of the
    envelope; -inf if fewer than 2."""
    L = 60.0 * fps / bpm
    vals = [_interp(r, k * L) for k in range(1, K_MULTIPLES + 1) if k * L <= MAX_LAG_FRACTION * (len(r) - 1)]
    return float(np.mean(vals)) if len(vals) >= 2 else -math.inf


def salience_half(r: np.ndarray, fps: float, bpm: float) -> float:
    """Mean ACF over the first 2 K_MULTIPLES half-beat multiples within MAX_LAG_FRACTION of the envelope; -inf if
    fewer than 2."""
    L = 30.0 * fps / bpm
    vals = [_interp(r, k * L) for k in range(1, 2 * K_MULTIPLES + 1) if k * L <= MAX_LAG_FRACTION * (len(r) - 1)]
    return float(np.mean(vals)) if len(vals) >= 2 else -math.inf


def salience_short(r: np.ndarray, fps: float, bpm: float) -> float:
    """tempo/0.3.0-proto, short material: the mean of the beat salience and the half-beat salience."""
    a, b = salience(r, fps, bpm), salience_half(r, fps, bpm)
    return 0.5 * (a + b) if math.isfinite(a) and math.isfinite(b) else -math.inf


def _circular_acf(e: np.ndarray) -> np.ndarray:
    e = e - e.mean()
    F = np.fft.rfft(e)
    r = np.fft.irfft(F * np.conj(F), len(e))
    return r / r[0] if r[0] > 0 else r


def _grid_alignment(times: np.ndarray, period: float) -> float:
    """Largest share of onset times within SPARSE_GRID_TOLERANCE of a grid of the given period, over 48 phases."""
    best = 0.0
    for ph in np.linspace(0.0, period, 48, endpoint=False):
        dev = np.abs(((times - ph + period / 2.0) % period) - period / 2.0)
        best = max(best, float(np.mean(dev <= SPARSE_GRID_TOLERANCE)))
    return best


def _loop_candidates(env: np.ndarray, pk: np.ndarray, duration: float, preferred_lo: float, aligned=None):
    """(b, n, grid alignment, bar repeat) for every whole-beat loop length inside the preferred octave. aligned (0.4.2):
    the onsets whose times enter the grid alignment (the hits); None for every onset."""
    times = np.array([frame_time(p) for p, a in zip(pk, aligned if aligned is not None else [True] * len(pk)) if a])
    j0, j1 = int(round(time_frame(0.0))), int(round(time_frame(duration)))
    loop = env[j0:j1]
    out = []
    if len(loop) < 16 or not len(times):
        return out
    r = np.concatenate([_circular_acf(loop), [1.0]])
    for n in LOOP_BEATS:
        b = 60.0 * n / duration
        if preferred_lo <= b < 2.0 * preferred_lo:
            out.append((b, n, _grid_alignment(times, 15.0 / b), _interp(r, 4.0 * len(loop) / n)))
    return out


def _sparse_loop(env, pk, duration, preferred_lo, aligned=None, strong_hits=None):
    """tempo/0.4.0-proto: the first loop candidate passing both thresholds, or None. strong_hits (0.5.0): the number of
    hits, when a candidate whose alignment over them reaches SPARSE_STRONG_ALIGNMENT may pass without bar repetition."""
    for b, n, al, rep in _loop_candidates(env, pk, duration, preferred_lo, aligned):
        if al >= SPARSE_MIN_ALIGNMENT and rep >= SPARSE_MIN_BAR_REPEAT:
            return b, n, al, rep
        if strong_hits is not None and strong_hits >= SPARSE_STRONG_MIN_HITS and al >= SPARSE_STRONG_ALIGNMENT:
            return b, n, al, rep
    return None


def percussive_share(x: np.ndarray, sr: int) -> float:
    """tempo/0.5.0-proto: energy of the percussive part of a median-filtering HPSS over the total (2048-point Hann, hop
    512, at 22.05 kHz)."""
    x = np.asarray(x, dtype=float)
    if sr != ANALYSIS_SR:
        g = math.gcd(int(sr), ANALYSIS_SR)
        x = resample_poly(x, ANALYSIS_SR // g, int(sr) // g)
    S = spectral.stft_mag(x, 2048, 512)
    _, pmask = spectral.hpss_masks(S)
    total = float(np.sum(S * S))
    return float(np.sum((S * pmask) ** 2) / total) if total > 0 else 0.0


def _sparse_evidence(env, pk, duration, preferred_lo, aligned=None):
    c = _loop_candidates(env, pk, duration, preferred_lo, aligned)
    return (c[0][2], c[0][3]) if c else (None, None)


def count_hits(x: np.ndarray, sr: int, pk: np.ndarray) -> int:
    return sum(hit_flags(x, sr, pk))


def hit_flags(x: np.ndarray, sr: int, pk: np.ndarray) -> list:
    """tempo/0.4.1-proto: the onsets (envelope frames pk) that are attacks. Across the onset time, compared over
    HIT_PRE_SECONDS before and HIT_POST_SECONDS after it: the input's mean square rises, or the median of its
    absolute first difference (a high-frequency level that one click cannot move) rises by more than
    HIT_HF_RATIO. A cut into silence fails both; a snare or hat over a kick's tail passes the second. An onset
    with nothing before it counts."""
    x = np.asarray(x, dtype=float)
    d = np.abs(np.diff(x, prepend=x[:1]))
    pre_n, post_n = int(round(HIT_PRE_SECONDS * sr)), int(round(HIT_POST_SECONDS * sr))
    flags = []
    for p in pk:
        i = max(0, int(round(frame_time(p) * sr)))
        lo = max(0, i - pre_n)
        pre, post = x[lo:i], x[i:i + post_n]
        e_pre = float(np.mean(pre * pre)) if len(pre) else 0.0
        e_post = float(np.mean(post * post)) if len(post) else 0.0
        m_pre = float(np.median(d[lo:i])) if i > lo else 0.0
        m_post = float(np.median(d[i:i + post_n])) if len(post) else 0.0
        flags.append(bool(e_post > e_pre or m_post > HIT_HF_RATIO * m_pre))
    return flags


def hit_times(env: np.ndarray, pk: np.ndarray, flags) -> np.ndarray:
    """tempo/0.7.0-proto: frame times of the hits, refined by parabolic interpolation of the onset envelope at each peak."""
    out = []
    for p, f in zip(pk, flags):
        if not f:
            continue
        j = float(p)
        if 0 < p < len(env) - 1:
            a, b, c = float(env[p - 1]), float(env[p]), float(env[p + 1])
            d = a - 2.0 * b + c
            if d != 0.0:
                j += 0.5 * (a - c) / d
        out.append(frame_time(j))
    return np.array(out)


def grid_phase(times: np.ndarray, bpm: float) -> float | None:
    """tempo/0.7.0-proto: the circular mean of the hit times after PHASE_SKIP_SECONDS modulo the 16th-note step of bpm, re
    PHASE_REFERENCE, in seconds within (-step / 2, step / 2]; None with fewer than PHASE_MIN_HITS such hits."""
    t = times[times > PHASE_SKIP_SECONDS] - PHASE_REFERENCE
    if len(t) < PHASE_MIN_HITS:
        return None
    step = 15.0 / bpm
    z = np.mean(np.exp(2j * np.pi * t / step))
    return float(np.angle(z)) / (2.0 * np.pi) * step


def _grid_peak(grid: np.ndarray, sal: np.ndarray) -> float:
    """The grid tempo of the largest finite salience, refined by parabolic interpolation (as in 0.1.0)."""
    i = int(np.nanargmax(np.where(np.isfinite(sal), sal, -np.inf)))
    bpm = float(grid[i])
    if 0 < i < len(grid) - 1 and all(np.isfinite(sal[i - 1:i + 2])):
        y0, y1, y2 = sal[i - 1], sal[i], sal[i + 1]
        den = y0 - 2 * y1 + y2
        if den < 0:
            bpm += GRID_STEP * 0.5 * (y0 - y2) / den
    return bpm


def estimate_tempo(x: np.ndarray, sr: int, preferred_lo: float = PREFERRED_LO, snap: bool = True,
                   version: str = METHOD_VERSION) -> TempoResult:
    if version not in VERSIONS:
        raise ValueError(f"unknown method version {version}")
    METHOD = version
    duration = len(x) / sr
    if duration < MIN_SECONDS:
        return TempoResult(METHOD, "too_short")
    if spectral.rms_db(x) < SILENCE_DB:
        return TempoResult(METHOD, "silent")
    env, fps = onset_strength(x, sr)
    top = float(np.percentile(env, 99))
    pk, _ = find_peaks(env, height=0.3 * top if top > 0 else 1.0, distance=max(1, int(0.05 * fps)))
    onsets = int(len(pk))
    if onsets < MIN_ONSETS:
        return TempoResult(METHOD, "not_rhythmic", onsets=onsets)
    flags = hit_flags(x, sr, pk) if version in V041X else None
    hits = sum(flags) if flags is not None else None
    if hits is not None and hits < MIN_ONSETS:           # 0.4.1: three hits (or fewer) are not a tempo
        return TempoResult(METHOD, "not_rhythmic", onsets=onsets, hits=hits)
    perc = percussive_share(x, sr) if version in V050X and onsets < FAMILY_MIN_ONSETS else None
    if perc is not None and perc < MIN_PERCUSSIVE:       # 0.5.0: a pad's chord changes are not a tempo (F-D8)
        return TempoResult(METHOD, "not_rhythmic", onsets=onsets, hits=hits, percussive_share=perc)
    r = _acf(env)
    half = version in (V030, V031) + V04X and SHORT_MULTIPLES * 60.0 * fps / preferred_lo > MAX_LAG_FRACTION * (len(r) - 1)
    sal_fn = salience_short if half else salience
    grid = np.arange(preferred_lo, 2.0 * preferred_lo, GRID_STEP)
    sal = np.array([sal_fn(r, fps, b) for b in grid])
    if not np.any(np.isfinite(sal)):
        return TempoResult(METHOD, "too_short", onsets=onsets)
    bpm = _grid_peak(grid, sal)
    # 0.3.1: the gate's estimate is the full-beat one (0.2.0's), whatever rule then chooses the reported tempo.
    gate_bpm = bpm
    if version in (V031,) + V04X and half:
        gate_bpm = _grid_peak(grid, np.array([salience(r, fps, b) for b in grid]))
    # Score, candidates and the rhythm gate use the full-beat salience in every version (0.3.0 changes only which
    # tempo is chosen, not whether the material is rhythmic).
    score = salience(r, fps, bpm)
    cands = []
    for b in (bpm / 2.0, bpm, bpm * 2.0):
        sv = salience(r, fps, b)
        cands.append((round(b, 3), round(sv, 4) if math.isfinite(sv) else None))
    res = TempoResult(METHOD, "ok", bpm=bpm, score=score, candidates=cands, onsets=onsets, half_beat=half, hits=hits,
                      percussive_share=perc)
    times = hit_times(env, pk, flags) if version == V070 else None

    def on_grid(b):
        """0.7.0 (F-D28): False when the hits' grid phase for b lies outside PHASE_TOLERANCE."""
        if version != V070:
            return True
        ph = grid_phase(times, b)
        res.grid_phase = ph
        if ph is not None and abs(ph) > PHASE_TOLERANCE:
            res.snap_vetoed = True
            return False
        return True

    def family_of(b):
        """Best selection salience over {b/2, b, 2b} (0.3.0 loop-length evidence)."""
        return max((v for v in (sal_fn(r, fps, b), sal_fn(r, fps, b / 2.0), sal_fn(r, fps, b * 2.0)) if math.isfinite(v)),
                   default=-math.inf)

    if version in (V031,) + V04X:
        res.gate_bpm = gate_bpm
        family = max((v for v in (salience(r, fps, gate_bpm), salience(r, fps, gate_bpm / 2.0), salience(r, fps, gate_bpm * 2.0))
                      if math.isfinite(v)), default=-math.inf)
    else:
        family = max(v for v in (score, salience(r, fps, bpm / 2.0), salience(r, fps, bpm * 2.0)) if math.isfinite(v))
    res.family_score = family
    use_family = version != V010 and onsets >= FAMILY_MIN_ONSETS
    low_onset_score = salience(r, fps, gate_bpm) if version in V04X else score     # F-D23 (0.4.0)
    if (family if use_family else low_onset_score) < MIN_PERIODICITY:
        res.gate, res.bpm = "not_rhythmic", None
        if version in V04X and snap and onsets >= FAMILY_MIN_ONSETS:
            aligned = flags if version in V042X else None     # 0.4.2: the grid alignment over the hits (F-D22)
            hit = _sparse_loop(env, pk, duration, preferred_lo, aligned, hits if version in V050X else None)
            if hit is not None and not on_grid(hit[0]):
                hit = None
            if hit is not None:
                b, n, al, rep = hit
                res.gate, res.bpm, res.snapped, res.loop_beats, res.sparse_loop = "ok", b, True, n, True
                res.unsnapped_bpm, res.grid_alignment, res.bar_repeat = bpm, al, rep
                res.score = salience(r, fps, b)
                res.candidates = [(round(c, 3), round(v, 4) if math.isfinite(v) else None)
                                  for c, v in ((c, salience(r, fps, c)) for c in (b / 2.0, b, b * 2.0))]
            elif version in V04X:
                res.grid_alignment, res.bar_repeat = _sparse_evidence(env, pk, duration, preferred_lo, aligned)
        return res
    if snap:
        best = None
        for n in LOOP_BEATS:
            b = 60.0 * n / duration
            rel = abs(bpm - b) / b
            if rel <= SNAP_TOLERANCE and (best is None or rel < best[0]):
                best = (rel, n, b)
        if best is not None:
            res.seam_correlation = seam_correlation(x, sr, best[2], best[1])
            if version in V060X and res.seam_correlation < SEAM_MIN_CORRELATION and best[1] >= 2 * 4 * PHRASE_BARS:
                # F-D22: the phrase-level seam test (a loop of two phrases or more)
                res.phrase_seam = seam_correlation(x, sr, best[2], best[1], bars_back=PHRASE_BARS)
                if res.phrase_seam >= PHRASE_MIN_CORRELATION:
                    res.phrase_evidence = "phrase_seam"
            if (res.seam_correlation >= SEAM_MIN_CORRELATION or res.phrase_evidence is not None) and not on_grid(best[2]):
                res.phrase_evidence = None
            elif res.seam_correlation >= SEAM_MIN_CORRELATION or res.phrase_evidence is not None:
                res.unsnapped_bpm = bpm
                res.bpm, res.snapped, res.loop_beats = best[2], True, best[1]
                if version in V041X:     # the alternatives are those of the reported (snapped) tempo
                    res.candidates = [(round(c, 3), round(v, 4) if math.isfinite(v) else None)
                                      for c, v in ((c, salience(r, fps, c)) for c in (res.bpm / 2.0, res.bpm, res.bpm * 2.0))]
        if version in (V030, V031) + V04X and not res.snapped:
            # Loop-length evidence (F-D14): a seamless whole-beat loop length whose metrical family is at least as
            # salient as the estimate's.
            for n in LOOP_BEATS:
                b = 60.0 * n / duration
                if not preferred_lo <= b < 2.0 * preferred_lo:
                    continue
                seam = seam_correlation(x, sr, b, n)
                phrase_seam = None             # 0.6.0: the phrase seam of a loop of two phrases or more
                if version in V060X and seam < SEAM_MIN_CORRELATION and n >= 2 * 4 * PHRASE_BARS:
                    phrase_seam = seam_correlation(x, sr, b, n, bars_back=PHRASE_BARS)
                phrase_ok = phrase_seam is not None and phrase_seam >= PHRASE_MIN_CORRELATION
                if (seam >= SEAM_MIN_CORRELATION or phrase_ok) and family_of(b) >= family_of(bpm) and on_grid(b):
                    if phrase_ok:
                        res.phrase_evidence, res.phrase_seam = "phrase_seam", phrase_seam
                    res.unsnapped_bpm, res.seam_correlation = bpm, seam
                    res.bpm, res.snapped, res.loop_beats, res.loop_evidence = b, True, n, True
                    res.score = salience(r, fps, b)
                    res.candidates = [(round(c, 3), round(v, 4) if math.isfinite(v) else None)
                                      for c, v in ((c, salience(r, fps, c)) for c in (b / 2.0, b, b * 2.0))]
                    break
    return res


def accuracy1(truth: float, est: float | None, tol: float = 0.04) -> bool:
    """Gouyon et al. (2006) Accuracy 1: within 4 % of the reference tempo."""
    return est is not None and abs(est - truth) <= tol * truth


def accuracy2(truth: float, est: float | None, tol: float = 0.04) -> bool:
    """Accuracy 2: within 4 % of the reference tempo or of 2, 3, 1/2 or 1/3 times it."""
    return est is not None and any(abs(est - f * truth) <= tol * f * truth for f in (1.0, 2.0, 3.0, 0.5, 1.0 / 3.0))

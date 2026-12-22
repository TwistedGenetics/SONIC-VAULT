"""tempo/0.8.0-proto (SV-BETA-007): tempo/0.4.0 for files of 2 s or more, unchanged; a rule for shorter loops.

tempo/0.4.0 refuses every file under 2 s, so a one-bar break above 120 BPM never gets a tempo. A file's length gives
the tempo only when the file IS a whole bar, so the length is used here only as a hypothesis that the hits must confirm:
  1. hypothesis: the file is one 4/4 bar, tempo 240 / duration, taken only between 118 and 200 BPM;
  2. hits: attacks (as tempo/0.4.1's hits) at sub-frame times; at least MIN_HITS, and one in every beat of the bar;
  3. grid: the hits lie on the bar's sixteenth grid (late odd sixteenths allowed: swing), a grid that begins within 25 ms of
     the START of the file, and lie on it more tightly than on the grids of files of 3, 5 or 7 beats;
  4. repetition: the onset envelope, wrapped round, repeats at one of the bar's halves, beats or half-beats;
  5. level: a backbeat (beats 2 and 4) or a hit on every beat says which octave the tempo is in. Without it the answer
     is "undetermined" with both the tempo and its half; no single tempo is given.
Failing 2, 3 or 4 is "undetermined" without candidates: too little evidence, or not a loop."""
from __future__ import annotations

import numpy as np
from scipy.signal import find_peaks

from . import spectral
from . import tempo as T

V080 = "tempo/0.8.0-proto"
BAR_LO, BAR_HI = 118.0, 200.0
MIN_HITS = 6
MAX_OFFSET = 0.025           # s, silence or a loose first hit before the grid begins
MIN_ALIGNED = 0.70
MIN_LEAD = 0.25              # over the best competing beat count
MIN_REPEAT = 0.15
SWINGS = (0.0, 0.08, 0.16, 0.24, 0.32)
STRONG = 0.36                # a beat's onset strength re the strongest onset


def features(x, sr):
    d = len(x) / sr
    env, fps = T.onset_strength(np.asarray(x, dtype=float), sr)
    top = float(np.percentile(env, 99))
    pk, _ = find_peaks(env, height=0.12 * top if top > 0 else 1.0, distance=max(1, int(0.045 * fps)))
    flags = T.hit_flags(x, sr, pk)
    t = T.hit_times(env, pk, flags) - T.PHASE_REFERENCE
    a = np.array([env[p] for p, f in zip(pk, flags) if f])
    keep = t < d - 0.02
    return d, env, t[keep], a[keep]


def _aligned(t, a, d, beats):
    """How tightly the hits sit on the sixteenth grid of a file of `beats` beats: the length of their mean phase vector
    (1 = all exactly on it, about 0.3 for scattered hits), weighted by the square root of strength, for the best swing;
    with that swing and the grid's offset from the file's start in seconds."""
    step = d / (4 * beats)
    w = np.sqrt(a) / np.sqrt(a).sum()
    best = (0.0, 0.0, 0.0)
    for s in SWINGS:
        u = t / step
        odd = np.floor(u + 0.5 - 0.5 * s) % 2 == 1
        z = complex((w * np.exp(2j * np.pi * (u - np.where(odd, s, 0.0)))).sum())
        if abs(z) > best[0] + 1e-9:
            best = (abs(z), s, float(np.angle(z)) / (2 * np.pi) * step)
    return best


def evidence(x, sr):
    d, env, t, a = features(x, sr)
    e = {"duration": d, "hits": len(t), "bpm": 240.0 / d}
    if len(t) < 2:
        return e
    e["aligned"], e["swing"], e["offset"] = _aligned(t, a, d, 4)
    others = {b: _aligned(t, a, d, b)[0] for b in (3, 5, 7)}
    e["rival"] = max(others.values())
    u = t - e["offset"]
    e["beats_hit"] = len({int(min(3, max(0, (v + d / 64) // (d / 4)))) for v in u})
    j0, j1 = int(round(T.time_frame(0.0))), int(round(T.time_frame(d)))
    r = np.concatenate([T._circular_acf(env[j0:j1]), [1.0]])
    n = j1 - j0
    e["repeat"] = max(T._interp(r, n / k) for k in (2, 4, 8))
    step = d / 16

    def strength(k):
        m = [v for v, q in zip(a, u) if abs(q - k * step) <= 0.35 * step]
        return max(m) / a.max() if m else 0.0
    e["beats"] = [round(float(strength(k)), 3) for k in (0, 4, 8, 12)]
    return e


def estimate_tempo(x, sr):
    x = np.asarray(x, dtype=float)
    if len(x) / sr >= T.MIN_SECONDS:
        r = T.estimate_tempo(x, sr, version=T.V040)
        r.method = V080
        return r
    r = T.TempoResult(V080, "too_short")
    bpm = 240.0 * sr / max(1, len(x))
    if not BAR_LO <= bpm <= BAR_HI:
        return r
    if spectral.rms_db(x) < T.SILENCE_DB:
        r.gate = "silent"
        return r
    e = evidence(x, sr)
    r.gate, r.onsets = "undetermined", e["hits"]
    if (e["hits"] < MIN_HITS or e["beats_hit"] < 4 or e["aligned"] < MIN_ALIGNED
            or abs(e["offset"]) > MAX_OFFSET or e["aligned"] - e["rival"] < MIN_LEAD
            or e["repeat"] < MIN_REPEAT):
        return r
    r.score, r.grid_alignment, r.bar_repeat, r.loop_beats = e["aligned"], e["aligned"], e["repeat"], 4
    r.candidates = [(round(bpm / 2, 3), None), (round(bpm, 3), None)]
    if min(e["beats"][1], e["beats"][3]) >= STRONG:
        r.gate, r.bpm, r.snapped = "ok", bpm, True
    return r

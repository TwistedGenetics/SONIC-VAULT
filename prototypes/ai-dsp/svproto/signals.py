"""Deterministic synthetic signals with analytically known ground truth (Stream D prototypes).

Every generator is a pure function of its arguments (random parts take an explicit seed). The ground truth
of a fixture is the generator's parameters, never the output of a method under test. Signals are float64
mono arrays in [-1, 1]. Partials above 0.45 * sample rate are omitted (band-limited by construction).
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np

A4_HZ = 440.0
A4_MIDI = 69


def midi_to_hz(midi: float) -> float:
    return A4_HZ * 2.0 ** ((midi - A4_MIDI) / 12.0)


def hz_to_midi(hz: float) -> float:
    return A4_MIDI + 12.0 * math.log2(hz / A4_HZ)


def cents(f_measured: float, f_reference: float) -> float:
    """DSP-Lab measurement mathematics: cents = 1200 log2(f_meas / f_ref)."""
    return 1200.0 * math.log2(f_measured / f_reference)


def _t(seconds: float, sr: int) -> np.ndarray:
    return np.arange(int(round(seconds * sr))) / sr


def adsr(n: int, sr: int, attack=0.005, decay=0.1, sustain=0.7, release=0.05) -> np.ndarray:
    """Linear attack, exponential-ish decay to sustain, linear release over the last `release` seconds."""
    env = np.full(n, sustain, dtype=float)
    a = max(1, int(attack * sr))
    d = max(1, int(decay * sr))
    r = max(1, int(release * sr))
    env[:a] = np.linspace(0.0, 1.0, a, endpoint=False)[: min(a, n)]
    if a < n:
        k = np.arange(min(d, n - a))
        env[a:a + len(k)] = sustain + (1.0 - sustain) * np.exp(-5.0 * k / d)
    if r < n:
        env[n - r:] *= np.linspace(1.0, 0.0, r)
    return env


def additive(f0: float, seconds: float, sr: int, amps, phases=None, f0_track=None) -> np.ndarray:
    """Sum of harmonics k*f0 (k = 1..len(amps)) with amplitudes amps[k-1]; harmonics above 0.45 sr are
    dropped. f0_track (array of instantaneous f0 per sample) overrides f0 for glides and vibrato."""
    n = int(round(seconds * sr))
    if f0_track is None:
        inst = np.full(n, float(f0))
    else:
        inst = np.asarray(f0_track, dtype=float)[:n]
    phase = 2.0 * np.pi * np.cumsum(inst) / sr
    out = np.zeros(n)
    fmax = float(np.max(inst))
    for k, a in enumerate(amps, start=1):
        if a == 0.0 or k * fmax >= 0.45 * sr:
            continue
        ph = 0.0 if phases is None else phases[k - 1]
        out += a * np.sin(k * phase + ph)
    return out


def saw_amps(n_harm: int):
    return [1.0 / k for k in range(1, n_harm + 1)]


def square_amps(n_harm: int):
    return [1.0 / k if k % 2 else 0.0 for k in range(1, n_harm + 1)]


def normalise(x: np.ndarray, peak: float = 0.8) -> np.ndarray:
    m = float(np.max(np.abs(x))) if x.size else 0.0
    return x * (peak / m) if m > 0 else x


def tone(f0: float, seconds: float, sr: int, timbre: str = "saw", n_harm: int = 40, env: bool = True) -> np.ndarray:
    if timbre == "sine":
        amps = [1.0]
    elif timbre == "saw":
        amps = saw_amps(n_harm)
    elif timbre == "square":
        amps = square_amps(n_harm)
    elif timbre == "triangle":
        amps = [((-1) ** ((k - 1) // 2)) / (k * k) if k % 2 else 0.0 for k in range(1, n_harm + 1)]
    else:
        raise ValueError(timbre)
    x = additive(f0, seconds, sr, amps)
    if env:
        x *= adsr(len(x), sr)
    return normalise(x)


def reese(f0: float, seconds: float, sr: int, detune_cents: float = 10.0, n_saws: int = 2) -> np.ndarray:
    """n detuned saws spread symmetrically over +/- detune_cents around f0 (the reference pitch is f0)."""
    x = np.zeros(int(round(seconds * sr)))
    offsets = np.linspace(-detune_cents, detune_cents, n_saws) if n_saws > 1 else [0.0]
    for i, c in enumerate(offsets):
        f = f0 * 2.0 ** (c / 1200.0)
        x += additive(f, seconds, sr, saw_amps(60), phases=[0.37 * i * k for k in range(1, 61)])
    x *= adsr(len(x), sr, attack=0.01, decay=0.2, sustain=0.8)
    return normalise(x)


def fm_tone(f0: float, seconds: float, sr: int, ratio: float = 1.0, index: float = 2.0) -> np.ndarray:
    t = _t(seconds, sr)
    x = np.sin(2 * np.pi * f0 * t + index * np.sin(2 * np.pi * ratio * f0 * t))
    return normalise(x * adsr(len(t), sr))


def distorted_saw(f0: float, seconds: float, sr: int, drive: float = 4.0) -> np.ndarray:
    """tanh(drive * saw): harmonics stay at multiples of f0 (some aliasing above Nyquist is possible; the
    saw itself is band-limited to 0.45 sr before the waveshaper)."""
    x = additive(f0, seconds, sr, saw_amps(60))
    x = np.tanh(drive * x / np.max(np.abs(x)))
    return normalise(x * adsr(len(x), sr))


def glide(f_start: float, f_end: float, seconds: float, sr: int, tau: float = 0.05) -> np.ndarray:
    """808-style sine whose pitch decays exponentially from f_start to f_end (time constant tau); the
    settled pitch is f_end. Amplitude decays slowly so the settled part is audible."""
    t = _t(seconds, sr)
    f = f_end + (f_start - f_end) * np.exp(-t / tau)
    x = additive(0.0, seconds, sr, [1.0, 0.08], f0_track=f)
    x *= np.exp(-t / (0.6 * seconds)) * np.minimum(1.0, t / 0.002 + 1e-9)
    return normalise(x)


def vibrato(f0: float, seconds: float, sr: int, depth_cents: float = 30.0, rate_hz: float = 5.5) -> np.ndarray:
    t = _t(seconds, sr)
    f = f0 * 2.0 ** (depth_cents * np.sin(2 * np.pi * rate_hz * t) / 1200.0)
    x = additive(0.0, seconds, sr, saw_amps(20), f0_track=f)
    return normalise(x * adsr(len(t), sr))


def chord(midis, seconds: float, sr: int, timbre: str = "saw", n_harm: int = 20) -> np.ndarray:
    x = np.zeros(int(round(seconds * sr)))
    for m in midis:
        x += tone(midi_to_hz(m), seconds, sr, timbre, n_harm, env=False)
    x *= adsr(len(x), sr)
    return normalise(x)


def shepard(pitch_class: int, seconds: float, sr: int, centre_midi: float = 60.0, width_oct: float = 1.5) -> np.ndarray:
    """Octave-ambiguous tone: sine partials at every octave of the pitch class, under a Gaussian envelope in
    log frequency centred on centre_midi. Its pitch class is defined; its octave is not."""
    t = _t(seconds, sr)
    x = np.zeros(len(t))
    for octave in range(0, 10):
        m = 12 * octave + pitch_class
        f = midi_to_hz(m)
        if f < 20 or f >= 0.45 * sr:
            continue
        w = math.exp(-0.5 * ((m - centre_midi) / (12.0 * width_oct)) ** 2)
        x += w * np.sin(2 * np.pi * f * t)
    return normalise(x * adsr(len(t), sr))


def white_noise(seconds: float, sr: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    return normalise(rng.standard_normal(int(round(seconds * sr))), 0.5)


# ---- drums ---------------------------------------------------------------------------------------------

def kick(sr: int, f_start=150.0, f_end=50.0, decay=0.25, seconds=0.4, click=0.3, seed=1) -> np.ndarray:
    t = _t(seconds, sr)
    f = f_end + (f_start - f_end) * np.exp(-t / 0.03)
    body = np.sin(2 * np.pi * np.cumsum(f) / sr) * np.exp(-t / decay)
    rng = np.random.default_rng(seed)
    clk = click * rng.standard_normal(len(t)) * np.exp(-t / 0.002)
    return normalise(body + clk, 0.9)


def snare(sr: int, tone_hz=190.0, seconds=0.25, noise_decay=0.06, seed=2) -> np.ndarray:
    t = _t(seconds, sr)
    rng = np.random.default_rng(seed)
    body = 0.5 * np.sin(2 * np.pi * tone_hz * t) * np.exp(-t / 0.05)
    nz = rng.standard_normal(len(t))
    nz = np.diff(nz, prepend=0.0)          # first difference: brighter noise
    return normalise(body + 0.6 * nz * np.exp(-t / noise_decay), 0.8)


def hat(sr: int, seconds=0.08, decay=0.015, seed=3, open_hat=False) -> np.ndarray:
    if open_hat:
        seconds, decay = 0.4, 0.12
    t = _t(seconds, sr)
    rng = np.random.default_rng(seed)
    nz = rng.standard_normal(len(t))
    for _ in range(3):                      # repeated first differences: strong high-pass
        nz = np.diff(nz, prepend=0.0)
    return normalise(nz * np.exp(-t / decay), 0.5)


def clap(sr: int, seconds=0.25, seed=4) -> np.ndarray:
    t = _t(seconds, sr)
    rng = np.random.default_rng(seed)
    nz = np.diff(rng.standard_normal(len(t)), prepend=0.0)
    env = np.zeros(len(t))
    for burst in (0.0, 0.011, 0.022):
        env += (t >= burst) * np.exp(-np.maximum(t - burst, 0) / 0.004)
    env += (t >= 0.03) * np.exp(-np.maximum(t - 0.03, 0) / 0.08)
    return normalise(nz * env, 0.8)


@dataclass(frozen=True)
class Pattern:
    """A one-bar 4/4 pattern on a 16-step grid: hit positions (steps 0..15) per drum."""
    name: str
    kick: tuple
    snare: tuple
    hat: tuple


PATTERNS = {
    # Four on the floor with off-beat hats.
    "four_floor": Pattern("four_floor", (0, 4, 8, 12), (4, 12), (2, 6, 10, 14)),
    # Two-step (drum and bass at the written tempo): kick 1 and the 'and' of 2.5, snare 2 and 4, 8th hats.
    "two_step": Pattern("two_step", (0, 10), (4, 12), (0, 2, 4, 6, 8, 10, 12, 14)),
    # A syncopated break in the spirit of classic breakbeats (not a copy of any recording).
    "break": Pattern("break", (0, 2, 10, 11), (4, 7, 9, 12, 15), (0, 2, 4, 6, 8, 10, 12, 14)),
    # Half-time: snare on beat 3 only.
    "half_time": Pattern("half_time", (0, 7), (8,), (0, 2, 4, 6, 8, 10, 12, 14)),
}


def drum_loop(bpm: float, bars: int, sr: int, pattern: str = "four_floor", swing: float = 0.0,
              seed: int = 10, humanise_ms: float = 0.0) -> np.ndarray:
    """A loop of exactly `bars` bars at `bpm` (length = bars * 4 * 60 / bpm seconds, rounded to the
    nearest sample). Hits start at exact grid positions (swing delays odd 16ths by swing * 1/16 note)."""
    p = PATTERNS[pattern]
    beat = 60.0 / bpm
    step = beat / 4.0
    n = int(round(bars * 4 * beat * sr))
    out = np.zeros(n + sr)                  # room for the last tails, trimmed below
    rng = np.random.default_rng(seed)
    voices = {
        "kick": kick(sr, seed=seed + 1),
        "snare": snare(sr, seed=seed + 2),
        "hat": hat(sr, seed=seed + 3),
    }
    gains = {"kick": 1.0, "snare": 0.8, "hat": 0.35}
    for bar in range(bars):
        for name, steps in (("kick", p.kick), ("snare", p.snare), ("hat", p.hat)):
            for s in steps:
                t0 = (bar * 16 + s) * step
                if s % 2 == 1:
                    t0 += swing * step
                if humanise_ms:
                    t0 += rng.normal(0.0, humanise_ms / 1000.0)
                i = max(0, int(round(t0 * sr)))
                v = voices[name]
                out[i:i + len(v)] += gains[name] * v[: len(out) - i]
    return normalise(out[:n], 0.9)


# ---- tonal progressions for key detection ---------------------------------------------------------------

MAJOR_SCALE = (0, 2, 4, 5, 7, 9, 11)
HARMONIC_MINOR = (0, 2, 3, 5, 7, 8, 11)


def triad(root_pc: int, quality: str, base_midi: int = 60):
    third = 4 if quality == "maj" else 3
    fifth = 7 if quality != "dim" else 6
    r = base_midi + root_pc
    return [r, r + third, r + fifth]


def progression(tonic_pc: int, mode: str, sr: int, chord_seconds: float = 0.75, timbre: str = "saw",
                detune_cents: float = 0.0, with_bass: bool = True, n_harm: int = 12) -> np.ndarray:
    """I-IV-V-I (major) or i-iv-V-i (minor, harmonic-minor dominant), chords voiced around middle C with
    a bass note an octave or two below. The key is (tonic_pc, mode) by construction."""
    if mode == "major":
        degrees = [(0, "maj"), (5, "maj"), (7, "maj"), (0, "maj")]
    elif mode == "minor":
        degrees = [(0, "min"), (5, "min"), (7, "maj"), (0, "min")]
    else:
        raise ValueError(mode)
    pieces = []
    for interval, quality in degrees:
        root = (tonic_pc + interval) % 12
        midis = triad(root, quality, 60 - 12 * (root >= 6))
        if with_bass:
            midis = midis + [36 + root]
        shifted = [m + detune_cents / 100.0 for m in midis]
        x = np.zeros(int(round(chord_seconds * sr)))
        for m in shifted:
            x += tone(midi_to_hz(m), chord_seconds, sr, timbre, n_harm, env=False)
        x *= adsr(len(x), sr, attack=0.01, decay=0.1, sustain=0.8, release=0.05)
        pieces.append(x)
    return normalise(np.concatenate(pieces))


def scale_melody(tonic_pc: int, mode: str, sr: int, note_seconds: float = 0.25, timbre: str = "triangle") -> np.ndarray:
    """Ascending and descending scale (harmonic minor for minor) over a sustained tonic drone."""
    steps = MAJOR_SCALE if mode == "major" else HARMONIC_MINOR
    seq = [60 + tonic_pc + s for s in steps] + [72 + tonic_pc] + [60 + tonic_pc + s for s in reversed(steps)]
    notes = [tone(midi_to_hz(m), note_seconds, sr, timbre, 10) for m in seq]
    mel = np.concatenate(notes)
    drone = 0.5 * tone(midi_to_hz(36 + tonic_pc), len(mel) / sr, sr, "saw", 10, env=False)
    return normalise(mel + drone[: len(mel)])


@dataclass
class Fixture:
    """A generated stimulus and its ground truth (from the generator's parameters)."""
    fixture_id: str
    x: np.ndarray
    sr: int
    truth: dict = field(default_factory=dict)
    description: str = ""


# ---- seeded variants for the fresh validation matrix (second increment) ---------------------------------
# New functions only: the generators above are unchanged, so the first increment's fixtures reproduce.

def progression_varied(tonic_pc: int, mode: str, sr: int, seed: int, chord_seconds: float = 0.65,
                       timbre: str = "saw", n_harm: int = 16, with_bass: bool = True) -> np.ndarray:
    """progression() with seeded variation: each voice of each chord gets an amplitude in [0.6, 1.0] and a
    detune in [-5, +5] cents, and the voicing is raised by an octave for chords whose root is below
    F (seeded coin). The key is (tonic_pc, mode) by construction."""
    rng = np.random.default_rng(seed)
    if mode == "major":
        degrees = [(0, "maj"), (5, "maj"), (7, "maj"), (0, "maj")]
    elif mode == "minor":
        degrees = [(0, "min"), (5, "min"), (7, "maj"), (0, "min")]
    else:
        raise ValueError(mode)
    pieces = []
    for interval, quality in degrees:
        root = (tonic_pc + interval) % 12
        base = 60 - 12 * (root >= 6) + (12 if (root < 5 and rng.random() < 0.3) else 0)
        midis = triad(root, quality, base) + ([36 + root] if with_bass else [])
        x = np.zeros(int(round(chord_seconds * sr)))
        for m in midis:
            cents_off = rng.uniform(-5.0, 5.0)
            amp = rng.uniform(0.6, 1.0)
            x += amp * tone(midi_to_hz(m + cents_off / 100.0), chord_seconds, sr, timbre, n_harm, env=False)
        x *= adsr(len(x), sr, attack=0.01, decay=0.1, sustain=0.8, release=0.05)
        pieces.append(x)
    return normalise(np.concatenate(pieces))


def dyad(lower_midi: float, interval: int, seconds: float, sr: int, timbre: str = "saw", n_harm: int = 20) -> np.ndarray:
    """Two notes `interval` semitones apart (7 = a fifth: a power chord)."""
    return chord([lower_midi, lower_midi + interval], seconds, sr, timbre, n_harm)


def weak_fundamental_tone(f0: float, seconds: float, sr: int, fundamental_db: float, n_harm: int = 1) -> np.ndarray:
    """A tone whose fundamental f0 is fundamental_db (negative) below its 2nd harmonic; harmonics 3..n_harm
    at 1/k of the 2nd harmonic's level when n_harm > 2."""
    amps = [10 ** (fundamental_db / 20.0), 1.0] + [2.0 / k for k in range(3, n_harm + 1)]
    x = additive(f0, seconds, sr, amps)
    return normalise(x * adsr(len(x), sr, attack=0.01, decay=0.2, sustain=0.9))


# ---- jungle / drum and bass material (second increment, independent review 01) -------------------------
# New functions only. Patterns are this repository's own designs in the style of jungle breaks; no recording
# is copied or imitated sample by sample.

JUNGLE_PATTERNS = {
    # 2-bar patterns on a 32-step (16th) grid: kick, snare, ghost snare, closed hat, open hat steps.
    "jungle_a": ((0, 10, 16, 26), (4, 12, 20, 28), (7, 9, 15, 23, 25, 30, 31), tuple(range(0, 32, 2)), (14, 30)),
    "jungle_b": ((0, 3, 10, 16, 19, 26), (4, 12, 20, 28), (6, 11, 14, 22, 27), tuple(range(0, 32, 1)), ()),
    "rolled": ((0, 10, 16, 26), (4, 12, 20, 28), (7, 9, 15, 23), tuple(range(0, 32, 2)), (14,)),
    "halftime": ((0, 7, 16, 23), (8, 24), (14, 30), tuple(range(0, 32, 2)), ()),
}


# fresh4 matrix (fourth increment): 2-bar patterns designed for validation only, never used to develop a method.
# Half-time patterns with off-beat kicks (snare on beat 3 of each bar) and counter-cases.
FRESH4_PATTERNS = {
    "ht_off_a": ((0, 6, 11, 16, 27), (8, 24), (13, 21, 29), tuple(range(0, 32, 2)), ()),
    "ht_off_b": ((0, 3, 10, 19, 22), (8, 24), (15, 31), tuple(range(0, 32, 2)), (14,)),
    "ht_off_c": ((0, 7, 9, 16, 25, 30), (8, 24), (), tuple(range(0, 32, 4)), ()),
    "ht_tresillo": ((0, 3, 6, 16, 19, 22), (8, 24), (12, 28), tuple(range(0, 32, 2)), ()),
    "steppa": ((0, 10, 16, 22), (8, 24), (), tuple(range(0, 32, 2)), ()),
    "break_c": ((0, 6, 10, 16, 26), (4, 12, 20, 28), (2, 15, 18, 31), tuple(range(0, 32, 2)), (30,)),
}
# fresh5 matrix (fifth increment): 2-bar patterns and kits designed for validation only. Half-time patterns with
# off-beat kicks and sparse or no hats (rhythm evidence near the gate threshold), and straight counter-cases.
FRESH5_PATTERNS = {
    "ht5_a": ((0, 5, 14, 16, 21, 30), (8, 24), (), tuple(range(0, 32, 4)), ()),
    "ht5_b": ((0, 9, 11, 16, 27), (8, 24), (19,), (2, 6, 10, 14, 18, 22, 26, 30), ()),
    "ht5_c": ((0, 3, 13, 16, 29), (8, 24), (), (), ()),
    "ht5_d": ((0, 6, 9, 19, 22), (8, 24), (15, 31), tuple(range(0, 32, 8)), ()),
    "dnb5_a": ((0, 10, 16, 26), (4, 12, 20, 28), (), tuple(range(0, 32, 2)), (14,)),
    "dnb5_b": ((0, 3, 10, 19, 26), (4, 12, 20, 28), (7, 23), tuple(range(0, 32, 1)), ()),
}
FRESH5_KITS = (
    {"kick": {"f_start": 120.0, "f_end": 48.0, "decay": 0.3}, "snare": {"tone_hz": 165.0, "noise_decay": 0.1}, "hat": {"decay": 0.01}},
    {"kick": {"f_start": 190.0, "f_end": 58.0, "decay": 0.14}, "snare": {"tone_hz": 220.0, "noise_decay": 0.05}, "hat": {"decay": 0.03}},
    {"kick": {"f_start": 150.0, "f_end": 40.0, "decay": 0.4}, "snare": {"tone_hz": 175.0, "noise_decay": 0.12}, "hat": {"decay": 0.015}},
)
# fresh6 matrix (sixth increment): sparse 2-bar patterns designed for validation only. Half-time (snare on beat 3)
# with kick and snare only, with ghost notes, or with one hat per bar; and straight counterparts (snare on 2 and 4).
FRESH6_PATTERNS = {
    "ks_a": ((0, 7, 10, 16, 23, 26), (8, 24), (), (), ()),
    "ks_b": ((0, 3, 11, 16, 19, 27), (8, 24), (), (), ()),
    "ksg_a": ((0, 6, 16, 22), (8, 24), (5, 13, 21, 29), (), ()),
    "ksg_b": ((0, 10, 16, 26, 29), (8, 24), (3, 14, 19, 30), (), ()),
    "ks1h_a": ((0, 7, 16, 23), (8, 24), (), (4, 20), ()),
    "ks1h_b": ((0, 5, 13, 16, 21), (8, 24), (), (12, 28), ()),
    "st_ks": ((0, 10, 16, 26), (4, 12, 20, 28), (), (), ()),
    "st_ksg": ((0, 6, 16, 22), (4, 12, 20, 28), (7, 15, 23, 31), (), ()),
    "st_ks1h": ((0, 10, 16, 26), (4, 12, 20, 28), (), (2, 18), ()),
}
FRESH6_KITS = (
    {"kick": {"f_start": 160.0, "f_end": 50.0, "decay": 0.22}, "snare": {"tone_hz": 195.0, "noise_decay": 0.07}, "hat": {"decay": 0.012}},
    {"kick": {"f_start": 130.0, "f_end": 42.0, "decay": 0.35}, "snare": {"tone_hz": 210.0, "noise_decay": 0.09}, "hat": {"decay": 0.025}},
    {"kick": {"f_start": 175.0, "f_end": 55.0, "decay": 0.16}, "snare": {"tone_hz": 170.0, "noise_decay": 0.06}, "hat": {"decay": 0.018}},
)
# fresh8 matrix (eighth increment): sparse 2-bar patterns and kits designed for validation only (F-D22: sparse loops
# whose sample ends fall off the grid), never used to develop a method.
FRESH8_PATTERNS = {
    "ks8_a": ((0, 5, 16, 21), (8, 24), (), (), ()),
    "ks8_b": ((0, 3, 10, 16, 19), (8, 24), (), (), ()),
    "ksg8_a": ((0, 6, 16, 27), (8, 24), (11, 30), (), ()),
    "ks1h8_a": ((0, 9, 16, 25), (8, 24), (), (12, 28), ()),
    "st8_ks": ((0, 3, 16, 19), (4, 12, 20, 28), (), (), ()),
}
FRESH8_KITS = (
    {"kick": {"f_start": 145.0, "f_end": 47.0, "decay": 0.45}, "snare": {"tone_hz": 188.0, "noise_decay": 0.11}, "hat": {"decay": 0.02}},
    {"kick": {"f_start": 182.0, "f_end": 53.0, "decay": 0.2}, "snare": {"tone_hz": 205.0, "noise_decay": 0.065}, "hat": {"decay": 0.014}},
    {"kick": {"f_start": 125.0, "f_end": 44.0, "decay": 0.3}, "snare": {"tone_hz": 178.0, "noise_decay": 0.09}, "hat": {"decay": 0.022}},
)
# fresh9 matrix (checkpoint of 2 December): sparse 2-bar patterns whose two bars differ (F-D22), kits, for validation only.
FRESH9_PATTERNS = {
    "kd9_a": ((0, 7, 16, 19, 26), (8, 24), (), (), ()),
    "kd9_b": ((0, 10, 16, 22, 29), (8, 24), (), (), ()),
    "kdg9_a": ((0, 5, 16, 27), (8, 24), (13, 31), (), ()),
    "kd1h9_a": ((0, 6, 16, 18, 25), (8, 24), (), (4, 28), ()),
    "st9_kd": ((0, 7, 16, 26), (4, 12, 20, 28), (), (), ()),
}
FRESH9_KITS = (
    {"kick": {"f_start": 168.0, "f_end": 49.0, "decay": 0.38}, "snare": {"tone_hz": 215.0, "noise_decay": 0.075}, "hat": {"decay": 0.017}},
    {"kick": {"f_start": 138.0, "f_end": 46.0, "decay": 0.26}, "snare": {"tone_hz": 172.0, "noise_decay": 0.105}, "hat": {"decay": 0.028}},
    {"kick": {"f_start": 158.0, "f_end": 51.0, "decay": 0.19}, "snare": {"tone_hz": 198.0, "noise_decay": 0.06}, "hat": {"decay": 0.011}},
)

# fresh10 matrix (14 December 2026, after fresh9 was declared used): sparse 2-bar patterns whose two bars differ (F-D22),
# a straight and a dense pattern, and kits that no earlier matrix used. For validation only, never for development.
FRESH10_PATTERNS = {
    "kd10_a": ((0, 9, 16, 21, 30), (8, 24), (), (), ()),
    "kd10_b": ((0, 11, 16, 19, 27), (8, 24), (), (), ()),
    "kdg10_a": ((0, 6, 16, 23, 29), (8, 24), (14, 26), (), ()),
    "kd1h10_a": ((0, 3, 16, 25), (8, 24), (), (12, 28), ()),
    "st10_kd": ((0, 9, 16, 22), (4, 12, 20, 28), (), (), ()),
    "dn10_a": ((0, 6, 10, 16, 22, 26), (4, 12, 20, 28), (3, 9, 15, 19, 25, 31), tuple(range(0, 32, 2)), (30,)),
}
FRESH10_KITS = (
    {"kick": {"f_start": 152.0, "f_end": 48.0, "decay": 0.33}, "snare": {"tone_hz": 222.0, "noise_decay": 0.07}, "hat": {"decay": 0.019}},
    {"kick": {"f_start": 176.0, "f_end": 55.0, "decay": 0.22}, "snare": {"tone_hz": 184.0, "noise_decay": 0.095}, "hat": {"decay": 0.013}},
    {"kick": {"f_start": 131.0, "f_end": 43.0, "decay": 0.41}, "snare": {"tone_hz": 207.0, "noise_decay": 0.082}, "hat": {"decay": 0.025}},
)
# fresh11 matrix (14 December 2026, after fresh10 was run once): sparse 2-bar patterns whose two bars differ (F-D22),
# straight and dense patterns, and kits that no earlier matrix used. For validation only, never for development.
FRESH11_PATTERNS = {
    "kd11_a": ((0, 5, 16, 22, 27), (8, 24), (), (), ()),
    "kd11_b": ((0, 13, 16, 18, 29), (8, 24), (), (), ()),
    "kdg11_a": ((0, 9, 16, 19, 25), (8, 24), (6, 30), (), ()),
    "kd1h11_a": ((0, 7, 16, 21), (8, 24), (), (2, 18), ()),
    "st11_kd": ((0, 6, 16, 26), (4, 12, 20, 28), (), (), ()),
    "dn11_a": ((0, 3, 10, 16, 19, 27), (4, 12, 20, 28), (7, 13, 15, 23, 29), tuple(range(0, 32, 2)), (14,)),
}
FRESH11_KITS = (
    {"kick": {"f_start": 161.0, "f_end": 50.0, "decay": 0.29}, "snare": {"tone_hz": 194.0, "noise_decay": 0.088}, "hat": {"decay": 0.016}},
    {"kick": {"f_start": 143.0, "f_end": 45.0, "decay": 0.36}, "snare": {"tone_hz": 231.0, "noise_decay": 0.062}, "hat": {"decay": 0.021}},
    {"kick": {"f_start": 189.0, "f_end": 57.0, "decay": 0.24}, "snare": {"tone_hz": 176.0, "noise_decay": 0.112}, "hat": {"decay": 0.012}},
)

def reese_release(f0: float, seconds: float, sr: int, detune_cents: float, n_saws: int, release: float) -> np.ndarray:
    """reese() with a release of `release` seconds at its end (fresh9, F-D12: a single note's release tail)."""
    x = np.zeros(int(round(seconds * sr)))
    offsets = np.linspace(-detune_cents, detune_cents, n_saws) if n_saws > 1 else [0.0]
    for i, c in enumerate(offsets):
        x += additive(f0 * 2.0 ** (c / 1200.0), seconds, sr, saw_amps(60), phases=[0.29 * i * k for k in range(1, 61)])
    x *= adsr(len(x), sr, attack=0.01, decay=0.2, sustain=0.8, release=release)
    return normalise(x)


FRESH4_KIT = {"kick": {"f_start": 140.0, "f_end": 45.0, "decay": 0.25}, "snare": {"tone_hz": 182.0, "noise_decay": 0.08},
              "hat": {"decay": 0.02}}


def jungle_break(bpm: float, bars: int, sr: int, pattern: str = "jungle_a", seed: int = 1, swing: float = 0.0,
                 humanise_ms: float = 0.0, chop: bool = False, kit: dict | None = None) -> np.ndarray:
    """A loop of exactly `bars` bars (even) at bpm. Ghost snares at -14 dB, hats alternating accents, a 32nd
    snare roll over the last beat for 'rolled'. chop=True rearranges the 16th slices within each beat (seeded;
    the first slice of every beat stays), as chopped breaks are, keeping the grid and the tempo."""
    if bars % 2:
        raise ValueError("bars must be even (2-bar patterns)")
    kicks, snares, ghosts, hats, opens = (JUNGLE_PATTERNS.get(pattern) or FRESH4_PATTERNS.get(pattern) or FRESH5_PATTERNS.get(pattern)
                                          or FRESH6_PATTERNS.get(pattern) or FRESH8_PATTERNS.get(pattern) or FRESH9_PATTERNS.get(pattern)
                                          or FRESH10_PATTERNS.get(pattern) or FRESH11_PATTERNS[pattern])
    beat = 60.0 / bpm
    step = beat / 4.0
    n = int(round(bars * 4 * beat * sr))
    out = np.zeros(n + sr)
    rng = np.random.default_rng(seed)
    if kit is None:
        v = {"kick": kick(sr, f_start=170.0, f_end=52.0, decay=0.18, seed=seed + 1), "snare": snare(sr, tone_hz=200.0, seed=seed + 2),
             "hat": hat(sr, seed=seed + 3), "open": hat(sr, seed=seed + 4, open_hat=True)}
    else:
        v = {"kick": kick(sr, seed=seed + 1, **kit["kick"]), "snare": snare(sr, seed=seed + 2, **kit["snare"]),
             "hat": hat(sr, seed=seed + 3, **kit["hat"]), "open": hat(sr, seed=seed + 4, open_hat=True)}

    def place(name, t0, gain):
        if humanise_ms:
            t0 += rng.normal(0.0, humanise_ms / 1000.0)
        i = max(0, int(round(t0 * sr)))
        out[i:i + len(v[name])] += gain * v[name][: len(out) - i]

    for rep in range(bars // 2):
        base = rep * 32
        for name, steps, gain in (("kick", kicks, 1.0), ("snare", snares, 0.85), ("snare", ghosts, 0.17),
                                  ("hat", hats, 0.3), ("open", opens, 0.25)):
            for s in steps:
                t0 = (base + s) * step + (swing * step if s % 2 else 0.0)
                g = gain * (1.0 if name != "hat" or s % 4 == 0 else 0.6)
                place(name, t0, g)
        if pattern == "rolled":
            for k in range(8):                       # 32nd notes over the last beat of the 2-bar phrase
                place("snare", (base + 28) * step + k * step / 2.0, 0.35 + 0.06 * k)
    x = out[:n]
    if chop:
        per = 4
        cuts = [int(round(i * step * sr)) for i in range(bars * 16 + 1)]
        slices = [x[cuts[i]:cuts[i + 1]] for i in range(bars * 16)]
        order = []
        for b in range(bars * 4):
            idx = list(range(b * per, b * per + per))
            rest = idx[1:]
            rng.shuffle(rest)
            order += [idx[0]] + rest
        x = np.concatenate([slices[i] for i in order])
    return normalise(x, 0.9)


def rate_change(x: np.ndarray, ratio: float) -> np.ndarray:
    """Playback at `ratio` times the speed (jungle's pitched-up breaks): tempo and pitch both scale by ratio.
    Uses resample_poly with ratio approximated as p / q (q <= 100)."""
    from fractions import Fraction

    from scipy.signal import resample_poly
    fr = Fraction(ratio).limit_denominator(100)
    return resample_poly(x, fr.denominator, fr.numerator)


def progression_chords(chords, sr: int, seed: int, chord_seconds: float = 0.8, timbre: str = "saw", n_harm: int = 14,
                       bass: bool = True) -> np.ndarray:
    """Any chord sequence: chords = [(root_pc, quality), ...], quality in maj, min, dim. Seeded voice levels."""
    rng = np.random.default_rng(seed)
    pieces = []
    for root, quality in chords:
        midis = triad(root, quality, 60 - 12 * (root >= 6)) + ([36 + root] if bass else [])
        x = np.zeros(int(round(chord_seconds * sr)))
        for m in midis:
            x += rng.uniform(0.6, 1.0) * tone(midi_to_hz(m), chord_seconds, sr, timbre, n_harm, env=False)
        pieces.append(x * adsr(len(x), sr, attack=0.02, decay=0.1, sustain=0.8, release=0.05))
    return normalise(np.concatenate(pieces))


def glide_linear(f_start: float, f_end: float, seconds: float, sr: int, glide_s: float = 0.1) -> np.ndarray:
    """808-style sine with a LINEAR (in Hz) glide over glide_s, then held at f_end."""
    t = _t(seconds, sr)
    f = np.where(t < glide_s, f_start + (f_end - f_start) * t / glide_s, f_end)
    x = additive(0.0, seconds, sr, [1.0, 0.08], f0_track=f)
    return normalise(x * np.exp(-t / (0.6 * seconds)) * np.minimum(1.0, t / 0.002 + 1e-9))


def detuned_pair(f0: float, detune_cents: float, seconds: float, sr: int) -> np.ndarray:
    """Two saws, one at f0 and one detune_cents above (asymmetric): the perceived centre is f0 * 2^(d/2400)."""
    x = additive(f0, seconds, sr, saw_amps(40)) + additive(f0 * 2 ** (detune_cents / 1200.0), seconds, sr, saw_amps(40))
    return normalise(x * adsr(len(x), sr))


def fm_bass(f0: float, seconds: float, sr: int, ratio: float = 1.0, index: float = 3.0, index_decay: float | None = None) -> np.ndarray:
    """FM bass: carrier f0, modulator ratio * f0, modulation index decaying with index_decay (s) when given."""
    t = _t(seconds, sr)
    idx = index * (np.exp(-t / index_decay) if index_decay else 1.0)
    x = np.sin(2 * np.pi * f0 * t + idx * np.sin(2 * np.pi * ratio * f0 * t))
    return normalise(x * adsr(len(t), sr))


def saturate(x: np.ndarray, kind: str, amount: float) -> np.ndarray:
    """tanh (drive), hardclip (threshold re peak), foldback (threshold), bitcrush (bits), downsample (factor:
    sample and hold, which aliases)."""
    y = x / max(np.max(np.abs(x)), 1e-12)
    if kind == "tanh":
        y = np.tanh(amount * y)
    elif kind == "hardclip":
        y = np.clip(y, -amount, amount)
    elif kind == "foldback":
        y = np.abs(np.mod(y - amount, 4 * amount) - 2 * amount) - amount
    elif kind == "bitcrush":
        q = 2.0 ** (amount - 1)
        y = np.round(y * q) / q
    elif kind == "downsample":
        k = int(amount)
        y = np.repeat(y[::k], k)[: len(y)]
    else:
        raise ValueError(kind)
    return normalise(y)


def unstable_tone(f0: float, seconds: float, sr: int, attack_semitones: float = 7.0, attack_tau: float = 0.04,
                  drift_cents: float = 0.0, timbre_harmonics: int = 20) -> np.ndarray:
    """A saw whose pitch starts attack_semitones above f0 and falls to it with time constant attack_tau, then
    drifts linearly by drift_cents over the second half (tape-style). The held note is f0."""
    t = _t(seconds, sr)
    semis = attack_semitones * np.exp(-t / attack_tau)
    drift = drift_cents * np.clip((t - 0.5 * seconds) / (0.5 * seconds), 0.0, 1.0) / 100.0
    f = f0 * 2.0 ** ((semis + drift) / 12.0)
    x = additive(0.0, seconds, sr, saw_amps(timbre_harmonics), f0_track=f)
    return normalise(x * adsr(len(t), sr))


def lowpass(x: np.ndarray, sr: int, fc: float) -> np.ndarray:
    """Two cascaded one-pole low-passes at fc (a gentle filter sweep stand-in)."""
    from scipy.signal import lfilter
    a = math.exp(-2 * math.pi * fc / sr)
    y = lfilter([1 - a], [1, -a], x)
    return normalise(lfilter([1 - a], [1, -a], y))


CHORD_TYPES = {"maj": (0, 4, 7), "min": (0, 3, 7), "dim": (0, 3, 6), "aug": (0, 4, 8), "maj7": (0, 4, 7, 11),
               "min7": (0, 3, 7, 10), "dom7": (0, 4, 7, 10), "sus2": (0, 2, 7), "sus4": (0, 5, 7)}


def chord_voicing(root_midi: int, kind: str, inversion: int = 0) -> list:
    notes = [root_midi + i for i in CHORD_TYPES[kind]]
    for _ in range(inversion % len(notes)):
        notes = notes[1:] + [notes[0] + 12]
    return notes

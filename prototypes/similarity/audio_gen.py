"""Generated audio for the near-duplicate prototype.

Everything here is synthesised from seeded random parameters: no recordings, no commercial samples and
none of the owner's files (PLAN.md section 6, "Fixtures"). Nothing is read from or written to any
library; the only files written are temporary WAV/MP3/M4A files for the FFmpeg round trip, in a
temporary directory that is removed afterwards.

Sound families are electronic-music one-shots and short loops. Variants model what turns one
recording into a "near duplicate" (F-32, R-21): gain, trim, sample-rate conversion, lossy re-encoding,
added noise, mild EQ, and combinations. Stress variants (varispeed pitch change, heavy noise, heavy
low-pass) are reported separately: they are outside what the fingerprint is designed to match.
"""
from __future__ import annotations

import math
import os
import shutil
import subprocess
import tempfile
from dataclasses import dataclass, field, replace
from fractions import Fraction

import numpy as np
from scipy.io import wavfile
from scipy.signal import lfilter, resample_poly, butter, sosfilt

SR = 44100
FAMILIES = ("kick", "snare", "hat", "clap", "bass", "reese", "pad", "pluck", "fm", "loop", "stab", "tone")
NOISE_FAMILIES = frozenset({"snare", "hat", "clap"})   # mostly noise, so a "noise twin" exists

MAIN_RELATIONS = ("gain", "trim", "resample", "encoding_mp3", "encoding_aac", "noise", "eq", "combo")
ENCODING_RELATIONS = frozenset({"encoding_mp3", "encoding_aac"})
STRESS_RELATIONS = ("pitch_up_1st", "pitch_down_1st", "noise_10db", "lowpass_1k")

# Maps a prototype relation to the schema's duplicate_members.relation vocabulary (schema 1, section 11).
SCHEMA_RELATION = {
    "gain": "gain", "trim": "trim", "resample": "resample", "encoding_mp3": "encoding", "encoding_aac": "encoding",
    "noise": "processed", "eq": "processed", "combo": "processed",
    "pitch_up_1st": "pitch", "pitch_down_1st": "pitch", "noise_10db": "processed", "lowpass_1k": "processed",
}


@dataclass
class Sound:
    name: str
    family: str
    sr: int
    x: np.ndarray                     # float32, shape (n,) or (n, 2)
    params: dict = field(default_factory=dict)
    relation: str | None = None       # None for an original
    source: str | None = None         # the original's name, for a variant or a twin

    @property
    def duration_s(self) -> float:
        return self.x.shape[0] / float(self.sr)


# ----------------------------------------------------------------------------------------------
# Small DSP helpers
# ----------------------------------------------------------------------------------------------

def biquad(kind: str, f0: float, sr: int, q: float = 0.7071, gain_db: float = 0.0):
    """RBJ Audio EQ Cookbook biquads. Returns (b, a) normalised so a[0] == 1."""
    f0 = min(f0, 0.45 * sr)
    w0 = 2.0 * math.pi * f0 / sr
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2.0 * q)
    A = 10.0 ** (gain_db / 40.0)
    if kind == "lowpass":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "highpass":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "bandpass":
        b = [alpha, 0.0, -alpha]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "peaking":
        b = [1 + alpha * A, -2 * cw, 1 - alpha * A]; a = [1 + alpha / A, -2 * cw, 1 - alpha / A]
    elif kind in ("lowshelf", "highshelf"):
        sa = 2.0 * math.sqrt(A) * alpha
        if kind == "lowshelf":
            b = [A * ((A + 1) - (A - 1) * cw + sa), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sa)]
            a = [(A + 1) + (A - 1) * cw + sa, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sa]
        else:
            b = [A * ((A + 1) + (A - 1) * cw + sa), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sa)]
            a = [(A + 1) - (A - 1) * cw + sa, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sa]
    else:
        raise ValueError(kind)
    b = np.asarray(b) / a[0]
    a = np.asarray(a) / a[0]
    return b, a


def _filt(kind, x, f0, sr, q=0.7071, gain_db=0.0):
    b, a = biquad(kind, f0, sr, q, gain_db)
    return lfilter(b, a, x, axis=0)


def _env(n, sr, tau):
    return np.exp(-np.arange(n) / (sr * tau))


def _attack(n, sr, attack_s):
    k = max(1, int(attack_s * sr))
    e = np.ones(n)
    e[:min(k, n)] = np.linspace(0.0, 1.0, min(k, n), endpoint=False)
    return e


def _fade_out(x, sr, ms=5.0):
    k = min(len(x), max(1, int(sr * ms / 1000.0)))
    ramp = np.linspace(1.0, 0.0, k)
    y = np.array(x, dtype=np.float64, copy=True)
    if y.ndim == 2:
        y[-k:] *= ramp[:, None]
    else:
        y[-k:] *= ramp
    return y


def _saw(freq, n, sr, phase0=0.0):
    ph = (phase0 + np.arange(n) * freq / sr) % 1.0
    return 2.0 * ph - 1.0


_NOTE_OFFSET = 0          # semitones added to every MIDI note; set only inside make_sound(note_offset=...)


def _midi_hz(m):
    return 440.0 * 2.0 ** ((m + _NOTE_OFFSET - 69) / 12.0)


def _normalise(x, peak_db=-1.0):
    p = np.max(np.abs(x))
    if p <= 0:
        return x.astype(np.float32)
    return (x * (10 ** (peak_db / 20.0) / p)).astype(np.float32)


def rms(x) -> float:
    x = np.asarray(x, dtype=np.float64)
    return float(np.sqrt(np.mean(x * x))) if x.size else 0.0


# ----------------------------------------------------------------------------------------------
# Families. Each draws its parameters from `prng` and its noise from `nrng`, so a "noise twin"
# (same parameters, different noise) is a family call with the same prng state and another nrng.
# ----------------------------------------------------------------------------------------------

def _kick(prng, nrng, sr):
    dur = prng.uniform(0.25, 0.8); n = int(dur * sr)
    f_start, f_end = prng.uniform(120, 300), prng.uniform(40, 65)
    tau_p, tau_a, click = prng.uniform(0.02, 0.08), prng.uniform(0.1, 0.4), prng.uniform(0.05, 0.3)
    t = np.arange(n) / sr
    f = f_end + (f_start - f_end) * np.exp(-t / tau_p)
    x = np.sin(2 * np.pi * np.cumsum(f) / sr) * _env(n, sr, tau_a)
    burst = nrng.standard_normal(n) * _env(n, sr, 0.004) * click
    x = x + _filt("highpass", burst, 2000, sr)
    return x, dict(dur=dur, f_start=f_start, f_end=f_end, tau_p=tau_p, tau_a=tau_a, click=click)


def _snare(prng, nrng, sr):
    dur = prng.uniform(0.2, 0.5); n = int(dur * sr)
    ft, tau_t = prng.uniform(160, 260), prng.uniform(0.03, 0.1)
    fc, tau_n, mix = prng.uniform(1500, 4000), prng.uniform(0.08, 0.25), prng.uniform(0.3, 0.7)
    tone = np.sin(2 * np.pi * ft * np.arange(n) / sr) * _env(n, sr, tau_t)
    noise = _filt("bandpass", nrng.standard_normal(n), fc, sr, q=0.7) * _env(n, sr, tau_n)
    noise /= max(1e-9, np.max(np.abs(noise)))
    return (1 - mix) * tone + mix * noise, dict(dur=dur, ft=ft, tau_t=tau_t, fc=fc, tau_n=tau_n, mix=mix)


def _hat(prng, nrng, sr):
    open_hat = prng.random() < 0.35
    dur = prng.uniform(0.25, 0.5) if open_hat else prng.uniform(0.05, 0.15)
    n = int(dur * sr)
    fc = prng.uniform(6000, 10000)
    tau = prng.uniform(0.06, 0.15) if open_hat else prng.uniform(0.012, 0.035)
    x = _filt("highpass", nrng.standard_normal(n), fc, sr, q=0.8) * _env(n, sr, tau)
    return x, dict(dur=dur, fc=fc, tau=tau, open=open_hat)


def _clap(prng, nrng, sr):
    dur = prng.uniform(0.2, 0.4); n = int(dur * sr)
    fc, spacing, bursts, tau_tail = prng.uniform(900, 2000), prng.uniform(0.008, 0.015), int(prng.integers(3, 5)), prng.uniform(0.05, 0.2)
    env = np.zeros(n)
    for i in range(bursts):
        s = int(i * spacing * sr)
        if s < n:
            env[s:] += _env(n - s, sr, 0.006) * (0.6 if i < bursts - 1 else 1.0)
    last = int((bursts - 1) * spacing * sr)
    if last < n:
        env[last:] += 0.5 * _env(n - last, sr, tau_tail)
    x = _filt("bandpass", nrng.standard_normal(n), fc, sr, q=1.5) * env
    return x, dict(dur=dur, fc=fc, spacing=spacing, bursts=bursts, tau_tail=tau_tail)


def _bass(prng, nrng, sr):
    dur = prng.uniform(0.3, 1.5); n = int(dur * sr)
    m, fc, q, tau = int(prng.integers(28, 53)), prng.uniform(200, 1500), prng.uniform(0.7, 4.0), prng.uniform(0.2, 1.0)
    x = _filt("lowpass", _saw(_midi_hz(m), n, sr), fc, sr, q=q) * _env(n, sr, tau) * _attack(n, sr, 0.004)
    return x, dict(dur=dur, midi=m, fc=fc, q=q, tau=tau)


def _reese(prng, nrng, sr):
    dur = prng.uniform(1.0, 3.0); n = int(dur * sr)
    m, cents, fc = int(prng.integers(28, 46)), prng.uniform(5, 25), prng.uniform(300, 1200)
    f = _midi_hz(m)
    left = _saw(f * 2 ** (cents / 1200), n, sr) + _saw(f * 2 ** (-cents / 1200), n, sr, 0.3)
    right = _saw(f * 2 ** (cents / 1100), n, sr, 0.5) + _saw(f * 2 ** (-cents / 1300), n, sr, 0.1)
    env = _attack(n, sr, 0.01) * np.minimum(1.0, _env(n, sr, dur * 0.8) * 1.2)
    x = np.stack([_filt("lowpass", left, fc, sr), _filt("lowpass", right, fc, sr)], axis=1) * env[:, None]
    return x, dict(dur=dur, midi=m, cents=cents, fc=fc)


def _pad(prng, nrng, sr):
    dur = prng.uniform(2.0, 4.0); n = int(dur * sr)
    root = int(prng.integers(48, 65))
    chords = ([0, 4, 7], [0, 3, 7], [0, 4, 7, 11], [0, 3, 7, 10], [0, 5, 7])
    chord = chords[int(prng.integers(0, len(chords)))]
    det, fc, att = prng.uniform(3, 12), prng.uniform(800, 3000), prng.uniform(0.2, 0.8)
    L = np.zeros(n); R = np.zeros(n)
    for i, iv in enumerate(chord):
        f = _midi_hz(root + iv)
        L += _saw(f * 2 ** (det / 1200), n, sr, 0.1 * i)
        R += _saw(f * 2 ** (-det / 1200), n, sr, 0.2 * i)
    env = _attack(n, sr, att) * np.minimum(1.0, _env(n, sr, dur))
    x = np.stack([_filt("lowpass", L, fc, sr), _filt("lowpass", R, fc, sr)], axis=1) * env[:, None]
    return x, dict(dur=dur, root=root, chord=chord, det=det, fc=fc, att=att)


def _pluck(prng, nrng, sr):
    dur = prng.uniform(0.5, 2.0); n = int(dur * sr)
    m, decay = int(prng.integers(45, 77)), prng.uniform(0.990, 0.999)
    L = max(2, int(round(sr / _midi_hz(m))))
    exc = np.zeros(n)
    exc[:L] = nrng.uniform(-1, 1, L)
    a = np.zeros(L + 2); a[0] = 1.0; a[L] = -decay / 2; a[L + 1] = -decay / 2
    return lfilter([1.0], a, exc), dict(dur=dur, midi=m, decay=decay)


def _fm(prng, nrng, sr):
    dur = prng.uniform(1.0, 3.0); n = int(dur * sr)
    m, ratio = int(prng.integers(60, 85)), float(prng.choice([1.0, 1.4, 2.0, 3.5, 7.0]))
    index, tau_i, tau_a = prng.uniform(1, 8), prng.uniform(0.1, 0.6), prng.uniform(0.3, 1.5)
    t = np.arange(n) / sr
    fc = _midi_hz(m)
    x = np.sin(2 * np.pi * fc * t + index * _env(n, sr, tau_i) * np.sin(2 * np.pi * fc * ratio * t)) * _env(n, sr, tau_a)
    return x * _attack(n, sr, 0.002), dict(dur=dur, midi=m, ratio=ratio, index=index, tau_i=tau_i, tau_a=tau_a)


def _loop(prng, nrng, sr):
    bpm = prng.uniform(120, 175)
    n = int(240.0 / bpm * sr)
    step = n / 16.0
    kick, _ = _kick(prng, nrng, sr); snare, _ = _snare(prng, nrng, sr); hat, _ = _hat(prng, nrng, sr)
    kick_steps = [0] + [s for s in (3, 6, 8, 10, 11, 14) if prng.random() < 0.35]
    hat_steps = [s for s in range(16) if s % 2 == 0 or prng.random() < 0.3]
    L = np.zeros(n + sr); R = np.zeros(n + sr)
    for steps, hit, gl, gr in ((kick_steps, kick, 1.0, 1.0), ([4, 12], snare, 0.8, 0.8), (hat_steps, hat, 0.25, 0.4)):
        for s in steps:
            i = int(s * step)
            L[i:i + len(hit)] += gl * hit
            R[i:i + len(hit)] += gr * hit
    x = np.stack([L[:n], R[:n]], axis=1)
    return x, dict(bpm=bpm, kick_steps=kick_steps, hat_steps=hat_steps)


def _stab(prng, nrng, sr):
    dur = prng.uniform(0.2, 0.6); n = int(dur * sr)
    root, tau, fc = int(prng.integers(55, 73)), prng.uniform(0.05, 0.25), prng.uniform(1500, 5000)
    chord = [0, 3, 7, 10] if prng.random() < 0.5 else [0, 4, 7]
    x = sum(_saw(_midi_hz(root + iv), n, sr, 0.13 * i) for i, iv in enumerate(chord))
    x = _filt("lowpass", x, fc, sr) * _env(n, sr, tau) * _attack(n, sr, 0.002)
    return x, dict(dur=dur, root=root, tau=tau, fc=fc, chord=chord)


def _tone(prng, nrng, sr):
    dur = prng.uniform(0.3, 2.0); n = int(dur * sr)
    m, tau = int(prng.integers(36, 97)), prng.uniform(0.2, 2.0)
    x = np.sin(2 * np.pi * _midi_hz(m) * np.arange(n) / sr) * _env(n, sr, tau) * _attack(n, sr, 0.003)
    return x, dict(dur=dur, midi=m, tau=tau)


_GEN = {"kick": _kick, "snare": _snare, "hat": _hat, "clap": _clap, "bass": _bass, "reese": _reese, "pad": _pad,
        "pluck": _pluck, "fm": _fm, "loop": _loop, "stab": _stab, "tone": _tone}


def make_sound(family: str, param_seed: int, noise_seed: int, name: str | None = None, sr: int = SR,
               note_offset: int = 0) -> Sound:
    """`note_offset` plays the same patch (same parameters) that many semitones higher; it only affects the
    families whose pitch is a MIDI note (PITCHED_FAMILIES)."""
    global _NOTE_OFFSET
    prng = np.random.default_rng(param_seed)
    nrng = np.random.default_rng(noise_seed)
    _NOTE_OFFSET = note_offset
    try:
        x, params = _GEN[family](prng, nrng, sr)
    finally:
        _NOTE_OFFSET = 0
    x = _fade_out(x, sr, 3.0)
    return Sound(name or f"{family}-{param_seed}", family, sr, _normalise(x), params)


def make_originals(seed: int, per_family: int) -> list[Sound]:
    """`per_family` originals of every family, with independent parameters (seeded, reproducible)."""
    ss = np.random.SeedSequence(seed)
    out = []
    for fi, fam in enumerate(FAMILIES):
        for k in range(per_family):
            ps, ns = (int(v) for v in np.random.SeedSequence([seed, fi, k]).generate_state(2))
            out.append(make_sound(fam, ps, ns, name=f"s{seed}-{fam}-{k:03d}"))
            out[-1].params["_seeds"] = (ps, ns)
    del ss
    return out


PITCHED_FAMILIES = ("bass", "reese", "pad", "pluck", "fm", "stab", "tone")   # pitch set by a MIDI note


def other_note(orig: Sound, semitones: int, seed: int) -> Sound:
    """The same patch played at another note and rendered separately (another noise seed), as one note of a
    multisampled instrument would be: not a copy of `orig`, so never a pitch variant of it."""
    if orig.family not in PITCHED_FAMILIES:
        raise ValueError(f"{orig.family} has no MIDI note")
    ps, ns = orig.params["_seeds"]
    s = make_sound(orig.family, ps, ns ^ (0x7F4A7C15 + seed), name=f"{orig.name}~note{semitones:+d}", note_offset=semitones)
    s.source = orig.name
    s.relation = "other_note"
    s.params["note_offset"] = semitones
    return s


def noise_twin(orig: Sound, seed: int) -> Sound:
    """Same family and parameters, different noise: perceptually close, but not the same recording."""
    ps, ns = orig.params["_seeds"]
    twin = make_sound(orig.family, ps, ns ^ (0x9E3779B9 + seed), name=orig.name + "~twin")
    twin.source = orig.name
    return twin


# ----------------------------------------------------------------------------------------------
# Variants
# ----------------------------------------------------------------------------------------------

def ffmpeg_available() -> bool:
    return shutil.which("ffmpeg") is not None


def ffmpeg_roundtrip(x: np.ndarray, sr: int, codec: str, bitrate: str = "128k") -> np.ndarray:
    """Encodes with FFmpeg (as a tool: nothing is linked) and decodes back to float32 at `sr`.
    Encoder delay and padding are kept, as a real re-encoded file would have them."""
    if not ffmpeg_available():
        raise RuntimeError("ffmpeg not found: re-encoding variants cannot be made (reported as ERROR, never skipped)")
    ch = 1 if x.ndim == 1 else x.shape[1]
    enc = {"mp3": (["-c:a", "libmp3lame", "-b:a", bitrate], "mp3"), "aac": (["-c:a", "aac", "-b:a", bitrate], "m4a"),
           "vorbis": (["-c:a", "libvorbis", "-q:a", "3"], "ogg")}[codec]
    with tempfile.TemporaryDirectory(prefix="sv-e-reencode-") as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out." + enc[1])
        wavfile.write(src, sr, np.asarray(x, dtype=np.float32))
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", src, *enc[0], dst], check=True)
        raw = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", dst, "-f", "f32le", "-ac", str(ch), "-ar", str(sr), "-"],
                             check=True, capture_output=True).stdout
    y = np.frombuffer(raw, dtype="<f4").astype(np.float32)
    return y.reshape(-1, ch) if ch > 1 else y


def _resample(x, sr_from, sr_to):
    frac = Fraction(sr_to, sr_from).limit_denominator(2000)
    return resample_poly(x, frac.numerator, frac.denominator, axis=0)


def _add_noise(x, rng, snr_db):
    sig = rms(x)
    n = rng.standard_normal(x.shape) * sig * 10 ** (-snr_db / 20.0)
    return x + n


def make_variant(orig: Sound, relation: str, rng: np.random.Generator) -> Sound:
    x = np.asarray(orig.x, dtype=np.float64)
    sr = orig.sr
    p: dict = {}
    if relation == "gain":
        g = rng.uniform(1, 12) * (1 if rng.random() < 0.5 else -1)
        x = x * 10 ** (g / 20); p["gain_db"] = g
    elif relation == "trim":
        n = x.shape[0]
        start = int(rng.uniform(0.001, min(0.030, 0.15 * n / sr)) * sr)
        keep = rng.uniform(0.7, 0.95)
        end = start + max(int((n - start) * keep), int(0.02 * sr))
        x = _fade_out(x[start:end], sr, 5.0); p.update(start_samples=start, keep_fraction=keep)
    elif relation == "resample":
        sr2 = int(rng.choice([22050, 32000, 48000, 96000]))
        x = _resample(x, sr, sr2); sr = sr2; p["sr"] = sr2
    elif relation in ENCODING_RELATIONS:
        codec = "mp3" if relation == "encoding_mp3" else "aac"
        br = str(rng.choice(["96k", "128k", "192k"]))
        x = ffmpeg_roundtrip(x, sr, codec, br); p.update(codec=codec, bitrate=br)
    elif relation == "noise":
        snr = rng.uniform(25, 40); x = _add_noise(x, rng, snr); p["snr_db"] = snr
    elif relation == "eq":
        kind = str(rng.choice(["lowshelf", "highshelf", "peaking"]))
        f0 = {"lowshelf": 200.0, "highshelf": 4000.0, "peaking": 1000.0}[kind]
        g = rng.uniform(3, 6) * (1 if rng.random() < 0.5 else -1)
        x = _filt(kind, x, f0, sr, q=0.7071 if kind != "peaking" else 1.0, gain_db=g); p.update(kind=kind, f0=f0, gain_db=g)
    elif relation == "combo":
        g = rng.uniform(-6, 6); x = x * 10 ** (g / 20)
        n = x.shape[0]; start = int(rng.uniform(0.001, min(0.02, 0.1 * n / sr)) * sr); x = x[start:]
        x = _filt("highshelf", x, 4000.0, sr, gain_db=rng.uniform(-4, 4))
        x = _resample(x, sr, 48000); sr = 48000
        x = _add_noise(x, rng, 40.0)
        if ffmpeg_available():
            x = ffmpeg_roundtrip(x, sr, "mp3", "160k"); p["mp3"] = True
        else:
            p["mp3"] = False
        p.update(gain_db=g, start_samples=start)
    elif relation in ("pitch_up_1st", "pitch_down_1st"):
        # Varispeed (sampler-style repitch): duration and pitch change together; the rate stays the same.
        ratio = 2 ** (1 / 12) if relation == "pitch_up_1st" else 2 ** (-1 / 12)
        frac = Fraction(ratio).limit_denominator(200)
        x = resample_poly(x, frac.denominator, frac.numerator, axis=0); p["ratio"] = float(frac)
    elif relation == "noise_10db":
        x = _add_noise(x, rng, 10.0); p["snr_db"] = 10.0
    elif relation == "lowpass_1k":
        sos = butter(4, 1000, "low", fs=sr, output="sos"); x = sosfilt(sos, x, axis=0); p["cutoff_hz"] = 1000
    else:
        raise ValueError(relation)
    return Sound(f"{orig.name}@{relation}", orig.family, sr, np.asarray(x, dtype=np.float32), p, relation=relation, source=orig.name)


def with_name(s: Sound, name: str) -> Sound:
    return replace(s, name=name)


# ----------------------------------------------------------------------------------------------
# Pitch variants (B-13 prototype). Made with other algorithms than the verifier uses: the verifier
# (pitch_variants.py) restores pitch with SciPy's polyphase resampler; these use a sampler-style
# 4-point Hermite interpolator without an anti-alias filter, and an own phase vocoder.
# ----------------------------------------------------------------------------------------------

PITCH_SHIFTS = (-12, -2, -1, 1, 2, 12)                 # semitones
PITCH_MODES = ("varispeed", "keep_duration")            # with and without time change


def varispeed_hermite(x: np.ndarray, ratio: float) -> np.ndarray:
    """Sampler-style repitch: reads the input `ratio` samples per output sample with 4-point Hermite
    (Catmull-Rom) interpolation and no anti-alias filter. Pitch is multiplied by `ratio` and duration
    divided by it; the sample rate is unchanged."""
    x = np.asarray(x, dtype=np.float64)
    n = x.shape[0]
    m = int(np.floor((n - 1) / ratio)) + 1
    t = np.arange(m) * ratio
    i = np.floor(t).astype(np.int64)
    f = t - i
    pad = [(1, 3)] + [(0, 0)] * (x.ndim - 1)
    xp = np.pad(x, pad)
    x0, x1, x2, x3 = xp[i], xp[i + 1], xp[i + 2], xp[i + 3]
    if x.ndim == 2:
        f = f[:, None]
    c1 = 0.5 * (x2 - x0)
    c2 = x0 - 2.5 * x1 + 2.0 * x2 - 0.5 * x3
    c3 = 0.5 * (x3 - x0) + 1.5 * (x1 - x2)
    return ((c3 * f + c2) * f + c1) * f + x1


def _pv_stretch_1d(x: np.ndarray, alpha: float, n_fft: int = 2048, hs: int = 256) -> np.ndarray:
    """Phase-vocoder time-stretch of one channel by `alpha` (duration times alpha, pitch kept):
    analysis hop hs/alpha, synthesis hop hs, Hann window, per-bin phase propagation (no phase locking)."""
    n = x.shape[0]
    half = n_fft // 2
    xp = np.pad(x, (half, half + n_fft))
    win = np.hanning(n_fft + 1)[:-1]
    ha = hs / alpha
    n_frames = int(np.floor((n + half) / ha)) + 1
    pos = np.rint(np.arange(n_frames) * ha).astype(np.int64)
    omega = 2.0 * np.pi * np.arange(half + 1) / n_fft
    out = np.zeros((n_frames - 1) * hs + n_fft)
    norm = np.zeros_like(out)
    prev_phase = None
    phase = None
    for k, p in enumerate(pos):
        X = np.fft.rfft(win * xp[p:p + n_fft])
        mag, ph = np.abs(X), np.angle(X)
        if prev_phase is None:
            phase = ph.copy()
        else:
            dt = p - pos[k - 1]
            dphi = ph - prev_phase - omega * dt
            dphi = (dphi + np.pi) % (2.0 * np.pi) - np.pi
            phase = phase + (omega + dphi / max(dt, 1)) * hs
        prev_phase = ph
        y = np.fft.irfft(mag * np.exp(1j * phase), n_fft) * win
        out[k * hs:k * hs + n_fft] += y
        norm[k * hs:k * hs + n_fft] += win * win
    out = out / np.maximum(norm, 1e-3 * norm.max())
    start = int(round(half))
    return out[start:start + int(round(alpha * n))]


def pitch_shift_keep_duration(x: np.ndarray, semitones: float, sr: int = SR) -> np.ndarray:
    """Pitch shift without time change: phase-vocoder stretch by r, then a repitch by r with Hermite
    interpolation, after an 8th-order Butterworth low-pass at 0.45 sr / r when r > 1 (a pitch shifter,
    unlike a sampler, band-limits before raising the pitch)."""
    r = 2.0 ** (semitones / 12.0)
    x = np.asarray(x, dtype=np.float64)
    chans = [x] if x.ndim == 1 else [x[:, c] for c in range(x.shape[1])]
    out = []
    for c in chans:
        y = _pv_stretch_1d(c, r)
        if r > 1.0:
            y = sosfilt(butter(8, 0.45 * sr / r, "low", fs=sr, output="sos"), y)
        y = varispeed_hermite(y, r)
        y = np.pad(y, (0, max(0, c.shape[0] - y.shape[0])))[: c.shape[0]]
        out.append(y)
    return out[0] if x.ndim == 1 else np.stack(out, axis=1)


def make_pitch_variant(orig: Sound, semitones: int, mode: str, rng: np.random.Generator) -> Sound:
    """A repitched copy of `orig` with a random gain of +/-6 dB. `mode` is "varispeed" (pitch and
    duration change together) or "keep_duration" (pitch only)."""
    r = 2.0 ** (semitones / 12.0)
    if mode == "varispeed":
        y = varispeed_hermite(orig.x, r)
    elif mode == "keep_duration":
        y = pitch_shift_keep_duration(orig.x, semitones, orig.sr)
    else:
        raise ValueError(mode)
    g = float(rng.uniform(-6.0, 6.0))
    y = _fade_out(y * 10 ** (g / 20.0), orig.sr, 3.0)
    rel = f"pitch_{mode}_{semitones:+d}"
    return Sound(f"{orig.name}@{rel}", orig.family, orig.sr, np.asarray(y, dtype=np.float32),
                 {"semitones": semitones, "mode": mode, "gain_db": g}, relation=rel, source=orig.name)

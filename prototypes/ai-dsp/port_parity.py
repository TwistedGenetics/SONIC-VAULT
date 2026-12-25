"""Parity of the C++ ports (tempo/0.2.0, 0.3.1, 0.4.0, 0.4.1, 0.4.2, 0.5.0, 0.6.0 and 0.7.0; key/0.2.0, 0.3.0, 0.4.0, 0.5.0 and 0.6.0;
octave-check/0.2.0, pitch-track/0.2.0, polyphony/0.2.0; root-note/0.3.0, 0.4.0, 0.5.0 and 0.6.0; written-compare/0.1.0 and 0.2.0, in
modules/sv_analysis/src/ml_*) with the Python references (the same versions, -proto).

    python prototypes/ai-dsp/port_parity.py --cli build/local/tests/sv_ai_dsp_cli --out DIR [--quick] [--part tempo|key|rest]

--part runs one family only (tempo; key; octave check, root note, written comparison and polyphony), so that the full
run can be queued in parts of about ten minutes each on the shared build slot; the parts together are the full run.

Each fixture is generated here, quantised to float32 (what C1 delivers), written as raw little-endian float32
for the C++ runner, and given as the same float32 values (in float64) to the Python reference. Parity is the
agreement of the two implementations; it is NOT correctness: the C++ port was written from the Python
reference, so their agreement says nothing about whether either is right. Correctness against analytic
references is the separate C++ validation report (sv_ai_dsp_report) and the Python validation runs.

Tolerances (stated before the run):
    categorical fields (gate, key, verdict, snapped, loop beats, onset count)   exact
    BPM                                                                         |difference| <= 1e-6 BPM
    scores, correlations, ratios, salience                                     |difference| <= 1e-9
    tuning (cents), sub-octave level (dB)                                       |difference| <= 1e-6
    key/0.3.0: opening bass, tonic evidence, single series                     exact
    tempo/0.3.1: half beat, loop evidence exact; gate estimate (BPM)          |difference| <= 1e-6
    tempo/0.4.0: sparse loop exact; grid alignment, bar repeat                 |difference| <= 1e-9
    root note: gate, MIDI, pitch class, octave and polyphony verdicts, octave
      correction, number of runs, harmonic locks, lowest strong harmonic        exact
    frequencies (Hz), cents, glide (cents), frame RMS (dB)                      |difference| <= 1e-6
    voiced probability, score, explained fractions, run and frame times         |difference| <= 1e-9
    pitch track: frame count and unvoiced (NaN) frames                          exact
    key/0.4.0: tonic evidence, relative pair keys exact; the pair's correlations
      and the bass shares within 5e-5 (the reference rounds them to 4 decimals)
    tempo/0.4.1: hits exact; candidate levels within 5e-4 BPM and saliences
      within 5e-5 (the reference rounds them to 3 and 4 decimals)
    root-note/0.4.0: octave candidates exact (both sides round as Python's round)
    written-compare 0.1.0 and 0.2.0: relation and measured note exact; evidence (dB) exact
(The 0.4.x tolerances were added in the eighth increment, before its first parity run.)
    tempo/0.4.2 and 0.5.0: as tempo/0.4.1; percussive share (0.5.0)            |difference| <= 1e-9
    key/0.5.0: as key/0.4.0
(The 0.4.2 and 0.5.0 tolerances were added on 14 December 2026, before their first parity run. Their own fixtures,
tempo050_fixtures and key050_fixtures, come from development matrices' designs only, never from fresh9 or fresh10.)
    tempo/0.6.0: as tempo/0.5.0; phrase evidence exact; phrase seam              |difference| <= 1e-9
    root-note/0.5.0: as root-note/0.4.0; series centre (Hz)                      |difference| <= 1e-6
      series explained share, spectral flatness                                   |difference| <= 1e-9
(The tempo/0.6.0 and root-note/0.5.0 tolerances were written later on 14 December 2026, before their first parity run.
tempo060_fixtures and root050_fixtures come from development material only: fresh7 and fresh9, which are development
material, and generated chords and noise; never fresh10.)
    key/0.6.0: as key/0.5.0; one chord exact; scale pairs (tonics, in order)     exact
      their outside presence                                                      |difference| <= 1e-9
    root-note/0.6.0: as root-note/0.5.0 (the series fields also when a measured pitch is a series harmonic)
    tempo/0.7.0: as tempo/0.6.0; snap vetoed exact; grid phase (s)               |difference| <= 1e-9
(The key/0.6.0, root-note/0.6.0 and tempo/0.7.0 tolerances were written on 14 December 2026, before their first parity
run. key060_fixtures, root060_fixtures and tempo070_fixtures come from development material only: fresh10's designs
(development material since its single run), the stress null's construction with other seeds, other parameters, and
generated chords; never fresh11.)
A missing value on one side only is FAIL; a crash of the runner is ERROR.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shlex
import subprocess
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from svproto import key as K            # noqa: E402
from svproto import pitch as P          # noqa: E402
from svproto import signals as S        # noqa: E402
from svproto import tempo as T          # noqa: E402
from svproto import validation as V     # noqa: E402

TOL_BPM, TOL_SCORE, TOL_FINE = 1e-6, 1e-9, 1e-6


def _run_cli(cli, mode, x32, sr, tmp, *extra):
    path = os.path.join(tmp, "fixture.f32")
    x32.astype("<f4").tofile(path)
    out = subprocess.run([cli, mode, path, str(sr), *map(str, extra)], capture_output=True, text=True, timeout=600)
    if out.returncode != 0:
        raise RuntimeError(f"runner exit {out.returncode}: {out.stderr.strip()}")
    return json.loads(out.stdout)


def _num(v):
    if isinstance(v, dict) and "status" in v:
        return {"nan": math.nan, "+inf": math.inf, "-inf": -math.inf}[v["status"]]
    return v


class Comparison:
    def __init__(self):
        self.diffs = []
        self.max_dev = {}

    def exact(self, name, a, b):
        if a != b:
            self.diffs.append(f"{name}: C++ {a!r}, Python {b!r}")

    def close(self, name, a, b, tol):
        a, b = _num(a), _num(b)
        if a is None and b is None:
            return
        if a is None or b is None:
            self.diffs.append(f"{name}: C++ {a!r}, Python {b!r} (missing on one side)")
            return
        if math.isinf(a) or math.isinf(b) or math.isnan(a) or math.isnan(b):
            if not (a == b or (math.isnan(a) and math.isnan(b))):
                self.diffs.append(f"{name}: C++ {a!r}, Python {b!r}")
            return
        d = abs(a - b)
        self.max_dev[name] = max(self.max_dev.get(name, 0.0), d)
        if d > tol:
            self.diffs.append(f"{name}: |C++ - Python| = {d:.3g} > {tol:g}")


def tempo_fixtures(quick):
    out = []
    seed = 9100
    for sr in (44100, 48000):
        for bpm in ((128, 174) if quick else (96, 128, 140, 165, 174)):
            for pat in (("break",) if quick else ("four_floor", "two_step", "break", "half_time")):
                seed += 1
                out.append((f"loop-{bpm}-{pat}-{sr}", S.drum_loop(bpm, 4, sr, pat, seed=seed), sr))
        for i, (bpm, pat) in enumerate(((172, "break"), (118, "two_step"), (140, "half_time"))[: 1 if quick else 3]):
            x = S.drum_loop(bpm, 8, sr, pat, swing=0.1, humanise_ms=3.0, seed=9200 + i)
            out.append((f"excerpt-{bpm}-{pat}-{sr}", x[int(0.37 * sr): int(0.37 * sr) + int(4.3 * sr)], sr))
    out += [("noise", S.white_noise(4.0, 44100, 9301), 44100), ("pad", S.progression(2, "minor", 44100), 44100),
            ("silence", np.zeros(3 * 44100), 44100), ("short", S.drum_loop(170, 1, 44100, seed=9302)[:60000], 44100)]
    return out


def tempo031_fixtures(quick):
    """Material for the tempo/0.3.1 rules, from development matrices only (dnb, fresh, fresh4): short 2-bar
    half-time loops, short excerpts (half-beat salience), a pitched loop at the range edge (loop-length evidence),
    the F-D20 borderline loop (the gate at 0.2.0's estimate), sparse half-time loops and the three-hit fixture."""
    out = [("dnb-halftime-174-2bar", S.jungle_break(174, 2, 44100, "halftime", seed=8039), 44100),
           ("fresh4-ht_off_b-175", S.jungle_break(175, 2, 44100, "ht_off_b", seed=12014, kit=S.FRESH4_KIT), 44100),
           ("dnb-pitched-160x1.1", S.rate_change(S.jungle_break(160, 2, 44100, "jungle_b", seed=8111), 1.1), 44100)]
    rng = np.random.default_rng(6777)
    for i in range(6):
        bpm = float(rng.choice([96, 112, 128, 142, 155, 167, 171, 175]))
        pat = str(rng.choice(["four_floor", "two_step", "break", "half_time"]))
        sr = int(rng.choice([44100, 48000]))
        a, L = rng.uniform(0.05, 2.0), rng.uniform(2.5, 7.5)
    out.append(("fresh-excerpt-05", S.drum_loop(bpm, 8, sr, pat, seed=6705)[int(a * sr):int(a * sr) + int(L * sr)], sr))
    if not quick:
        for k, (pat, bpm) in enumerate((("ht_off_c", 167), ("ht_tresillo", 169), ("ht_off_a", 173), ("halftime", 165), ("jungle_b", 172))):
            out.append((f"halftime-{pat}-{bpm}-48k", S.jungle_break(bpm, 2, 48000, pat, seed=60000 + k, kit=S.FRESH4_KIT if pat.startswith("ht_") else None), 48000))
        for k, (pat, bpm, sw) in enumerate((("jungle_a", 162, 0.0), ("jungle_b", 172, 0.16), ("rolled", 170, 0.08), ("break_c", 166, 0.05))):
            x = S.jungle_break(bpm, 8, 44100, pat, seed=60100 + k, swing=sw, humanise_ms=2.0, kit=S.FRESH4_KIT if pat == "break_c" else None)
            out.append((f"excerpt-{pat}-{bpm}", x[int((0.2 + 0.1 * k) * 44100):int((0.2 + 0.1 * k + 2.6 + 0.2 * k) * 44100)], 44100))
        out.append(("three-hits", np.concatenate([S.kick(44100, seed=12903)] * 3 + [np.zeros(2 * 44100)]), 44100))
        out.append(("sparse-ht_off_c-4bar", S.jungle_break(171, 4, 44100, "ht_off_c", seed=60200, kit=S.FRESH4_KIT), 44100))
    return out


def tempo040_fixtures(quick):
    """Material for the tempo/0.4.0 sparse-loop test, from development matrices only (fresh5 sparse half-time loops,
    rescued and still refused) and random drum hits (the kind of null the thresholds were set on)."""
    out = [("fresh5-ht5_d-171-4bar", S.jungle_break(171, 4, 44100, "ht5_d", seed=14040, kit=S.FRESH5_KITS[1]), 44100),
           ("fresh5-ht5_c-157-2bar-48k", S.jungle_break(157, 2, 48000, "ht5_c", seed=14017, kit=S.FRESH5_KITS[2]), 48000)]
    if not quick:
        for k, (pat, bpm, sr) in enumerate((("ht5_c", 165, 44100), ("ht5_d", 172.5, 48000), ("ht5_d", 174.5, 44100), ("ht5_a", 162, 48000))):
            out.append((f"sparse-{pat}-{bpm:g}", S.jungle_break(bpm, 2, sr, pat, seed=61000 + k, kit=S.FRESH5_KITS[k % 3]), sr))
        rng = np.random.default_rng(61100)
        voices = (S.kick(44100, seed=11), S.snare(44100, seed=12), S.hat(44100, seed=13))
        for k in range(4):
            d = rng.uniform(2.4, 6.0)
            x = np.zeros(int(d * 44100))
            for _ in range(int(rng.integers(8, 30))):
                v = voices[int(rng.integers(0, 3))]
                t = int(rng.uniform(0, d - 0.05) * 44100)
                x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
            out.append((f"random-hits-{k}", x, 44100))
    return out


def tempo041_fixtures(quick):
    """Material for tempo/0.4.1 (hits; alternatives of the snapped tempo), from development matrices only: the fresh4 and
    fresh6 three-hit files, cut and faded hits, four and five hits, and sparse loops at the hit threshold."""
    sr = 44100
    fade = lambda v: v * np.linspace(1.0, 0.0, len(v)) ** 2  # noqa: E731
    out = [("fresh6-three-kicks", np.concatenate([S.kick(sr, seed=16930)] * 3 + [np.zeros(2 * sr)]), sr),
           ("fresh6-ks1h_a-166", S.jungle_break(166, 2, 48000, "ks1h_a", seed=16003, kit=S.FRESH6_KITS[0]), 48000)]
    if not quick:
        out += [("three-faded-snares", np.concatenate([np.pad(fade(S.snare(sr, seed=62001)), (0, int(0.1 * sr)))] * 3 + [np.zeros(2 * sr)]), sr),
                ("four-kicks", np.concatenate([S.kick(sr, seed=62002)] * 4 + [np.zeros(2 * sr)]), sr),
                ("five-kicks-48k", np.concatenate([S.kick(48000, seed=62003)] * 5 + [np.zeros(2 * 48000)]), 48000),
                ("fresh6-ks_b-174", S.jungle_break(174, 2, sr, "ks_b", seed=16012, kit=S.FRESH6_KITS[0]), sr),
                ("dnb-halftime-87-4bar", S.jungle_break(87, 4, sr, "halftime", seed=62004), sr)]
    return out


def tempo060_fixtures(quick):
    """Material for tempo/0.6.0 (the phrase seam): 4-bar loops whose two bars differ (fresh9's designs, development
    material since 14 December 2026, other seeds), a 2-bar one (as 0.5.0) and excerpts of a whole number of beats within
    0.1 % (the null of the threshold)."""
    out = [("kdg9_a-160-4bar", S.jungle_break(160, 4, 44100, "kdg9_a", seed=69001, kit=S.FRESH9_KITS[1]), 44100),
           ("kd9_a-163-2bar", S.jungle_break(163, 2, 44100, "kd9_a", seed=69002, kit=S.FRESH9_KITS[2]), 44100)]
    if not quick:
        out += [("kd1h9_a-169.5-4bar-48k", S.jungle_break(169.5, 4, 48000, "kd1h9_a", seed=69003, kit=S.FRESH9_KITS[0]), 48000),
                ("ksg8_a-166-4bar", S.jungle_break(166, 4, 44100, "ksg8_a", seed=69004, kit=S.FRESH8_KITS[1]), 44100)]
        for k, (pat, bpm, e) in enumerate((("kd9_b", 159.0, 0.001), ("rolled", 171.0, -0.001))):
            loop = S.jungle_break(bpm, 8, 44100, pat, seed=69010 + k)
            out.append((f"excerpt-{pat}-{bpm:g}-16beats{e:+g}", loop[int(0.4 * 44100): int(0.4 * 44100) + int(16 * 60.0 / bpm * (1 + e) * 44100)], 44100))
    return out


def tempo070_fixtures(quick):
    """Material for tempo/0.7.0 (the grid phase of the hits): excerpts of looped patterns cut a little away from a whole
    number of beats, at the downbeat and between steps (the stress null's construction, seeds 72300+), and loops."""
    out = [("loop-kd10_a-167-2bar", S.jungle_break(167, 2, 44100, "kd10_a", seed=72300, kit=S.FRESH10_KITS[0]), 44100)]
    cuts = ((("jungle_a", 170.0, 8, -0.003, 0.61), ("rolled", 166.0, 16, -0.002, 0.43)) if quick else
            (("jungle_a", 170.0, 8, -0.003, 0.61), ("rolled", 166.0, 16, -0.002, 0.43), ("kd9_b", 161.0, 16, 0.001, 0.52),
             ("ks8_b", 168.0, 8, 0.002, 0.0), ("break_c", 164.0, 16, 0.0005, 0.47), ("ht5_d", 172.0, 16, -0.002, 0.0)))
    for k, (pat, bpm, nb, e, off) in enumerate(cuts):
        loop = S.jungle_break(bpm, 8, 44100, pat, seed=72310 + k)
        out.append((f"excerpt-{pat}-{bpm:g}-{nb}beats{e:+g}-off{off:g}",
                    loop[int(off * 44100): int(off * 44100) + int(nb * 60.0 / bpm * (1 + e) * 44100)], 44100))
    if not quick:
        out += [("loop-st10_kd-159-4bar-48k", S.jungle_break(159, 4, 48000, "st10_kd", seed=72320, kit=S.FRESH10_KITS[1]), 48000),
                ("loop-jungle_b-171", S.jungle_break(171, 2, 44100, "jungle_b", seed=72321), 44100)]
    return out


def root050_fixtures(quick):
    """Material for root-note/0.5.0 (candidates when refused): wide Reese basses refused as atonal or not_single_pitch
    (fresh7's and fresh9's designs, development material, other parameters), and refused chords and noise."""
    out = [("reese-40-11saws-36c", S.reese_release(S.midi_to_hz(40), 0.95, 44100, 36, 11, 0.1), 44100),
           ("reese-45-9saws-30c-lp350-48k", S.lowpass(S.reese_release(S.midi_to_hz(45), 0.95, 48000, 30, 9, 0.1), 48000, 350.0), 48000)]
    if not quick:
        out += [("reese-50-11saws-40c", S.reese_release(S.midi_to_hz(50), 0.95, 44100, 40, 11, 0.1), 44100),
                ("reese-28-13saws-45c-48k", S.reese_release(S.midi_to_hz(28), 0.95, 48000, 45, 13, 0.1), 48000),
                ("reese-40-9saws-28c", S.reese_release(S.midi_to_hz(40), 0.95, 44100, 28, 9, 0.1), 44100),
                ("chord-minor", S.chord([45, 48, 52], 1.0, 44100), 44100),
                ("chord-major-octave", S.chord([36, 40, 43, 48], 1.2, 44100), 44100),
                ("detuned-chord-D-A-D", S.normalise(sum(S.reese_release(S.midi_to_hz(n), 1.0, 44100, 17, 3, 0.2) for n in (38, 45, 50))), 44100),
                ("noise", S.white_noise(1.0, 44100, 69101), 44100)]
    return out


def tempo050_fixtures(quick):
    """Material for tempo/0.4.2 and 0.5.0 (alignment over the hits; pads; two different bars), from development matrices'
    designs only (fresh6 to fresh8): pads with regular chord changes and a sustained chord (F-D8), low-onset rhythmic
    hits that keep their tempo, and sparse 2-bar loops whose bars differ (F-D22)."""
    out = [("pad-A-minor-0.6s-saw", S.progression_varied(9, "minor", 44100, 64001, chord_seconds=0.6, timbre="saw"), 44100),
           ("fresh8-ksg8_a-168.5", S.jungle_break(168.5, 2, 44100, "ksg8_a", seed=64002, kit=S.FRESH8_KITS[0]), 44100)]
    if not quick:
        out += [("pad-E-major-0.9s-square-48k", S.progression_varied(4, "major", 48000, 64003, chord_seconds=0.9, timbre="square"), 48000),
                ("pad-D-minor-0.5s-triangle", S.progression_varied(2, "minor", 44100, 64004, chord_seconds=0.5, timbre="triangle"), 44100),
                ("sustained-chord", S.chord([48, 55, 60, 64], 4.0, 44100), 44100),
                ("four-kicks-0.45s", np.concatenate([np.pad(S.kick(44100, seed=64005), (0, int(0.05 * 44100)))] * 4 + [np.zeros(2 * 44100)]), 44100),
                ("five-snares-48k", np.concatenate([np.pad(S.snare(48000, seed=64006), (0, int(0.15 * 48000)))] * 5 + [np.zeros(2 * 48000)]), 48000),
                ("six-kicks", np.concatenate([S.kick(44100, seed=64007)] * 6 + [np.zeros(2 * 44100)]), 44100),
                ("fresh8-ks8_b-171", S.jungle_break(171, 2, 48000, "ks8_b", seed=64008, kit=S.FRESH8_KITS[1]), 48000),
                ("fresh8-ks1h8_a-163-4bar", S.jungle_break(163, 4, 44100, "ks1h8_a", seed=64009, kit=S.FRESH8_KITS[2]), 44100)]
    return out


def key050_fixtures(quick):
    """Material for key/0.5.0 (full segments; scale fit), from development matrices' designs only (fresh3, fresh8): loops
    with a non-tonic chord held longer and a vamp, I-iii loops, single Reese notes with release tails and a wide detuned
    Reese."""
    out = []
    loops = (("i-VII-VII-VI", [(0, "min"), (10, "maj"), (10, "maj"), (8, "maj")]),
             ("I-IV-IV-V", [(0, "maj"), (5, "maj"), (5, "maj"), (7, "maj")]),
             ("I-iii-vi-IV", [(0, "maj"), (4, "min"), (9, "min"), (5, "maj")]),
             ("i-VII-i-VII", [(0, "min"), (10, "maj"), (0, "min"), (10, "maj")]))
    for t in ((5,) if quick else (1, 5, 8)):
        for name, chords in (loops[:1] if quick else loops):
            ch = [((t + i) % 12, q) for i, q in chords]
            out.append((f"{name}-{K.PITCH_CLASS_NAMES[t]}", S.progression_chords(ch, 44100, 64100 + t, chord_seconds=0.5, timbre="square"), 44100))
    out.append(("reese-release-29-5saws-20c", S.reese_release(S.midi_to_hz(29), 2.9, 44100, 20, 5, 0.3), 44100))
    if not quick:
        out += [("reese-31-6saws-35c-48k", S.reese(S.midi_to_hz(31), 3.0, 48000, detune_cents=35, n_saws=6), 48000),
                ("reese-release-40-7saws-25c", S.reese_release(S.midi_to_hz(40), 2.7, 48000, 25, 7, 0.45), 48000)]
    return out


def key060_fixtures(quick):
    """Material for key/0.6.0 (scale ambiguity; one chord), from fresh10's designs (development material since its run),
    other tonics and seeds: loops whose chords use five or six pitch classes, loops that use seven, and detuned chords."""
    out = []
    loops = (("III-III-VII-i", [(3, "maj"), (3, "maj"), (10, "maj"), (0, "min")]),
             ("I-V-I-V", [(0, "maj"), (7, "maj"), (0, "maj"), (7, "maj")]),
             ("ii-ii-V-I", [(2, "min"), (2, "min"), (7, "maj"), (0, "maj")]),
             ("i-VI-iv-V", [(0, "min"), (8, "maj"), (5, "min"), (7, "maj")]))
    for t in ((4,) if quick else (4, 11)):
        for k, (name, chords) in enumerate(loops[:2] if quick else loops):
            ch = [((t + i) % 12, q) for i, q in chords]
            timbre, cs, sr = (("saw", 1.05, 48000), ("triangle", 0.7, 44100), ("square", 0.8, 48000))[(k + t) % 3]
            out.append((f"{name}-{K.PITCH_CLASS_NAMES[t]}-{timbre}", S.progression_chords(ch, sr, 64200 + 10 * t + k, chord_seconds=cs,
                                                                                         timbre=timbre, bass=timbre != "saw"), sr))
    chords = ((45, "maj7"), (51, "min")) if quick else ((45, "maj7"), (51, "min"), (40, "sus4"), (47, "dom7"))
    for root, kind in chords:
        out.append((f"detuned-chord-{root}-{kind}", S.normalise(sum(S.reese_release(S.midi_to_hz(n), 3.4, 48000, 13, 4, 0.25)
                                                                    for n in S.chord_voicing(root, kind))), 48000))
    return out


def root060_fixtures(quick):
    """Material for root-note/0.6.0 (a measured pitch that is a harmonic of one detuned series), from fresh10's designs
    (development material since its run) with other notes and parameters: wide Reese basses read as their third harmonic
    or an octave, and clean tones that must keep their root."""
    out = [("reese-37-12saws-40c", S.reese_release(S.midi_to_hz(37), 1.1, 44100, 40, 12, 0.15), 44100),
           ("saw-35", S.tone(S.midi_to_hz(35), 1.1, 48000, "saw"), 48000)]
    if not quick:
        out += [("reese-43-8saws-33c", S.reese_release(S.midi_to_hz(43), 1.1, 44100, 33, 8, 0.15), 44100),
                ("reese-48-12saws-40c-48k", S.reese_release(S.midi_to_hz(48), 1.1, 48000, 40, 12, 0.15), 48000),
                ("reese-36-12saws-40c", S.reese_release(S.midi_to_hz(36), 1.1, 44100, 40, 12, 0.15), 44100),
                ("reese-37-8saws-33c-lp300", S.lowpass(S.reese_release(S.midi_to_hz(37), 1.1, 44100, 33, 8, 0.15), 44100, 300.0), 44100),
                ("square-45", S.tone(S.midi_to_hz(45), 1.1, 44100, "square"), 44100),
                ("808-glide-31", S.glide(S.midi_to_hz(55), S.midi_to_hz(31), 1.4, 44100, 0.05), 44100)]
    return out


def key040_fixtures(quick):
    """Material for key/0.4.0 (no first-chord rule; the relative pair), from development matrices' designs: a loop and its
    rotation, bass-decided and leading-tone-decided loops, and the fresh3-style square loops of the bass-ratio study."""
    out = []
    for t in ((9,) if quick else (0, 2, 9, 11)):
        for name, chords in (("i-VI-III-VII", [(0, "min"), (8, "maj"), (3, "maj"), (10, "maj")]),
                             ("III-VII-i-VI", [(3, "maj"), (10, "maj"), (0, "min"), (8, "maj")]),
                             ("i-VI-i-VII", [(0, "min"), (8, "maj"), (0, "min"), (10, "maj")]),
                             ("III-iv-V-i", [(3, "maj"), (5, "min"), (7, "maj"), (0, "min")]),
                             ("IV-V-I-I", [(5, "maj"), (7, "maj"), (0, "maj"), (0, "maj")])):
            ch = [((t + i) % 12, q) for i, q in chords]
            out.append((f"{name}-{K.PITCH_CLASS_NAMES[t]}", S.progression_chords(ch, 44100, 63000 + t, timbre="saw"), 44100))
    if not quick:
        for t in (9, 10):
            ch = [((t + i) % 12, q) for i, q in ((0, "min"), (8, "maj"), (3, "maj"), (10, "maj"))]
            out.append((f"square-0.6s-48k-{K.PITCH_CLASS_NAMES[t]}", S.progression_chords(ch, 48000, 63100 + t, chord_seconds=0.6, timbre="square"), 48000))
    return out


def written_fixtures(quick):
    """(name, signal, rate, [(written pc, written octave or None, C3 = 60), ...]) for written-compare 0.1.0 and 0.2.0."""
    sr = 44100
    out = [("weak-41--14dB-2h", S.weak_fundamental_tone(S.midi_to_hz(41), 0.8, sr, -14.0, 2), sr,
            [(5, 1, True), (5, 0, True), (5, 2, True), (5, 2, False), (6, 1, True), (5, None, True)])]
    if not quick:
        out += [("weak-33--20dB-8h", S.weak_fundamental_tone(S.midi_to_hz(33), 0.8, sr, -20.0, 8), sr, [(9, 0, True), (9, 1, True), (9, 1, False)]),
                ("weak-47--24dB-2h-48k", S.weak_fundamental_tone(S.midi_to_hz(47), 0.8, 48000, -24.0, 2), 48000, [(11, 1, True), (11, 2, True), (11, 2, False)]),
                ("reese-29-5saws", S.reese(S.midi_to_hz(29), 0.9, sr, detune_cents=15, n_saws=5), sr, [(5, 0, True), (5, 1, True), (5, 1, False)]),
                ("saw-45", S.tone(S.midi_to_hz(45), 0.8, sr), sr, [(9, 1, True), (9, 2, True), (9, 2, False), (9, None, True)]),
                ("shepard-C", S.shepard(0, 0.8, sr), sr, [(0, 3, True), (0, 4, True)])]
    return out


def key_fixtures(quick):
    out = []
    tonics = (0, 7) if quick else range(12)
    for sr, timbre in ((44100, "square"), (48000, "saw")):
        for mode in ("major", "minor"):
            for t in tonics:
                out.append((f"prog-{K.PITCH_CLASS_NAMES[t]}-{mode}-{timbre}-{sr}",
                            S.progression_varied(t, mode, sr, 9400 + t + 12 * (mode == "minor"), timbre=timbre), sr))
    out += [("drums", S.drum_loop(168, 2, 44100, "break", seed=9501), 44100), ("triad", S.chord([62, 66, 69], 3.0, 44100), 44100),
            ("noise", S.white_noise(3.0, 44100, 9502), 44100), ("silence", np.zeros(3 * 44100), 44100)]
    return out


def key030_fixtures(quick):
    """Material for the key/0.3.0 rules: natural-minor loops (opening bass), major loops, single notes and a
    detuned chord (single harmonic series)."""
    out = []
    for t in ((9,) if quick else (0, 4, 7, 9)):
        for name, chords in (("i-VI-III-VII", [(t, "min"), ((t + 8) % 12, "maj"), ((t + 3) % 12, "maj"), ((t + 10) % 12, "maj")]),
                             ("i-VII-VI-VII", [(t, "min"), ((t + 10) % 12, "maj"), ((t + 8) % 12, "maj"), ((t + 10) % 12, "maj")]),
                             ("I-V-vi-IV", [(t, "maj"), ((t + 7) % 12, "maj"), ((t + 9) % 12, "min"), ((t + 5) % 12, "maj")]),
                             ("vi-IV-I-V", [((t + 9) % 12, "min"), ((t + 5) % 12, "maj"), (t, "maj"), ((t + 7) % 12, "maj")])):
            out.append((f"{name}-{K.PITCH_CLASS_NAMES[t]}", S.progression_chords(chords, 44100, 9700 + t, timbre="square"), 44100))
    for m, n_saws, det in (((29, 5, 20),) if quick else ((29, 5, 20), (26, 3, 10), (31, 6, 35), (35, 8, 12))):
        out.append((f"reese-{m}-{n_saws}saws-{det}c", S.reese(S.midi_to_hz(m), 3.0, 44100, detune_cents=det, n_saws=n_saws), 44100))
    if not quick:
        out.append(("detuned-chord-45-maj", S.normalise(sum(S.reese(S.midi_to_hz(n), 3.0, 44100, detune_cents=15, n_saws=3)
                                                            for n in S.chord_voicing(45, "maj"))), 44100))
        out.append(("detuned-pair-36", S.detuned_pair(S.midi_to_hz(36), 25, 3.0, 48000), 48000))
    return out


def octave_fixtures(quick):
    out = []
    for sr in (44100, 48000):
        for timbre in (("saw",) if quick else ("saw", "square", "sine", "reese")):
            for midi in ((33, 57) if quick else (28, 40, 52, 64, 76)):
                f = S.midi_to_hz(midi + 0.07)
                x = (S.reese(f, 0.5, sr) if timbre == "reese" else S.tone(f, 0.5, sr, timbre))[int(0.05 * sr):]
                for tag, g in (("true", f), ("x2", 2 * f), ("half", f / 2)):
                    out.append((f"{timbre}-{midi}-{tag}-{sr}", x, sr, g))
        out.append((f"weak-41.2--20dB-{sr}", S.weak_fundamental_tone(41.2, 0.8, sr, -20.0)[int(0.05 * sr):], sr, 82.4))
        out.append((f"shepard-C-{sr}", S.shepard(0, 0.6, sr)[int(0.05 * sr):], sr, S.midi_to_hz(60)))
    return out


def root_fixtures(quick):
    """(name, signal, sample rate, run the pitch track comparison too)."""
    out = []
    sr_cycle = (44100, 48000)
    k = 0
    for timbre in (("saw", "sine") if quick else ("saw", "square", "sine", "triangle")):
        for midi in ((33, 57) if quick else (23, 33, 45, 57, 69, 81)):
            k += 1
            sr = sr_cycle[k % 2]
            out.append((f"tone-{timbre}-{midi}-{sr}", S.tone(S.midi_to_hz(midi + 0.23), 0.7, sr, timbre), sr, k % 4 == 0))
    for midi in ((24,) if quick else (24, 26, 31)):
        for n_saws in ((7,) if quick else (2, 5, 7)):
            x = S.reese(S.midi_to_hz(midi), 1.0, 44100, detune_cents=15, n_saws=n_saws)
            out.append((f"reese-{midi}-{n_saws}saws", x, 44100, False))
            out.append((f"reese-{midi}-{n_saws}saws-lp400", S.lowpass(x, 44100, 400.0), 44100, n_saws == 7))
    for midi in ((31,) if quick else (28, 31, 36)):
        for up in ((24,) if quick else (12, 24)):
            out.append((f"808-{midi}-up{up}", S.glide(S.midi_to_hz(midi + up), S.midi_to_hz(midi), 1.4, 44100, 0.05), 44100, up == 24))
    if not quick:
        out += [("unstable-40", S.unstable_tone(S.midi_to_hz(40), 1.0, 44100, 7.0, 0.04, -30.0), 44100, True),
                ("unstable-52-48k", S.unstable_tone(S.midi_to_hz(52), 1.0, 48000, 12.0, 0.05, 0.0), 48000, False),
                ("fm-r1-i3", S.fm_bass(S.midi_to_hz(33), 0.8, 44100, 1.0, 3.0), 44100, False),
                ("fm-r2-i3", S.fm_bass(S.midi_to_hz(33), 0.8, 44100, 2.0, 3.0), 44100, False),
                ("dist-tanh8", S.saturate(S.tone(S.midi_to_hz(36), 0.8, 44100), "tanh", 8), 44100, False),
                ("vibrato", S.vibrato(S.midi_to_hz(57), 1.0, 44100), 44100, True),
                ("sine-30Hz", S.tone(30.0, 1.0, 44100, "sine"), 44100, True),
                ("long-6s", S.tone(S.midi_to_hz(40), 6.0, 44100), 44100, False),
                ("weak-fundamental", S.weak_fundamental_tone(41.2, 0.8, 44100, -20.0), 44100, False),
                ("power-chord", S.dyad(48, 7, 1.0, 44100), 44100, False),
                ("sine-dyad", S.dyad(48, 7, 1.0, 44100, "sine"), 44100, False),
                ("minor-triad", S.chord([57, 60, 64], 1.0, 44100), 44100, False),
                ("shepard", S.shepard(0, 0.8, 44100), 44100, False),
                ("kick", S.kick(44100), 44100, True), ("snare", S.snare(44100), 44100, False), ("hat", S.hat(44100), 44100, False)]
    out += [("noise", S.white_noise(1.0, 44100, 9601), 44100, True), ("silence", np.zeros(44100), 44100, False),
            ("short-60ms", S.tone(220.0, 0.06, 44100), 44100, False)]
    return out


def poly_fixtures(quick):
    out = [("saw-110", S.tone(110.0, 0.6, 44100), 44100, 110.0), ("power-chord", S.dyad(48, 7, 0.6, 44100), 44100, S.midi_to_hz(36)),
           ("minor-triad", S.chord([57, 60, 64], 0.6, 44100), 44100, S.midi_to_hz(57))]
    if not quick:
        out += [("sine-dyad", S.dyad(48, 7, 0.6, 44100, "sine"), 44100, S.midi_to_hz(36)),
                ("missing-fundamental", S.weak_fundamental_tone(98.0, 0.6, 44100, -60.0, n_harm=8), 44100, 98.0),
                ("fm-inharmonic", S.fm_tone(220.0, 0.6, 44100, 1.41, 3.0), 44100, 220.0),
                ("square-48k", S.tone(S.midi_to_hz(50), 0.6, 48000, "square"), 48000, S.midi_to_hz(50))]
    return out


def _cmp_octave(cmp, prefix, c, p):
    cmp.exact(prefix + "verdict", c["verdict"], p.verdict)
    cmp.exact(prefix + "shift", c["shift"], p.shift_semitones)
    for fld, pv in (("sub_ratio", p.sub_ratio), ("odd_ratio", p.odd_ratio), ("explained", p.explained),
                    ("explained_half", (p.evidence or {}).get("explained_half")), ("explained_double", (p.evidence or {}).get("explained_double"))):
        cmp.close(fld, c[fld], pv, TOL_SCORE)
    cmp.close("sub_octave_db", c["sub_octave_db"], (p.evidence or {}).get("sub_octave_db"), TOL_FINE)


def run(cli, quick=False, out=None, command="", parts=("tempo", "key", "rest")):
    repo = os.path.abspath(os.path.join(HERE, "..", ".."))
    rep = V.Report("Parity of the C++ ports with the Python references (synthetic fixtures)" + (" - quick" if quick else ""),
                   command, V.environment(repo), limitations=[
                       "Parity is agreement between two implementations by the same author, the C++ written from the Python: it is not evidence of correctness.",
                       "Fixtures are synthetic; float32-quantised as C1 delivers PCM.",
                       "Linux sandbox build (GCC, RelWithDebInfo); other compilers or -ffast-math could change the last bits (the project does not use fast-math)."])
    rep.env["cli"] = os.path.relpath(cli, repo) if os.path.isabs(cli) else cli
    maxdev = {}
    t0 = time.time()
    with tempfile.TemporaryDirectory() as tmp:
        def record(tid, method, stim, sr, cmp_or_exc, expected, measured):
            if isinstance(cmp_or_exc, Exception):
                rep.add(V.Record(tid, method, stim, {"sr": sr}, "Python reference on the same float32 input", expected, None,
                                 "-", "see module docstring", "ERROR", reason=f"{type(cmp_or_exc).__name__}: {cmp_or_exc}"))
                return
            for k, v in cmp_or_exc.max_dev.items():
                maxdev[k] = max(maxdev.get(k, 0.0), v)
            rep.add(V.Record(tid, method, stim, {"sr": sr}, "Python reference on the same float32 input", expected, measured,
                             "-", "see module docstring", "PASS" if not cmp_or_exc.diffs else "FAIL",
                             reason="; ".join(cmp_or_exc.diffs[:4])))

        tempo_sets = [(name, x, sr, v) for name, x, sr in tempo_fixtures(quick) for v in ("0.2.0", "0.3.1", "0.4.0")]
        tempo_sets += [(name, x, sr, v) for name, x, sr in tempo031_fixtures(quick) for v in ("0.3.1", "0.4.0")]
        tempo_sets += [(name, x, sr, "0.4.0") for name, x, sr in tempo040_fixtures(quick)]
        # Eighth increment: every tempo fixture again with tempo/0.4.1, plus its own.
        tempo_sets += [(name, x, sr, "0.4.1") for name, x, sr in tempo_fixtures(quick) + tempo031_fixtures(quick)
                       + tempo040_fixtures(quick) + tempo041_fixtures(quick)]
        # 14 December 2026: every tempo fixture again with tempo/0.4.2 and 0.5.0, plus their own.
        tempo_sets += [(name, x, sr, v) for name, x, sr in tempo_fixtures(quick) + tempo031_fixtures(quick) + tempo040_fixtures(quick)
                       + tempo041_fixtures(quick) + tempo050_fixtures(quick) for v in ("0.4.2", "0.5.0")]
        # Later on 14 December 2026: every tempo fixture again with tempo/0.6.0, plus its own.
        tempo_sets += [(name, x, sr, "0.6.0") for name, x, sr in tempo_fixtures(quick) + tempo031_fixtures(quick) + tempo040_fixtures(quick)
                       + tempo041_fixtures(quick) + tempo050_fixtures(quick) + tempo060_fixtures(quick)]
        # Later on 14 December 2026: every tempo fixture again with tempo/0.7.0, plus its own.
        tempo_sets += [(name, x, sr, "0.7.0") for name, x, sr in tempo_fixtures(quick) + tempo031_fixtures(quick) + tempo040_fixtures(quick)
                       + tempo041_fixtures(quick) + tempo050_fixtures(quick) + tempo060_fixtures(quick) + tempo070_fixtures(quick)]
        if "tempo" not in parts:
            tempo_sets = []
        for name, x, sr, v in tempo_sets:
            x32 = np.asarray(x, dtype=np.float32)
            tid = f"PARITY-TEMPO{ {'0.2.0': '', '0.3.1': '31', '0.4.0': '40', '0.4.1': '41', '0.4.2': '42', '0.5.0': '50', '0.6.0': '60', '0.7.0': '70'}[v] }-{name}"
            method = f"tempo/{v} vs tempo/{v}-proto"
            try:
                c = _run_cli(cli, "tempo", x32, sr, tmp, v)
                p = T.estimate_tempo(x32.astype(np.float64), sr, version={"0.2.0": T.V020, "0.3.1": T.V031, "0.4.0": T.V040, "0.4.1": T.V041,
                                                                          "0.4.2": T.V042, "0.5.0": T.V050, "0.6.0": T.V060, "0.7.0": T.V070}[v])
                cmp = Comparison()
                cmp.exact("method", c["method"], p.method.replace("-proto", ""))
                if v != "0.2.0":
                    cmp.exact("half_beat", c["half_beat"], bool(p.half_beat))
                    cmp.exact("loop_evidence", c["loop_evidence"], bool(p.loop_evidence))
                    cmp.close("gate_bpm", c["gate_bpm"], p.gate_bpm, TOL_BPM)
                if v in ("0.4.1", "0.4.2", "0.5.0", "0.6.0", "0.7.0"):
                    cmp.exact("hits", c["hits"], p.hits)
                    cmp.exact("candidates", len(c["candidates"]), len(p.candidates))
                    for (cb, cs), (pb, ps) in zip(c["candidates"], p.candidates):
                        cmp.close("candidate_bpm (3 decimals)", cb, float(pb), 5e-4)
                        cmp.close("candidate_salience (4 decimals)", _num(cs), None if ps is None else float(ps), 5e-5)
                if v in ("0.5.0", "0.6.0", "0.7.0"):
                    cmp.close("percussive_share", c["percussive_share"], p.percussive_share, TOL_SCORE)
                if v in ("0.6.0", "0.7.0"):
                    cmp.exact("phrase_evidence", c["phrase_evidence"], p.phrase_evidence)
                    cmp.close("phrase_seam", c["phrase_seam"], p.phrase_seam, TOL_SCORE)
                if v == "0.7.0":
                    cmp.exact("snap_vetoed", c["snap_vetoed"], bool(p.snap_vetoed))
                    cmp.close("grid_phase", c["grid_phase"], p.grid_phase, TOL_SCORE)
                if v in ("0.4.0", "0.4.1", "0.4.2", "0.5.0", "0.6.0", "0.7.0"):
                    cmp.exact("sparse_loop", c["sparse_loop"], bool(p.sparse_loop))
                    cmp.close("grid_alignment", c["grid_alignment"], p.grid_alignment, TOL_SCORE)
                    cmp.close("bar_repeat", c["bar_repeat"], p.bar_repeat, TOL_SCORE)
                cmp.exact("gate", c["gate"], p.gate)
                cmp.exact("snapped", c["snapped"], bool(p.snapped))
                cmp.exact("loop_beats", c["loop_beats"], p.loop_beats or 0)
                cmp.exact("onsets", c["onsets"], p.onsets)
                cmp.close("bpm", c["bpm"], p.bpm, TOL_BPM)
                cmp.close("unsnapped_bpm", c["unsnapped_bpm"], getattr(p, "unsnapped_bpm", None), TOL_BPM)
                cmp.close("score", c["score"], p.score, TOL_SCORE)
                cmp.close("family_score", c["family_score"], p.family_score, TOL_SCORE)
                cmp.close("seam_correlation", c["seam_correlation"], p.seam_correlation, TOL_SCORE)
                record(tid, method, name, sr, cmp, f"{p.gate} {p.bpm}", f"{c['gate']} {c['bpm']}")
            except Exception as exc:
                record(tid, method, name, sr, exc, None, None)

        key_sets = [(name, x, sr, v) for name, x, sr in key_fixtures(quick) for v in ("0.2.0", "0.3.0")]
        key_sets += [(name, x, sr, "0.3.0") for name, x, sr in key030_fixtures(quick)]
        # Eighth increment: every key fixture again with key/0.4.0, plus its own.
        key_sets += [(name, x, sr, "0.4.0") for name, x, sr in key_fixtures(quick) + key030_fixtures(quick) + key040_fixtures(quick)]
        # 14 December 2026: every key fixture again with key/0.5.0, plus its own.
        key_sets += [(name, x, sr, "0.5.0") for name, x, sr in key_fixtures(quick) + key030_fixtures(quick) + key040_fixtures(quick)
                     + key050_fixtures(quick)]
        # Later on 14 December 2026: every key fixture again with key/0.6.0, plus its own.
        key_sets += [(name, x, sr, "0.6.0") for name, x, sr in key_fixtures(quick) + key030_fixtures(quick) + key040_fixtures(quick)
                     + key050_fixtures(quick) + key060_fixtures(quick)]
        if "key" not in parts:
            key_sets = []
        for name, x, sr, v in key_sets:
            x32 = np.asarray(x, dtype=np.float32)
            method = f"key/{v} vs key/{v}-proto"
            tid = f"PARITY-KEY{ {'0.2.0': '', '0.3.0': '3', '0.4.0': '4', '0.5.0': '5', '0.6.0': '6'}[v] }-{name}"
            try:
                c = _run_cli(cli, "key", x32, sr, tmp, v)
                p = K.detect_key(x32.astype(np.float64), sr, version={"0.2.0": K.V020, "0.3.0": K.V030, "0.4.0": K.V040, "0.5.0": K.V050,
                                                                      "0.6.0": K.V060}[v])
                cmp = Comparison()
                cmp.exact("method", c["method"], p.method.replace("-proto", ""))
                cmp.exact("gate", c["gate"], p.gate)
                cmp.exact("key", c["name"], p.name)
                for fld, pv, tol in (("score", p.score, TOL_SCORE), ("margin", p.margin, TOL_SCORE),
                                     ("tuning_cents", p.tuning_cents, TOL_FINE), ("harmonic_ratio", p.harmonic_ratio, TOL_SCORE),
                                     ("harmonic_change", p.harmonic_change, TOL_SCORE)):
                    cmp.close(fld, c[fld], pv, tol)
                if p.candidates and c["candidates"]:
                    cmp.exact("top candidates", [(t, m) for t, m, _ in c["candidates"][:3]], [(t, m) for t, m, _ in p.candidates[:3]])
                if v == "0.3.0":
                    cmp.exact("opening_bass", c["opening_bass"], p.opening_bass)
                    cmp.exact("tonic_evidence", c["tonic_evidence"], p.tonic_evidence)
                    cmp.exact("single_series", c["single_series"], p.single_series)
                if v == "0.6.0":
                    cmp.exact("one_chord", c["one_chord"], p.one_chord)
                    cmp.exact("scale_pairs", [(a, b) for a, b, _ in c["scale_pairs"]], [(a, b) for a, b, _ in p.scale_pairs])
                    for (_, _, co), (_, _, po) in zip(c["scale_pairs"], p.scale_pairs):
                        cmp.close("scale_pair_outside", co, float(po), TOL_SCORE)
                if v in ("0.4.0", "0.5.0", "0.6.0"):
                    cmp.exact("tonic_evidence", c["tonic_evidence"], p.tonic_evidence)
                    cmp.exact("single_series", c["single_series"], p.single_series)
                    cmp.exact("relative_pair", [(t, m) for t, m, _ in c["relative_pair"]], [(t, m) for t, m, _ in p.relative_pair])
                    for (_, _, cr), (_, _, pr) in zip(c["relative_pair"], p.relative_pair):
                        cmp.close("relative_pair_r (4 decimals)", cr, float(pr), 5e-5)
                    cmp.exact("bass_chroma present", c["bass_chroma"] is None, not p.bass_chroma)
                    if c["bass_chroma"] is not None and p.bass_chroma:
                        for cb, pb in zip(c["bass_chroma"], p.bass_chroma):
                            cmp.close("bass_share (4 decimals)", cb, float(pb), 5e-5)
                record(tid, method, name, sr, cmp, f"{p.gate} {p.name}", f"{c['gate']} {c['name']}")
            except Exception as exc:
                record(tid, method, name, sr, exc, None, None)

        for name, x, sr, g in (octave_fixtures(quick) if "rest" in parts else []):
            x32 = np.asarray(x, dtype=np.float32)
            try:
                c = _run_cli(cli, "octave", x32, sr, tmp, repr(float(g)))
                p = P.octave_check(x32.astype(np.float64), sr, float(g), version=P.OCT_V020)
                cmp = Comparison()
                cmp.exact("verdict", c["verdict"], p.verdict)
                cmp.exact("shift", c["shift"], p.shift_semitones)
                cmp.exact("partials", c["partials"], p.evidence.get("partials", 0) if p.evidence else 0)
                cmp.exact("octave_stack", c["octave_stack"], bool(p.evidence.get("octave_stack", False)) if p.evidence else False)
                for fld, pv, tol in (("sub_ratio", p.sub_ratio, TOL_SCORE), ("odd_ratio", p.odd_ratio, TOL_SCORE),
                                     ("explained", p.explained, TOL_SCORE),
                                     ("explained_half", (p.evidence or {}).get("explained_half"), TOL_SCORE),
                                     ("explained_double", (p.evidence or {}).get("explained_double"), TOL_SCORE),
                                     ("sub_octave_db", (p.evidence or {}).get("sub_octave_db"), TOL_FINE)):
                    cmp.close(fld, c[fld], pv, tol)
                record(f"PARITY-OCT-{name}", "octave-check/0.2.0 vs octave-check/0.2.0-proto", name, sr, cmp, p.verdict, c["verdict"])
            except Exception as exc:
                record(f"PARITY-OCT-{name}", "octave-check/0.2.0 vs octave-check/0.2.0-proto", name, sr, exc, None, None)

        root_sets = [(name, x, sr, wt, "0.3.0") for name, x, sr, wt in root_fixtures(quick)]
        root_sets += [(name, x, sr, False, "0.4.0") for name, x, sr, _ in root_fixtures(quick)]   # eighth increment
        # Later on 14 December 2026: every root fixture again with root-note/0.5.0, plus its own.
        root_sets += [(name, x, sr, False, "0.5.0") for name, x, sr, _ in root_fixtures(quick)]
        root_sets += [(name, x, sr, False, "0.5.0") for name, x, sr in root050_fixtures(quick)]
        # Later on 14 December 2026: every root fixture again with root-note/0.6.0, plus its own.
        root_sets += [(name, x, sr, False, "0.6.0") for name, x, sr, _ in root_fixtures(quick)]
        root_sets += [(name, x, sr, False, "0.6.0") for name, x, sr in root050_fixtures(quick) + root060_fixtures(quick)]
        if "rest" not in parts:
            root_sets = []
        for name, x, sr, with_track, rv in root_sets:
            x32 = np.asarray(x, dtype=np.float32)
            xd = x32.astype(np.float64)
            rtag = {"0.3.0": "ROOT", "0.4.0": "ROOT4", "0.5.0": "ROOT5", "0.6.0": "ROOT6"}[rv]
            try:
                c = _run_cli(cli, "root", x32, sr, tmp, rv)
                p = P.root_note(xd, sr, version={"0.3.0": P.ROOT_V030, "0.4.0": P.ROOT_V040, "0.5.0": P.ROOT_V050, "0.6.0": P.ROOT_V060}[rv])
                cmp = Comparison()
                cmp.exact("method", c["method"], p.method.replace("-proto", ""))
                if rv in ("0.4.0", "0.5.0", "0.6.0"):
                    cmp.exact("octave_candidates", [list(t) for t in c["octave_candidates"]],
                              [[int(m), float(e), None if d is None else float(d)] for m, e, d in p.octave_candidates])
                if rv in ("0.5.0", "0.6.0"):
                    cmp.close("series_hz", c["series_hz"], p.series_hz, TOL_FINE)
                    cmp.close("series_explained", c["series_explained"], p.series_explained, TOL_SCORE)
                    cmp.close("spectral_flatness", c["spectral_flatness"], p.spectral_flatness, TOL_SCORE)
                cmp.exact("gate", c["gate"], p.gate)
                cmp.exact("root_midi", c["root_midi"], p.root_midi)
                cmp.exact("pitch_class", c["pitch_class"], p.pitch_class)
                cmp.exact("octave_corrected", c["octave_corrected"], p.octave_corrected)
                cmp.exact("harmonic_locks", c["harmonic_locks"], p.harmonic_locks)
                cmp.exact("runs", len(c["runs"]), len(p.runs))
                for fld, pv in (("cents", p.cents), ("settled_hz", p.settled_hz), ("main_hz", p.main_hz), ("attack_hz", p.attack_hz),
                                ("glide_cents", p.glide_cents)):
                    cmp.close(fld, c[fld], pv, TOL_FINE)
                cmp.close("score", c["score"], p.score, TOL_SCORE)
                if len(c["runs"]) == len(p.runs):
                    for (cs, ce, cm), (ps, pe, pm) in zip(c["runs"], p.runs):
                        cmp.close("run_time", cs, ps, TOL_SCORE)
                        cmp.close("run_time", ce, pe, TOL_SCORE)
                        cmp.close("run_median_hz", cm, pm, TOL_FINE)
                cmp.exact("poly", c["poly"] is None, p.poly is None)
                if c["poly"] is not None and p.poly is not None:
                    cmp.exact("poly_verdict", c["poly"]["verdict"], p.poly.verdict)
                    cmp.exact("lowest_strong_harmonic", c["poly"]["lowest_strong_harmonic"], p.poly.lowest_strong_harmonic)
                    cmp.close("poly_explained", c["poly"]["explained"], p.poly.explained, TOL_SCORE)
                cmp.exact("octave", c["octave"] is None, p.octave is None)
                if c["octave"] is not None and p.octave is not None:
                    _cmp_octave(cmp, "octave_", c["octave"], p.octave)
                if with_track:
                    t = _run_cli(cli, "track", x32, sr, tmp)
                    pt = P.track(xd, sr, P.TRACK_V020)
                    cmp.exact("track_frames", len(t["f0"]), len(pt.f0))
                    if len(t["f0"]) == len(pt.f0):
                        cf0 = [_num(v) for v in t["f0"]]
                        cmp.exact("unvoiced_frames", [math.isnan(v) for v in cf0], [bool(math.isnan(v)) for v in pt.f0])
                        for a_, b_ in zip(cf0, pt.f0):
                            if not (math.isnan(a_) or math.isnan(b_)):
                                cmp.close("track_f0_hz", a_, float(b_), TOL_FINE)
                        for a_, b_ in zip(t["voiced_prob"], pt.voiced_prob):
                            cmp.close("voiced_prob", a_, float(b_), TOL_SCORE)
                        for a_, b_ in zip(t["rms_db"], pt.rms_db):
                            cmp.close("frame_rms_db", a_, float(b_), TOL_FINE)
                        for a_, b_ in zip(t["times"], pt.times):
                            cmp.close("frame_time", a_, float(b_), TOL_SCORE)
                record(f"PARITY-{rtag}-{name}", f"root-note/{rv} vs root-note/{rv}-proto" + (" (+ pitch track)" if with_track else ""), name, sr,
                       cmp, f"{p.gate} {p.root_midi}", f"{c['gate']} {c['root_midi']}")
            except Exception as exc:
                record(f"PARITY-{rtag}-{name}", f"root-note/{rv} vs root-note/{rv}-proto", name, sr, exc, None, None)

        for name, x, sr, cases in (written_fixtures(quick) if "rest" in parts else []):
            x32 = np.asarray(x, dtype=np.float32)
            xd = x32.astype(np.float64)
            p = P.root_note(xd, sr, version=P.ROOT_V040)
            for pc, octv, c3 in cases:
                tid = f"PARITY-WRITTEN-{name}-pc{pc}-oct{octv}-{'c3' if c3 else 'c4'}"
                try:
                    c = _run_cli(cli, "written", x32, sr, tmp, pc, "none" if octv is None else octv, "c3" if c3 else "c4")
                    cmp = Comparison()
                    if p.settled_hz is None:
                        cmp.exact("no measurement", c["v010"], None)
                        got = exp = "no measurement"
                    else:
                        m = 69.0 + 12.0 * math.log2(p.settled_hz / 440.0)
                        cmp.close("measured_midi", c["measured_midi"], m, TOL_FINE)
                        a = P.compare_with_written(m, p.octave, pc, octv, c3)
                        b = P.compare_with_written(m, p.octave, pc, octv, c3, candidates=p.octave_candidates)
                        for tag, cc, pp in (("0.1.0", c["v010"], a), ("0.2.0", c["v020"], b)):
                            cmp.exact(f"{tag} relation", cc["relation"], pp["relation"])
                            cmp.exact(f"{tag} measured", cc["measured"], pp["measured"])
                            cmp.exact(f"{tag} method", cc["method"], pp.get("method", cc["method"]).replace("-proto", ""))
                            cmp.exact(f"{tag} evidence_db", cc["evidence_db"], pp.get("evidence_db"))
                        exp, got = f"{a['relation']} / {b['relation']}", f"{c['v010']['relation']} / {c['v020']['relation']}"
                    record(tid, "written-compare/0.1.0 and 0.2.0 vs -proto (on root-note/0.4.0)", name, sr, cmp, exp, got)
                except Exception as exc:
                    record(tid, "written-compare/0.1.0 and 0.2.0 vs -proto", name, sr, exc, None, None)

        for name, x, sr, f0 in (poly_fixtures(quick) if "rest" in parts else []):
            x32 = np.asarray(x, dtype=np.float32)
            try:
                c = _run_cli(cli, "poly", x32, sr, tmp, repr(float(f0)))
                p = P.polyphony(x32.astype(np.float64), sr, float(f0), version=P.POLY_V020)
                cmp = Comparison()
                cmp.exact("verdict", c["verdict"], p.verdict)
                cmp.exact("lowest_strong_harmonic", c["lowest_strong_harmonic"], p.lowest_strong_harmonic)
                cmp.close("explained", c["explained"], p.explained, TOL_SCORE)
                record(f"PARITY-POLY-{name}", "polyphony/0.2.0 vs polyphony/0.2.0-proto", name, sr, cmp, p.verdict, c["verdict"])
            except Exception as exc:
                record(f"PARITY-POLY-{name}", "polyphony/0.2.0 vs polyphony/0.2.0-proto", name, sr, exc, None, None)

    rep.summaries["parity"] = {"max_abs_deviation": {k: float(f"{v:.3g}") for k, v in sorted(maxdev.items())},
                               "seconds": round(time.time() - t0, 1)}
    if out:
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(out, "parity.json"), "w") as f:
            f.write(rep.to_json())
        with open(os.path.join(out, "parity.md"), "w") as f:
            f.write(markdown(rep))
    return rep


def markdown(rep):
    e = rep.env
    c = rep.counts()
    lines = [f"# {rep.title}", "", "Generated by `prototypes/ai-dsp/port_parity.py`; do not edit by hand.", "",
             f"- Command: `{rep.command}`", f"- Commit: `{e.get('commit')}` (working tree clean: {e.get('working_tree_clean')})",
             f"- Runner: `{e.get('cli')}`; Python {e.get('python')}, NumPy {e.get('numpy')}, SciPy {e.get('scipy')}; {e.get('platform')}", "",
             f"**{c['PASS']} PASS, {c['FAIL']} FAIL, {c['ERROR']} ERROR** of {len(rep.records)} fixtures.", "",
             "Tolerances: categorical fields exact; BPM 1e-6; scores, correlations, ratios, probabilities and times 1e-9; "
             "tuning cents, cents, Hz and dB 1e-6 (module docstring).", "",
             "## Largest deviation observed per quantity", "", "| Quantity | max abs(C++ - Python) |", "|---|---|"]
    for k, v in rep.summaries["parity"]["max_abs_deviation"].items():
        lines.append(f"| {k} | {v:.3g} |")
    bad = [r for r in rep.records if r.verdict != "PASS"]
    lines += ["", "## Fixtures that did not pass", ""]
    lines += ["None."] if not bad else ["| ID | Verdict | Reason |", "|---|---|---|"] + [f"| {r.test_id} | {r.verdict} | {r.reason} |" for r in bad]
    lines += ["", "## Limitations", ""] + [f"- {x}" for x in rep.limitations] + [""]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cli", required=True, help="path of the built sv_ai_dsp_cli")
    ap.add_argument("--out")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--part", choices=("tempo", "key", "rest"), help="one family only (default: all)")
    a = ap.parse_args()
    cmd = "python " + " ".join(shlex.quote(x) for x in [os.path.relpath(sys.argv[0])] + sys.argv[1:])
    rep = run(a.cli, a.quick, a.out, cmd, parts=(a.part,) if a.part else ("tempo", "key", "rest"))
    print(rep.counts(), rep.summaries["parity"])
    for r in rep.records:
        if r.verdict != "PASS":
            print("NOT PASSED:", r.test_id, r.verdict, r.reason)
    sys.exit(0 if all(r.verdict == "PASS" for r in rep.records) and rep.records else 1)


if __name__ == "__main__":
    main()

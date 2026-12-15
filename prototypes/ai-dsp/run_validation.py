"""Validation run for the Stream D prototypes (DSP-Lab-compatible records).

    python prototypes/ai-dsp/run_validation.py --out DIR [--quick] [--version 0.1.0|0.2.0|0.3.0] [--matrix original|fresh|dnb|fresh3|fresh4|fresh5|fresh6|fresh7|fresh8|fresh9|fresh10|fresh11] [--structure-only]
    python prototypes/ai-dsp/run_validation.py --version 0.1.0 --reproduce docs/research/ai-dsp/validation/validation.json
    python prototypes/ai-dsp/run_validation.py --compare BEFORE.json AFTER.json --out DIR

The original matrix is the first increment's, unchanged; run with --version 0.1.0 it must reproduce the
committed record exactly (--reproduce). The fresh matrix (second increment) uses new seeds, timbres, chord
lengths and sample rates, and targeted cases for findings F-D1 to F-D6. The dnb matrix (independent review 01)
covers jungle and drum-and-bass breaks (chopped, pitched-up, swung, excerpts, half-time), natural-minor keys,
sub-bass and 808s, Reese basses, asymmetric detune, FM bass, distortion, pitch instability in attack and decay,
short drum hits, polyphonic material and octave errors on those timbres. The fresh3 matrix (third increment)
is fresh material for the 0.3.0 findings F-D11, F-D12 and F-D15, which were developed on the dnb matrix; it
reuses none of the dnb matrix's seeds, chord orders, pitches, saw counts, detunes or cutoffs, and it adds the
cases the new rules must leave alone. The fresh4 matrix (fourth increment) is tempo material for findings
F-D7, F-D14, F-D16 and F-D17, committed before any tempo/0.3.0 work and never used for its development; it is
development material from the fifth increment on. The fresh5 matrix (fifth increment) is tempo material for F-D20
and F-D7, committed before tempo/0.3.1, and development material from the sixth increment on. The fresh6 matrix
(sixth increment) is sparse tempo material for F-D22 with counter-cases, committed before tempo/0.4.0, and development
material from the seventh increment on. The fresh7 matrix (seventh increment, Review 02) is key, tempo and root-note
material for the analysis policies, committed before key/0.4.0, tempo/0.4.1 and root-note/0.4.0, and development material
from the eighth increment on. The fresh8 matrix (eighth increment) is key and tempo material for F-D22, F-D24, F-D25,
F-D26 and the four-and-five-hit question, committed before any method change of that increment, and development
material from the engineering checkpoint on. The fresh9 matrix (checkpoint of 2 December) is key, tempo and root-note
material for F-D12, F-D24, F-D25, F-D22, F-D8 and F-D27, committed before the method versions it judges; it was declared
used on 14 December 2026, before any full run (docs/research/ai-dsp/validation/session-2026-12-14/fresh9-verification.md),
and is development material from then on. The fresh10 matrix (14 December 2026) is the same kind of material with new
parameters, committed before the revision after set 0.5.0, which it judges; run() refuses it with real methods on any
version set that existed at its commit (FRESH10_NOT_FOR). fresh10 was run once on set 0.6.0 on 14 December 2026 and is
development material from then on. The fresh11 matrix (14 December 2026) is committed before the revision after set 0.6.0,
which it judges; run() refuses it with real methods on every version set that existed at its commit (FRESH11_NOT_FOR).
--structure-only replaces every method by a checking stub.

Every expected value comes from a generator's parameters (analytic ground truth), never from a method under
test. The development material used to choose thresholds (seeds 10-60, the 22.05 kHz saw and triangle key
set, see the method docstrings) is not reused here: this matrix uses other seeds, timbres, chord lengths and
sample rates. Self-checks gate the exit status (non-zero on FAIL or ERROR); characterisation rows are
reported and never gate. Synthetic results do not predict accuracy on real sample libraries.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shlex
import sys
import time
from dataclasses import asdict

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from svproto import classify as CL      # noqa: E402
from svproto import key as K            # noqa: E402
from svproto import pitch as P          # noqa: E402
from svproto import signals as S        # noqa: E402
from svproto import tempo as T          # noqa: E402
from svproto import validation as V     # noqa: E402

GEN = "generator parameters (analytic)"

# Method versions under test, set by run() from --version. 0.3.0 changes key and root-note only (findings
# F-D11, F-D12, F-D15); tempo and octave-check stay at 0.2.0 in that set.
VERSION_SETS = {
    "0.1.0": {"key": K.V010, "tempo": T.V010, "root": P.ROOT_V010, "oct": P.OCT_V010},
    "0.2.0": {"key": K.V020, "tempo": T.V020, "root": P.ROOT_V020, "oct": P.OCT_V020},
    "0.3.0": {"key": K.V030, "tempo": T.V020, "root": P.ROOT_V030, "oct": P.OCT_V020},
    # Fourth increment: tempo/0.3.0-proto (findings F-D7, F-D14); key and root as in 0.3.0. The 0.3.0 set keeps
    # tempo/0.2.0-proto so its recorded runs stay reproducible.
    "0.3.0+tempo0.3.0": {"key": K.V030, "tempo": T.V030, "root": P.ROOT_V030, "oct": P.OCT_V020},
    # Fifth increment: tempo/0.3.1-proto (the rhythm gate, F-D20, lead decision E-108).
    "0.3.0+tempo0.3.1": {"key": K.V030, "tempo": T.V031, "root": P.ROOT_V030, "oct": P.OCT_V020},
    # Sixth increment: tempo/0.4.0-proto (sparse loops, F-D22; the low-onset gate, F-D23).
    "0.3.0+tempo0.4.0": {"key": K.V030, "tempo": T.V040, "root": P.ROOT_V030, "oct": P.OCT_V020},
    # Seventh increment (Review 02 policies): tempo/0.4.1-proto (no tempo from three hits, F-D21).
    "0.3.0+tempo0.4.1": {"key": K.V030, "tempo": T.V041, "root": P.ROOT_V030, "oct": P.OCT_V020},
    # Seventh increment, all three Review 02 versions: key/0.4.0-proto (no first-chord rule; relative pair),
    # tempo/0.4.1-proto, root-note/0.4.0-proto (octave candidates).
    "0.4.0": {"key": K.V040, "tempo": T.V041, "root": P.ROOT_V040, "oct": P.OCT_V020},
    # Eighth increment: tempo/0.4.2-proto (the sparse-loop alignment over the hits, F-D22).
    "0.4.0+tempo0.4.2": {"key": K.V040, "tempo": T.V042, "root": P.ROOT_V040, "oct": P.OCT_V020},
    # Engineering checkpoint: key/0.5.0-proto (F-D12 full segments; F-D24/F-D25 scale fit).
    "0.4.0+key0.5.0": {"key": K.V050, "tempo": T.V042, "root": P.ROOT_V040, "oct": P.OCT_V020},
    # Engineering checkpoint: key/0.5.0-proto and tempo/0.5.0-proto (F-D8 pads; F-D22 two different bars).
    "0.5.0": {"key": K.V050, "tempo": T.V050, "root": P.ROOT_V040, "oct": P.OCT_V020},
    # Session of 14 December 2026: tempo/0.6.0-proto (F-D22, the phrase-level seam test) and root-note/0.5.0-proto
    # (F-D27, candidates when refused); key stays 0.5.0. Judged once by fresh10.
    "0.6.0": {"key": K.V050, "tempo": T.V060, "root": P.ROOT_V050, "oct": P.OCT_V020},
    # Later on 14 December 2026: key/0.6.0-proto (F-D24 scale ambiguity, F-D12 one chord), tempo/0.7.0-proto (F-D28, the
    # grid phase of the hits) and root-note/0.6.0-proto (F-D29, a harmonic of one detuned series). Judged once by fresh11.
    "0.7.0": {"key": K.V060, "tempo": T.V070, "root": P.ROOT_V060, "oct": P.OCT_V020},
}
CFG = dict(VERSION_SETS["0.3.0+tempo0.4.0"])
MATRICES = ("original", "fresh", "dnb", "fresh3", "fresh4", "fresh5", "fresh6", "fresh7", "fresh8", "fresh9", "fresh10", "fresh11")
NAMES = K.PITCH_CLASS_NAMES


def keyname(t, m):
    return None if t is None else f"{NAMES[t]} {m}"


# ---- key -----------------------------------------------------------------------------------------------

def validate_key(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = range(0, 12, 5) if quick else range(12)
    correct = total = 0
    mirex = []
    for sr, timbre in ((44100, "square"), (48000, "saw")):
        for mode in ("major", "minor"):
            for t in tonics:
                x = S.progression(t, mode, sr, chord_seconds=0.6, timbre=timbre, n_harm=16)
                r = K.detect_key(x, sr, version=CFG["key"])
                verdict, why = V.judge_equal(keyname(t, mode), r.name) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                rep.add(V.Record(f"KEY-PROG-{NAMES[t]}-{mode}-{timbre}-{sr}", CFG["key"],
                                 f"I-IV-V-I progression, {timbre}, 16 harmonics, 0.6 s chords, bass", {"sr": sr},
                                 GEN, keyname(t, mode), r.name, "key", "exact", verdict, reason=why))
                total += 1
                correct += verdict == "PASS"
                mirex.append(K.mirex_score(t, mode, r.tonic, r.mode))
    for mode in ("major", "minor"):
        for t in tonics:
            x = S.scale_melody(t, mode, 44100, note_seconds=0.2, timbre="saw")
            r = K.detect_key(x, 44100, version=CFG["key"])
            verdict, why = V.judge_equal(keyname(t, mode), r.name) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
            rep.add(V.Record(f"KEY-SCALE-{NAMES[t]}-{mode}", CFG["key"],
                             "scale up and down over a saw tonic drone (harmonic minor for minor)", {"sr": 44100},
                             GEN, keyname(t, mode), r.name, "key", "exact", verdict, reason=why))
            total += 1
            correct += verdict == "PASS"
            mirex.append(K.mirex_score(t, mode, r.tonic, r.mode))
    for i, t in enumerate(tonics):
        mode = ("major", "minor")[i % 2]
        for det in (30.0, -40.0):
            x = S.progression(t, mode, 44100, timbre="saw", detune_cents=det)
            r = K.detect_key(x, 44100, version=CFG["key"])
            verdict, why = V.judge_equal(keyname(t, mode), r.name) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
            rep.add(V.Record(f"KEY-DETUNE-{NAMES[t]}-{mode}-{det:+.0f}c", CFG["key"],
                             f"progression detuned {det:+.0f} cents from A440", {"sr": 44100}, GEN,
                             keyname(t, mode), r.name, "key", "exact", verdict, reason=why))
            tv, tw = V.judge_numeric(det, r.tuning_cents, 5.0) if r.tuning_cents is not None else ("FAIL", f"gate {r.gate}")
            rep.add(V.Record(f"KEY-TUNING-{NAMES[t]}-{det:+.0f}c", CFG["key"], "tuning estimate of the same stimulus",
                             {"sr": 44100}, GEN, det, r.tuning_cents, "cents", "+/- 5", tv, reason=tw))
    # No key where none exists.
    sr = 44100
    negatives = {
        "noise-21": S.white_noise(3.0, sr, 21), "noise-22": S.white_noise(5.0, sr, 22),
        "drums-break-174": S.drum_loop(174, 2, sr, "break", seed=221),
        "drums-two_step-170": S.drum_loop(170, 4, sr, "two_step", seed=222),
        "drums-four_floor-124": S.drum_loop(124, 2, sr, "four_floor", seed=223),
        "drums-half_time-140": S.drum_loop(140, 2, sr, "half_time", seed=224),
        "triad-C-major": S.chord([60, 64, 67], 3.0, sr), "triad-A-minor": S.chord([57, 60, 64], 3.0, sr),
        "triad-F#-major": S.chord([54, 58, 61], 3.0, sr, timbre="square"),
        "triad-Eb-minor": S.chord([63, 66, 70], 3.0, sr, timbre="triangle"),
        "note-A3-saw": S.tone(220.0, 3.0, sr), "note-E1-square": S.tone(41.2, 3.0, sr, "square"),
        "reese-F#1": S.reese(46.25, 3.0, sr), "silence": np.zeros(3 * sr),
    }
    for name, x in negatives.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        verdict, why = ("PASS", f"gate {r.gate}") if r.gate != "ok" else ("FAIL", f"reported {r.name}")
        rep.add(V.Record(f"KEY-GATE-{name}", CFG["key"], f"{name}: no key exists or one chord/note only",
                         {"sr": sr}, GEN, "no key", r.name or r.gate, "gate", "any gate except ok", verdict, reason=why))
    # Characterisation: drums mixed with a progression (a real key exists; the gate is conservative).
    d = S.drum_loop(170, 4, sr, "break", seed=231)
    p = np.tile(S.progression(2, "minor", sr), 3)[: len(d)]
    for lvl in (0.25, 0.5, 1.0):
        r = K.detect_key(p + lvl * d, sr, version=CFG["key"])
        wrong = r.gate == "ok" and r.name != keyname(2, "minor")
        rep.add(V.Record(f"KEY-CHAR-MIX-drums{lvl:g}", CFG["key"], f"D minor progression + break at gain {lvl:g}",
                         {"sr": sr}, GEN, keyname(2, "minor"), r.name or f"gate {r.gate} (top {r.candidates[:1]})",
                         "key", "no wrong key", "FAIL" if wrong else "PASS", role="characterisation",
                         reason=f"harmonic ratio {r.harmonic_ratio:.3f}" if r.harmonic_ratio is not None else ""))
    # Characterisation: the alternative (Temperley) profile on the progression set.
    tc = tt = 0
    for mode in ("major", "minor"):
        for t in tonics:
            r = K.detect_key(S.progression(t, mode, 44100, chord_seconds=0.6, timbre="square", n_harm=16), 44100, profile="temperley", version=CFG["key"])
            tt += 1
            tc += r.name == keyname(t, mode)
    rep.add(V.Record("KEY-CHAR-TEMPERLEY", CFG["key"] + " (profile=temperley)", "square progressions, 44.1 kHz",
                     {"sr": 44100}, GEN, tt, tc, "correct keys", "reported only", "PASS" if tc == tt else "FAIL",
                     role="characterisation"))
    rep.summaries["key"] = {"progressions_scales_correct": f"{correct}/{total}", "mirex_mean": round(float(np.mean(mirex)), 4),
                            "seconds": round(time.time() - t0, 1)}


# ---- tempo ---------------------------------------------------------------------------------------------

def validate_tempo(rep: V.Report, quick: bool):
    t0 = time.time()
    bpms = (90, 128, 174) if quick else (90, 110, 128, 140, 160, 170, 174, 175)
    seed = 300
    snapped = n_loops = 0
    worst = 0.0
    for sr in (44100, 48000):
        for bpm in bpms:
            for pat in ("four_floor", "two_step", "break", "half_time"):
                for bars in (2, 4):
                    seed += 1
                    r = T.estimate_tempo(S.drum_loop(bpm, bars, sr, pat, seed=seed), sr, version=CFG["tempo"])
                    v, why = V.judge_numeric(bpm, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                    if v == "PASS" and not r.snapped:
                        v, why = "FAIL", "within 0.01 BPM but not snapped"
                    n_loops += 1
                    snapped += r.snapped
                    if r.bpm is not None:
                        worst = max(worst, abs(r.bpm - bpm))
                    rep.add(V.Record(f"TEMPO-LOOP-{bpm}-{pat}-{bars}bar-{sr}", CFG["tempo"],
                                     f"trimmed {bars}-bar {pat} loop, seed {seed}", {"sr": sr}, GEN, bpm, r.bpm, "BPM",
                                     "+/- 0.01 and snapped", v, reason=why))
    for bpm in ((128, 174) if quick else (100, 128, 160, 174)):
        for pat in ("two_step", "break"):
            for swing in (0.1, 0.2):
                seed += 1
                x = S.drum_loop(bpm, 4, 44100, pat, swing=swing, humanise_ms=3.0, seed=seed)
                r = T.estimate_tempo(x, 44100, version=CFG["tempo"])
                ok = T.accuracy1(bpm, r.bpm)
                rep.add(V.Record(f"TEMPO-SWING-{bpm}-{pat}-{swing:g}", CFG["tempo"],
                                 f"4-bar {pat}, swing {swing:g}, timing jitter sd 3 ms, seed {seed}", {"sr": 44100}, GEN,
                                 bpm, r.bpm, "BPM", "Accuracy 1 (4 %)", "PASS" if ok else "FAIL",
                                 reason=f"gate {r.gate}, snapped {r.snapped}"))
    rng = np.random.default_rng(777)
    for i in range(6 if quick else 24):
        bpm = float(rng.choice([92, 105, 126, 138, 150, 165, 172, 174]))
        pat = str(rng.choice(["four_floor", "two_step", "break", "half_time"]))
        sr = int(rng.choice([44100, 48000]))
        x = S.drum_loop(bpm, 8, sr, pat, seed=900 + i)
        a = int(rng.uniform(0.05, 2.0) * sr)
        L = int(rng.uniform(2.5, 7.5) * sr)
        r = T.estimate_tempo(x[a:a + L], sr, version=CFG["tempo"])
        ok = T.accuracy1(bpm, r.bpm)
        v = "PASS" if ok else "FAIL"
        rep.add(V.Record(f"TEMPO-EXCERPT-{i:02d}", CFG["tempo"],
                         f"{pat} at {bpm:g} BPM, excerpt {a / sr:.2f}+{L / sr:.2f} s", {"sr": sr}, GEN, bpm, r.bpm, "BPM",
                         "Accuracy 1 (4 %)", v, reason=f"gate {r.gate}"))
        v2, w2 = V.judge_equal(False, r.snapped)
        rep.add(V.Record(f"TEMPO-EXCERPT-{i:02d}-NOSNAP", CFG["tempo"], "the same excerpt is not a loop",
                         {"sr": sr}, GEN, False, r.snapped, "snapped", "exact", v2, reason=f"seam {r.seam_correlation}"))
    for bpm in (70, 80, 85, 180):
        for pat in ("four_floor", "break"):
            seed += 1
            r = T.estimate_tempo(S.drum_loop(bpm, 4, 44100, pat, seed=seed), 44100, version=CFG["tempo"])
            ok2 = T.accuracy2(bpm, r.bpm)
            rep.add(V.Record(f"TEMPO-OUTRANGE-{bpm}-{pat}", CFG["tempo"], f"4-bar {pat} outside the preferred octave",
                             {"sr": 44100, "preferred": "88-176"}, GEN, bpm, r.bpm, "BPM", "Accuracy 2 (x2, x3, 1/2, 1/3)",
                             "PASS" if ok2 else "FAIL", reason=f"gate {r.gate}"))
            rep.add(V.Record(f"TEMPO-OUTRANGE-{bpm}-{pat}-LEVEL", CFG["tempo"], "metrical level reported under the range policy",
                             {"sr": 44100}, GEN, bpm, r.bpm, "BPM", "Accuracy 1 (reported only)",
                             "PASS" if T.accuracy1(bpm, r.bpm) else "FAIL", role="characterisation",
                             reason="by policy the octave 88-176 BPM is reported; candidates keep the other levels"))
    sr = 44100
    gates = {"noise": S.white_noise(4.0, sr, 41), "pad": S.progression(5, "minor", sr, timbre="saw"),
             "kick": S.kick(sr), "silence": np.zeros(3 * sr), "short-loop-1.5s": S.drum_loop(170, 1, sr, seed=42)[: int(1.5 * sr)]}
    for name, x in gates.items():
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        rep.add(V.Record(f"TEMPO-GATE-{name}", CFG["tempo"], f"{name}: no tempo should be reported", {"sr": sr}, GEN,
                         "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate", "any gate except ok", v))
    # Injected defect: the declared sample rate is wrong; the reference must catch it.
    x = S.drum_loop(170, 4, 48000, "four_floor", seed=43)
    r = T.estimate_tempo(x, 44100, version=CFG["tempo"])
    harness, _ = V.judge_numeric(170.0, r.bpm, 0.01)
    v, why = V.judge_equal("FAIL", harness)
    rep.add(V.Record("TEMPO-NEG-WRONG-RATE", CFG["tempo"], "48 kHz loop declared as 44.1 kHz (defect injected)",
                     {"declared_sr": 44100, "true_sr": 48000}, GEN, "harness verdict FAIL", f"harness verdict {harness} ({r.bpm})",
                     "verdict", "exact", v, reason=why))
    rep.summaries["tempo"] = {"trimmed_loops_snapped": f"{snapped}/{n_loops}", "worst_abs_error_bpm_trimmed": round(worst, 5),
                              "seconds": round(time.time() - t0, 1)}


# ---- pitch, octave check, root note --------------------------------------------------------------------

def _timbre(name, f, sec, sr):
    if name == "reese":
        return S.reese(f, sec, sr)
    if name == "fm":
        return S.fm_tone(f, sec, sr)
    if name == "dist":
        return S.distorted_saw(f, sec, sr)
    if name == "missing":
        return S.normalise(S.additive(f, sec, sr, [0, 1, 1, 1, 1, 1]) * S.adsr(int(round(sec * sr)), sr))
    if name == "sub2":
        return S.normalise(S.additive(f, sec, sr, [0.5, 1.0]) * S.adsr(int(round(sec * sr)), sr))
    return S.tone(f, sec, sr, name)


def validate_pitch(rep: V.Report, quick: bool):
    t0 = time.time()
    rng = np.random.default_rng(4242)
    step = 7 if quick else 1
    ok_roots = n_roots = 0
    worst_cents = 0.0
    for sr, timbres in ((44100, ("saw", "square", "sine", "reese", "fm", "dist")), (48000, ("saw", "sine", "reese"))):
        for timbre in timbres:
            for midi in range(24, 85, step):
                off = float(rng.uniform(-35.0, 35.0))
                x = _timbre(timbre, S.midi_to_hz(midi + off / 100.0), 0.5, sr)
                r = P.root_note(x, sr, version=CFG["root"])
                v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                rep.add(V.Record(f"ROOT-SWEEP-{timbre}-{midi}-{sr}", CFG["root"], f"{timbre} at MIDI {midi} {off:+.1f} cents, 0.5 s",
                                 {"sr": sr}, GEN, midi, r.root_midi, "MIDI", "exact", v, reason=why))
                vc, wc = V.judge_numeric(off, r.cents, 5.0) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                rep.add(V.Record(f"ROOT-CENTS-{timbre}-{midi}-{sr}", CFG["root"], "cents of the same stimulus",
                                 {"sr": sr}, GEN, round(off, 2), r.cents, "cents", "+/- 5", vc, reason=wc))
                n_roots += 1
                ok_roots += v == "PASS"
                if r.cents is not None:
                    worst_cents = max(worst_cents, abs(r.cents - off))
    sr = 44100
    corpus = [
        ("reese-46.25", S.reese(46.25, 1.0, sr), 30), ("reese-55", S.reese(55.0, 1.0, sr), 33),
        ("reese-73.42", S.reese(73.42, 1.0, sr), 38), ("fm-55", S.fm_tone(55.0, 1.0, sr), 33),
        ("sub-41.2-0.3s", S.tone(41.2, 0.3, sr, "sine"), 28),
        ("missing-fundamental-110", _timbre("missing", 110.0, 1.0, sr), 45),
        ("distorted-55", S.distorted_saw(55.0, 1.0, sr), 33),
        ("supersaw-110", S.reese(110.0, 1.0, sr, detune_cents=20, n_saws=7), 45),
        ("808-150-to-G1", S.glide(150.0, S.midi_to_hz(31), 1.0, sr), 31),
        ("vibrato-220", S.vibrato(220.0, 1.0, sr), 57),
    ]
    for name, x, midi in corpus:
        r = P.root_note(x, sr, version=CFG["root"])
        v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        rep.add(V.Record(f"ROOT-SVR04-{name}", CFG["root"], f"SV-R04 corpus case {name} (regenerated independently)",
                         {"sr": sr}, GEN, midi, r.root_midi, "MIDI", "exact", v, reason=why))
    refusals = [
        ("chord-C-E-G", S.chord([60, 64, 67], 1.0, sr), ("not_single_pitch",)),
        ("short-sine-60ms", S.tone(220.0, 0.06, sr, "sine"), ("too_short",)),
        ("snare", S.snare(sr, seed=61), ("atonal", "not_single_pitch")),
        ("closed-hat", S.hat(sr, seed=62), ("atonal", "not_single_pitch")),
        ("white-noise", S.white_noise(1.0, sr, 63), ("atonal", "not_single_pitch")),
        ("silence", np.zeros(sr), ("silent",)),
    ]
    for name, x, allowed in refusals:
        r = P.root_note(x, sr, version=CFG["root"])
        v, why = V.judge_in(allowed, r.gate)
        rep.add(V.Record(f"ROOT-SVR04-{name}", CFG["root"], f"SV-R04 corpus case {name}: no root note",
                         {"sr": sr}, GEN, "|".join(allowed), r.gate, "gate", "one of the allowed gates", v, reason=why))
    for pc in (range(0, 12, 4) if quick else range(12)):
        r = P.root_note(S.shepard(pc, 1.0, sr), sr, version=CFG["root"])
        v, why = V.judge_equal(("octave_ambiguous", pc), (r.gate, r.pitch_class))
        rep.add(V.Record(f"ROOT-SHEPARD-{NAMES[pc]}", CFG["root"], "octave-stacked tone: pitch class only",
                         {"sr": sr}, GEN, f"octave_ambiguous, pc {pc}", f"{r.gate}, pc {r.pitch_class}", "gate", "exact", v, reason=why))
    # Octave check with injected octave errors (the f0 given is the truth, twice it, or half of it).
    counts = {"consistent": [0, 0], "suspect_high": [0, 0], "suspect_low": [0, 0]}
    for timbre in ("sine", "saw", "square", "triangle", "reese", "fm", "dist", "missing", "sub2"):
        for midi in range(26, 81, 18 if quick else 6):
            f = S.midi_to_hz(midi)
            x = _timbre(timbre, f, 0.5, sr)[int(0.05 * sr):]
            for tag, g, exp in (("true", f, "consistent"), ("x2", 2 * f, "suspect_high"), ("half", f / 2, "suspect_low")):
                r = P.octave_check(x, sr, g, version=CFG["oct"])
                v, why = V.judge_equal(exp, r.verdict)
                counts[exp][0] += v == "PASS"
                counts[exp][1] += 1
                rep.add(V.Record(f"OCT-INJ-{timbre}-{midi}-{tag}", CFG["oct"],
                                 f"{timbre} at MIDI {midi}; f0 given = {tag}", {"sr": sr}, GEN, exp, r.verdict, "verdict",
                                 "exact", v, reason=f"sub {r.sub_ratio}, odd {r.odd_ratio}, explained {r.explained}"))
    # Written-note comparison decision table (prototype for SV-R41 / KI-64).
    oc = lambda v, sh: P.OctaveCheck(CFG["oct"], v, sh)  # noqa: E731
    table = [
        ("agree", 66.1, oc("consistent", 0), 6, 3, True), ("other-convention", 54.0, oc("consistent", 0), 6, 3, True),
        ("octave-conflict", 30.0, oc("consistent", 0), 6, 3, True), ("pc-conflict", 31.0, oc("consistent", 0), 6, 3, True),
        ("no-octave", 30.0, oc("consistent", 0), 6, None, True),
        ("ki64-measured-low", 54.0, oc("suspect_low", 12), 6, 3, True),
        ("ki64-ambiguous", 54.0, oc("ambiguous", None), 6, 3, True),
        ("ki64-measured-high", 78.0, oc("suspect_high", -12), 6, 3, True),
        ("c4-pref-agree", 54.0, oc("consistent", 0), 6, 3, False), ("c4-pref-other", 66.0, oc("consistent", 0), 6, 3, False),
    ]
    expected = {"agree": "agree", "other-convention": "other_convention", "octave-conflict": "octave_conflict",
                "pc-conflict": "pitch_class_conflict", "no-octave": "pitch_class_agrees",
                "ki64-measured-low": "measurement_octave_error", "ki64-ambiguous": "octave_undetermined",
                "ki64-measured-high": "measurement_octave_error", "c4-pref-agree": "agree", "c4-pref-other": "other_convention"}
    for name, m, o, pc, octv, c3 in table:
        got = P.compare_with_written(m, o, pc, octv, c3)["relation"]
        v, why = V.judge_equal(expected[name], got)
        rep.add(V.Record(f"NOTE-CMP-{name}", CFG["oct"] + " + compare_with_written",
                         f"measured {m}, octave check {o.verdict}, written pc {pc} octave {octv}, C3=60 {c3}", {},
                         "decision table (SV-R41 reading, KI-64)", expected[name], got, "relation", "exact", v, reason=why))
    # Characterisation (reported, never gating).
    chars = [
        ("sub-2nd-harm-+6dB", S.normalise(S.additive(41.2, 1.0, sr, [0.5, 1.0])), 28),
        ("sub-2nd-harm-+12dB", S.normalise(S.additive(41.2, 1.0, sr, [0.25, 1.0])), 28),
        ("sub-2nd-harm-+20dB", S.normalise(S.additive(41.2, 1.0, sr, [0.1, 1.0])), 28),
        ("power-chord-C3-G3", S.chord([48, 55], 1.0, sr), 48),
        ("octave-doubled-C3-C4", S.chord([48, 60], 1.0, sr), 48),
        ("harmonics-3-to-10-only", S.normalise(S.additive(110.0, 1.0, sr, [0, 0] + [1.0 / k for k in range(3, 11)])), 45),
        ("fm-bell-ratio-1.41", S.fm_tone(220.0, 1.0, sr, ratio=1.41, index=3.0), None),
        ("sine-30Hz", S.tone(30.0, 1.0, sr, "sine"), round(S.hz_to_midi(30.0))),
        ("sine-33Hz", S.tone(32.7, 1.0, sr, "sine"), 24),
        ("reese-36.7Hz", S.reese(36.71, 1.0, sr), 26),
        ("vibrato-50c", S.vibrato(220.0, 1.0, sr, depth_cents=50.0), 57),
        ("808-slow-glide-tau-150ms", S.glide(200.0, S.midi_to_hz(33), 1.5, sr, tau=0.15), 33),
        ("minor-triad", S.chord([57, 60, 64], 1.0, sr), None),
        ("dominant-7th", S.chord([55, 59, 62, 65], 1.0, sr), None),
    ]
    noise_rng = np.random.default_rng(99)
    for snr in (20, 10, 0):
        x = S.tone(110.0, 1.0, sr, "saw")
        n = noise_rng.standard_normal(len(x))
        n *= math.sqrt(np.mean(x ** 2) / np.mean(n ** 2)) * 10 ** (-snr / 20)
        chars.append((f"saw-110-noise-snr{snr}dB", x + n, 45))
    for name, x, midi in chars:
        r = P.root_note(x, sr, version=CFG["root"])
        if midi is None:
            v = "PASS" if r.root_midi is None else "FAIL"
            exp = "no root"
        else:
            v = "PASS" if r.root_midi == midi else "FAIL"
            exp = midi
        rep.add(V.Record(f"ROOT-CHAR-{name}", CFG["root"], name, {"sr": sr}, GEN, exp,
                         f"{r.root_midi} (gate {r.gate}, octave {r.octave.verdict if r.octave else None}, "
                         f"poly {r.poly.verdict if r.poly else None}, corrected {r.octave_corrected})",
                         "MIDI", "reported only", v, role="characterisation"))
    rep.summaries["pitch"] = {"sweep_roots_correct": f"{ok_roots}/{n_roots}", "worst_cents_error_sweep": round(worst_cents, 2),
                              "octave_check": {k: f"{a}/{b}" for k, (a, b) in counts.items()},
                              "seconds": round(time.time() - t0, 1)}


# ---- classifier baseline -------------------------------------------------------------------------------

def validate_classifier(rep: V.Report, quick: bool):
    t0 = time.time()
    fam, mem = (3, 2) if quick else (6, 6)
    X, y, g = CL.dataset(families=fam, members=mem)
    r = CL.evaluate(X, y, g, folds=3)
    m = CL.METHOD_VERSION
    stim = f"{len(CL.CLASSES)} generated classes x {fam} synthesis families x {mem} members, 22.05 kHz"
    v, why = V.judge_equal(True, bool(np.all(np.isfinite(X))))
    rep.add(V.Record("CLASS-FEATURES-FINITE", m, stim, {"features": CL.FEATURES_VERSION}, "-", True, bool(np.all(np.isfinite(X))),
                     "bool", "exact", v, reason=why))
    v, why = V.judge_equal(True, r.leakage_free)
    rep.add(V.Record("CLASS-SPLIT-NO-LEAKAGE", m, stim, {"folds": 3, "grouping": "synthesis family"},
                     "group membership of each split", True, r.leakage_free, "bool", "exact", v, reason=why))
    v, why = V.judge_equal(True, r.probabilities_valid)
    rep.add(V.Record("CLASS-PROBABILITIES-VALID", m, stim, {}, "probability axioms", True, r.probabilities_valid,
                     "bool", "finite, rows sum to 1", v, reason=why))
    char = [("CLASS-ACCURACY", "top-1 accuracy (held-out families)", r.accuracy),
            ("CLASS-MACRO-F1", "macro F1 (held-out families)", r.macro_f1),
            ("CLASS-ECE-RAW", "expected calibration error, raw softmax", r.ece_raw),
            ("CLASS-ECE-TEMPERATURE", "expected calibration error after temperature scaling", r.ece_temperature),
            ("CLASS-ABSTENTION", f"abstention rate at calibrated confidence < {r.abstain_threshold}", r.abstention_rate),
            ("CLASS-ACCURACY-ANSWERED", "accuracy of the answered items", r.accuracy_when_answered)]
    for tid, what, val in char:
        rep.add(V.Record(tid, m, stim, {"model": "standardised multinomial logistic regression"}, GEN + " (class labels)",
                         "reported only", round(float(val), 4), "ratio", "none", "PASS", role="characterisation", reason=what))
    worst = min(r.per_class.items(), key=lambda kv: kv[1][2])
    rep.add(V.Record("CLASS-WORST-F1", m, stim, {}, GEN + " (class labels)", "reported only",
                     f"{worst[0]}: F1 {worst[1][2]:.3f}", "F1", "none", "PASS", role="characterisation",
                     reason="confusion matrix in validation.json summaries"))
    rep.summaries["classifier"] = {"accuracy": round(r.accuracy, 4), "macro_f1": round(r.macro_f1, 4),
                                   "ece_raw": round(r.ece_raw, 4), "ece_temperature": round(r.ece_temperature, 4),
                                   "temperatures": [round(t, 3) for t in r.temperatures],
                                   "per_class_f1": {c: round(v[2], 3) for c, v in r.per_class.items()},
                                   "confusion": r.confusion, "seconds": round(time.time() - t0, 1)}


# ---- fresh matrix (second increment): new seeds, timbres, chord lengths and targeted finding cases ------

def _rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role="self-check", reason=""):
    rep.add(V.Record(tid, method, stim, settings, GEN, expected, measured, unit, tol, verdict, role=role, reason=reason))


def validate_key_fresh(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = range(0, 12, 5) if quick else range(12)
    correct = total = 0
    for sr, timbre, n_harm, cs, base in ((44100, "square", 20, 0.5, 5000), (48000, "saw", 24, 0.8, 5100),
                                         (44100, "triangle", 12, 0.65, 5200)):
        for mode in ("major", "minor"):
            for t in tonics:
                seed = base + t + (12 if mode == "minor" else 0)
                x = S.progression_varied(t, mode, sr, seed, chord_seconds=cs, timbre=timbre, n_harm=n_harm)
                r = K.detect_key(x, sr, version=CFG["key"])
                v, why = V.judge_equal(keyname(t, mode), r.name) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                _rec(rep, f"KEYF-PROG-{NAMES[t]}-{mode}-{timbre}-{sr}", r.method,
                     f"I-IV-V-I, {timbre} {n_harm} harmonics, {cs} s chords, seeded voice levels and detune (seed {seed})",
                     {"sr": sr}, keyname(t, mode), r.name, "key", "exact", v, reason=why)
                total += 1
                correct += v == "PASS"
    for mode in ("major", "minor"):
        for t in tonics:
            r = K.detect_key(S.scale_melody(t, mode, 48000, note_seconds=0.22, timbre="square"), 48000, version=CFG["key"])
            v, why = V.judge_equal(keyname(t, mode), r.name) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
            _rec(rep, f"KEYF-SCALE-{NAMES[t]}-{mode}", r.method, "square scale over a saw drone, 0.22 s notes",
                 {"sr": 48000}, keyname(t, mode), r.name, "key", "exact", v, reason=why)
            total += 1
            correct += v == "PASS"
    sr = 44100
    negatives = {
        "noise-5301": S.white_noise(4.0, sr, 5301), "noise-5302": S.white_noise(6.0, sr, 5302),
        "drums-break-168": S.drum_loop(168, 4, sr, "break", seed=5311),
        "drums-two_step-132-swing": S.drum_loop(132, 2, sr, "two_step", swing=0.15, seed=5312),
        "drums-four_floor-120": S.drum_loop(120, 2, sr, "four_floor", seed=5313),
        "drums-half_time-150": S.drum_loop(150, 2, sr, "half_time", seed=5314),
        "triad-D-major-square": S.chord([62, 66, 69], 3.0, sr, timbre="square"),
        "triad-G#-minor-saw": S.chord([56, 59, 63], 3.0, sr), "triad-B-major-triangle": S.chord([59, 63, 66], 3.0, sr, timbre="triangle"),
        "note-C2-saw": S.tone(S.midi_to_hz(36), 3.0, sr), "note-E4-square": S.tone(S.midi_to_hz(64), 3.0, sr, "square"),
        "reese-F1": S.reese(S.midi_to_hz(29), 3.0, sr), "power-chord-A2-E3": S.dyad(45, 7, 3.0, sr),
        "silence": np.zeros(3 * sr),
    }
    for name, x in negatives.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        v, why = ("PASS", f"gate {r.gate}") if r.gate != "ok" else ("FAIL", f"reported {r.name}")
        _rec(rep, f"KEYF-GATE-{name}", r.method, f"{name}: no key", {"sr": sr}, "no key", r.name or r.gate, "gate",
             "any gate except ok", v, reason=why)
    rep.summaries["key"] = {"progressions_scales_correct": f"{correct}/{total}", "seconds": round(time.time() - t0, 1)}


def validate_tempo_fresh(rep: V.Report, quick: bool):
    t0 = time.time()
    bpms = (118, 172) if quick else (92, 118, 132, 146, 158, 168, 172)
    seed = 6000
    snapped = n_loops = 0
    worst = 0.0
    for sr in (44100, 48000):
        for bpm in bpms:
            for pat in ("four_floor", "two_step", "break", "half_time"):
                for bars in (2, 4):
                    seed += 1
                    r = T.estimate_tempo(S.drum_loop(bpm, bars, sr, pat, seed=seed), sr, version=CFG["tempo"])
                    v, why = V.judge_numeric(bpm, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                    if v == "PASS" and not r.snapped:
                        v, why = "FAIL", "within 0.01 BPM but not snapped"
                    n_loops += 1
                    snapped += bool(r.snapped)
                    if r.bpm is not None:
                        worst = max(worst, abs(r.bpm - bpm))
                    _rec(rep, f"TEMPOF-LOOP-{bpm}-{pat}-{bars}bar-{sr}", r.method, f"trimmed {bars}-bar {pat}, seed {seed}",
                         {"sr": sr}, bpm, r.bpm, "BPM", "+/- 0.01 and snapped", v, reason=why)
    seed = 6500
    swing_ok = swing_n = 0
    for bpm in ((165, 174) if quick else (140, 165, 174)):
        for pat in ("break", "two_step"):
            for swing in ((0.1, 0.2) if quick else (0.05, 0.1, 0.15, 0.2)):
                for jit in ((3.0,) if quick else (2.0, 4.0)):
                    seed += 1
                    x = S.drum_loop(bpm, 4, 44100, pat, swing=swing, humanise_ms=jit, seed=seed)
                    r = T.estimate_tempo(x, 44100, version=CFG["tempo"])
                    ok = T.accuracy1(bpm, r.bpm)
                    swing_ok += ok
                    swing_n += 1
                    _rec(rep, f"TEMPOF-SWING-{bpm}-{pat}-{swing:g}-{jit:g}ms", r.method,
                         f"4-bar {pat}, swing {swing:g}, timing jitter sd {jit:g} ms, seed {seed}", {"sr": 44100}, bpm,
                         r.bpm, "BPM", "Accuracy 1 (4 %)", "PASS" if ok else "FAIL", reason=f"gate {r.gate}")
    rng = np.random.default_rng(6777)
    for i in range(6 if quick else 24):
        bpm = float(rng.choice([96, 112, 128, 142, 155, 167, 171, 175]))
        pat = str(rng.choice(["four_floor", "two_step", "break", "half_time"]))
        sr = int(rng.choice([44100, 48000]))
        x = S.drum_loop(bpm, 8, sr, pat, seed=6700 + i)
        a = int(rng.uniform(0.05, 2.0) * sr)
        L = int(rng.uniform(2.5, 7.5) * sr)
        r = T.estimate_tempo(x[a:a + L], sr, version=CFG["tempo"])
        ok = T.accuracy1(bpm, r.bpm)
        _rec(rep, f"TEMPOF-EXCERPT-{i:02d}", r.method, f"{pat} at {bpm:g} BPM, excerpt {a / sr:.2f}+{L / sr:.2f} s",
             {"sr": sr}, bpm, r.bpm, "BPM", "Accuracy 1 (4 %)", "PASS" if ok else "FAIL", reason=f"gate {r.gate}")
        v2, w2 = V.judge_equal(False, r.snapped)
        _rec(rep, f"TEMPOF-EXCERPT-{i:02d}-NOSNAP", r.method, "the same excerpt is not a loop", {"sr": sr}, False,
             r.snapped, "snapped", "exact", v2, reason=w2)
    sr = 44100
    gates = {"noise-6801": S.white_noise(4.0, sr, 6801), "noise-6802": S.white_noise(7.0, sr, 6802),
             "kick": S.kick(sr, seed=6803), "silence": np.zeros(4 * sr),
             "short-loop-1.8s": S.drum_loop(160, 2, sr, seed=6804)[: int(1.8 * sr)]}
    for k, (tonic, mode, timbre) in enumerate(((0, "major", "saw"), (3, "minor", "square"), (8, "major", "triangle"), (10, "minor", "saw"))):
        gates[f"pad-{NAMES[tonic]}-{mode}-{timbre}"] = S.progression_varied(tonic, mode, sr, 6810 + k, chord_seconds=0.9, timbre=timbre)
    for name, x in gates.items():
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        # Pads change chords at a regular rate, so whether a pad loop should get a tempo is a policy question
        # (finding F-D8). The pad expectation ("no tempo") stays a gating self-check until the engineering
        # authority or the owner changes it: moving it to characterisation (as briefly done before the runs
        # at 8ff2648) would weaken a check, which the independent review forbids.
        _rec(rep, f"TEMPOF-GATE-{name}", r.method, f"{name}: no tempo", {"sr": sr}, "no tempo",
             r.bpm if r.gate == "ok" else r.gate, "gate", "any gate except ok", "PASS" if r.gate != "ok" else "FAIL",
             reason="expectation under review (F-D8)" if name.startswith("pad-") else "")
    rep.summaries["tempo"] = {"trimmed_loops_snapped": f"{snapped}/{n_loops}", "worst_abs_error_bpm_trimmed": round(worst, 5),
                              "swing_accuracy1": f"{swing_ok}/{swing_n}", "seconds": round(time.time() - t0, 1)}


def _timbre_fresh(name, f, sec, sr):
    if name == "reese":
        return S.reese(f, sec, sr, detune_cents=15.0)
    if name == "fm":
        return S.fm_tone(f, sec, sr, ratio=1.0, index=3.0)
    if name == "dist":
        return S.distorted_saw(f, sec, sr, drive=6.0)
    if name == "missing":
        return S.normalise(S.additive(f, sec, sr, [0, 1, 0.8, 0.6, 0.5, 0.4, 0.3]) * S.adsr(int(round(sec * sr)), sr))
    if name == "sub2":
        return S.weak_fundamental_tone(f, sec, sr, -8.0)
    return S.tone(f, sec, sr, name)


def validate_pitch_fresh(rep: V.Report, quick: bool):
    t0 = time.time()
    rng = np.random.default_rng(7777)
    step = 9 if quick else 1
    ok_roots = n_roots = 0
    worst = 0.0
    for sr, timbres in ((44100, ("saw", "square", "triangle", "reese", "fm")), (48000, ("saw", "sine", "dist"))):
        for timbre in timbres:
            for midi in range(21, 91, step):
                off = float(rng.uniform(-35.0, 35.0))
                x = _timbre_fresh(timbre, S.midi_to_hz(midi + off / 100.0), 0.6, sr)
                r = P.root_note(x, sr, version=CFG["root"])
                v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                _rec(rep, f"ROOTF-SWEEP-{timbre}-{midi}-{sr}", r.method, f"{timbre} at MIDI {midi} {off:+.1f} cents, 0.6 s",
                     {"sr": sr}, midi, r.root_midi, "MIDI", "exact", v, reason=why)
                vc, wc = V.judge_numeric(off, r.cents, 5.0) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                _rec(rep, f"ROOTF-CENTS-{timbre}-{midi}-{sr}", r.method, "cents of the same stimulus", {"sr": sr},
                     round(off, 2), r.cents, "cents", "+/- 5", vc, reason=wc)
                n_roots += 1
                ok_roots += v == "PASS"
                if r.cents is not None and r.root_midi == midi:
                    worst = max(worst, abs(r.cents - off))
    sr = 44100
    # F-D4: weak fundamentals. A wrong octave is a failure; a flagged ambiguity (pitch class right) is not.
    for f in ((41.2, 55.0) if quick else (36.71, 41.2, 49.0, 55.0, 61.74)):
        midi = round(S.hz_to_midi(f))
        for db in ((-6, -20) if quick else (-6, -12, -16, -20, -24, -28)):
            for nh in ((1,) if quick else (1, 6)):
                r = P.root_note(S.weak_fundamental_tone(f, 1.0, sr, db, n_harm=nh), sr, version=CFG["root"])
                if r.gate == "ok":
                    v = "PASS" if r.root_midi == midi else "FAIL"
                elif r.gate == "octave_ambiguous":
                    v = "PASS" if r.pitch_class == midi % 12 else "FAIL"
                else:
                    v = "FAIL"
                _rec(rep, f"ROOTF-WEAKFUND-{f:g}-{db}dB-{nh}h", r.method, f"fundamental {f:g} Hz {db} dB under its 2nd harmonic, {nh} harmonics",
                     {"sr": sr}, f"{midi} or octave_ambiguous with pc {midi % 12}",
                     f"{r.root_midi} (gate {r.gate}, octave {r.octave.verdict if r.octave else None})", "MIDI",
                     "no wrong octave", v)
    # F-D5: fifth dyads are not single pitches; controls stay single pitches.
    for lower in ((40, 48) if quick else (36, 40, 43, 45, 48, 52)):
        for timbre in (("saw",) if quick else ("saw", "square", "sine")):
            r = P.root_note(S.dyad(lower, 7, 1.0, sr, timbre), sr, version=CFG["root"])
            v, why = V.judge_equal("not_single_pitch", r.gate)
            _rec(rep, f"ROOTF-DYAD5-{lower}-{timbre}", r.method, f"power chord MIDI {lower} + {lower + 7}, {timbre}", {"sr": sr},
                 "not_single_pitch", r.gate, "gate", "exact", v, reason=f"root {r.root_midi}")
    for f in ((110.0,) if quick else (82.41, 110.0, 146.83, 196.0)):
        midi = round(S.hz_to_midi(f))
        for top in ((6,) if quick else (6, 8, 10)):
            x = S.normalise(S.additive(f, 1.0, sr, [0.0] + [1.0 / k for k in range(2, top + 1)]))
            r = P.root_note(x, sr, version=CFG["root"])
            v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
            _rec(rep, f"ROOTF-MISSINGFUND-{f:g}-2to{top}", r.method, f"harmonics 2..{top} of {f:g} Hz (no fundamental)",
                 {"sr": sr}, midi, r.root_midi, "MIDI", "exact", v, reason=why)
    for lower in ((48,) if quick else (36, 45, 52)):
        r = P.root_note(S.dyad(lower, 12, 1.0, sr), sr, version=CFG["root"])
        v, why = V.judge_equal(lower, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        _rec(rep, f"ROOTF-OCTAVEDOUBLE-{lower}", r.method, f"MIDI {lower} + {lower + 12} (octave doubling)", {"sr": sr},
             lower, r.root_midi, "MIDI", "exact", v, reason=why)
    # Octave check with injected errors on fresh timbres and pitches; weak-fundamental band.
    counts = {}
    for timbre in ("saw", "square", "triangle", "reese", "fm", "dist", "missing", "sub2"):
        for midi in range(29, 84, 18 if quick else 6):
            f = S.midi_to_hz(midi + 0.03)
            x = _timbre_fresh(timbre, f, 0.5, sr)[int(0.05 * sr):]
            for tag, g, exp in (("true", f, "consistent"), ("x2", 2 * f, "suspect_high"), ("half", f / 2, "suspect_low")):
                r = P.octave_check(x, sr, g, version=CFG["oct"])
                v, why = V.judge_equal(exp, r.verdict)
                c = counts.setdefault(exp, [0, 0])
                c[0] += v == "PASS"
                c[1] += 1
                _rec(rep, f"OCTF-INJ-{timbre}-{midi}-{tag}", r.method, f"{timbre} at MIDI {midi}.03; f0 given = {tag}",
                     {"sr": sr}, exp, r.verdict, "verdict", "exact", v, reason=f"sub {r.sub_ratio}, odd {r.odd_ratio}")
    for f in ((41.2,) if quick else (36.71, 49.0, 73.42)):
        for db in ((-20,) if quick else (-15, -20, -25)):
            x = S.weak_fundamental_tone(f, 0.8, sr, db)[int(0.05 * sr):]
            r = P.octave_check(x, sr, 2 * f, version=CFG["oct"])
            v, why = V.judge_equal("weak_fundamental", r.verdict)
            _rec(rep, f"OCTF-WEAK-{f:g}-{db}dB", r.method, f"tracker f0 = 2 x {f:g} Hz; fundamental {db} dB under",
                 {"sr": sr}, "weak_fundamental", r.verdict, "verdict", "exact", v, reason=why)
    rep.summaries["pitch"] = {"sweep_roots_correct": f"{ok_roots}/{n_roots}", "worst_cents_error_sweep": round(worst, 2),
                              "octave_check": {k: f"{a}/{b}" for k, (a, b) in counts.items()}, "seconds": round(time.time() - t0, 1)}


# ---- jungle / drum and bass matrix (second increment; independent review 01) ---------------------------
# Self-checks follow the conservative rule used throughout: a refusal (a gate) is never a wrong answer, a
# wrong answer is a FAIL. "no wrong X" checks pass when X is right or no X is reported.

def validate_tempo_dnb(rep: V.Report, quick: bool):
    t0 = time.time()
    seed = 8000
    bpms = (165, 174) if quick else (160, 165, 170, 172, 174, 175)
    loops_ok = loops = 0
    for sr in ((44100,) if quick else (44100, 48000)):
        for bpm in bpms:
            for pat in (("jungle_a", "rolled") if quick else ("jungle_a", "jungle_b", "rolled", "halftime")):
                for bars in ((2,) if quick else (2, 4)):
                    seed += 1
                    r = T.estimate_tempo(S.jungle_break(bpm, bars, sr, pat, seed=seed), sr, version=CFG["tempo"])
                    v, why = V.judge_numeric(bpm, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
                    if v == "PASS" and not r.snapped:
                        v, why = "FAIL", "within 0.01 BPM but not snapped"
                    loops += 1
                    loops_ok += v == "PASS"
                    _rec(rep, f"TEMPOD-BREAK-{bpm}-{pat}-{bars}bar-{sr}", r.method, f"trimmed {bars}-bar {pat} break, seed {seed}",
                         {"sr": sr}, bpm, r.bpm, "BPM", "+/- 0.01 and snapped", v, reason=why)
    for i in range(3 if quick else 10):
        seed += 1
        bpm = (160, 168, 172, 174, 175)[i % 5]
        r = T.estimate_tempo(S.jungle_break(bpm, 4, 44100, ("jungle_a", "jungle_b")[i % 2], seed=seed, chop=True), 44100, version=CFG["tempo"])
        v, why = V.judge_numeric(bpm, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        _rec(rep, f"TEMPOD-CHOPPED-{i:02d}", r.method, f"4-bar chopped break at {bpm} BPM, seed {seed}", {"sr": 44100}, bpm, r.bpm,
             "BPM", "+/- 0.01 (a chopped loop is still a trimmed loop)", v, reason=why)
    for i, (bpm, ratio) in enumerate(((135, 1.25), (136, 1.25), (140, 1.2), (150, 1.15), (160, 1.1), (166, 1.05))[: 2 if quick else 6]):
        seed += 1
        y = S.rate_change(S.jungle_break(bpm, 2, 44100, "jungle_b", seed=seed), ratio)
        truth = 60.0 * 8 * 44100 / len(y)
        r = T.estimate_tempo(y, 44100, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        _rec(rep, f"TEMPOD-PITCHED-{bpm}x{ratio:g}", r.method, f"2-bar break at {bpm} BPM played {ratio:g}x faster (tempo and pitch)",
             {"sr": 44100}, round(truth, 4), r.bpm, "BPM", "+/- 0.01 (truth = 60 x 8 beats / new length)", v, reason=why)
    for i in range(4 if quick else 16):
        seed += 1
        bpm = (162, 170, 172, 174)[i % 4]
        pat = ("jungle_a", "jungle_b", "rolled", "halftime")[(i // 4) % 4]
        x = S.jungle_break(bpm, 8, 44100, pat, seed=seed, swing=0.08 * (i % 3), humanise_ms=2.0 + i % 3)
        a, L = int((0.11 + 0.07 * i) * 44100), int((3.0 + 0.25 * i) * 44100)
        r = T.estimate_tempo(x[a:a + L], 44100, version=CFG["tempo"])
        _rec(rep, f"TEMPOD-EXCERPT-{i:02d}", r.method, f"{pat} at {bpm} BPM, swing {0.08 * (i % 3):g}, jitter, excerpt {L / 44100:.2f} s",
             {"sr": 44100}, bpm, r.bpm, "BPM", "Accuracy 1 (4 %)", "PASS" if T.accuracy1(bpm, r.bpm) else "FAIL", reason=f"gate {r.gate}")
    # Half-time / double-time ambiguity: the metrical level is a policy (88-176 BPM); Accuracy 2 must hold and both
    # levels must be among the candidates.
    for bpm, pat in ((86, "jungle_a"), (87, "halftime"), (85, "jungle_b"), (172, "halftime"), (174, "halftime"), (140, "halftime"))[: 3 if quick else 6]:
        seed += 1
        r = T.estimate_tempo(S.jungle_break(bpm, 4, 44100, pat, seed=seed), 44100, version=CFG["tempo"])
        ok2 = T.accuracy2(bpm, r.bpm)
        _rec(rep, f"TEMPOD-LEVEL-{bpm}-{pat}", r.method, f"{pat} written at {bpm} BPM", {"sr": 44100, "preferred": "88-176"}, bpm,
             r.bpm, "BPM", "Accuracy 2", "PASS" if ok2 else "FAIL", reason=f"gate {r.gate}")
        cands = [b for b, _ in r.candidates] if r.candidates else []
        has = any(abs(b - bpm) <= 0.04 * bpm for b in cands)
        _rec(rep, f"TEMPOD-LEVEL-{bpm}-{pat}-CANDIDATES", r.method, "the written level is kept among the candidates",
             {"sr": 44100}, bpm, cands, "BPM", "within 4 %", "PASS" if has else "FAIL", role="characterisation",
             reason=f"reported {r.bpm} (Accuracy 1: {T.accuracy1(bpm, r.bpm)})")
    rep.summaries["tempo"] = {"breaks_exact": f"{loops_ok}/{loops}", "seconds": round(time.time() - t0, 1)}


def validate_key_dnb(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (0, 9) if quick else range(12)
    correct = wrong = total = 0
    mirex = []
    # Natural-minor (Aeolian) progressions, no leading tone: i - VI - III - VII, and i - iv - v.
    for t in tonics:
        for name, chords in (("i-VI-III-VII", [(t, "min"), ((t + 8) % 12, "maj"), ((t + 3) % 12, "maj"), ((t + 10) % 12, "maj")]),
                             ("i-iv-v", [(t, "min"), ((t + 5) % 12, "min"), ((t + 7) % 12, "min"), (t, "min")])):
            x = S.progression_chords(chords, 44100, 8500 + t, timbre="saw")
            r = K.detect_key(x, 44100, version=CFG["key"])
            right = r.gate == "ok" and (r.tonic, r.mode) == (t, "minor")
            v = "PASS" if (right or r.gate != "ok") else "FAIL"
            total += 1
            correct += right
            wrong += v == "FAIL"
            mirex.append(K.mirex_score(t, "minor", r.tonic, r.mode))
            _rec(rep, f"KEYD-AEOLIAN-{NAMES[t]}-{name}", r.method, f"{NAMES[t]} minor, {name} (no leading tone), saw pads with bass",
                 {"sr": 44100}, keyname(t, "minor"), r.name or f"gate {r.gate}", "key", "no wrong key (right, or refused)", v,
                 reason=f"top {r.candidates[:2]}")
    sr = 44100
    negatives = {f"break-{p}": S.jungle_break(172, 2, sr, p, seed=8600 + i) for i, p in enumerate(("jungle_a", "jungle_b", "rolled", "halftime"))}
    negatives["stab-min7"] = S.chord(S.chord_voicing(57, "min7"), 3.0, sr)
    negatives["808-G1"] = S.glide(150.0, S.midi_to_hz(31), 3.0, sr)
    negatives["reese-F1"] = S.reese(S.midi_to_hz(29), 3.0, sr, detune_cents=20, n_saws=5)
    for name, x in negatives.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        _rec(rep, f"KEYD-GATE-{name}", r.method, f"{name}: no key", {"sr": sr}, "no key", r.name or r.gate, "gate",
             "any gate except ok", "PASS" if r.gate != "ok" else "FAIL")
    rep.summaries["key"] = {"aeolian_correct": f"{correct}/{total}", "aeolian_wrong_key": wrong,
                            "mirex_mean": round(float(np.mean(mirex)), 4), "seconds": round(time.time() - t0, 1)}


def validate_pitch_dnb(rep: V.Report, quick: bool):
    t0 = time.time()
    sr = 44100
    counts = {}

    def root_case(tid, stim, x, midi, cents=None):
        r = P.root_note(x, sr, version=CFG["root"])
        v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        g = tid.split("-")[1]
        c = counts.setdefault(g, [0, 0])
        c[0] += v == "PASS"
        c[1] += 1
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi, "MIDI", "exact", v, reason=why)
        if cents is not None and r.gate == "ok":
            _rec(rep, tid + "-CENTS", r.method, "cents of the same stimulus", {"sr": sr}, round(cents, 2), r.cents, "cents", "+/- 10",
                 "PASS" if r.cents is not None and abs(r.cents - cents) <= 10 else "FAIL", role="characterisation")
        return r

    def no_wrong(tid, stim, x, allowed_midis):
        r = P.root_note(x, sr, version=CFG["root"])
        v = "PASS" if (r.gate != "ok" or r.root_midi in allowed_midis) else "FAIL"
        g = tid.split("-")[1]
        c = counts.setdefault(g, [0, 0])
        c[0] += v == "PASS"
        c[1] += 1
        _rec(rep, tid, r.method, stim, {"sr": sr}, f"no root or one of {sorted(allowed_midis)}", f"{r.root_midi} (gate {r.gate})",
             "MIDI", "no wrong root", v)

    notes = (28, 33) if quick else (24, 26, 28, 29, 31, 33, 36)
    for m in notes:                                       # sub-bass sines
        root_case(f"ROOTD-SUB-{m}", f"sub sine MIDI {m}, 1.5 s", S.tone(S.midi_to_hz(m), 1.5, sr, "sine"), m)
    for m in notes:                                       # 808s: start 1 or 2 octaves up, three glide speeds, clean or saturated
        for up in ((24,) if quick else (12, 24)):
            for tau in ((0.05,) if quick else (0.02, 0.08, 0.2)):
                for sat in ((None,) if quick else (None, 3.0)):
                    x = S.glide(S.midi_to_hz(m + up), S.midi_to_hz(m), 1.5, sr, tau=tau)
                    if sat:
                        x = S.saturate(x, "tanh", sat)
                    root_case(f"ROOTD-808-{m}-up{up}-tau{tau:g}-{'sat' if sat else 'clean'}", f"808 to MIDI {m} from +{up}, tau {tau} s" + (", tanh 3" if sat else ""), x, m)
        if not quick:
            root_case(f"ROOTD-808-{m}-linear", f"808 linear glide to MIDI {m}", S.glide_linear(S.midi_to_hz(m + 12), S.midi_to_hz(m), 1.5, sr, 0.12), m)
    for m in notes:                                       # Reese basses
        for n_saws in ((2, 7) if quick else (2, 3, 5, 7)):
            for det in ((15,) if quick else (5, 15, 30)):
                x = S.reese(S.midi_to_hz(m), 1.0, sr, detune_cents=det, n_saws=n_saws)
                root_case(f"ROOTD-REESE-{m}-{n_saws}saws-{det}c", f"Reese MIDI {m}, {n_saws} saws +/-{det} cents", x, m)
                if not quick and det == 15:
                    root_case(f"ROOTD-REESE-{m}-{n_saws}saws-{det}c-lp400", "the same, low-passed at 400 Hz", S.lowpass(x, sr, 400.0), m)
    for m in ((33, 40) if quick else (28, 33, 40, 45)):  # asymmetric detuned pairs: centre = f0 * 2^(d/2400)
        for d in ((20,) if quick else (10, 20, 30)):
            centre = m + d / 200.0
            root_case(f"ROOTD-DETUNE-{m}-{d}c", f"saw at MIDI {m} and +{d} cents", S.detuned_pair(S.midi_to_hz(m), d, 1.0, sr), round(centre), 100 * (centre - round(centre)))
    for m in ((33,) if quick else (28, 33, 40)):          # FM bass, integer ratios: fundamental = carrier
        for ratio in (1.0, 2.0, 3.0):
            for idx in ((3.0,) if quick else (1.0, 3.0, 6.0)):
                for dec in ((None,) if quick else (None, 0.1)):
                    root_case(f"ROOTD-FM-{m}-r{ratio:g}-i{idx:g}-{'dec' if dec else 'static'}", f"FM MIDI {m}, ratio {ratio:g}, index {idx:g}" + (", index decaying 0.1 s" if dec else ""),
                              S.fm_bass(S.midi_to_hz(m), 1.0, sr, ratio, idx, dec), m)
    for m in ((33,) if quick else (28, 33, 40)):          # distorted and saturated
        for kind, amt in (("tanh", 3), ("tanh", 20), ("hardclip", 0.3), ("foldback", 0.5), ("bitcrush", 6), ("bitcrush", 4))[: 2 if quick else 6]:
            root_case(f"ROOTD-DIST-{m}-{kind}{amt:g}", f"saw MIDI {m}, {kind} {amt:g}", S.saturate(S.tone(S.midi_to_hz(m), 1.0, sr), kind, amt), m)
    for m in ((40,) if quick else (33, 40, 52)):          # pitch instability in attack and decay
        for up, tau in ((7, 0.04),) if quick else ((3, 0.02), (7, 0.04), (12, 0.06)):
            for drift in ((-40,) if quick else (0, -20, -40)):
                root_case(f"ROOTD-UNSTABLE-{m}-up{up}-tau{tau:g}-drift{drift}", f"saw MIDI {m}, attack +{up} st (tau {tau}), decay drift {drift} c",
                          S.unstable_tone(S.midi_to_hz(m), 1.0, sr, up, tau, drift), m)
    for dur in ((0.06, 0.2) if quick else (0.03, 0.06, 0.1, 0.2, 0.4)):   # short drum hits: never a wrong root
        no_wrong(f"ROOTD-KICK-{int(dur * 1000)}ms", f"kick 170 -> 52 Hz, {dur} s", S.kick(sr, f_start=170, f_end=52.0, decay=0.15, seconds=dur), {round(S.hz_to_midi(52.0))})
        no_wrong(f"ROOTD-SNARE-{int(dur * 1000)}ms", f"snare with a 196 Hz tone, {dur} s", S.snare(sr, tone_hz=196.0, seconds=max(dur, 0.03)), {55})
        no_wrong(f"ROOTD-HAT-{int(dur * 1000)}ms", f"hat, {dur} s", S.hat(sr, seconds=dur), set())
        no_wrong(f"ROOTD-CLAP-{int(dur * 1000)}ms", f"clap, {dur} s", S.clap(sr, seconds=max(dur, 0.04)), set())
    for root in ((57,) if quick else (45, 50, 57, 62)):   # polyphonic material: no single root
        for kind in (("min", "min7") if quick else tuple(S.CHORD_TYPES)):
            for inv in ((0,) if quick else (0, 1)):
                for timbre, secs in (("saw", 1.0),) if quick else (("saw", 1.0), ("square", 0.25)):
                    no_wrong(f"ROOTD-POLY-{root}-{kind}-inv{inv}-{timbre}", f"{kind} chord on MIDI {root}, inversion {inv}, {timbre}, {secs} s",
                             S.chord(S.chord_voicing(root, kind, inv), secs, sr, timbre), set())
        for timbre in (("saw",) if quick else ("saw", "square")):
            no_wrong(f"ROOTD-POWER-{root}-{timbre}", f"power chord MIDI {root} + {root + 7}, {timbre}", S.dyad(root, 7, 1.0, sr, timbre), set())
        root_case(f"ROOTD-OCTAVES-{root}", f"MIDI {root} + {root + 12}", S.dyad(root, 12, 1.0, sr), root)
    # Octave check on drum-and-bass timbres with injected octave errors.
    for timbre, make in (("reese", lambda f: S.reese(f, 0.6, sr, detune_cents=20, n_saws=5)), ("fm2", lambda f: S.fm_bass(f, 0.6, sr, 2.0, 3.0)),
                         ("dist", lambda f: S.saturate(S.tone(f, 0.6, sr), "tanh", 8)), ("808tail", lambda f: S.glide(f * 4, f, 1.2, sr, 0.03)[int(0.5 * sr):])):
        for m in ((33,) if quick else (28, 33, 40, 45)):
            f = S.midi_to_hz(m)
            x = make(f)
            for tag, g, exp in (("true", f, "consistent"), ("x2", 2 * f, "suspect_high"), ("half", f / 2, "suspect_low")):
                r = P.octave_check(x, sr, g, version=CFG["oct"])
                v, why = V.judge_equal(exp, r.verdict)
                c = counts.setdefault("OCT", [0, 0])
                c[0] += v == "PASS"
                c[1] += 1
                _rec(rep, f"OCTD-{timbre}-{m}-{tag}", r.method, f"{timbre} at MIDI {m}; f0 given = {tag}", {"sr": sr}, exp, r.verdict,
                     "verdict", "exact", v, reason=why)
    # Characterisation: physically ambiguous by design.
    for name, x, note in (("fm-ratio-0.5", S.fm_bass(55.0, 1.0, sr, 0.5, 3.0), "carrier 55 Hz, physical fundamental 27.5 Hz"),
                          ("downsample-x4", S.saturate(S.tone(55.0, 1.0, sr), "downsample", 4), "sample-and-hold aliasing (inharmonic images)"),
                          ("fm-bell-1.41", S.fm_bass(110.0, 1.0, sr, 1.41, 4.0), "inharmonic"),
                          ("chord-stab-short", S.chord(S.chord_voicing(57, "min"), 0.12, sr), "120 ms stab")):
        r = P.root_note(x, sr, version=CFG["root"])
        _rec(rep, f"ROOTD-CHAR-{name}", r.method, name, {"sr": sr}, note, f"{r.root_midi} (gate {r.gate})", "MIDI", "reported only",
             "PASS", role="characterisation")
    rep.summaries["pitch"] = {k: f"{a}/{b}" for k, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


# ---- reproduction and before/after comparison -----------------------------------------------------------

# ---- fresh3 matrix (third increment): fresh material for the 0.3.0 findings F-D11, F-D12 and F-D15 ----------
#
# 0.3.0 was developed on the dnb matrix. This matrix uses none of its seeds, timbre-duration pairs, chord orders,
# pitches, saw counts, detunes or filter cutoffs, and it adds the cases the new rules must leave alone: major
# loops (also starting on IV), harmonic-minor loops, minor loops that start on VI (the opening-bass rule cannot
# help there), 808 drops and unstable attacks whose later run legitimately differs from the attack.

def _deg(t, chords):
    return [((t + i) % 12, q) for i, q in chords]


FRESH3_MINOR_FROM_I = {                    # natural minor, no leading tone, starting on i
    "i-VII-VI-VII": [(0, "min"), (10, "maj"), (8, "maj"), (10, "maj")],
    "i-iv-VI-VII": [(0, "min"), (5, "min"), (8, "maj"), (10, "maj")],
    "i-VI-III-VII": [(0, "min"), (8, "maj"), (3, "maj"), (10, "maj")],
}
FRESH3_MINOR_FROM_VI = {"VI-VII-i-i": [(8, "maj"), (10, "maj"), (0, "min"), (0, "min")]}
FRESH3_HARMONIC_MINOR = {"i-iv-V-i": [(0, "min"), (5, "min"), (7, "maj"), (0, "min")],
                         "III-iv-V-i": [(3, "maj"), (5, "min"), (7, "maj"), (0, "min")]}
FRESH3_MAJOR = {"I-V-vi-IV": [(0, "maj"), (7, "maj"), (9, "min"), (5, "maj")],
                "I-vi-IV-V": [(0, "maj"), (9, "min"), (5, "maj"), (7, "maj")],
                "IV-V-I-I": [(5, "maj"), (7, "maj"), (0, "maj"), (0, "maj")]}
FRESH3_MAJOR_FROM_VI = {"vi-IV-I-V": [(9, "min"), (5, "maj"), (0, "maj"), (7, "maj")]}


def validate_key_fresh3(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (2, 9) if quick else range(12)
    styles = (("square", 0.6, 48000, True), ("triangle", 1.0, 44100, True), ("saw", 0.7, 48000, False))
    if quick:
        styles = styles[:1]
    tally = {}

    def case(tid, stim, x, sr, truth_t, truth_m, group, role="self-check", accept_relative=False):
        r = K.detect_key(x, sr, version=CFG["key"])
        right = r.gate == "ok" and (r.tonic, r.mode) == (truth_t, truth_m)
        rel = ((truth_t + 9) % 12, "minor") if truth_m == "major" else ((truth_t + 3) % 12, "major")
        rel_ok = accept_relative and r.gate == "ok" and (r.tonic, r.mode) == rel
        v = "PASS" if (right or rel_ok or r.gate != "ok") else "FAIL"
        c = tally.setdefault(group, [0, 0, 0])
        c[0] += right
        c[1] += v == "FAIL"
        c[2] += 1
        expected = keyname(truth_t, truth_m) + (f" or {keyname(*rel)}" if accept_relative else "")
        _rec(rep, tid, r.method, stim, {"sr": sr}, expected, r.name or f"gate {r.gate}", "key",
             "no wrong key (right, or refused)" + ("; the relative key is also accepted" if accept_relative else ""), v, role=role,
             reason=f"opening bass {r.opening_bass}, tonic evidence {r.tonic_evidence}, top {r.candidates[:2]}")

    seed = 9300
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for groupname, table, mode, role, acc in (("MINOR-FROM-I", FRESH3_MINOR_FROM_I, "minor", "self-check", False),
                                                      ("MINOR-FROM-VI", FRESH3_MINOR_FROM_VI, "minor", "self-check", False),
                                                      ("HARMMINOR", FRESH3_HARMONIC_MINOR, "minor", "self-check", False),
                                                      ("MAJOR", FRESH3_MAJOR, "major", "self-check", False),
                                                      ("MAJOR-FROM-VI", FRESH3_MAJOR_FROM_VI, "major", "characterisation", True)):
                for name, chords in table.items():
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    case(f"KEY3-{groupname}-{NAMES[t]}-{name}-{timbre}", f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords"
                         + ("" if bass else ", no bass"), x, sr, t, mode, groupname, role, acc)

    # Single sustained notes and single chords: no key (F-D12). Gating: any gate except ok.
    sr = 44100
    singles = {}
    for m in ((31,) if quick else (26, 31, 35, 40)):
        for n_saws, det in (((4, 25),) if quick else ((3, 10), (4, 25), (6, 35), (8, 12))):
            singles[f"reese-{m}-{n_saws}saws-{det}c"] = S.reese(S.midi_to_hz(m), 3.0, sr, detune_cents=det, n_saws=n_saws)
    if not quick:
        singles["reese-33-6saws-18c-lp600"] = S.lowpass(S.reese(S.midi_to_hz(33), 3.0, sr, detune_cents=18, n_saws=6), sr, 600.0)
        singles["reese-38-4saws-30c-48k"] = S.reese(S.midi_to_hz(38), 3.0, 48000, detune_cents=30, n_saws=4)
        singles["detuned-pair-36-25c"] = S.detuned_pair(S.midi_to_hz(36), 25, 3.0, sr)
        singles["saw-43-vibrato"] = S.vibrato(S.midi_to_hz(43), 3.0, sr, depth_cents=40, rate_hz=4.5)
        singles["square-50"] = S.tone(S.midi_to_hz(50), 3.0, sr, "square", 30)
        singles["fm-34-r1-i2"] = S.fm_bass(S.midi_to_hz(34), 3.0, sr, 1.0, 2.0)
        singles["dist-30-tanh10"] = S.saturate(S.tone(S.midi_to_hz(30), 3.0, sr), "tanh", 10)
        singles["sub-808-27"] = S.glide(S.midi_to_hz(39), S.midi_to_hz(27), 3.0, sr, 0.04)
        for k, (root, kind) in enumerate(((52, "min"), (45, "maj"), (50, "min7"))):
            notes = S.chord_voicing(root, kind)
            x = sum(S.reese(S.midi_to_hz(n), 3.0, sr, detune_cents=15, n_saws=3) for n in notes)
            singles[f"detuned-chord-{root}-{kind}"] = S.normalise(x)
    for name, x in singles.items():
        rate = 48000 if name.endswith("48k") else sr
        r = K.detect_key(x, rate, version=CFG["key"])
        ok = r.gate != "ok"
        c = tally.setdefault("SINGLE", [0, 0, 0])
        c[0] += ok
        c[1] += not ok
        c[2] += 1
        _rec(rep, f"KEY3-SINGLE-{name}", r.method, f"{name}: one note or one chord, no key", {"sr": rate}, "no key",
             r.name or r.gate, "gate", "any gate except ok", "PASS" if ok else "FAIL",
             reason=f"single_series {r.single_series}, harmonic change {r.harmonic_change}")
    rep.summaries["key"] = {g: f"{c[0]} right, {c[1]} wrong of {c[2]}" for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def validate_pitch_fresh3(rep: V.Report, quick: bool):
    t0 = time.time()
    counts = {}

    def root_case(tid, stim, x, sr, midi, group):
        r = P.root_note(x, sr, version=CFG["root"])
        v, why = V.judge_equal(midi, r.root_midi) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        c = counts.setdefault(group, [0, 0])
        c[0] += v == "PASS"
        c[1] += 1
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi, "MIDI", "exact", v,
             reason=why if v != "PASS" else (f"harmonic locks skipped: {len(r.harmonic_locks)}" if r.harmonic_locks else ""))

    # Low-passed and plain wide Reese basses (F-D15): new pitches, saw counts, detunes and cutoffs.
    notes = (25, 30) if quick else (23, 25, 27, 30, 32, 34)
    k = 0
    for m in notes:
        for n_saws in ((6,) if quick else (4, 6, 8)):
            for det in ((20,) if quick else (12, 20, 25)):
                k += 1
                sr = 48000 if k % 2 else 44100
                sec = 1.2 if k % 3 == 0 else 0.8
                x = S.reese(S.midi_to_hz(m), sec, sr, detune_cents=det, n_saws=n_saws)
                for fc in ((300,) if quick else (300, 600)):
                    root_case(f"ROOT3-REESE-{m}-{n_saws}saws-{det}c-lp{fc}-{sr}", f"Reese MIDI {m}, {n_saws} saws +/-{det} cents, {sec} s, low-passed at {fc} Hz",
                              S.lowpass(x, sr, float(fc)), sr, m, "REESE-LP")
                if det == 20:
                    root_case(f"ROOT3-REESE-{m}-{n_saws}saws-{det}c-{sr}", f"Reese MIDI {m}, {n_saws} saws +/-{det} cents, {sec} s", x, sr, m, "REESE")
    # Long release tails on low notes (the F-D15 lock happened in a release).
    for m in ((28,) if quick else (24, 28, 33)):
        for timbre in (("saw",) if quick else ("saw", "square")):
            x = S.additive(S.midi_to_hz(m), 1.5, 44100, S.saw_amps(40) if timbre == "saw" else S.square_amps(40))
            x = S.lowpass(S.normalise(x * S.adsr(len(x), 44100, attack=0.005, decay=0.15, sustain=0.6, release=0.4)), 44100, 500.0)
            root_case(f"ROOT3-RELEASE-{m}-{timbre}", f"{timbre} MIDI {m}, 0.4 s release, low-passed at 500 Hz", x, 44100, m, "RELEASE")
    # Controls: later runs that legitimately differ from the attack must still give the held note.
    for m in ((30,) if quick else (25, 30, 35)):
        for up in ((12,) if quick else (12, 24)):
            for tau in ((0.03,) if quick else (0.03, 0.12)):
                root_case(f"ROOT3-808-{m}-up{up}-tau{tau:g}", f"808 to MIDI {m} from +{up}, tau {tau} s",
                          S.glide(S.midi_to_hz(m + up), S.midi_to_hz(m), 1.4, 44100, tau), 44100, m, "808")
    for m in ((45,) if quick else (38, 45)):
        for up, tau in (((12, 0.05),) if quick else ((5, 0.03), (12, 0.05))):
            root_case(f"ROOT3-UNSTABLE-{m}-up{up}-tau{tau:g}", f"saw MIDI {m}, attack +{up} st (tau {tau}), drift -30 c",
                      S.unstable_tone(S.midi_to_hz(m), 1.0, 44100, up, tau, -30.0), 44100, m, "UNSTABLE")
    # Characterisation: a note followed by its octave at the same level. Which is the root is undefined.
    if not quick:
        for m in (33, 40):
            a = S.tone(S.midi_to_hz(m), 0.6, 44100)
            b = S.tone(S.midi_to_hz(m + 12), 0.6, 44100)
            x = np.concatenate([a, b])
            r = P.root_note(x, 44100, version=CFG["root"])
            _rec(rep, f"ROOT3-CHAR-two-notes-{m}-then-{m + 12}", r.method, f"saw MIDI {m} for 0.6 s, then MIDI {m + 12} for 0.6 s",
                 {"sr": 44100}, f"{m} or {m + 12} (undefined)", r.root_midi, "MIDI", "reported only",
                 "PASS" if r.root_midi in (m, m + 12) or r.gate != "ok" else "FAIL", role="characterisation",
                 reason=f"gate {r.gate}, harmonic locks {r.harmonic_locks}")
    rep.summaries["pitch"] = {g: f"{a}/{b}" for g, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh4 matrix (fourth increment): tempo material never used to develop a method -------------------------
#
# Committed before any tempo/0.3.0 work (findings F-D7, F-D14, F-D16, F-D17). New 2-bar patterns
# (signals.FRESH4_PATTERNS) and a different drum kit (signals.FRESH4_KIT), seeds from 12000, tempi and excerpt
# lengths not used by the earlier matrices, and the counter-cases a new rule must leave alone. Expected values
# follow the existing range policy: a tempo is reported in the preferred octave [88, 176) BPM, so the expected
# value of a loop outside it is folded into it (an owner decision, ARCHITECTURE.md section 11).

def _fold(bpm, lo=88.0):
    while bpm >= 2 * lo:
        bpm /= 2.0
    while bpm < lo:
        bpm *= 2.0
    return bpm


def validate_tempo_fresh4(rep: V.Report, quick: bool):
    t0 = time.time()
    kit = S.FRESH4_KIT
    seed = 12000
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def loop_case(tid, stim, x, sr, truth, group, need_snap=True):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if need_snap and v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, round(truth, 4), r.bpm, "BPM",
             "+/- 0.01" + (" and snapped" if need_snap else ""), v, reason=why)

    # F-D14: 2-bar half-time breaks with off-beat kicks (trimmed loops), and the same at 4 bars (counter-cases).
    tempi = (163, 173) if quick else (158, 163, 167, 169, 171, 173, 175)
    pats = ("ht_off_a", "ht_tresillo") if quick else ("ht_off_a", "ht_off_b", "ht_off_c", "ht_tresillo")
    k = 0
    for pat in pats:
        for bpm in tempi:
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            loop_case(f"TEMPO4-HT2-{pat}-{bpm}-{sr}", f"2-bar half-time {pat} at {bpm} BPM, fresh kit, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kit), sr, bpm, "HT2")
    for pat in pats:
        for bpm in ((169,) if quick else (161, 169, 174)):
            seed += 1
            loop_case(f"TEMPO4-HT4-{pat}-{bpm}", f"4-bar half-time {pat} at {bpm} BPM (counter-case), seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kit), 44100, bpm, "HT4")
    # Counter-cases: straight 2- and 4-bar loops that must keep their exact tempo.
    straight = (("steppa", 171), ("break_c", 166)) if quick else \
        (("steppa", 171), ("steppa", 164), ("break_c", 166), ("break_c", 174), ("jungle_a", 159), ("rolled", 168))
    for pat, bpm in straight:
        for bars in ((2,) if quick else (2, 4)):
            seed += 1
            loop_case(f"TEMPO4-LOOP-{pat}-{bpm}-{bars}bar", f"{bars}-bar {pat} at {bpm} BPM (counter-case), seed {seed}",
                      S.jungle_break(bpm, bars, 44100, pat, seed=seed, kit=kit if pat in S.FRESH4_PATTERNS else None), 44100, bpm, "LOOP")
    for pat, bpm in ((("four_floor", 124),) if quick else (("four_floor", 124), ("two_step", 138), ("break", 106), ("half_time", 146))):
        for bars in ((2,) if quick else (2, 4)):
            seed += 1
            loop_case(f"TEMPO4-LOOP-{pat}-{bpm}-{bars}bar", f"{bars}-bar {pat} drum loop at {bpm} BPM (counter-case), seed {seed}",
                      S.drum_loop(bpm, bars, 44100, pat, seed=seed), 44100, bpm, "LOOP")

    # F-D7: short excerpts that are not loops (2.2 to 3.4 s), and longer excerpts as counter-cases. Accuracy 1.
    def excerpt(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if T.accuracy1(truth, r.bpm) else "FAIL"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "Accuracy 1 (4 %)", v,
             reason=f"gate {r.gate}, Accuracy 2 {T.accuracy2(truth, r.bpm)}")

    rng = np.random.default_rng(12345)
    short = 4 if quick else 24
    for i in range(short):
        seed += 1
        if i % 2:
            pat, bpm = ("four_floor", "two_step", "break", "half_time")[(i // 2) % 4], (92, 96, 99, 104, 112, 118, 126, 134)[(i // 2) % 8]
            x = S.drum_loop(bpm, 8, 44100, pat, swing=0.06 * (i % 3), seed=seed, humanise_ms=2.0)
        else:
            pat, bpm = ("ht_off_b", "break_c", "steppa", "ht_off_c")[(i // 2) % 4], (162, 167, 171, 173)[(i // 2) % 4]
            x = S.jungle_break(bpm, 8, 44100, pat, seed=seed, swing=0.05 * (i % 3), humanise_ms=2.5, kit=kit)
        L = int(rng.uniform(2.2, 3.4) * 44100)
        a = int(rng.uniform(0.05, 1.5) * 44100)
        excerpt(f"TEMPO4-EXC-{i:02d}", f"{pat} at {bpm} BPM, excerpt {L / 44100:.2f} s from {a / 44100:.2f} s, seed {seed}",
                x[a:a + L], 44100, bpm, "EXC-SHORT")
    for i in range(2 if quick else 8):
        seed += 1
        pat, bpm = (("break", 97), ("two_step", 121), ("ht_off_a", 170), ("break_c", 165))[i % 4]
        x = S.drum_loop(bpm, 8, 44100, pat, seed=seed, humanise_ms=2.0) if pat in ("break", "two_step") else \
            S.jungle_break(bpm, 8, 44100, pat, seed=seed, humanise_ms=2.0, kit=kit)
        L = int(rng.uniform(5.0, 8.0) * 44100)
        a = int(rng.uniform(0.1, 1.0) * 44100)
        excerpt(f"TEMPO4-EXCLONG-{i:02d}", f"{pat} at {bpm} BPM, excerpt {L / 44100:.2f} s (counter-case), seed {seed}",
                x[a:a + L], 44100, bpm, "EXC-LONG")

    # F-D16: chopped loops whose bars do not repeat across the seam (trimmed loops: the tempo is exact).
    for i in range(3 if quick else 12):
        seed += 1
        bpm = (162, 169, 174, 175)[i % 4]
        bars = (2, 4, 8)[i % 3]
        pat = ("ht_off_a", "break_c", "jungle_b", "steppa")[i % 4]
        x = S.jungle_break(bpm, bars, 44100, pat, seed=seed, chop=True, kit=kit if pat in S.FRESH4_PATTERNS else None)
        loop_case(f"TEMPO4-CHOP-{i:02d}", f"{bars}-bar chopped {pat} at {bpm} BPM, seed {seed}", x, 44100, bpm, "CHOP", need_snap=False)

    # F-D17: pitched-up 2-bar breaks whose true tempo lies near the 176 BPM edge (and near 88), folded by policy.
    edges = (175.9, 176.3) if quick else (174.6, 175.5, 175.9, 175.97, 176.03, 176.3, 177.2, 87.7, 87.97, 88.03, 88.4)
    for i, target in enumerate(edges):
        seed += 1
        pat = ("break_c", "ht_off_b", "steppa")[i % 3]
        base = 150.0 if target > 120 else 75.0
        y = S.rate_change(S.jungle_break(base, 2, 44100, pat, seed=seed, kit=kit), target / base)
        truth = 60.0 * 8 * 44100 / len(y)
        loop_case(f"TEMPO4-EDGE-{target:g}", f"2-bar {pat} at {base:g} BPM played {target / base:.5f}x faster; true tempo {truth:.4f}, "
                  f"expected under the 88-176 policy {_fold(truth):.4f}, seed {seed}", y, 44100, _fold(truth), "EDGE", need_snap=False)

    # Gates (counter-cases): nothing rhythmic, nothing to report.
    gates = {"noise": S.white_noise(3.3, 44100, 12901), "silence": np.zeros(3 * 44100),
             "short-1.6s": S.jungle_break(171, 2, 44100, "steppa", seed=12902, kit=kit)[: int(1.6 * 44100)],
             "three-hits": np.concatenate([S.kick(44100, seed=12903)] * 3 + [np.zeros(2 * 44100)])}
    for name, x in (list(gates.items())[:2] if quick else gates.items()):
        r = T.estimate_tempo(x, 44100, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        count("GATE", v)
        _rec(rep, f"TEMPO4-GATE-{name}", r.method, f"{name}: no tempo", {"sr": 44100}, "no tempo", r.bpm if r.gate == "ok" else r.gate,
             "gate", "any gate except ok", v)
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh5 matrix (fifth increment): tempo material never used to develop a method -------------------------
#
# Committed before tempo/0.3.1 (lead decision E-108 on finding F-D20). New 2-bar patterns (signals.FRESH5_PATTERNS:
# half-time with off-beat kicks and sparse or no hats, whose rhythm evidence lies near the gate threshold, and
# straight counter-cases), three new kits (signals.FRESH5_KITS), seeds from 14000, tempi and excerpt lengths not
# used before. fresh4 becomes development material. Expected values from generator parameters; the range policy
# (88-176 BPM) is unchanged and every tempo here lies inside it.

def validate_tempo_fresh5(rep: V.Report, quick: bool):
    t0 = time.time()
    kits = S.FRESH5_KITS
    seed = 14000
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"family {r.family_score}")

    def excerpt(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if T.accuracy1(truth, r.bpm) else "FAIL"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "Accuracy 1 (4 %)", v,
             reason=f"gate {r.gate}, Accuracy 2 {T.accuracy2(truth, r.bpm)}")

    # F-D20: 2-bar half-time breaks with off-beat kicks and sparse hats, several tempi and kits (rhythm evidence near
    # the gate threshold); and the same patterns at 4 bars.
    k = 0
    pats = ("ht5_a", "ht5_c") if quick else ("ht5_a", "ht5_b", "ht5_c", "ht5_d")
    for pat in pats:
        for bpm in ((162, 172.5) if quick else (157, 159.5, 162, 165, 166.5, 168, 172.5, 174.5)):
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            kit = kits[k % 3]
            loop_case(f"TEMPO5-HT2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kit), sr, bpm, "HT2")
    for pat in pats:
        for bpm in ((165,) if quick else (160.5, 171)):
            seed += 1
            loop_case(f"TEMPO5-HT4-{pat}-{bpm:g}", f"4-bar half-time {pat} at {bpm:g} BPM, kit 1, seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[1]), 44100, bpm, "HT4")
    # Counter-cases: straight loops.
    for pat in (("dnb5_a",) if quick else ("dnb5_a", "dnb5_b")):
        for bpm in ((169,) if quick else (161, 169, 173.5)):
            for bars in ((2,) if quick else (2, 4)):
                seed += 1
                loop_case(f"TEMPO5-LOOP-{pat}-{bpm:g}-{bars}bar", f"{bars}-bar {pat} at {bpm:g} BPM, kit 2, seed {seed}",
                          S.jungle_break(bpm, bars, 44100, pat, seed=seed, kit=kits[2]), 44100, bpm, "LOOP")
    for pat, bpm in ((("four_floor", 119),) if quick else (("four_floor", 119), ("two_step", 133))):
        for bars in ((2,) if quick else (2, 4)):
            seed += 1
            loop_case(f"TEMPO5-LOOP-{pat}-{bpm}-{bars}bar", f"{bars}-bar {pat} drum loop at {bpm} BPM, seed {seed}",
                      S.drum_loop(bpm, bars, 44100, pat, seed=seed), 44100, bpm, "LOOP")
    # F-D7: short excerpts that are not loops (2.2 to 3.4 s); longer excerpts as counter-cases.
    rng = np.random.default_rng(14141)
    for i in range(4 if quick else 24):
        seed += 1
        if i % 2:
            pat, bpm = ("four_floor", "two_step", "break", "half_time")[(i // 2) % 4], (94, 101, 108, 115, 122, 131, 139, 148)[(i // 2) % 8]
            x = S.drum_loop(bpm, 8, 44100, pat, swing=0.05 * (i % 3), seed=seed, humanise_ms=1.5)
        else:
            pat, bpm = ("ht5_a", "dnb5_b", "ht5_d", "dnb5_a")[(i // 2) % 4], (158.5, 163, 167.5, 171.5)[(i // 2) % 4]
            x = S.jungle_break(bpm, 8, 44100, pat, seed=seed, swing=0.04 * (i % 3), humanise_ms=2.0, kit=kits[i % 3])
        L = int(rng.uniform(2.2, 3.4) * 44100)
        a = int(rng.uniform(0.05, 1.5) * 44100)
        excerpt(f"TEMPO5-EXC-{i:02d}", f"{pat} at {bpm:g} BPM, excerpt {L / 44100:.2f} s from {a / 44100:.2f} s, seed {seed}",
                x[a:a + L], 44100, bpm, "EXC")
    for i in range(2 if quick else 8):
        seed += 1
        pat, bpm = (("break", 103), ("half_time", 127), ("ht5_b", 166), ("dnb5_a", 170.5))[i % 4]
        x = S.drum_loop(bpm, 8, 44100, pat, seed=seed, humanise_ms=1.5) if pat in ("break", "half_time") else \
            S.jungle_break(bpm, 8, 44100, pat, seed=seed, humanise_ms=1.5, kit=kits[i % 3])
        L = int(rng.uniform(5.0, 8.0) * 44100)
        a = int(rng.uniform(0.1, 1.0) * 44100)
        excerpt(f"TEMPO5-EXCLONG-{i:02d}", f"{pat} at {bpm:g} BPM, excerpt {L / 44100:.2f} s, seed {seed}", x[a:a + L], 44100, bpm, "EXCLONG")
    # Gate group (counter-cases): nothing rhythmic to report.
    gates = {"noise": S.white_noise(3.6, 44100, 14901), "silence": np.zeros(3 * 44100),
             "short-1.5s": S.jungle_break(168, 2, 44100, "dnb5_a", seed=14902, kit=kits[0])[: int(1.5 * 44100)],
             "sustained-chord": S.chord([50, 53, 57, 60], 3.5, 44100)}
    for name, x in (list(gates.items())[:2] if quick else gates.items()):
        r = T.estimate_tempo(x, 44100, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        count("GATE", v)
        _rec(rep, f"TEMPO5-GATE-{name}", r.method, f"{name}: no tempo", {"sr": 44100}, "no tempo", r.bpm if r.gate == "ok" else r.gate,
             "gate", "any gate except ok", v)
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh6 matrix (sixth increment): sparse tempo material never used to develop a method -------------------
#
# Committed before tempo/0.4.0 (lead decisions after finding F-D22). Sparse half-time loops (kick and snare only;
# kick, snare and ghost notes; one hat per bar: signals.FRESH6_PATTERNS) over the drum-and-bass tempo range with
# three new kits (signals.FRESH6_KITS), their straight counterparts, and counter-cases that must stay refused (noise,
# pads with regular chord changes: F-D8 stays gating, sustained chords, one-shots). Three even hits (F-D21, an owner
# question) are characterisation, decided before any run. Seeds from 16000. fresh5 becomes development material.

def validate_tempo_fresh6(rep: V.Report, quick: bool):
    t0 = time.time()
    kits = S.FRESH6_KITS
    seed = 16000
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"family {r.family_score}")

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, family {r.family_score}")

    # Sparse half-time loops (F-D22), 2 bars over the drum-and-bass range and 4 bars.
    k = 0
    sparse = ("ks_a", "ksg_a", "ks1h_a") if quick else ("ks_a", "ks_b", "ksg_a", "ksg_b", "ks1h_a", "ks1h_b")
    for pat in sparse:
        for bpm in ((166,) if quick else (160, 163.5, 166, 169.5, 171, 174)):
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            loop_case(f"TEMPO6-SPARSE2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm, "SPARSE2")
    for pat in sparse:
        for bpm in ((172,) if quick else (161.5, 172)):
            k += 1
            seed += 1
            loop_case(f"TEMPO6-SPARSE4-{pat}-{bpm:g}-kit{k % 3}", f"4-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "SPARSE4")
    # Straight counterparts (snare on 2 and 4).
    for pat in (("st_ks",) if quick else ("st_ks", "st_ksg", "st_ks1h")):
        for bpm in ((168,) if quick else (162, 168, 173)):
            for bars in ((2,) if quick else (2, 4)):
                k += 1
                seed += 1
                loop_case(f"TEMPO6-STRAIGHT-{pat}-{bpm:g}-{bars}bar", f"{bars}-bar sparse straight {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                          S.jungle_break(bpm, bars, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "STRAIGHT")
    # Counter-cases that must stay refused.
    sr = 44100
    counters = [("noise-a", "white noise 3.2 s", S.white_noise(3.2, sr, 16901)),
                ("noise-b", "white noise 6 s", S.white_noise(6.0, sr, 16902))]
    pads = ((2, "minor", 0.6, "saw"), (7, "major", 0.75, "square"), (10, "minor", 0.9, "triangle"),
            (4, "major", 1.0, "saw"), (9, "minor", 0.8, "triangle"), (0, "major", 1.2, "square"))
    for j, (t, mode, cs, timbre) in enumerate(pads[:2] if quick else pads):
        counters.append((f"pad-{NAMES[t]}-{mode}-{cs:g}s-{timbre}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre}",
                         S.progression_varied(t, mode, sr, 16910 + j, chord_seconds=cs, timbre=timbre)))
    if not quick:
        counters += [("sustained-chord-a", "sustained chord 3.5 s", S.chord([48, 55, 60, 63], 3.5, sr)),
                     ("sustained-chord-b", "sustained detuned chord 4 s", S.normalise(sum(S.reese(S.midi_to_hz(n), 4.0, sr, 12.0, 3) for n in (45, 52, 57)))),
                     ("oneshot-kick", "one kick then silence (2.5 s)", np.concatenate([S.kick(sr, seed=16920), np.zeros(int(2.1 * sr))])),
                     ("oneshot-snare", "one snare then silence (2.5 s)", np.concatenate([S.snare(sr, seed=16921), np.zeros(int(2.25 * sr))])),
                     ("oneshot-808", "one 808 note, 2.5 s", S.glide(S.midi_to_hz(43), S.midi_to_hz(31), 2.5, sr, 0.04)),
                     ("oneshot-crash", "one noise burst then silence (2.5 s)",
                      np.concatenate([S.white_noise(0.3, sr, 16922) * np.exp(-np.arange(int(0.3 * sr)) / (0.1 * sr)), np.zeros(int(2.2 * sr))]))]
    for name, stim, x in counters:
        refused(f"TEMPO6-COUNTER-{name}", f"{stim}: no tempo", x, sr, "COUNTER")
    # Three even hits (F-D21, owner question): characterisation, reported whatever they show.
    fade = lambda v: v * np.linspace(1.0, 0.0, len(v)) ** 2
    if not quick:
        hits = (("kicks-0.4s", "three kicks 0.4 s apart, then silence", np.concatenate([S.kick(sr, seed=16930)] * 3 + [np.zeros(2 * sr)])),
                ("snares-0.35s-faded", "three faded snares 0.35 s apart, then silence",
                 np.concatenate([np.pad(fade(S.snare(sr, seed=16931)), (0, int(0.1 * sr)))] * 3 + [np.zeros(2 * sr)])),
                ("kicks-0.5s-faded", "three faded kicks 0.5 s apart, then silence",
                 np.concatenate([np.pad(fade(S.kick(sr, seed=16932)), (0, int(0.1 * sr)))] * 3 + [np.zeros(2 * sr)])))
        for name, stim, x in hits:
            refused(f"TEMPO6-THREEHITS-{name}", f"{stim} (F-D21, owner question)", x, sr, "THREEHITS", role="characterisation")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh7 matrix (seventh increment, Review 02): material for the analysis policies ----------------------
#
# Committed before key/0.4.0-proto, tempo/0.4.1-proto and root-note/0.4.0-proto, and never used to develop them.
# Seeds from 17000; chord orders, chord lengths, timbre and rate combinations, pitches, saw counts, detunes,
# cutoffs, kits and tempi that no earlier matrix used. The roles follow the Review 02 policies (D-35, E-115) and
# are set here, before any result of the new versions exists:
#   key    no wrong key. A key loop is not wrong when the right key is reported, when the key is refused, or when
#          the method reports the relative major/minor pair as ambiguous and the right key is in that pair
#          (KeyResult.relative_pair, gate 'relative_ambiguous'). Loops that start on a chord other than the tonic
#          are gating: the first chord must not by itself establish the key. Single notes and chords: no key.
#   tempo  three equally spaced hits, and two: no tempo (gating). Four and five hits: reported only. Loops: the
#          written tempo, snapped (gating, a guard for any new gate). For every reported tempo T, the half-time and
#          double-time alternatives T/2 and 2T are kept among the candidates (gating). Pads: no tempo (F-D8).
#   root   no wrong root (the written note, or pitch class only, or refused) and the written note among the
#          octave candidates with at least one alternative octave (RootResult.octave_candidates), for
#          weak-fundamental tones and Reese basses (gating); clean tones: the written note (gating), their
#          candidates reported only.
# The new result fields are read with getattr, so the frozen versions run on this matrix too (their missing
# fields count as missing evidence, never as a pass).

FRESH7_MINOR_FROM_I = {"i-VI-VII-VII": [(0, "min"), (8, "maj"), (10, "maj"), (10, "maj")],
                       "i-III-VI-VII": [(0, "min"), (3, "maj"), (8, "maj"), (10, "maj")],
                       "i-iv-VII-III": [(0, "min"), (5, "min"), (10, "maj"), (3, "maj")]}
FRESH7_MINOR_FROM_OTHER = {"VI-III-VII-i": [(8, "maj"), (3, "maj"), (10, "maj"), (0, "min")],
                           "iv-VII-i-i": [(5, "min"), (10, "maj"), (0, "min"), (0, "min")],
                           "III-VII-i-iv": [(3, "maj"), (10, "maj"), (0, "min"), (5, "min")],
                           "VII-i-VI-i": [(10, "maj"), (0, "min"), (8, "maj"), (0, "min")]}
FRESH7_HARMONIC_MINOR = {"i-VI-V-i": [(0, "min"), (8, "maj"), (7, "maj"), (0, "min")],
                         "iv-V-i-VI": [(5, "min"), (7, "maj"), (0, "min"), (8, "maj")]}
FRESH7_MAJOR_FROM_I = {"I-IV-vi-V": [(0, "maj"), (5, "maj"), (9, "min"), (7, "maj")],
                       "I-iii-IV-V": [(0, "maj"), (4, "min"), (5, "maj"), (7, "maj")],
                       "I-V-IV-IV": [(0, "maj"), (7, "maj"), (5, "maj"), (5, "maj")]}
FRESH7_MAJOR_FROM_OTHER = {"vi-IV-V-I": [(9, "min"), (5, "maj"), (7, "maj"), (0, "maj")],
                           "IV-I-V-vi": [(5, "maj"), (0, "maj"), (7, "maj"), (9, "min")],
                           "ii-V-I-I": [(2, "min"), (7, "maj"), (0, "maj"), (0, "maj")],
                           "V-vi-IV-I": [(7, "maj"), (9, "min"), (5, "maj"), (0, "maj")]}


def validate_key_fresh7(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (4, 11) if quick else range(12)
    styles = (("saw", 0.85, 44100, True), ("square", 0.65, 44100, False), ("triangle", 0.55, 48000, True))
    if quick:
        styles = styles[:1]
    tally = {}

    def case(tid, stim, x, sr, truth_t, truth_m, group):
        r = K.detect_key(x, sr, version=CFG["key"])
        pair = getattr(r, "relative_pair", None) or []
        in_pair = r.gate == "relative_ambiguous" and (truth_t, truth_m) in [(t, m) for t, m, *_ in pair]
        right = r.gate == "ok" and (r.tonic, r.mode) == (truth_t, truth_m)
        wrong = (r.gate == "ok" and not right) or (r.gate == "relative_ambiguous" and not in_pair)
        v = "FAIL" if wrong else "PASS"
        c = tally.setdefault(group, {"right": 0, "pair": 0, "refused": 0, "wrong": 0})
        c["right" if right else "pair" if in_pair else "wrong" if wrong else "refused"] += 1
        got = r.name if r.gate == "ok" else (f"relative pair {[keyname(t, m) for t, m, *_ in pair]}" if r.gate == "relative_ambiguous"
                                            else f"gate {r.gate}")
        _rec(rep, tid, r.method, stim, {"sr": sr}, keyname(truth_t, truth_m), got, "key",
             "no wrong key (right; refused; or the relative pair reported as ambiguous with the right key in it)", v,
             reason=f"tonic evidence {getattr(r, 'tonic_evidence', None)}, top {r.candidates[:2]}")

    seed = 17000
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for groupname, table, mode in (("MINOR-FROM-I", FRESH7_MINOR_FROM_I, "minor"),
                                           ("MINOR-FROM-OTHER", FRESH7_MINOR_FROM_OTHER, "minor"),
                                           ("HARMMINOR", FRESH7_HARMONIC_MINOR, "minor"),
                                           ("MAJOR-FROM-I", FRESH7_MAJOR_FROM_I, "major"),
                                           ("MAJOR-FROM-OTHER", FRESH7_MAJOR_FROM_OTHER, "major")):
                for name, chords in (list(table.items())[:1] if quick else table.items()):
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    case(f"KEY7-{groupname}-{NAMES[t]}-{name}-{timbre}", f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords"
                         + ("" if bass else ", no bass") + f", seed {seed}", x, sr, t, mode, groupname)
    # Single notes and single chords: no key (F-D12). Drums and noise: no key.
    sr = 44100
    singles = {}
    for m in ((30,) if quick else (27, 30, 34, 37)):
        for n_saws, det in (((5, 22),) if quick else ((3, 14), (5, 22), (7, 30), (9, 16))):
            singles[f"reese-{m}-{n_saws}saws-{det}c"] = S.reese(S.midi_to_hz(m), 3.0, sr, detune_cents=det, n_saws=n_saws)
    if not quick:
        singles["reese-41-4saws-19c-lp450"] = S.lowpass(S.reese(S.midi_to_hz(41), 3.0, sr, detune_cents=19, n_saws=4), sr, 450.0)
        singles["square-47"] = S.tone(S.midi_to_hz(47), 3.0, sr, "square", 30)
        singles["triangle-53-vibrato"] = S.vibrato(S.midi_to_hz(53), 3.0, sr, depth_cents=25, rate_hz=6.0)
        for root, kind in ((48, "maj"), (55, "min"), (43, "sus4")):
            notes = S.chord_voicing(root, kind)
            singles[f"detuned-chord-{root}-{kind}"] = S.normalise(sum(S.reese(S.midi_to_hz(n), 3.0, sr, detune_cents=21, n_saws=3) for n in notes))
        singles["drums-jungle_b-167"] = S.jungle_break(167, 4, sr, "jungle_b", seed=17901)
        singles["noise-17902"] = S.white_noise(4.5, sr, 17902)
    for name, x in singles.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        ok = r.gate not in ("ok", "relative_ambiguous")
        c = tally.setdefault("SINGLE", {"refused": 0, "wrong": 0})
        c["refused" if ok else "wrong"] += 1
        _rec(rep, f"KEY7-SINGLE-{name}", r.method, f"{name}: one note, one chord, drums or noise; no key", {"sr": sr}, "no key",
             r.name or r.gate, "gate", "any gate except ok or relative_ambiguous", "PASS" if ok else "FAIL",
             reason=f"single_series {getattr(r, 'single_series', None)}, harmonic change {r.harmonic_change}")
    rep.summaries["key"] = {g: ", ".join(f"{k} {n}" for k, n in c.items()) for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def _hits(make, spacing: float, count: int, sr: int, faded: bool, tail: float = 2.0) -> np.ndarray:
    """count copies of one hit, each cut or padded to `spacing` seconds (an unfaded cut leaves an abrupt end),
    then `tail` seconds of silence."""
    n = int(round(spacing * sr))
    h = make(sr)
    h = h[:n] if len(h) >= n else np.pad(h, (0, n - len(h)))
    if faded:
        h = h * np.linspace(1.0, 0.0, len(h)) ** 2
    return np.concatenate([h] * count + [np.zeros(int(tail * sr))])


def validate_tempo_fresh7(rep: V.Report, quick: bool):
    t0 = time.time()
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, hits {getattr(r, 'hits', None)}, family {r.family_score}")

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"family {r.family_score}, hits {getattr(r, 'hits', None)}")
        # Half-time and double-time alternatives of the reported tempo are kept (Review 02).
        if r.gate == "ok" and r.bpm is not None:
            levels = [c for c, _ in r.candidates]
            have = [any(abs(c - f * r.bpm) <= 0.01 * f for c in levels) for f in (0.5, 2.0)]
            va = "PASS" if all(have) else "FAIL"
            got = levels
        else:
            va, got = "FAIL", f"no tempo reported (gate {r.gate})"
        count("ALT", va)
        _rec(rep, tid.replace("TEMPO7-", "TEMPO7-ALT-", 1), r.method, f"{stim}: alternatives of the reported tempo", {"sr": sr},
             "T/2 and 2T among the candidates", got, "BPM", "within 0.01 x level", va, reason=f"candidates {r.candidates}")

    kick = lambda sr, s=17100: S.kick(sr, seed=s)
    snare = lambda sr, s=17101: S.snare(sr, seed=s)
    clap = lambda sr, s=17102: S.clap(sr, seed=s)
    k = 0
    # Three equally spaced hits, cut or faded, then silence: no tempo (Review 02 policy, F-D21). Two hits: no tempo.
    for hname, make in ((("kick", kick),) if quick else (("kick", kick), ("snare", snare), ("clap", clap))):
        for spacing in ((0.45,) if quick else (0.3, 0.45, 0.6, 0.75)):
            for faded in ((False,) if quick else (False, True)):
                k += 1
                sr = 48000 if k % 2 else 44100
                refused(f"TEMPO7-THREEHITS-{hname}-{spacing:g}s-{'faded' if faded else 'cut'}-{sr}",
                        f"three {hname}s {spacing:g} s apart, {'faded' if faded else 'cut at the spacing'}, then 2 s of silence",
                        _hits(make, spacing, 3, sr, faded), sr, "THREEHITS")
    if not quick:
        refused("TEMPO7-TWOHITS-kick-0.5s-cut", "two kicks 0.5 s apart, cut, then 2 s of silence", _hits(kick, 0.5, 2, 44100, False), 44100, "TWOHITS")
        refused("TEMPO7-TWOHITS-snare-0.4s-cut", "two snares 0.4 s apart, cut, then 2 s of silence", _hits(snare, 0.4, 2, 44100, False), 44100, "TWOHITS")
        for name, make, spacing, cnt in (("kick", kick, 0.4, 4), ("kick", kick, 0.4, 5), ("snare", snare, 0.35, 4)):
            refused(f"TEMPO7-FEWHITS-{cnt}-{name}s-{spacing:g}s-cut", f"{cnt} {name}s {spacing:g} s apart, cut, then 2 s of silence (reported only)",
                    _hits(make, spacing, cnt, 44100, False), 44100, "FEWHITS", role="characterisation")
    # Loops: the written tempo, snapped; and the alternatives of every reported tempo.
    pats = ("ks_a", "jungle_a") if quick else ("ks_a", "ksg_b", "ks1h_b", "st_ksg", "jungle_a", "rolled", "ht5_b")
    seed = 17200
    for pat in pats:
        for bpm in ((167.5,) if quick else (162.5, 167.5, 173.5)):
            for bars in ((2,) if quick else (2, 4)):
                k += 1
                seed += 1
                sr = 48000 if k % 2 else 44100
                kit = (S.FRESH6_KITS + S.FRESH5_KITS)[k % (len(S.FRESH6_KITS) + len(S.FRESH5_KITS))]
                loop_case(f"TEMPO7-LOOP-{pat}-{bpm:g}-{bars}bar-{sr}", f"{bars}-bar {pat} at {bpm:g} BPM, seed {seed}",
                          S.jungle_break(bpm, bars, sr, pat, seed=seed, kit=kit), sr, bpm, "LOOP")
    # Pads with regular chord changes: no tempo (F-D8, gating).
    for j, (t, mode, cs, timbre) in enumerate(((5, "minor", 0.65, "saw"),) if quick else
                                              ((5, "minor", 0.65, "saw"), (11, "major", 0.7, "triangle"),
                                               (3, "minor", 0.85, "square"), (8, "major", 1.1, "saw"))):
        refused(f"TEMPO7-PAD-{NAMES[t]}-{mode}-{cs:g}s-{timbre}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre}",
                S.progression_varied(t, mode, 44100, 17300 + j, chord_seconds=cs, timbre=timbre), 44100, "PAD")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


def validate_root_fresh7(rep: V.Report, quick: bool):
    t0 = time.time()
    counts = {}

    def count(group, verdict):
        c = counts.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def case(tid, stim, x, sr, midi, group, candidates_role="self-check"):
        r = P.root_note(x, sr, version=CFG["root"])
        if r.gate == "ok":
            v, why = V.judge_equal(midi, r.root_midi)
        elif r.gate == "octave_ambiguous":
            v, why = ("PASS", "pitch class only") if r.pitch_class == midi % 12 else ("FAIL", f"pitch class {r.pitch_class}")
        else:
            v, why = ("PASS", f"refused: gate {r.gate}") if group != "CLEAN" else ("FAIL", f"gate {r.gate}")
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi if r.gate == "ok" else f"gate {r.gate}, pitch class {r.pitch_class}",
             "MIDI", "the written note, pitch class only, or refused" if group != "CLEAN" else "exact", v, reason=why)
        cands = [c[0] for c in (getattr(r, "octave_candidates", None) or [])]
        has = midi in cands and len({c for c in cands if (c - midi) % 12 == 0}) >= 2
        vc = "PASS" if has else "FAIL"
        if candidates_role == "self-check":
            count(group + "-CANDIDATES", vc)
        _rec(rep, tid + "-CANDIDATES", r.method, f"{stim}: octave candidates", {"sr": sr}, f"{midi} and another octave",
             cands or "none reported", "MIDI", "the written note and at least one other octave", vc, role=candidates_role,
             reason=f"octave check {r.octave.verdict if r.octave else None}")

    k = 0
    for m in ((33,) if quick else (28, 33, 38, 43, 47)):
        for db in ((-18,) if quick else (-12, -18, -24)):
            for n_harm in ((8,) if quick else (2, 8)):
                k += 1
                sr = 48000 if k % 2 else 44100
                case(f"ROOT7-WEAKFUND-{m}-{-db}dB-{n_harm}h-{sr}", f"MIDI {m}, fundamental {db} dB re the 2nd harmonic, {n_harm} harmonics, 0.9 s",
                     S.weak_fundamental_tone(S.midi_to_hz(m), 0.9, sr, float(db), n_harm), sr, m, "WEAKFUND")
    for m in ((29,) if quick else (24, 26, 29, 31, 36, 40)):
        for n_saws, det in (((5, 17),) if quick else ((3, 9), (5, 17), (7, 23), (9, 28))):
            k += 1
            sr = 48000 if k % 2 else 44100
            x = S.reese(S.midi_to_hz(m), 0.9, sr, detune_cents=det, n_saws=n_saws)
            case(f"ROOT7-REESE-{m}-{n_saws}saws-{det}c-{sr}", f"Reese MIDI {m}, {n_saws} saws +/-{det} cents, 0.9 s", x, sr, m, "REESE")
            if not quick:
                case(f"ROOT7-REESE-{m}-{n_saws}saws-{det}c-lp250-{sr}", f"Reese MIDI {m}, {n_saws} saws +/-{det} cents, 0.9 s, low-passed at 250 Hz",
                     S.lowpass(x, sr, 250.0), sr, m, "REESE-LP")
    for m in ((40,) if quick else (31, 40, 52)):
        for timbre in (("saw",) if quick else ("saw", "square", "triangle")):
            case(f"ROOT7-CLEAN-{m}-{timbre}", f"{timbre} MIDI {m}, 0.9 s", S.tone(S.midi_to_hz(m), 0.9, 44100, timbre), 44100, m, "CLEAN",
                 candidates_role="characterisation")
    rep.summaries["pitch"] = {g: f"{a}/{b}" for g, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh8 matrix (eighth increment): material for F-D22, F-D24, F-D25, F-D26 and the four-and-five-hit question ----
#
# Committed before any method change of the eighth increment and never used to develop one; fresh7 is development
# material from now on. Seeds from 18000; patterns (signals.FRESH8_PATTERNS), kits, tempi, chord orders, chord lengths
# and timbre/rate combinations that no earlier matrix used. Roles, set here before any result:
#   key    no wrong key, as fresh7 (the right key; refused; or the relative pair holding the right key). Loops where a
#          chord other than the tonic is held longer (F-D24), I-iii loops (F-D25) and short chords with the tonic held
#          twice (F-D26), with plain controls. Gating.
#   tempo  sparse loops: the written tempo, snapped (F-D22, gating); random hits, noise and pads: no tempo (gating;
#          pads per E-116); three equal hits: no tempo (gating); four, five and six equal hits: reported only (E-116:
#          four or five keep a tempo under tempo/0.4.1 for now, for the reviewer).

FRESH8_KEY = {
    # (group, mode): {name: chords as (degree, quality)}
    ("VII-HEAVY", "minor"): {"i-VII-VII-VI": [(0, "min"), (10, "maj"), (10, "maj"), (8, "maj")],
                             "VII-VI-VII-i": [(10, "maj"), (8, "maj"), (10, "maj"), (0, "min")],
                             "i-VII-i-VII": [(0, "min"), (10, "maj"), (0, "min"), (10, "maj")]},
    ("IV-V-HEAVY", "major"): {"I-IV-IV-V": [(0, "maj"), (5, "maj"), (5, "maj"), (7, "maj")],
                              "I-V-V-IV": [(0, "maj"), (7, "maj"), (7, "maj"), (5, "maj")],
                              "IV-IV-I-V": [(5, "maj"), (5, "maj"), (0, "maj"), (7, "maj")]},
    ("I-iii", "major"): {"I-iii-vi-IV": [(0, "maj"), (4, "min"), (9, "min"), (5, "maj")],
                         "I-iii-IV-IV": [(0, "maj"), (4, "min"), (5, "maj"), (5, "maj")]},
    ("TONIC-TWICE", "minor"): {"i-i-VI-VII": [(0, "min"), (0, "min"), (8, "maj"), (10, "maj")]},
    ("TONIC-TWICE", "major"): {"I-I-IV-V": [(0, "maj"), (0, "maj"), (5, "maj"), (7, "maj")]},
    ("CONTROL", "major"): {"I-IV-V-I": [(0, "maj"), (5, "maj"), (7, "maj"), (0, "maj")]},
    ("CONTROL", "minor"): {"i-iv-V-i": [(0, "min"), (5, "min"), (7, "maj"), (0, "min")]},
}


def validate_key_fresh8(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (3, 8) if quick else range(12)
    styles = (("square", 0.5, 44100, True), ("saw", 0.6, 48000, True), ("triangle", 0.9, 44100, False))
    if quick:
        styles = styles[:1]
    tally = {}
    seed = 18000
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for (group, mode), table in FRESH8_KEY.items():
                for name, chords in (list(table.items())[:1] if quick else table.items()):
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    r = K.detect_key(x, sr, version=CFG["key"])
                    pair = getattr(r, "relative_pair", None) or []
                    in_pair = r.gate == "relative_ambiguous" and (t, mode) in [(a, b) for a, b, *_ in pair]
                    right = r.gate == "ok" and (r.tonic, r.mode) == (t, mode)
                    wrong = (r.gate == "ok" and not right) or (r.gate == "relative_ambiguous" and not in_pair)
                    c = tally.setdefault(group, {"right": 0, "pair": 0, "refused": 0, "wrong": 0})
                    c["right" if right else "pair" if in_pair else "wrong" if wrong else "refused"] += 1
                    got = r.name if r.gate == "ok" else (f"relative pair {[keyname(a, b) for a, b, *_ in pair]}" if r.gate == "relative_ambiguous"
                                                        else f"gate {r.gate}")
                    _rec(rep, f"KEY8-{group}-{NAMES[t]}-{name}-{timbre}", r.method,
                         f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords" + ("" if bass else ", no bass") + f", seed {seed}", {"sr": sr},
                         keyname(t, mode), got, "key",
                         "no wrong key (right; refused; or the relative pair reported as ambiguous with the right key in it)",
                         "FAIL" if wrong else "PASS", reason=f"tonic evidence {getattr(r, 'tonic_evidence', None)}, top {r.candidates[:2]}")
    rep.summaries["key"] = {g: ", ".join(f"{k} {n}" for k, n in c.items()) for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def validate_tempo_fresh8(rep: V.Report, quick: bool):
    t0 = time.time()
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, hits {getattr(r, 'hits', None)}, family {r.family_score}")

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"sparse {getattr(r, 'sparse_loop', None)}, alignment {getattr(r, 'grid_alignment', None)}, "
                                            f"hits {getattr(r, 'hits', None)}")

    kits = S.FRESH8_KITS
    seed, k = 18500, 0
    sparse = ("ks8_a", "ksg8_a") if quick else ("ks8_a", "ks8_b", "ksg8_a", "ks1h8_a")
    for pat in sparse:
        for bpm in ((168.5,) if quick else (159, 164.5, 168.5, 175.5)):
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            loop_case(f"TEMPO8-SPARSE2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm, "SPARSE2")
    for pat in sparse:
        for bpm in ((170.5,) if quick else (165.5, 170.5)):
            k += 1
            seed += 1
            loop_case(f"TEMPO8-SPARSE4-{pat}-{bpm:g}-kit{k % 3}", f"4-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "SPARSE4")
    for bpm in ((166.5,) if quick else (161, 166.5, 173)):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO8-STRAIGHT-st8_ks-{bpm:g}-{bars}bar", f"{bars}-bar sparse straight st8_ks at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 44100, "st8_ks", seed=seed, kit=kits[k % 3]), 44100, bpm, "STRAIGHT")
    # Null: random drum hits (no rhythm) and noise; pads (E-116: no tempo).
    sr = 44100
    rng = np.random.default_rng(18700)
    voices = (S.kick(sr, seed=18701), S.snare(sr, seed=18702), S.hat(sr, seed=18703))
    for j in range(2 if quick else 10):
        d = float(rng.uniform(2.3, 7.0))
        x = np.zeros(int(d * sr))
        for _ in range(int(rng.integers(8, 41))):
            v = voices[int(rng.integers(0, 3))]
            t = int(rng.uniform(0, d - 0.05) * sr)
            x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
        refused(f"TEMPO8-NULL-random-hits-{j}", f"random drum hits, {d:.2f} s", S.normalise(x), sr, "NULL")
    if not quick:
        refused("TEMPO8-NULL-noise", "white noise 4.7 s", S.white_noise(4.7, sr, 18710), sr, "NULL")
    for j, (t, mode, cs, timbre) in enumerate(((1, "minor", 0.7, "square"),) if quick else
                                              ((1, "minor", 0.7, "square"), (6, "major", 0.55, "saw"), (10, "minor", 0.95, "triangle"),
                                               (3, "major", 0.8, "square"))):
        refused(f"TEMPO8-PAD-{NAMES[t]}-{mode}-{cs:g}s-{timbre}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre} (E-116: no tempo)",
                S.progression_varied(t, mode, sr, 18720 + j, chord_seconds=cs, timbre=timbre), sr, "PAD")
    # Equal hits: three gating; four, five and six reported only.
    kick = lambda r, s=18730: S.kick(r, seed=s)  # noqa: E731
    snare = lambda r, s=18731: S.snare(r, seed=s)  # noqa: E731
    for cnt in ((3, 4) if quick else (3, 4, 5, 6)):
        for hname, make in ((("kick", kick),) if quick else (("kick", kick), ("snare", snare))):
            for spacing in ((0.42,) if quick else (0.33, 0.42, 0.58)):
                for faded in ((False,) if quick else (False, True)):
                    k += 1
                    rr = 48000 if k % 2 else 44100
                    stim = f"{cnt} {hname}s {spacing:g} s apart, {'faded' if faded else 'cut at the spacing'}, then 2 s of silence"
                    group = {3: "THREEHITS", 4: "FOURHITS", 5: "FIVEHITS", 6: "SIXHITS"}[cnt]
                    refused(f"TEMPO8-{group}-{hname}-{spacing:g}s-{'faded' if faded else 'cut'}-{rr}", stim,
                            _hits(make, spacing, cnt, rr, faded), rr, group, role="self-check" if cnt == 3 else "characterisation")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh9 matrix (engineering checkpoint, 2 December): material for F-D12, F-D24, F-D25, F-D22, F-D8 and F-D27 ----
#
# Committed before any method change it will judge, and run once. fresh8 is development material from now on. Seeds from
# 19000; chord orders, chord lengths, timbre/rate styles, note and detune sets, patterns (signals.FRESH9_PATTERNS),
# kits and tempi that no earlier matrix used. Roles, set here before any result:
#   key    no wrong key (as fresh7 and fresh8) for loops where a non-tonic chord is held longer (F-D24), I-iii loops
#          (F-D25) and controls; single notes with release tails, wide Reese notes and detuned chords: no key (F-D12).
#          All gating.
#   tempo  2-bar sparse loops whose two bars differ (F-D22) and 4-bar versions, straight counterparts: the written
#          tempo, snapped; random hits and noise: no tempo; pads with regular chord changes and sustained chords: no
#          tempo (F-D8, E-116). Gating. Four and five equal hits: reported only (E-116).
#   root   wide Reese basses (F-D27): no wrong root, and the written note among the octave candidates with another
#          octave; clean tones: the written note. Gating.

FRESH9_KEY = {
    ("NONTONIC-HELD", "minor"): {"VII-i-VII-VI": [(10, "maj"), (0, "min"), (10, "maj"), (8, "maj")],
                                 "i-VII-VI-VI": [(0, "min"), (10, "maj"), (8, "maj"), (8, "maj")],
                                 "iv-VII-VII-i": [(5, "min"), (10, "maj"), (10, "maj"), (0, "min")]},
    ("NONTONIC-HELD", "major"): {"V-V-I-IV": [(7, "maj"), (7, "maj"), (0, "maj"), (5, "maj")],
                                 "IV-I-IV-V": [(5, "maj"), (0, "maj"), (5, "maj"), (7, "maj")],
                                 "I-IV-V-V": [(0, "maj"), (5, "maj"), (7, "maj"), (7, "maj")]},
    ("I-iii", "major"): {"I-iii-ii-V": [(0, "maj"), (4, "min"), (2, "min"), (7, "maj")],
                         "iii-IV-I-V": [(4, "min"), (5, "maj"), (0, "maj"), (7, "maj")]},
    ("CONTROL", "major"): {"I-vi-ii-V": [(0, "maj"), (9, "min"), (2, "min"), (7, "maj")]},
    ("CONTROL", "minor"): {"i-iv-VI-V": [(0, "min"), (5, "min"), (8, "maj"), (7, "maj")]},
}


def validate_key_fresh9(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (1, 6) if quick else range(12)
    styles = (("saw", 0.75, 44100, True), ("square", 0.95, 48000, True), ("triangle", 0.6, 48000, False))
    if quick:
        styles = styles[:1]
    tally = {}
    seed = 19000
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for (group, mode), table in FRESH9_KEY.items():
                for name, chords in (list(table.items())[:1] if quick else table.items()):
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    r = K.detect_key(x, sr, version=CFG["key"])
                    pair = getattr(r, "relative_pair", None) or []
                    in_pair = r.gate == "relative_ambiguous" and (t, mode) in [(a, b) for a, b, *_ in pair]
                    right = r.gate == "ok" and (r.tonic, r.mode) == (t, mode)
                    wrong = (r.gate == "ok" and not right) or (r.gate == "relative_ambiguous" and not in_pair)
                    c = tally.setdefault(group, {"right": 0, "pair": 0, "refused": 0, "wrong": 0})
                    c["right" if right else "pair" if in_pair else "wrong" if wrong else "refused"] += 1
                    got = r.name if r.gate == "ok" else (f"relative pair {[keyname(a, b) for a, b, *_ in pair]}" if r.gate == "relative_ambiguous"
                                                        else f"gate {r.gate}")
                    _rec(rep, f"KEY9-{group}-{NAMES[t]}-{mode}-{name}-{timbre}", r.method,
                         f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords" + ("" if bass else ", no bass") + f", seed {seed}", {"sr": sr},
                         keyname(t, mode), got, "key",
                         "no wrong key (right; refused; or the relative pair reported as ambiguous with the right key in it)",
                         "FAIL" if wrong else "PASS", reason=f"tonic evidence {getattr(r, 'tonic_evidence', None)}, top {r.candidates[:2]}")
    # Single notes with release tails, wide Reese notes, detuned chords: no key (F-D12).
    singles = {}
    for m in ((28,) if quick else (24, 28, 32, 36, 41)):
        for n_saws, det, rel in (((5, 21, 0.4),) if quick else ((3, 11, 0.25), (5, 21, 0.4), (7, 27, 0.5), (9, 33, 0.3))):
            sr = 48000 if (m + n_saws) % 2 else 44100
            singles[f"reese-{m}-{n_saws}saws-{det}c-rel{rel:g}-{sr}"] = (S.reese_release(S.midi_to_hz(m), 2.6 + 0.2 * (n_saws % 3), sr, det, n_saws, rel), sr)
    if not quick:
        for root, kind in ((47, "maj"), (40, "min"), (52, "sus2"), (45, "min7")):
            notes = S.chord_voicing(root, kind)
            singles[f"detuned-chord-{root}-{kind}"] = (S.normalise(sum(S.reese_release(S.midi_to_hz(n), 3.0, 44100, 17, 3, 0.35) for n in notes)), 44100)
    for name, (x, sr) in singles.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        ok = r.gate not in ("ok", "relative_ambiguous")
        c = tally.setdefault("SINGLE", {"refused": 0, "wrong": 0})
        c["refused" if ok else "wrong"] += 1
        _rec(rep, f"KEY9-SINGLE-{name}", r.method, f"{name}: one note or one chord, no key", {"sr": sr}, "no key",
             r.name or r.gate, "gate", "any gate except ok or relative_ambiguous", "PASS" if ok else "FAIL",
             reason=f"single_series {getattr(r, 'single_series', None)}, harmonic change {r.harmonic_change}")
    rep.summaries["key"] = {g: ", ".join(f"{k} {n}" for k, n in c.items()) for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def validate_tempo_fresh9(rep: V.Report, quick: bool):
    t0 = time.time()
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, hits {getattr(r, 'hits', None)}, family {r.family_score}")

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"sparse {getattr(r, 'sparse_loop', None)}, alignment {getattr(r, 'grid_alignment', None)}, "
                                            f"bar repeat {getattr(r, 'bar_repeat', None)}, hits {getattr(r, 'hits', None)}")

    kits = S.FRESH9_KITS
    seed, k = 19500, 0
    sparse = ("kd9_a", "kdg9_a") if quick else ("kd9_a", "kd9_b", "kdg9_a", "kd1h9_a")
    for pat in sparse:
        for bpm in ((163,) if quick else (158.5, 163, 167, 171.5, 174.5)):
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            loop_case(f"TEMPO9-SPARSE2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar sparse half-time {pat} (bars differ) at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm, "SPARSE2")
    for pat in sparse:
        for bpm in ((169.5,) if quick else (160, 169.5)):
            k += 1
            seed += 1
            loop_case(f"TEMPO9-SPARSE4-{pat}-{bpm:g}-kit{k % 3}", f"4-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "SPARSE4")
    for bpm in ((165.5,) if quick else (160.5, 165.5, 172)):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO9-STRAIGHT-st9_kd-{bpm:g}-{bars}bar", f"{bars}-bar straight st9_kd at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 44100, "st9_kd", seed=seed, kit=kits[k % 3]), 44100, bpm, "STRAIGHT")
    for pat, bpm in ((("jungle_b", 164.5),) if quick else (("jungle_b", 164.5), ("rolled", 170.5), ("dnb5_b", 175))):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO9-DENSE-{pat}-{bpm:g}-{bars}bar", f"{bars}-bar dense {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "DENSE")
    sr = 44100
    rng = np.random.default_rng(19700)
    voices = (S.kick(sr, seed=19701), S.snare(sr, seed=19702), S.hat(sr, seed=19703))
    for j in range(2 if quick else 10):
        d = float(rng.uniform(2.4, 7.2))
        x = np.zeros(int(d * sr))
        for _ in range(int(rng.integers(8, 41))):
            v = voices[int(rng.integers(0, 3))]
            t = int(rng.uniform(0, d - 0.05) * sr)
            x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
        refused(f"TEMPO9-NULL-random-hits-{j}", f"random drum hits, {d:.2f} s", S.normalise(x), sr, "NULL")
    if not quick:
        refused("TEMPO9-NULL-noise", "white noise 5.3 s", S.white_noise(5.3, sr, 19710), sr, "NULL")
    pads = ((0, "minor", 0.6, "saw", 44100),) if quick else \
        ((0, "minor", 0.6, "saw", 44100), (5, "major", 0.5, "square", 48000), (8, "minor", 0.85, "triangle", 44100),
         (2, "major", 1.05, "saw", 48000), (11, "minor", 0.7, "square", 44100), (7, "major", 0.9, "triangle", 48000),
         (4, "minor", 0.55, "saw", 44100), (9, "major", 0.75, "square", 48000))
    for j, (t, mode, cs, timbre, sr) in enumerate(pads):
        refused(f"TEMPO9-PAD-{NAMES[t]}-{mode}-{cs:g}s-{timbre}-{sr}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre} (E-116: no tempo)",
                S.progression_varied(t, mode, sr, 19720 + j, chord_seconds=cs, timbre=timbre), sr, "PAD")
    if not quick:
        refused("TEMPO9-PAD-sustained-chord", "sustained chord 4.2 s", S.chord([50, 57, 62, 65], 4.2, 44100), 44100, "PAD")
    kick = lambda r, s=19730: S.kick(r, seed=s)  # noqa: E731
    for cnt in ((3, 4) if quick else (3, 4, 5)):
        for spacing in ((0.4,) if quick else (0.37, 0.48)):
            for faded in ((False,) if quick else (False, True)):
                k += 1
                rr = 48000 if k % 2 else 44100
                group = {3: "THREEHITS", 4: "FOURHITS", 5: "FIVEHITS"}[cnt]
                refused(f"TEMPO9-{group}-kick-{spacing:g}s-{'faded' if faded else 'cut'}-{rr}",
                        f"{cnt} kicks {spacing:g} s apart, {'faded' if faded else 'cut at the spacing'}, then 2 s of silence",
                        _hits(kick, spacing, cnt, rr, faded), rr, group, role="self-check" if cnt == 3 else "characterisation")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


def validate_root_fresh9(rep: V.Report, quick: bool):
    t0 = time.time()
    counts = {}

    def count(group, verdict):
        c = counts.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def case(tid, stim, x, sr, midi, group):
        r = P.root_note(x, sr, version=CFG["root"])
        if r.gate == "ok":
            v, why = V.judge_equal(midi, r.root_midi)
        elif r.gate == "octave_ambiguous":
            v, why = ("PASS", "pitch class only") if r.pitch_class == midi % 12 else ("FAIL", f"pitch class {r.pitch_class}")
        else:
            v, why = ("PASS", f"refused: gate {r.gate}") if group != "CLEAN" else ("FAIL", f"gate {r.gate}")
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi if r.gate == "ok" else f"gate {r.gate}, pitch class {r.pitch_class}",
             "MIDI", "the written note, pitch class only, or refused" if group != "CLEAN" else "exact", v, reason=why)
        if group == "CLEAN":
            return
        cands = [c[0] for c in (getattr(r, "octave_candidates", None) or [])]
        has = midi in cands and len({c for c in cands if (c - midi) % 12 == 0}) >= 2
        vc = "PASS" if has else "FAIL"
        count(group + "-CANDIDATES", vc)
        _rec(rep, tid + "-CANDIDATES", r.method, f"{stim}: octave candidates", {"sr": sr}, f"{midi} and another octave",
             cands or "none reported", "MIDI", "the written note and at least one other octave", vc,
             reason=f"gate {r.gate}, octave check {r.octave.verdict if r.octave else None}")

    k = 0
    for m in ((30,) if quick else (25, 30, 35, 40, 45)):
        for n_saws, det in (((9, 30),) if quick else ((7, 26), (9, 30), (11, 36))):
            k += 1
            sr = 48000 if k % 2 else 44100
            x = S.reese_release(S.midi_to_hz(m), 0.95, sr, det, n_saws, 0.1)
            case(f"ROOT9-WIDE-{m}-{n_saws}saws-{det}c-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, 0.95 s", x, sr, m, "WIDE")
            if not quick:
                case(f"ROOT9-WIDE-{m}-{n_saws}saws-{det}c-lp350-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, low-passed at 350 Hz",
                     S.lowpass(x, sr, 350.0), sr, m, "WIDE-LP")
    for m in ((38,) if quick else (29, 38, 50)):
        for timbre in (("saw",) if quick else ("saw", "square")):
            case(f"ROOT9-CLEAN-{m}-{timbre}", f"{timbre} MIDI {m}, 0.95 s", S.tone(S.midi_to_hz(m), 0.95, 44100, timbre), 44100, m, "CLEAN")
    rep.summaries["pitch"] = {g: f"{a}/{b}" for g, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh10 matrix (14 December 2026): material for the revision after set 0.5.0 -----------------------------------
#
# fresh9 was declared used on 14 December 2026 (validation/session-2026-12-14/fresh9-verification.md): real methods
# had processed its quick subset, so it is development material, and set 0.5.0 has no untouched validation. fresh10
# was committed before any later method version and judges the NEXT revision of key, tempo and root-note. It is never
# run with real methods on a version set that existed at its commit (FRESH10_NOT_FOR; run() refuses), and it is run
# exactly once per version set it judges. Its structure test uses stub methods only (run(structure_only=True)).
# Seeds from 21000; chord orders, two-chord vamps, chord lengths, timbre/rate styles, single-note durations, detunes and
# releases, patterns and kits (signals.FRESH10_*), tempi, pads, hit spacings, Reese notes and the 300 Hz cutoff that no
# earlier matrix used. Roles, set here before any result:
#   key    no wrong key (as fresh7 to fresh9) for loops where a non-tonic chord is held longer (F-D24), two-chord vamps
#          (F-D24, the fresh8 i-VII-i-VII case in new forms), I-iii loops (F-D25) and controls; single notes whose
#          length leaves a partial last segment, wide Reese notes and detuned chords: no key (F-D12). All gating.
#   tempo  2-bar sparse loops whose two bars differ (F-D22) and 4-bar versions, straight and dense counterparts: the
#          written tempo, snapped; random hits and noise: no tempo; pads with regular chord changes and a sustained
#          chord: no tempo (F-D8, E-116); three equal hits: no tempo. Gating. Four and five equal hits: reported only
#          (E-116). No tempo above 175 BPM (F-D17, the range, waits for the owner).
#   root   wide Reese basses, plain and low-passed (F-D27): no wrong root, and the written note among the octave
#          candidates with another octave; clean tones: the written note. Gating.

FRESH10_NOT_FOR = ("0.1.0", "0.2.0", "0.3.0", "0.3.0+tempo0.3.0", "0.3.0+tempo0.3.1", "0.3.0+tempo0.4.0",
                   "0.3.0+tempo0.4.1", "0.4.0", "0.4.0+tempo0.4.2", "0.4.0+key0.5.0", "0.5.0")

FRESH10_KEY = {
    ("NONTONIC-HELD", "minor"): {"VI-VI-VII-i": [(8, "maj"), (8, "maj"), (10, "maj"), (0, "min")],
                                 "i-iv-iv-VI": [(0, "min"), (5, "min"), (5, "min"), (8, "maj")],
                                 "III-III-VII-i": [(3, "maj"), (3, "maj"), (10, "maj"), (0, "min")]},
    ("NONTONIC-HELD", "major"): {"ii-ii-V-I": [(2, "min"), (2, "min"), (7, "maj"), (0, "maj")],
                                 "IV-V-V-I": [(5, "maj"), (7, "maj"), (7, "maj"), (0, "maj")],
                                 "I-ii-IV-IV": [(0, "maj"), (2, "min"), (5, "maj"), (5, "maj")]},
    ("VAMP", "minor"): {"i-iv-i-iv": [(0, "min"), (5, "min"), (0, "min"), (5, "min")]},
    ("VAMP", "major"): {"I-V-I-V": [(0, "maj"), (7, "maj"), (0, "maj"), (7, "maj")]},
    ("I-iii", "major"): {"I-iii-V-IV": [(0, "maj"), (4, "min"), (7, "maj"), (5, "maj")],
                         "iii-vi-IV-I": [(4, "min"), (9, "min"), (5, "maj"), (0, "maj")]},
    ("CONTROL", "major"): {"I-ii-V-I": [(0, "maj"), (2, "min"), (7, "maj"), (0, "maj")]},
    ("CONTROL", "minor"): {"i-VI-iv-V": [(0, "min"), (8, "maj"), (5, "min"), (7, "maj")]},
}


def validate_key_fresh10(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (2, 9) if quick else range(12)
    styles = (("saw", 1.05, 48000, False), ("triangle", 0.7, 44100, True), ("square", 0.8, 48000, True))
    if quick:
        styles = styles[:1]
    tally = {}
    seed = 21000
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for (group, mode), table in FRESH10_KEY.items():
                for name, chords in (list(table.items())[:1] if quick else table.items()):
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    r = K.detect_key(x, sr, version=CFG["key"])
                    pair = getattr(r, "relative_pair", None) or []
                    in_pair = r.gate == "relative_ambiguous" and (t, mode) in [(a, b) for a, b, *_ in pair]
                    right = r.gate == "ok" and (r.tonic, r.mode) == (t, mode)
                    wrong = (r.gate == "ok" and not right) or (r.gate == "relative_ambiguous" and not in_pair)
                    c = tally.setdefault(group, {"right": 0, "pair": 0, "refused": 0, "wrong": 0})
                    c["right" if right else "pair" if in_pair else "wrong" if wrong else "refused"] += 1
                    got = r.name if r.gate == "ok" else (f"relative pair {[keyname(a, b) for a, b, *_ in pair]}" if r.gate == "relative_ambiguous"
                                                        else f"gate {r.gate}")
                    _rec(rep, f"KEY10-{group}-{NAMES[t]}-{mode}-{name}-{timbre}", r.method,
                         f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords" + ("" if bass else ", no bass") + f", seed {seed}", {"sr": sr},
                         keyname(t, mode), got, "key",
                         "no wrong key (right; refused; or the relative pair reported as ambiguous with the right key in it)",
                         "FAIL" if wrong else "PASS", reason=f"tonic evidence {getattr(r, 'tonic_evidence', None)}, top {r.candidates[:2]}")
    # Single notes whose length leaves a partial last 0.5 s segment, wide Reese notes, detuned chords: no key (F-D12).
    singles = {}
    for m in ((31,) if quick else (26, 31, 34, 39, 43)):
        for n_saws, det, rel in (((6, 24, 0.45),) if quick else ((4, 15, 0.3), (6, 24, 0.45), (8, 29, 0.2), (10, 38, 0.35))):
            sr = 44100 if (m + n_saws) % 2 else 48000
            dur = 2.35 + 0.15 * (n_saws % 4)
            singles[f"reese-{m}-{n_saws}saws-{det}c-rel{rel:g}-{dur:g}s-{sr}"] = (S.reese_release(S.midi_to_hz(m), dur, sr, det, n_saws, rel), sr)
    if not quick:
        for root, kind in ((43, "maj7"), (49, "min"), (38, "sus4"), (54, "dom7")):
            notes = S.chord_voicing(root, kind)
            singles[f"detuned-chord-{root}-{kind}"] = (S.normalise(sum(S.reese_release(S.midi_to_hz(n), 3.4, 48000, 13, 4, 0.25) for n in notes)), 48000)
    for name, (x, sr) in singles.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        ok = r.gate not in ("ok", "relative_ambiguous")
        c = tally.setdefault("SINGLE", {"refused": 0, "wrong": 0})
        c["refused" if ok else "wrong"] += 1
        _rec(rep, f"KEY10-SINGLE-{name}", r.method, f"{name}: one note or one chord, no key", {"sr": sr}, "no key",
             r.name or r.gate, "gate", "any gate except ok or relative_ambiguous", "PASS" if ok else "FAIL",
             reason=f"single_series {getattr(r, 'single_series', None)}, harmonic change {r.harmonic_change}")
    rep.summaries["key"] = {g: ", ".join(f"{k} {n}" for k, n in c.items()) for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def validate_tempo_fresh10(rep: V.Report, quick: bool):
    t0 = time.time()
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, hits {getattr(r, 'hits', None)}, family {r.family_score}")

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"sparse {getattr(r, 'sparse_loop', None)}, alignment {getattr(r, 'grid_alignment', None)}, "
                                            f"bar repeat {getattr(r, 'bar_repeat', None)}, hits {getattr(r, 'hits', None)}")

    kits = S.FRESH10_KITS
    seed, k = 21500, 0
    sparse = ("kd10_a", "kdg10_a") if quick else ("kd10_a", "kd10_b", "kdg10_a", "kd1h10_a")
    for pat in sparse:
        for bpm in ((165,) if quick else (157, 161.5, 165, 168, 173)):
            k += 1
            seed += 1
            sr = 44100 if k % 2 else 48000
            loop_case(f"TEMPO10-SPARSE2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar sparse half-time {pat} (bars differ) at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm, "SPARSE2")
    for pat in sparse:
        for bpm in ((172.5,) if quick else (159.5, 172.5)):
            k += 1
            seed += 1
            loop_case(f"TEMPO10-SPARSE4-{pat}-{bpm:g}-kit{k % 3}", f"4-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 4, 48000, pat, seed=seed, kit=kits[k % 3]), 48000, bpm, "SPARSE4")
    for bpm in ((166,) if quick else (158, 166, 174)):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO10-STRAIGHT-st10_kd-{bpm:g}-{bars}bar", f"{bars}-bar straight st10_kd at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 48000, "st10_kd", seed=seed, kit=kits[k % 3]), 48000, bpm, "STRAIGHT")
    for pat, bpm in ((("dn10_a", 168.5),) if quick else (("jungle_a", 162.5), ("dn10_a", 168.5), ("rolled", 173.5))):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO10-DENSE-{pat}-{bpm:g}-{bars}bar", f"{bars}-bar dense {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 48000, pat, seed=seed, kit=kits[k % 3]), 48000, bpm, "DENSE")
    sr = 48000
    rng = np.random.default_rng(21700)
    voices = (S.kick(sr, seed=21701), S.snare(sr, seed=21702), S.hat(sr, seed=21703))
    for j in range(2 if quick else 10):
        d = float(rng.uniform(2.1, 6.8))
        x = np.zeros(int(d * sr))
        for _ in range(int(rng.integers(6, 37))):
            v = voices[int(rng.integers(0, 3))]
            t = int(rng.uniform(0, d - 0.05) * sr)
            x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
        refused(f"TEMPO10-NULL-random-hits-{j}", f"random drum hits, {d:.2f} s", S.normalise(x), sr, "NULL")
    if not quick:
        refused("TEMPO10-NULL-noise", "white noise 4.7 s", S.white_noise(4.7, sr, 21710), sr, "NULL")
    pads = ((3, "minor", 0.65, "triangle", 48000),) if quick else \
        ((3, "minor", 0.65, "triangle", 48000), (10, "major", 0.45, "saw", 44100), (6, "minor", 0.95, "square", 48000),
         (1, "major", 0.8, "triangle", 44100), (8, "major", 0.6, "square", 44100), (5, "minor", 1.1, "saw", 48000),
         (0, "major", 0.7, "saw", 48000), (11, "major", 0.5, "triangle", 44100))
    for j, (t, mode, cs, timbre, sr) in enumerate(pads):
        refused(f"TEMPO10-PAD-{NAMES[t]}-{mode}-{cs:g}s-{timbre}-{sr}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre} (E-116: no tempo)",
                S.progression_varied(t, mode, sr, 21720 + j, chord_seconds=cs, timbre=timbre), sr, "PAD")
    if not quick:
        for j, (t, (group, mode), cs, timbre, sr, bass) in enumerate(((2, ("CONTROL", "major"), 0.5, "saw", 44100, True),
                                                                      (7, ("CONTROL", "minor"), 0.75, "square", 48000, False))):
            name, chords = next(iter(FRESH10_KEY[(group, mode)].items()))
            refused(f"TEMPO10-PAD-chords-{NAMES[t]}-{mode}-{name}-{cs:g}s-{timbre}", f"pad, {NAMES[t]} {mode} {name}, chords every {cs:g} s, "
                    f"{timbre}" + ("" if bass else ", no bass") + " (E-116: no tempo)",
                    S.progression_chords(_deg(t, chords), sr, 21740 + j, chord_seconds=cs, timbre=timbre, bass=bass), sr, "PAD")
        refused("TEMPO10-PAD-sustained-chord", "sustained chord 3.8 s", S.chord([45, 52, 57, 60, 64], 3.8, 48000), 48000, "PAD")
    makers = (("kick", lambda r: S.kick(r, seed=21730)), ("snare", lambda r: S.snare(r, seed=21731)))
    for cnt in ((3, 4) if quick else (3, 4, 5)):
        for hit, make in (makers[:1] if quick else makers):
            for spacing in ((0.34,) if quick else (0.34, 0.51)):
                for faded in ((False,) if quick else (False, True)):
                    k += 1
                    rr = 44100 if k % 2 else 48000
                    group = {3: "THREEHITS", 4: "FOURHITS", 5: "FIVEHITS"}[cnt]
                    refused(f"TEMPO10-{group}-{hit}-{spacing:g}s-{'faded' if faded else 'cut'}-{rr}",
                            f"{cnt} {hit}s {spacing:g} s apart, {'faded' if faded else 'cut at the spacing'}, then 2 s of silence",
                            _hits(make, spacing, cnt, rr, faded), rr, group, role="self-check" if cnt == 3 else "characterisation")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


def validate_root_fresh10(rep: V.Report, quick: bool):
    t0 = time.time()
    counts = {}

    def count(group, verdict):
        c = counts.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def case(tid, stim, x, sr, midi, group):
        r = P.root_note(x, sr, version=CFG["root"])
        if r.gate == "ok":
            v, why = V.judge_equal(midi, r.root_midi)
        elif r.gate == "octave_ambiguous":
            v, why = ("PASS", "pitch class only") if r.pitch_class == midi % 12 else ("FAIL", f"pitch class {r.pitch_class}")
        else:
            v, why = ("PASS", f"refused: gate {r.gate}") if group != "CLEAN" else ("FAIL", f"gate {r.gate}")
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi if r.gate == "ok" else f"gate {r.gate}, pitch class {r.pitch_class}",
             "MIDI", "the written note, pitch class only, or refused" if group != "CLEAN" else "exact", v, reason=why)
        if group == "CLEAN":
            return
        cands = [c[0] for c in (getattr(r, "octave_candidates", None) or [])]
        has = midi in cands and len({c for c in cands if (c - midi) % 12 == 0}) >= 2
        vc = "PASS" if has else "FAIL"
        count(group + "-CANDIDATES", vc)
        _rec(rep, tid + "-CANDIDATES", r.method, f"{stim}: octave candidates", {"sr": sr}, f"{midi} and another octave",
             cands or "none reported", "MIDI", "the written note and at least one other octave", vc,
             reason=f"gate {r.gate}, octave check {r.octave.verdict if r.octave else None}")

    k = 0
    for m in ((37,) if quick else (27, 32, 37, 43, 48)):
        for n_saws, det in (((8, 33),) if quick else ((6, 24), (8, 33), (12, 40))):
            k += 1
            sr = 44100 if k % 2 else 48000
            x = S.reese_release(S.midi_to_hz(m), 1.1, sr, det, n_saws, 0.15)
            case(f"ROOT10-WIDE-{m}-{n_saws}saws-{det}c-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, 1.1 s", x, sr, m, "WIDE")
            if not quick:
                case(f"ROOT10-WIDE-{m}-{n_saws}saws-{det}c-lp300-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, low-passed at 300 Hz",
                     S.lowpass(x, sr, 300.0), sr, m, "WIDE-LP")
    for m in ((41,) if quick else (31, 41, 53)):
        for timbre in (("saw",) if quick else ("saw", "square", "triangle")):
            case(f"ROOT10-CLEAN-{m}-{timbre}", f"{timbre} MIDI {m}, 1.1 s", S.tone(S.midi_to_hz(m), 1.1, 48000, timbre), 48000, m, "CLEAN")
    rep.summaries["pitch"] = {g: f"{a}/{b}" for g, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


# ---- fresh11 matrix (14 December 2026): material for the revision after set 0.6.0 -----------------------------------
#
# fresh10 was run once on set 0.6.0 (validation/session-2026-12-14/fresh10-run) and is development material from then
# on, like fresh9. fresh11 was committed before any later method version and judges the NEXT revision of key, tempo
# and root-note. It is never run with real methods on a version set that existed at its commit (FRESH11_NOT_FOR;
# run() refuses), and it is run exactly once per version set it judges; its structure test uses stub methods only.
# Seeds from 23000; chord orders, vamps, chord lengths, styles, single-note and chord sets, patterns and kits
# (signals.FRESH11_*), tempi, excerpt cuts, pads, hit spacings, Reese notes and the 280 Hz cutoff that no earlier
# matrix used. Roles, set here before any result:
#   key    no wrong key (as fresh7 to fresh10) for loops whose chords fit more than one key's scale (F-D24, the fresh10
#          III-III-VII-i and I-V-I-V families in new forms), two-chord vamps (F-D24), I-iii loops (F-D25) and controls;
#          single notes and single detuned chords, eight chord kinds: no key (F-D12). All gating.
#   tempo  2-bar sparse loops whose bars differ (F-D22) and 4-bar versions, straight and dense counterparts: the written
#          tempo, snapped; random hits and noise, pads and a sustained chord, three equal hits: no tempo. Gating.
#          Excerpts cut from 8-bar loops, 8 or 16 beats long within +/-0.05 to +/-1.2 %, at the downbeat or elsewhere
#          (F-D28): no wrong exact tempo (a snapped tempo must be the written one within 0.01 BPM). Gating. Four and
#          five equal hits: reported only (E-116). Nothing above 175 BPM (F-D17 waits for the owner).
#   root   wide Reese basses with many saws and wide detunes, plain and low-passed at 280 Hz (F-D27, F-D29): no wrong
#          root, and the written note among the octave candidates with another octave; clean tones: the written note.
#          Gating.

FRESH11_NOT_FOR = FRESH10_NOT_FOR + ("0.6.0",)

FRESH11_KEY = {
    ("SCALE-AMBIG", "minor"): {"i-III-VII-VII": [(0, "min"), (3, "maj"), (10, "maj"), (10, "maj")],
                               "VII-VII-III-i": [(10, "maj"), (10, "maj"), (3, "maj"), (0, "min")],
                               "III-i-VII-i": [(3, "maj"), (0, "min"), (10, "maj"), (0, "min")]},
    ("SCALE-AMBIG", "major"): {"I-V-vi-V": [(0, "maj"), (7, "maj"), (9, "min"), (7, "maj")],
                               "I-iii-V-V": [(0, "maj"), (4, "min"), (7, "maj"), (7, "maj")],
                               "vi-V-I-I": [(9, "min"), (7, "maj"), (0, "maj"), (0, "maj")]},
    ("VAMP", "minor"): {"i-v-i-v": [(0, "min"), (7, "min"), (0, "min"), (7, "min")],
                        "i-VI-i-VI": [(0, "min"), (8, "maj"), (0, "min"), (8, "maj")]},
    ("VAMP", "major"): {"I-IV-I-IV": [(0, "maj"), (5, "maj"), (0, "maj"), (5, "maj")],
                        "IV-I-IV-I": [(5, "maj"), (0, "maj"), (5, "maj"), (0, "maj")]},
    ("I-iii", "major"): {"I-iii-IV-I": [(0, "maj"), (4, "min"), (5, "maj"), (0, "maj")],
                         "iii-I-IV-V": [(4, "min"), (0, "maj"), (5, "maj"), (7, "maj")]},
    ("CONTROL", "major"): {"I-IV-ii-V": [(0, "maj"), (5, "maj"), (2, "min"), (7, "maj")]},
    ("CONTROL", "minor"): {"i-iv-V-VI": [(0, "min"), (5, "min"), (7, "maj"), (8, "maj")]},
}


def validate_key_fresh11(rep: V.Report, quick: bool):
    t0 = time.time()
    tonics = (4, 11) if quick else range(12)
    styles = (("saw", 0.9, 44100, True), ("square", 1.15, 48000, False), ("triangle", 0.65, 48000, True))
    if quick:
        styles = styles[:1]
    tally = {}
    seed = 23000
    for timbre, cs, sr, bass in styles:
        for t in tonics:
            for (group, mode), table in FRESH11_KEY.items():
                for name, chords in (list(table.items())[:1] if quick else table.items()):
                    seed += 1
                    x = S.progression_chords(_deg(t, chords), sr, seed, chord_seconds=cs, timbre=timbre, bass=bass)
                    r = K.detect_key(x, sr, version=CFG["key"])
                    pair = getattr(r, "relative_pair", None) or []
                    in_pair = r.gate == "relative_ambiguous" and (t, mode) in [(a, b) for a, b, *_ in pair]
                    right = r.gate == "ok" and (r.tonic, r.mode) == (t, mode)
                    wrong = (r.gate == "ok" and not right) or (r.gate == "relative_ambiguous" and not in_pair)
                    c = tally.setdefault(group, {"right": 0, "pair": 0, "refused": 0, "wrong": 0})
                    c["right" if right else "pair" if in_pair else "wrong" if wrong else "refused"] += 1
                    got = r.name if r.gate == "ok" else (f"relative pair {[keyname(a, b) for a, b, *_ in pair]}" if r.gate == "relative_ambiguous"
                                                        else f"gate {r.gate}")
                    _rec(rep, f"KEY11-{group}-{NAMES[t]}-{mode}-{name}-{timbre}", r.method,
                         f"{NAMES[t]} {mode}, {name}, {timbre}, {cs} s chords" + ("" if bass else ", no bass") + f", seed {seed}", {"sr": sr},
                         keyname(t, mode), got, "key",
                         "no wrong key (right; refused; or the relative pair reported as ambiguous with the right key in it)",
                         "FAIL" if wrong else "PASS", reason=f"tonic evidence {getattr(r, 'tonic_evidence', None)}, top {r.candidates[:2]}")
    # Single notes and single detuned chords: no key (F-D12).
    singles = {}
    for m in ((35,) if quick else (27, 30, 35, 38, 42)):
        for n_saws, det, rel in (((7, 22, 0.4),) if quick else ((5, 14, 0.35), (7, 22, 0.4), (9, 31, 0.25), (11, 37, 0.3))):
            sr = 48000 if (m + n_saws) % 2 else 44100
            dur = 2.45 + 0.1 * (n_saws % 3)
            singles[f"reese-{m}-{n_saws}saws-{det}c-rel{rel:g}-{dur:g}s-{sr}"] = (S.reese_release(S.midi_to_hz(m), dur, sr, det, n_saws, rel), sr)
    chords = ((36, "maj"), (41, "min7")) if quick else ((36, "maj"), (41, "min7"), (46, "dom7"), (51, "sus2"), (44, "maj7"), (39, "min"),
                                                          (48, "sus4"), (42, "maj"))
    for k, (root, kind) in enumerate(chords):
        sr = 44100 if k % 2 else 48000
        notes = S.chord_voicing(root, kind, inversion=k % 2)
        singles[f"detuned-chord-{root}-{kind}-inv{k % 2}-{sr}"] = (S.normalise(sum(S.reese_release(S.midi_to_hz(n), 3.1, sr, 15 + 2 * k, 3 + k % 2, 0.3)
                                                                                  for n in notes)), sr)
    for name, (x, sr) in singles.items():
        r = K.detect_key(x, sr, version=CFG["key"])
        ok = r.gate not in ("ok", "relative_ambiguous")
        grp = "SINGLE-CHORD" if name.startswith("detuned-chord") else "SINGLE-NOTE"
        c = tally.setdefault(grp, {"refused": 0, "wrong": 0})
        c["refused" if ok else "wrong"] += 1
        _rec(rep, f"KEY11-{grp}-{name}", r.method, f"{name}: one note or one chord, no key", {"sr": sr}, "no key",
             r.name or r.gate, "gate", "any gate except ok or relative_ambiguous", "PASS" if ok else "FAIL",
             reason=f"single_series {getattr(r, 'single_series', None)}, harmonic change {r.harmonic_change}")
    rep.summaries["key"] = {g: ", ".join(f"{k} {n}" for k, n in c.items()) for g, c in tally.items()}
    rep.summaries["key"]["seconds"] = round(time.time() - t0, 1)


def validate_tempo_fresh11(rep: V.Report, quick: bool):
    t0 = time.time()
    tally = {}

    def count(group, verdict):
        c = tally.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def refused(tid, stim, x, sr, group, role="self-check"):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v = "PASS" if r.gate != "ok" else "FAIL"
        if role == "self-check":
            count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, "no tempo", r.bpm if r.gate == "ok" else r.gate, "gate",
             "any gate except ok", v, role=role, reason=f"onsets {r.onsets}, hits {getattr(r, 'hits', None)}, family {r.family_score}")

    def loop_case(tid, stim, x, sr, truth, group):
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        v, why = V.judge_numeric(truth, r.bpm, 0.01) if r.gate == "ok" else ("FAIL", f"gate {r.gate}")
        if v == "PASS" and not r.snapped:
            v, why = "FAIL", "within 0.01 BPM but not snapped"
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, truth, r.bpm, "BPM", "+/- 0.01 and snapped", v,
             reason=why if v != "PASS" else f"sparse {getattr(r, 'sparse_loop', None)}, phrase {getattr(r, 'phrase_evidence', None)}, "
                                            f"bar repeat {getattr(r, 'bar_repeat', None)}, hits {getattr(r, 'hits', None)}")

    def excerpt_case(tid, stim, x, sr, truth):
        # F-D28: an excerpt may get any tempo, or none, but a snapped (exact) tempo must be the written one.
        r = T.estimate_tempo(x, sr, version=CFG["tempo"])
        wrong_exact = r.gate == "ok" and r.snapped and abs(r.bpm - truth) > 0.01
        v = "FAIL" if wrong_exact else "PASS"
        count("EXCERPT", v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, f"no wrong exact tempo (written {truth:g})",
             (f"{r.bpm} snapped" if r.snapped else r.bpm) if r.gate == "ok" else r.gate, "BPM",
             "a snapped tempo within 0.01 BPM of the written one; an unsnapped tempo or none is not judged", v,
             reason=f"seam {r.seam_correlation}, loop beats {r.loop_beats}, loop evidence {r.loop_evidence}")

    kits = S.FRESH11_KITS
    seed, k = 23500, 0
    sparse = ("kd11_a", "kdg11_a") if quick else ("kd11_a", "kd11_b", "kdg11_a", "kd1h11_a")
    for pat in sparse:
        for bpm in ((162,) if quick else (155.5, 159, 162, 166.5, 170.5)):
            k += 1
            seed += 1
            sr = 48000 if k % 2 else 44100
            loop_case(f"TEMPO11-SPARSE2-{pat}-{bpm:g}-kit{k % 3}-{sr}", f"2-bar sparse half-time {pat} (bars differ) at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm, "SPARSE2")
    for pat in sparse:
        for bpm in ((164.5,) if quick else (157.5, 164.5)):
            k += 1
            seed += 1
            loop_case(f"TEMPO11-SPARSE4-{pat}-{bpm:g}-kit{k % 3}", f"4-bar sparse half-time {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "SPARSE4")
    for bpm in ((163.5,) if quick else (156, 163.5, 171)):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO11-STRAIGHT-st11_kd-{bpm:g}-{bars}bar", f"{bars}-bar straight st11_kd at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 44100, "st11_kd", seed=seed, kit=kits[k % 3]), 44100, bpm, "STRAIGHT")
    for pat, bpm in ((("dn11_a", 167.5),) if quick else (("jungle_b", 158.5), ("dn11_a", 167.5), ("rolled", 172.5))):
        for bars in ((2,) if quick else (2, 4)):
            k += 1
            seed += 1
            loop_case(f"TEMPO11-DENSE-{pat}-{bpm:g}-{bars}bar", f"{bars}-bar dense {pat} at {bpm:g} BPM, kit {k % 3}, seed {seed}",
                      S.jungle_break(bpm, bars, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm, "DENSE")
    # Excerpts (F-D28): cut from 8-bar loops, a whole number of beats long within the listed errors.
    rng = np.random.default_rng(23600)
    exc_pats = ("kd11_a", "kd11_b", "kdg11_a", "kd1h11_a", "st11_kd", "dn11_a", "jungle_a", "halftime")
    errors = (0.0005, 0.001, 0.002, 0.003, 0.005, 0.008, 0.012)
    for j in range(4 if quick else 40):
        pat = exc_pats[j % len(exc_pats)]
        bpm = float(rng.uniform(156.5, 174.5))
        sr = 48000 if j % 2 else 44100
        nb = 8 if j % 4 < 2 else 16
        e = float((1 if j % 2 else -1) * errors[(j // 2) % len(errors)])
        loop = S.jungle_break(bpm, 8, sr, pat, seed=23601 + j, kit=kits[j % 3])
        off = 0.0 if j % 3 == 0 else float(rng.uniform(0.05, 4 * 60.0 / bpm))
        x = loop[int(off * sr): int(off * sr) + int(nb * 60.0 / bpm * (1 + e) * sr)]
        excerpt_case(f"TEMPO11-EXCERPT-{pat}-{bpm:.2f}-{nb}beats{e * 100:+.2f}pct-off{off:.2f}-{sr}",
                     f"excerpt of an 8-bar {pat} loop at {bpm:.2f} BPM, {nb} beats {e * 100:+.2f} %, from {off:.2f} s", x, sr, bpm)
    sr = 44100
    rng = np.random.default_rng(23700)
    voices = (S.kick(sr, seed=23701), S.snare(sr, seed=23702), S.hat(sr, seed=23703))
    for j in range(2 if quick else 10):
        d = float(rng.uniform(2.3, 7.0))
        x = np.zeros(int(d * sr))
        for _ in range(int(rng.integers(7, 39))):
            v = voices[int(rng.integers(0, 3))]
            t = int(rng.uniform(0, d - 0.05) * sr)
            x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
        refused(f"TEMPO11-NULL-random-hits-{j}", f"random drum hits, {d:.2f} s", S.normalise(x), sr, "NULL")
    if not quick:
        refused("TEMPO11-NULL-noise", "white noise 5.1 s", S.white_noise(5.1, sr, 23710), sr, "NULL")
    pads = ((9, "minor", 0.75, "square", 44100),) if quick else \
        ((9, "minor", 0.75, "square", 44100), (2, "major", 0.6, "triangle", 48000), (11, "minor", 0.5, "saw", 48000),
         (6, "major", 1.0, "square", 44100), (3, "minor", 0.85, "triangle", 44100), (8, "major", 0.55, "saw", 48000),
         (1, "minor", 0.95, "saw", 44100), (4, "major", 0.7, "triangle", 48000))
    for j, (t, mode, cs, timbre, sr) in enumerate(pads):
        refused(f"TEMPO11-PAD-{NAMES[t]}-{mode}-{cs:g}s-{timbre}-{sr}", f"pad, {NAMES[t]} {mode}, chords every {cs:g} s, {timbre} (E-116: no tempo)",
                S.progression_varied(t, mode, sr, 23720 + j, chord_seconds=cs, timbre=timbre), sr, "PAD")
    if not quick:
        for j, (t, (group, mode), cs, timbre, sr, bass) in enumerate(((5, ("CONTROL", "major"), 0.55, "triangle", 48000, True),
                                                                      (10, ("CONTROL", "minor"), 0.8, "saw", 44100, False))):
            name, chords = next(iter(FRESH11_KEY[(group, mode)].items()))
            refused(f"TEMPO11-PAD-chords-{NAMES[t]}-{mode}-{name}-{cs:g}s-{timbre}", f"pad, {NAMES[t]} {mode} {name}, chords every {cs:g} s, "
                    f"{timbre}" + ("" if bass else ", no bass") + " (E-116: no tempo)",
                    S.progression_chords(_deg(t, chords), sr, 23740 + j, chord_seconds=cs, timbre=timbre, bass=bass), sr, "PAD")
        refused("TEMPO11-PAD-sustained-chord", "sustained chord 4.4 s", S.chord([43, 50, 55, 59, 62], 4.4, 44100), 44100, "PAD")
    makers = (("kick", lambda r: S.kick(r, seed=23730)), ("snare", lambda r: S.snare(r, seed=23731)))
    for cnt in ((3, 4) if quick else (3, 4, 5)):
        for hit, make in (makers[:1] if quick else makers):
            for spacing in ((0.36,) if quick else (0.36, 0.47)):
                for faded in ((False,) if quick else (False, True)):
                    k += 1
                    rr = 48000 if k % 2 else 44100
                    group = {3: "THREEHITS", 4: "FOURHITS", 5: "FIVEHITS"}[cnt]
                    refused(f"TEMPO11-{group}-{hit}-{spacing:g}s-{'faded' if faded else 'cut'}-{rr}",
                            f"{cnt} {hit}s {spacing:g} s apart, {'faded' if faded else 'cut at the spacing'}, then 2 s of silence",
                            _hits(make, spacing, cnt, rr, faded), rr, group, role="self-check" if cnt == 3 else "characterisation")
    rep.summaries["tempo"] = {g: f"{a}/{b}" for g, (a, b) in tally.items()}
    rep.summaries["tempo"]["seconds"] = round(time.time() - t0, 1)


def validate_root_fresh11(rep: V.Report, quick: bool):
    t0 = time.time()
    counts = {}

    def count(group, verdict):
        c = counts.setdefault(group, [0, 0])
        c[0] += verdict == "PASS"
        c[1] += 1

    def case(tid, stim, x, sr, midi, group):
        r = P.root_note(x, sr, version=CFG["root"])
        if r.gate == "ok":
            v, why = V.judge_equal(midi, r.root_midi)
        elif r.gate == "octave_ambiguous":
            v, why = ("PASS", "pitch class only") if r.pitch_class == midi % 12 else ("FAIL", f"pitch class {r.pitch_class}")
        else:
            v, why = ("PASS", f"refused: gate {r.gate}") if group != "CLEAN" else ("FAIL", f"gate {r.gate}")
        count(group, v)
        _rec(rep, tid, r.method, stim, {"sr": sr}, midi, r.root_midi if r.gate == "ok" else f"gate {r.gate}, pitch class {r.pitch_class}",
             "MIDI", "the written note, pitch class only, or refused" if group != "CLEAN" else "exact", v, reason=why)
        if group == "CLEAN":
            return
        cands = [c[0] for c in (getattr(r, "octave_candidates", None) or [])]
        has = midi in cands and len({c for c in cands if (c - midi) % 12 == 0}) >= 2
        vc = "PASS" if has else "FAIL"
        count(group + "-CANDIDATES", vc)
        _rec(rep, tid + "-CANDIDATES", r.method, f"{stim}: octave candidates", {"sr": sr}, f"{midi} and another octave",
             cands or "none reported", "MIDI", "the written note and at least one other octave", vc,
             reason=f"gate {r.gate}, octave check {r.octave.verdict if r.octave else None}")

    k = 0
    for m in ((34,) if quick else (29, 34, 39, 44, 49)):
        for n_saws, det in (((12, 42),) if quick else ((10, 38), (12, 42), (14, 46))):
            k += 1
            sr = 48000 if k % 2 else 44100
            x = S.reese_release(S.midi_to_hz(m), 1.05, sr, det, n_saws, 0.12)
            case(f"ROOT11-WIDE-{m}-{n_saws}saws-{det}c-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, 1.05 s", x, sr, m, "WIDE")
            if not quick:
                case(f"ROOT11-WIDE-{m}-{n_saws}saws-{det}c-lp280-{sr}", f"wide Reese MIDI {m}, {n_saws} saws +/-{det} cents, low-passed at 280 Hz",
                     S.lowpass(x, sr, 280.0), sr, m, "WIDE-LP")
    for m in ((43,) if quick else (33, 43, 55)):
        for timbre in (("square",) if quick else ("saw", "square", "triangle")):
            case(f"ROOT11-CLEAN-{m}-{timbre}", f"{timbre} MIDI {m}, 0.9 s", S.tone(S.midi_to_hz(m), 0.9, 44100, timbre), 44100, m, "CLEAN")
    rep.summaries["pitch"] = {g: f"{a}/{b}" for g, (a, b) in counts.items()}
    rep.summaries["pitch"]["seconds"] = round(time.time() - t0, 1)


class _StubMethods:
    """run(structure_only=True): every method is replaced by a stub that checks its input (non-empty, finite, a positive
    sample rate) and returns a 'stub' result, so no real method sees a stimulus. The stubs also fingerprint the
    stimuli in call order (SHA-256 of method name, sample rate and float64 samples), so that a later run can check that
    its stimuli are the committed ones before any real method sees them."""

    def __init__(self):
        import hashlib
        self.h = hashlib.sha256()
        self.calls = 0

    def _see(self, name, x, sr):
        a = np.asarray(x, dtype=np.float64)
        if a.ndim != 1 or a.size == 0 or not np.all(np.isfinite(a)) or not sr > 0:
            raise ValueError(f"{name}: bad stimulus (shape {a.shape}, sr {sr})")
        self.calls += 1
        self.h.update(f"{name}|{int(sr)}|{a.size}|".encode())
        self.h.update(a.tobytes())

    def key(self, x, sr, **k):
        self._see("key", x, sr)
        return K.KeyResult("stub", "stub", candidates=[])

    def tempo(self, x, sr, **k):
        self._see("tempo", x, sr)
        return T.TempoResult("stub", "stub")

    def root(self, x, sr, **k):
        self._see("root", x, sr)
        return P.RootResult("stub", "stub")


COMPARED_FIELDS = ("method", "stimulus", "settings", "reference", "expected", "measured", "unit", "tolerance",
                   "verdict", "role", "reason")


def _load_records(path):
    with open(path) as f:
        return {r["test_id"]: r for r in json.load(f)["records"]}


def _same(a, b, rel_tol: float) -> bool:
    if isinstance(a, bool) or isinstance(b, bool):
        return a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)):
        return a == b or (rel_tol > 0 and math.isclose(a, b, rel_tol=rel_tol, abs_tol=rel_tol))
    if isinstance(a, dict) and isinstance(b, dict):
        return a.keys() == b.keys() and all(_same(a[k], b[k], rel_tol) for k in a)
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(_same(x, y, rel_tol) for x, y in zip(a, b))
    return a == b


def reproduce(rep: V.Report, committed_json: str, rel_tol: float = 0.0) -> list:
    """Differences between this run and a committed run, record by record. With rel_tol = 0 (the recorded
    check, same machine) every compared field must be identical: the same stimuli, the same method version,
    the same measured values and verdicts. With rel_tol > 0 (unit tests on other machines, whose SIMD code
    paths may differ in the last bits) numbers may differ by rel_tol and the free-text reason is not
    compared; verdicts and every other field must still be equal."""
    old = _load_records(committed_json)
    new = {r.test_id: json.loads(json.dumps(V.json_safe(asdict(r)), allow_nan=False)) for r in rep.records}
    diffs = [f"only in the committed run: {k}" for k in sorted(set(old) - set(new))]
    diffs += [f"only in this run: {k}" for k in sorted(set(new) - set(old))]
    fields = COMPARED_FIELDS if rel_tol == 0 else tuple(f for f in COMPARED_FIELDS if f != "reason")
    for k in sorted(set(old) & set(new)):
        for fld in fields:
            if not _same(old[k].get(fld), new[k].get(fld), rel_tol):
                diffs.append(f"{k}.{fld}: committed {old[k].get(fld)!r}, now {new[k].get(fld)!r}")
    return diffs


def compare_markdown(before_json: str, after_json: str, title: str) -> str:
    a, b = _load_records(before_json), _load_records(after_json)

    def group(tid):
        return "-".join(tid.split("-")[:2])
    lines = [f"# {title}", "", f"Before: `{before_json}`  ", f"After: `{after_json}`", "",
             "| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |", "|---|---|---|---|---|---|---|"]
    groups = {}
    for tid in sorted(set(a) | set(b)):
        ra, rb = a.get(tid), b.get(tid)
        role = (rb or ra)["role"]
        g = groups.setdefault((group(tid), role), [0, 0, 0, 0, 0])
        g[0] += 1
        g[1] += bool(ra and ra["verdict"] == "PASS")
        g[2] += bool(rb and rb["verdict"] == "PASS")
        g[3] += bool(ra and ra["verdict"] in ("FAIL", "ERROR"))
        g[4] += bool(rb and rb["verdict"] in ("FAIL", "ERROR"))
    for (g, role), c in groups.items():
        lines.append(f"| {g} | {role} | {c[0]} | {c[1]} | {c[2]} | {c[3]} | {c[4]} |")
    changed = [(tid, a[tid], b[tid]) for tid in sorted(set(a) & set(b)) if a[tid]["verdict"] != b[tid]["verdict"]]
    lines += ["", f"## Records whose verdict changed ({len(changed)})", ""]
    if changed:
        lines += ["| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |", "|---|---|---|---|---|"]
        for tid, ra, rb in changed:
            lines.append(f"| {tid} | {rb['role']} | {rb['expected']} | {ra['measured']}, {ra['verdict']} | {rb['measured']}, {rb['verdict']} |")
    else:
        lines.append("None.")
    return "\n".join(lines) + "\n"


LIMITATIONS = [
    "All stimuli are synthetic and generated by this repository; results do not predict accuracy on real sample libraries (D-14 reference set needed).",
    "The generators and the methods were written by the same author in the same session: a shared misconception (for example in note numbering) would not be caught by the analytic references alone. Mitigations: textbook-constant tests of the note mathematics and injected defects (wrong sample rate, wrong octave).",
    "Thresholds were chosen on development material (different seeds, timbres and rates from this matrix), not tuned on it, but the development and validation material come from the same generator family.",
    "Scores are raw and uncalibrated; no confidence or probability is claimed.",
    "Key: the percussive gate refuses loops that mix drums with tonal parts (conservative); modal, atonal, modulating and microtonal music are not covered.",
    "Tempo: constant tempo only, 4/4 patterns on a 16th grid; the metrical level is a policy (88-176 BPM), an owner decision; one-bar loops are not snapped.",
    "Pitch: 30 Hz to 2 kHz; the attack pitch of fast glides is averaged over one 80 ms frame; the octave check reasons about harmonic series only (no timbre model).",
    "Classifier: eleven synthetic classes from this repository's generators are far easier than real samples; its accuracy and calibration numbers only show that the evaluation machinery works.",
    "No timing claim: the run time printed is this sandbox (shared 2-core Linux VM), not the reference Mac.",
]


def to_markdown(rep: V.Report) -> str:
    e = rep.env
    lines = [f"# {rep.title}", "",
             "Generated by `prototypes/ai-dsp/run_validation.py`; do not edit by hand. Synthetic material only: "
             "these results are not accuracy claims about real sample libraries.", "",
             "## Run", "", f"- Command: `{rep.command}`",
             f"- Commit: `{e.get('commit')}` (working tree clean: {e.get('working_tree_clean')})",
             f"- Environment: Python {e.get('python')}, NumPy {e.get('numpy')}, SciPy {e.get('scipy')}, scikit-learn {e.get('scikit-learn')}; {e.get('platform')}",
             f"- DSP-Lab documents followed: `{e.get('dsp_lab_commit')}` (read only)",
             f"- Matrix: {e.get('matrix', 'original')}; method versions: {', '.join((e.get('method_versions') or {}).values()) or 'first increment (0.1.0-proto)'}", "",
             "## Counts", "", "| Role | PASS | FAIL | SKIP | ERROR |", "|---|---|---|---|---|"]
    for role in V.ROLES:
        c = rep.counts(role)
        lines.append(f"| {role} | {c['PASS']} | {c['FAIL']} | {c['SKIP']} | {c['ERROR']} |")
    lines += ["", f"Self-checks gate the exit status: **{'all passed' if rep.gating_ok() else 'FAILED'}**.", "", "## Summaries", ""]
    for k, v in rep.summaries.items():
        lines.append(f"- **{k}**: " + ", ".join(f"{a} = {b}" for a, b in v.items() if a != "confusion"))
    lines += ["", "## Self-checks that did not pass", ""]
    bad = [r for r in rep.records if r.role == "self-check" and r.verdict not in ("PASS", "SKIP")]
    if not bad:
        lines.append("None.")
    else:
        lines += ["| ID | Method | Expected | Measured | Verdict | Reason |", "|---|---|---|---|---|---|"]
        lines += [f"| {r.test_id} | {r.method} | {r.expected} | {r.measured} | {r.verdict} | {r.reason} |" for r in bad]
    lines += ["", "## Characterisation (reported, not gating)", "",
              "| ID | Stimulus | Expected | Measured | Outcome | Note |", "|---|---|---|---|---|---|"]
    for r in rep.records:
        if r.role == "characterisation":
            lines.append(f"| {r.test_id} | {r.stimulus} | {r.expected} | {r.measured} | {r.verdict} | {r.reason} |")
    lines += ["", "## Self-check groups", "", "| Group | Records | PASS | FAIL | ERROR |", "|---|---|---|---|---|"]
    groups = {}
    for r in rep.records:
        if r.role != "self-check":
            continue
        g = "-".join(r.test_id.split("-")[:2])
        c = groups.setdefault(g, {"n": 0, "PASS": 0, "FAIL": 0, "ERROR": 0, "SKIP": 0})
        c["n"] += 1
        c[r.verdict] += 1
    for g, c in groups.items():
        lines.append(f"| {g} | {c['n']} | {c['PASS']} | {c['FAIL']} | {c['ERROR']} |")
    lines += ["", "## Limitations", ""] + [f"- {x}" for x in rep.limitations]
    lines += ["", "Every record (stimulus, settings, reference, expected, measured, unit, tolerance, verdict, reason) is in `validation.json` beside this file.", ""]
    return "\n".join(lines)


def run(quick: bool = False, out: str | None = None, command: str = "", version: str = "0.3.0+tempo0.4.0",
        matrix: str = "original", structure_only: bool = False) -> V.Report:
    """matrix 'original' is the first increment's matrix, unchanged (its classifier section included);
    'fresh' is the second increment's matrix with new seeds and the finding cases. version selects the
    method versions (VERSION_SETS). structure_only replaces every method by a checking stub (_StubMethods): no
    real method sees a stimulus, and the report says so. fresh10 with real methods is refused for the version sets
    that existed at its commit (FRESH10_NOT_FOR): it judges the next revision."""
    if version not in VERSION_SETS or matrix not in MATRICES:
        raise ValueError("unknown version or matrix")
    if matrix == "fresh10" and version in FRESH10_NOT_FOR and not structure_only:
        raise ValueError(f"fresh10 judges the revision after set 0.5.0; set {version} existed at fresh10's commit and is never "
                         "run on it (rule 13). Use --structure-only for a stub check.")
    if matrix == "fresh11" and version in FRESH11_NOT_FOR and not structure_only:
        raise ValueError(f"fresh11 judges the revision after set 0.6.0; set {version} existed at fresh11's commit and is never "
                         "run on it (rule 13). Use --structure-only for a stub check.")
    if structure_only:
        from unittest import mock
        stubs = _StubMethods()
        with mock.patch.object(K, "detect_key", stubs.key), mock.patch.object(T, "estimate_tempo", stubs.tempo), \
                mock.patch.object(P, "root_note", stubs.root):
            rep = _run(quick, None, command, version, matrix, structure_only=True)
        rep.env["stimulus_fingerprint"] = f"sha256:{stubs.h.hexdigest()} over {stubs.calls} method calls"
        if out:
            _write(rep, out)
        return rep
    return _run(quick, out, command, version, matrix)


def _write(rep: V.Report, out: str):
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "validation.json"), "w") as f:
        f.write(rep.to_json())
    with open(os.path.join(out, "validation.md"), "w") as f:
        f.write(to_markdown(rep))


def _run(quick: bool, out: str | None, command: str, version: str, matrix: str, structure_only: bool = False) -> V.Report:
    CFG.clear()
    CFG.update(VERSION_SETS[version])
    repo = os.path.abspath(os.path.join(HERE, "..", ".."))
    env = V.environment(repo)
    env["matrix"] = matrix
    env["method_versions"] = dict(CFG)
    dsp_lab = "/home/claude/dsp-lab"
    try:
        import subprocess
        env["dsp_lab_commit"] = subprocess.run(["git", "-C", dsp_lab, "rev-parse", "--short", "HEAD"],
                                               capture_output=True, text=True, check=True).stdout.strip()
    except Exception:
        env["dsp_lab_commit"] = "not available"
    title = "Stream D prototype validation (synthetic material)"
    if matrix != "original":
        title += f" - {matrix} matrix, methods {version}"
    elif version != "0.1.0":
        title += f" - original matrix, methods {version}"
    if structure_only:
        env["structure_only"] = "stub methods; no real method saw a stimulus; no verdict is a measurement"
        title += " - STRUCTURE ONLY (stub methods)"
    rep = V.Report(title + (" - quick subset" if quick else ""), command, env, limitations=LIMITATIONS)
    sections = {"original": (("key", validate_key), ("tempo", validate_tempo), ("pitch", validate_pitch), ("classifier", validate_classifier)),
                "fresh": (("key", validate_key_fresh), ("tempo", validate_tempo_fresh), ("pitch", validate_pitch_fresh)),
                "dnb": (("key", validate_key_dnb), ("tempo", validate_tempo_dnb), ("pitch", validate_pitch_dnb)),
                "fresh3": (("key", validate_key_fresh3), ("pitch", validate_pitch_fresh3)),
                "fresh4": (("tempo", validate_tempo_fresh4),),
                "fresh5": (("tempo", validate_tempo_fresh5),),
                "fresh6": (("tempo", validate_tempo_fresh6),),
                "fresh7": (("key", validate_key_fresh7), ("tempo", validate_tempo_fresh7), ("pitch", validate_root_fresh7)),
                "fresh8": (("key", validate_key_fresh8), ("tempo", validate_tempo_fresh8)),
                "fresh9": (("key", validate_key_fresh9), ("tempo", validate_tempo_fresh9), ("pitch", validate_root_fresh9)),
                "fresh10": (("key", validate_key_fresh10), ("tempo", validate_tempo_fresh10), ("pitch", validate_root_fresh10)),
                "fresh11": (("key", validate_key_fresh11), ("tempo", validate_tempo_fresh11), ("pitch", validate_root_fresh11))}[matrix]
    for section, fn in sections:
        try:
            fn(rep, quick)
        except Exception as exc:  # a crash is an ERROR record, never a silent pass
            rep.add(V.Record(f"{section.upper()}-HARNESS", section, "section run", {}, "-", "section completes",
                             None, "-", "-", "ERROR", reason=f"{type(exc).__name__}: {exc}"))
    if out:
        _write(rep, out)
    return rep


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", help="directory for validation.json and validation.md")
    ap.add_argument("--quick", action="store_true", help="a reduced matrix (the unit tests use it)")
    ap.add_argument("--version", default="0.3.0+tempo0.4.0", choices=sorted(VERSION_SETS), help="method versions under test")
    ap.add_argument("--matrix", default="original", choices=MATRICES)
    ap.add_argument("--structure-only", action="store_true",
                    help="replace every method by a checking stub (no real method sees a stimulus); records are not measurements")
    ap.add_argument("--reproduce", metavar="JSON",
                    help="compare every record with a committed validation.json; exit 1 on any difference")
    ap.add_argument("--compare", nargs=2, metavar=("BEFORE_JSON", "AFTER_JSON"),
                    help="write a before/after table of two runs to --out/before-after.md and exit")
    a = ap.parse_args()
    if a.compare:
        md = compare_markdown(a.compare[0], a.compare[1], "Before and after: " + " vs ".join(a.compare))
        if a.out:
            os.makedirs(a.out, exist_ok=True)
            with open(os.path.join(a.out, "before-after.md"), "w") as f:
                f.write(md)
        print(md)
        return
    cmd = "python " + " ".join(shlex.quote(x) for x in [os.path.relpath(sys.argv[0])] + sys.argv[1:])
    rep = run(a.quick, a.out, cmd, a.version, a.matrix, structure_only=a.structure_only)
    for role in V.ROLES:
        print(role, rep.counts(role))
    for k, v in rep.summaries.items():
        if k != "classifier":
            print(k, v)
    for r in rep.records:
        if r.role == "self-check" and r.verdict not in ("PASS", "SKIP"):
            print("NOT PASSED:", r.test_id, r.expected, r.measured, r.verdict, r.reason)
    if a.reproduce:
        diffs = reproduce(rep, a.reproduce)
        text = (f"# Reproduction check\n\nRun: `{cmd}`\n\nCompared with `{a.reproduce}`: {len(rep.records)} records, "
                f"fields {', '.join(COMPARED_FIELDS)}.\n\n**{'Identical' if not diffs else f'{len(diffs)} differences'}.**\n")
        if diffs:
            text += "\n" + "\n".join(f"- {d}" for d in diffs[:200]) + "\n"
        print(text)
        if a.out:
            with open(os.path.join(a.out, "reproduction.md"), "w") as f:
                f.write(text)
        if diffs:
            sys.exit(1)
    sys.exit(0 if rep.gating_ok() else 1)


if __name__ == "__main__":
    main()

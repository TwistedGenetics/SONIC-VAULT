#!/usr/bin/env python3
"""Generate the audio data drawn by the editor mockups (design/editor/variant-*.html).

Mockup tooling only (Stream C, D-31). Nothing here is product code and nothing is measured on a
real sample: the two signals are synthesised, so every waveform, slice marker and onset curve in the
mockups is drawn from audio that exists, but the audio itself is fictional.

1. Synthesises two fictional stereo files at 44.1 kHz:
   - "Amen_Break_Chopped_170.wav": a 4-bar break at 170 BPM (kicks, snares, ghost snares, ride),
     humanised by up to +/-2 ms, short room tails that differ per channel, vinyl-style noise floor;
   - "Reese_Roller_Loop_F#_174.wav": a 4-bar rolling Reese bassline at 174 BPM (two detuned
     band-limited saws per channel plus a sub sine, 4-pole low-pass, soft saturation).
2. Finds the break's onsets with a simple detector written for this script (band-limited log-energy
   rise, peak picking, 40 ms minimum gap, refinement to the sample and a snap to a preceding zero
   crossing within 0.3 ms). It is NOT the product's detector (that is the Paula's Revenge port planned
   for Phase 3b); it only makes the drawn slices sit on real transients of the drawn audio. The Reese
   slices are its synthesised note starts with the same zero-crossing snap, because this detector is not
   reliable on legato bass. The log line prints how far each slice start is from the synthesised hit.
3. Writes design/editor/src/editor-data.js: per-channel min/max envelopes (int16, base64), the
   onset-strength curve, slice frames, raw samples around one slice start for the sample-level view,
   and derived numbers (frames, lengths, stretch results) that the pages print.

Deterministic: fixed seeds, no clock. Run:  python3 design/editor/tools/gen_editor_data.py
Requires NumPy (2.5.3 used) and SciPy (1.18.1 used). Optional --wav DIR also writes the two WAVs for
listening (never committed).
"""
import argparse
import base64
import hashlib
import json
import math
import os
import sys

import numpy as np
from scipy import signal

FS = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "src", "editor-data.js"))
COLUMNS = 16384  # envelope columns per file (about 15 frames per column for 4 bars)


def frames_per_step(bpm):
    return 60.0 / bpm / 4.0 * FS


# ----------------------------------------------------------------------------------------------- drums
def kick(rng, vel):
    n = int(0.42 * FS)
    t = np.arange(n) / FS
    f = 47.0 + 120.0 * np.exp(-t / 0.032)
    ph = 2 * np.pi * np.cumsum(f) / FS
    body = np.sin(ph) * np.exp(-t / 0.17)
    click = rng.standard_normal(n) * np.exp(-t / 0.0015) * 0.35
    b, a = signal.butter(2, 3000 / (FS / 2), "high")
    click = signal.lfilter(b, a, click)
    return (body * 0.95 + click) * vel


def snare(rng, vel, ghost=False):
    n = int(0.34 * FS)
    t = np.arange(n) / FS
    dec = 0.075 if ghost else 0.13
    tone = (np.sin(2 * np.pi * 186 * t) * np.exp(-t / 0.05) * 0.55
            + np.sin(2 * np.pi * 334 * t) * np.exp(-t / 0.035) * 0.25)
    noise = rng.standard_normal(n)
    sos = signal.butter(2, [900 / (FS / 2), 9000 / (FS / 2)], "band", output="sos")
    noise = signal.sosfilt(sos, noise) * np.exp(-t / dec) * 0.75
    x = tone + noise
    x[: int(0.0008 * FS)] *= np.linspace(0, 1, int(0.0008 * FS))
    return x * vel


def ride(rng, vel):
    n = int(0.5 * FS)
    t = np.arange(n) / FS
    noise = rng.standard_normal(n)
    sos = signal.butter(2, 6500 / (FS / 2), "high", output="sos")
    noise = signal.sosfilt(sos, noise) * np.exp(-t / 0.035)
    metal = sum(np.sign(np.sin(2 * np.pi * f * t + p)) for f, p in ((3170, 0.3), (4710, 1.1), (6130, 2.0), (8290, 0.7)))
    metal = signal.sosfilt(sos, metal) * np.exp(-t / 0.22) * 0.18
    return (noise * 0.9 + metal) * vel


def place(buf, x, at):
    at = int(at)
    end = min(len(buf), at + len(x))
    if end > at:
        buf[at:end] += x[: end - at]


def make_break():
    bpm = 170.0
    spf = frames_per_step(bpm)
    bars = 4
    n = int(round(bars * 16 * spf))
    rng = np.random.default_rng(170)
    # (step, kind, velocity). k = kick, s = snare, g = ghost snare. Two 2-bar phrases, the second chopped.
    hits = [
        (0, "k", 1.0), (2, "k", .82), (4, "s", 1.0), (7, "g", .40), (9, "g", .44), (10, "k", .88), (12, "s", .98), (15, "g", .42),
        (16, "k", 1.0), (18, "k", .84), (20, "s", 1.0), (23, "g", .38), (25, "g", .43), (26, "k", .90), (28, "s", .96), (31, "g", .46),
        (32, "k", 1.0), (34, "k", .80), (36, "s", 1.0), (39, "g", .41), (41, "g", .45), (42, "k", .86), (44, "s", .97), (46, "s", .62),
        (48, "k", 1.0), (50, "k", .82), (52, "s", 1.0), (55, "g", .40), (58, "k", .88), (60, "s", .98), (62, "s", .66), (63, "g", .40),
    ]
    rides = [(s, .22 if s % 4 == 0 else .17) for s in range(0, 64, 2)]
    L = np.zeros(n + FS)
    R = np.zeros(n + FS)
    truth = []
    for step, kind, vel in hits:
        jitter = 0 if step in (16, 48) else int(round(rng.uniform(-2.0, 2.0) * FS / 1000))
        at = int(round(step * spf)) + jitter
        x = kick(rng, vel) if kind == "k" else snare(rng, vel, ghost=(kind == "g"))
        place(L, x * 0.98, at)
        place(R, x, at)
        truth.append((at, kind, step))
    for step, vel in rides:
        at = int(round(step * spf)) + int(round(rng.uniform(-1.5, 3.0) * FS / 1000))
        x = ride(rng, vel)
        place(L, x * 0.72, at)
        place(R, x, at)
    # room: short decaying-noise tails, different per channel
    for ch, seed in ((L, 1), (R, 2)):
        r2 = np.random.default_rng(seed)
        ir_n = int(0.22 * FS)
        ir = r2.standard_normal(ir_n) * np.exp(-np.arange(ir_n) / FS / 0.05)
        ir /= np.sqrt(np.sum(ir ** 2))
        wet = signal.fftconvolve(ch, ir)[: len(ch)]
        ch += wet * 0.16
    # vinyl-style floor and a gentle top roll-off
    floor = rng.standard_normal(len(L)) * 10 ** (-60 / 20)
    sos = signal.butter(2, 12000 / (FS / 2), "low", output="sos")
    L = signal.sosfilt(sos, L + floor)
    R = signal.sosfilt(sos, R + np.roll(floor, 977))
    x = np.stack([L[:n], R[:n]])
    x *= 10 ** (-0.3 / 20) / np.max(np.abs(x))
    return x, bpm, spf, sorted(truth)


# ----------------------------------------------------------------------------------------------- reese
def polyblep_saw(freq, phase0=0.0):
    dt = freq / FS
    ph = (phase0 + np.cumsum(dt)) % 1.0
    y = 2 * ph - 1
    m = ph < dt
    t = ph[m] / dt[m]
    y[m] -= t + t - t * t - 1
    m = ph > 1 - dt
    t = (ph[m] - 1) / dt[m]
    y[m] -= t * t + t + t + 1
    return y


def make_reese():
    bpm = 174.0
    spf = frames_per_step(bpm)
    bars = 4
    n = int(round(bars * 16 * spf))
    # (start step, length in steps, MIDI note). MIDI 30 = F#0 when C3 = 60 (F#1 when C4 = 60).
    phrase_a = [(0, 3, 30), (3, 3, 30), (6, 2, 33), (8, 4, 30), (12, 2, 28), (14, 2, 25),
                (16, 3, 30), (19, 3, 30), (22, 2, 33), (24, 4, 35), (28, 2, 33), (30, 2, 28)]
    phrase_b = [(s + 32, l, m) for s, l, m in phrase_a[:6]] + [(48, 6, 30), (54, 2, 33), (56, 4, 37), (60, 4, 35)]
    notes = phrase_a + phrase_b
    freq = np.zeros(n)
    env = np.zeros(n)
    bright = np.zeros(n)  # per-note filter envelope: each note opens bright and settles darker
    att, rel = int(0.004 * FS), int(0.014 * FS)
    starts = []
    for s, l, m in notes:
        a = int(round(s * spf))
        b = min(n, int(round((s + l) * spf)))
        f = 440.0 * 2 ** ((m - 69) / 12)
        freq[a:b] = f
        e = np.ones(b - a)
        e[:att] = np.linspace(0, 1, att)
        e[-rel:] = np.minimum(e[-rel:], np.linspace(1, 0, rel))
        dec = 0.78 + 0.22 * np.exp(-np.arange(b - a) / FS / 0.09)
        env[a:b] = e * dec
        bright[a:b] = np.exp(-np.arange(b - a) / FS / 0.045)
        starts.append((a, m, s))
    t = np.arange(n) / FS
    lfo = 1 + 0.0007 * np.sin(2 * np.pi * 0.37 * t)
    chans = []
    for det, ph in ((11.0, (0.0, 0.41)), (14.0, (0.23, 0.77))):
        up = polyblep_saw(freq * 2 ** (det / 1200) * lfo, ph[0])
        dn = polyblep_saw(freq * 2 ** (-det / 1200) / lfo, ph[1])
        sub = np.sin(2 * np.pi * np.cumsum(freq) / FS)
        chans.append(0.5 * (up + dn) + 0.55 * sub)
    dark = signal.butter(4, 900 / (FS / 2), "low", output="sos")
    open_ = signal.butter(4, 3600 / (FS / 2), "low", output="sos")
    x = np.stack([signal.sosfilt(dark, c) + (signal.sosfilt(open_, c) - signal.sosfilt(dark, c)) * bright for c in chans]) * env
    x = np.tanh(1.5 * x) / np.tanh(1.5)
    x *= 10 ** (-0.8 / 20) / np.max(np.abs(x))
    return x, bpm, spf, starts


# ----------------------------------------------------------------------------------------------- analysis
HOP = 128
WIN = 512
SENS_BREAK = 62  # the slicer's sensitivity as the mockups show it: threshold (dB rise) = 20 - 0.24 x sensitivity


def sens_to_db(sens):
    return round(20.0 - 0.24 * sens, 2)


def onset_curve(x, lo=40.0, hi=5000.0):
    mono = x.mean(axis=0)
    sos = signal.butter(2, [lo / (FS / 2), hi / (FS / 2)], "band", output="sos")
    y = signal.sosfilt(sos, mono)
    nfr = (len(y) - WIN) // HOP + 1
    idx = np.arange(WIN)[None, :] + HOP * np.arange(nfr)[:, None]
    e = np.sum(y[idx] ** 2, axis=1)
    loge = 10 * np.log10(e + 1e-10)
    # rise of this window's level over the loudest of the windows just before it (no overlap)
    odf = np.zeros(nfr)
    for i in range(8, nfr):
        odf[i] = max(0.0, loge[i] - np.max(loge[i - 8:i - 3]))
    return odf


def pick_peaks(odf, thresh_db, min_gap_s=0.040):
    gap = int(round(min_gap_s * FS / HOP))
    peaks = []
    for i in range(1, len(odf) - 1):
        if odf[i] >= thresh_db and odf[i] >= odf[i - 1] and odf[i] > odf[i + 1]:
            if peaks and i - peaks[-1] < gap:
                if odf[i] > odf[peaks[-1]]:
                    peaks[-1] = i
                continue
            peaks.append(i)
    return peaks


def refine(x, frame_idx):
    """Frame index -> sample. The level is a running maximum of |x| over the previous 3 ms (so it rises
    exactly when a hit starts and does not dip at the zero crossings of a low kick). Walk back from the
    loudest point near the frame to where that level was within 15 % of the rise above the level before
    the hit, then back to a zero crossing <= 0.3 ms."""
    mono = x.mean(axis=0)
    w = int(0.003 * FS)
    centre = frame_idx * HOP + WIN // 2
    a, b = max(1600 + w, centre - 768), min(len(mono), centre + 512)
    lo = a - 1600 - w
    run = np.lib.stride_tricks.sliding_window_view(np.abs(mono[lo:b]), w + 1).max(axis=1)
    env = np.zeros(b - lo)
    env[w:] = run  # env[k] = max |x| over [k - w, k] (local coordinates)
    p = (a - lo) + int(np.argmax(env[a - lo:]))
    base = float(np.median(env[p - 1500:p - 300]))
    thr = base + 0.15 * (env[p] - base)
    k = p
    while k > p - 1500 and env[k] > thr:
        k -= 1
    return snap_zero(x, lo + k + 1)


def envelope(x, columns):
    n = x.shape[1]
    edges = np.linspace(0, n, columns + 1).astype(int)
    out = []
    for ch in x:
        mins = np.minimum.reduceat(ch, edges[:-1])
        maxs = np.maximum.reduceat(ch, edges[:-1])
        q = np.empty(columns * 2, dtype="<i2")
        q[0::2] = np.clip(np.round(mins * 32767), -32767, 32767)
        q[1::2] = np.clip(np.round(maxs * 32767), -32767, 32767)
        out.append(base64.b64encode(q.tobytes()).decode("ascii"))
    return out


def detect(x, odf, thresh):
    return [refine(x, i) for i in pick_peaks(odf, thresh)]


def snap_zero(x, at):
    """The nearest zero crossing at or before `at`, within 0.3 ms (13 frames at 44.1 kHz)."""
    mono = x.mean(axis=0)
    for k in range(at, max(0, at - 13) - 1, -1):
        if k > 0 and (mono[k - 1] <= 0 < mono[k] or mono[k - 1] >= 0 > mono[k]):
            return k
    return at


def describe(name, x, bpm, spf, truth, odf, thresh, region_steps, inset_slices, onsets=None, inset_span=(28, 36)):
    """onsets=None: run the detector; otherwise use the given frames (the Reese's synthesised note starts)."""
    onsets = detect(x, odf, thresh) if onsets is None else onsets
    t_frames = [t[0] for t in truth]
    r0, r1 = region_steps
    rs_grid, re_grid = int(round(r0 * spf)), int(round(r1 * spf))
    # region boundaries snap to the detected onsets nearest the grid (slice 1 starts the region)
    rs = min(onsets, key=lambda o: abs(o - rs_grid))
    re_candidates = [o for o in onsets if abs(o - re_grid) < spf / 2]
    re = re_candidates[0] if re_candidates else re_grid
    slices = [o for o in onsets if rs <= o < re]
    # the log compares each synthesised hit inside the region with the nearest slice start
    errs = [min(slices, key=lambda o: abs(o - tf)) - tf for tf in t_frames if rs - spf / 2 <= tf < re - spf / 2]
    inset = {}
    for i in inset_slices:  # raw samples around these slice starts, for the sample-level views
        s = slices[i]
        lo, hi = s - inset_span[0], s + inset_span[1]
        inset[str(i)] = {"from": lo, "frames": [[round(float(v), 5) for v in x[c, lo:hi]] for c in range(2)], "marker": s}
    peak_db = 20 * math.log10(float(np.max(np.abs(x))))
    rms_db = 10 * math.log10(float(np.mean(x ** 2)))
    how = f"threshold {thresh} dB" if odf is not None else "synthesised note starts"
    print(f"{name}: {x.shape[1]} frames, {len(onsets)} onsets ({how}), "
          f"region {rs}-{re} ({re - rs} frames), {len(slices)} slices; "
          f"onset error vs synthesised hits: max {max(abs(e) for e in errs)} frames, "
          f"mean {np.mean(np.abs(errs)):.1f} frames", file=sys.stderr)
    return {
        "name": name, "frames": int(x.shape[1]), "rate": FS, "channels": 2, "bpm": bpm,
        "framesPerStep": spf, "columns": COLUMNS, "env": envelope(x, COLUMNS),
        "onsets": onsets, "region": [rs, re], "slices": slices, "sensitivity": SENS_BREAK if odf is not None else None,
        "odf": None if odf is None else {"hop": HOP, "win": WIN, "threshold": thresh, "values": [round(float(v), 1) for v in odf]},
        "inset": inset, "peakDb": round(peak_db, 2), "rmsDb": round(rms_db, 2),
        "truthErrorFrames": {"max": int(max(abs(e) for e in errs)), "mean": round(float(np.mean(np.abs(errs))), 2)},
    }


def recipe_id(obj):
    canon = json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False)
    return hashlib.sha256(canon.encode("utf-8")).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--wav", help="also write the two synthesised WAVs (24-bit) into this folder for listening")
    args = ap.parse_args()

    brk, bpm_b, spf_b, truth_b = make_break()
    odf_b = onset_curve(brk)
    reese, bpm_r, spf_r, truth_r = make_reese()
    # The simple detector above is not reliable on legato saw bass (the only cue is a 14 ms dip), so the
    # Reese slices are its synthesised note starts, snapped to a zero crossing like detected onsets.
    notes_r = [snap_zero(reese, a) for a, _, _ in truth_r]

    data = {
        "generator": "design/editor/tools/gen_editor_data.py",
        "note": "Synthesised fictional audio for mockups; not a measurement of any real sample or of the product.",
        "break": describe("Amen_Break_Chopped_170.wav", brk, bpm_b, spf_b, truth_b, odf_b, sens_to_db(SENS_BREAK), (16, 48), (6, 8)),
        "reese": describe("Reese_Roller_Loop_F#_174.wav", reese, bpm_r, spf_r, truth_r, None, None, (0, 32), (4,), notes_r, (60, 140)),
    }
    # illustrative identities: SHA-256 over this script's own JSON (not sv_recipe's canonical form)
    for key in ("break", "reese"):
        d = data[key]
        d["recipeId"] = recipe_id({"src": d["name"], "region": d["region"], "slices": d["slices"]})
        d["renderKey"] = recipe_id({"recipe": d["recipeId"], "renderer": "0.1.0"})
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("/* Generated by design/editor/tools/gen_editor_data.py - do not edit. Synthesised, fictional audio. */\n")
        f.write("window.SVED = ")
        json.dump(data, f, separators=(",", ":"))
        f.write(";\n")
    print(f"wrote {OUT} ({os.path.getsize(OUT) // 1024} KB)", file=sys.stderr)

    if args.wav:
        from scipy.io import wavfile
        os.makedirs(args.wav, exist_ok=True)
        for key, x in (("break", brk), ("reese", reese)):
            pcm = np.round(x.T * (2 ** 23 - 1)).astype(np.int32) << 8
            wavfile.write(os.path.join(args.wav, data[key]["name"]), FS, pcm)


if __name__ == "__main__":
    main()

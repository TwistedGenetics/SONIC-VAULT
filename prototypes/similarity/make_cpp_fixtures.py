"""Writes the Python reference results that the C++ parity tests check (tests/streams/similarity/fixtures/).

    python3 prototypes/similarity/make_cpp_fixtures.py

Both sides generate identical inputs without sharing data files:
* Vectors come from the mock C2 provider (bit-exact in both languages; checked by SHA-256 of the float32
  and float16 bytes).
* Test signals are defined analytically, with SplitMix64 noise, in both languages (signal_spec below,
  mirrored by tests/streams/similarity/ParitySignals.h). They are generated, never recorded audio.

Fixtures:
* index_parity.json: exact float16 brute-force neighbours (top 11, scores) for fixed queries, and the
  Python IVF-PQ and IVF-Flat prototypes' recall@10 at fixed parameters (the C++ ports are compared with a
  stated tolerance, as their k-means starts from a different random draw).
* fingerprint_parity.json: fingerprints (sign and mask bits) of the test signals and their variants,
  pair scores, and resampler samples.
* pitch_invariant_parity.json: the pitch-invariant summary (pitch-invariant-summary/0.1-proto) of the same
  signals plus a 13 s tone, with its intermediate steps (analysis signal samples, log-spectrum samples,
  the 128 spectral values, the envelope and its onset and end frames).
* spectral_summary_parity.json: the spectral summary (fp-summary/0.1-proto, fingerprint.summary_vector) of
  the same signals plus the 13 s tone and a silent signal, with the mel bank's row sums and the band powers'
  frame count (session of 15 December 2026; the integrated app's near-duplicate candidates and "Spectral").
* pitch_variant_parity.json: the pitch-variant check (pitch-variant/0.1-proto) on pairs of those signals and
  of repitched copies made with resample_poly (so both languages can make them): per item the duration,
  analysis length, log-spectrum samples and fingerprint size; per pair every shift candidate (shift,
  source, timbre-gate correlation, the resampling fraction and both hypotheses' scores) and the result.
"""
from __future__ import annotations

import hashlib
import json
import math
import os
import sys

import numpy as np
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fingerprint as fpm            # noqa: E402
import pitch_invariant as pi         # noqa: E402
import pitch_variants as pv          # noqa: E402
from fractions import Fraction       # noqa: E402
import mock_embedding as me          # noqa: E402
from ann_index import IVF            # noqa: E402

OUT = os.path.join(HERE, "..", "..", "tests", "streams", "similarity", "fixtures")

# ---- vector index ------------------------------------------------------------------------------

N, DIM, FAMILIES = 4000, 64, 16


def item_hash(i: int) -> str:
    return f"{((i + 1) * me.GOLDEN) & me.MASK64:016x}{i:016x}"


def plant_for(i: int) -> me.Plant:
    if i % 8 == 7:
        return me.Plant(base=item_hash(i - 1), t=0.15 + 0.05 * (i % 3))
    return me.Plant(family=(i * 7) % FAMILIES, spread=0.8 + 0.1 * (i % 7))


def index_fixture() -> dict:
    p = me.MockEmbeddingProvider(dim=DIM, plants={item_hash(i): plant_for(i) for i in range(N)})
    X = np.stack([p.vector(item_hash(i)) for i in range(N)]).astype(np.float32)
    X16 = X.astype(np.float16)
    S16 = X16.astype(np.float32)
    queries = [int((k * 97 + 7) % N) for k in range(40)]
    expected = []
    for q in queries:
        s = S16 @ X[q]
        s[q] = -np.inf
        order = np.argsort(-s, kind="stable")[:11]
        expected.append({"query": q, "ids": order.tolist(), "scores": [float(s[i]) for i in order]})
    # Python IVF-PQ prototype (ann_index.IVF) on the same vectors.
    ivf = IVF(DIM, 16, pq_m=(16,), seed=3)
    ivf.train(X, coarse_iters=15, pq_iters=15)
    ivf.begin(N)
    ivf.encode_chunk(0, X)
    ivf.finish_layout()
    ivf.fill_chunk(0, X)
    recall_queries = list(range(0, N, 10))
    configs = []
    for nprobe, rerank in ((2, 20), (4, 40), (16, N)):
        rec = []
        for q in recall_queries:
            s = S16 @ X[q]
            s[q] = -np.inf
            exact = set(np.argsort(-s, kind="stable")[:10].tolist())
            got = ivf.search_pq(X[q], 10, nprobe, 16, rerank, q)[0]
            rec.append(len(exact & set(got.tolist())) / 10)
        configs.append({"nlist": 16, "m": 16, "nprobe": nprobe, "rerank": rerank, "python_recall_at_10": round(float(np.mean(rec)), 4)})
    # Python IVF-Flat (ann_index.IVF.search_flat: exact float16 scores in the probed lists) on the same lists.
    flat = []
    for nprobe in (1, 2, 4, 16):
        rec = []
        for q in recall_queries:
            s = S16 @ X[q]
            s[q] = -np.inf
            exact = set(np.argsort(-s, kind="stable")[:10].tolist())
            got = ivf.search_flat(X[q], 10, nprobe, q)[0]
            rec.append(len(exact & set(got.tolist())) / 10)
        flat.append({"nlist": 16, "nprobe": nprobe, "python_recall_at_10": round(float(np.mean(rec)), 4)})
    return {
        "generator": "prototypes/similarity/make_cpp_fixtures.py (mock C2 provider, dim 64, version 1.0)",
        "n": N, "dim": DIM, "families": FAMILIES,
        "rule": "hash(i) = ((i+1)*0x9E3779B97F4A7C15 mod 2^64 as 16 hex) + (i as 16 hex); i%8==7: base=hash(i-1), t=0.15+0.05*(i%3); "
                "else family=(i*7)%16, spread=0.8+0.1*(i%7)",
        "sha256_float32": hashlib.sha256(X.tobytes()).hexdigest(),
        "sha256_float16": hashlib.sha256(X16.tobytes()).hexdigest(),
        "queries": expected,
        "recall_queries": {"first": 0, "step": 10, "count": len(recall_queries)},
        "ivfpq": configs,
        "ivfflat": flat,
    }


# ---- fingerprints --------------------------------------------------------------------------------

def noise(seed: int, n: int) -> np.ndarray:
    g = me.splitmix64(seed)
    return np.array([2.0 * ((next(g) >> 11) * (1.0 / 9007199254740992.0)) - 1.0 for _ in range(n)])


def synth(spec: dict) -> np.ndarray:
    sr, n = spec["sr"], spec["n"]
    t = np.arange(n) / sr
    k = spec["kind"]
    if k == "kick":
        f = spec["f_end"] + (spec["f_start"] - spec["f_end"]) * np.exp(-t / spec["tau_p"])
        x = np.sin(2 * np.pi * np.cumsum(f) / sr) * np.exp(-t / spec["tau_a"])
        x = x + spec["click"] * noise(spec["seed"], n) * np.exp(-t / 0.004)
    elif k == "chord":
        x = np.zeros(n)
        for i, semi in enumerate(spec["notes"]):
            fr = 440.0 * 2.0 ** ((spec["root"] + semi - 69) / 12.0)
            x = x + (2.0 * np.mod(0.1 * i + np.arange(n) * fr / sr, 1.0) - 1.0)
        x = x * np.exp(-t / spec["tau"]) / len(spec["notes"])
        if spec.get("stereo"):
            r = np.zeros(n)
            for i, semi in enumerate(spec["notes"]):
                fr = 440.0 * 2.0 ** ((spec["root"] + semi - 69) / 12.0) * 1.003
                r = r + (2.0 * np.mod(0.2 * i + np.arange(n) * fr / sr, 1.0) - 1.0)
            r = r * np.exp(-t / spec["tau"]) / len(spec["notes"])
            x = np.stack([x, r], axis=1)
    elif k == "burst":
        x = noise(spec["seed"], n) * np.exp(-t / spec["tau"])
    elif k == "tone":
        x = np.sin(2 * np.pi * spec["freq"] * t) * np.exp(-t / spec["tau"])
    else:
        raise ValueError(k)
    return (x * spec.get("gain", 1.0)).astype(np.float32)


SIGNALS = [
    {"name": "kick", "kind": "kick", "sr": 44100, "n": 26460, "f_start": 220.0, "f_end": 50.0, "tau_p": 0.04, "tau_a": 0.25, "click": 0.2, "seed": 11},
    {"name": "chord", "kind": "chord", "sr": 44100, "n": 35280, "root": 57, "notes": [0, 4, 7], "tau": 0.6, "stereo": True},
    {"name": "hat", "kind": "burst", "sr": 44100, "n": 5292, "tau": 0.03, "seed": 21},
    {"name": "hat_twin", "kind": "burst", "sr": 44100, "n": 5292, "tau": 0.03, "seed": 22},
    {"name": "tone", "kind": "tone", "sr": 44100, "n": 30870, "freq": 440.0, "tau": 0.5},
    {"name": "tone_22k", "kind": "tone", "sr": 22050, "n": 15435, "freq": 440.0, "tau": 0.5},
    {"name": "kick_gain", "kind": "kick", "sr": 44100, "n": 26460, "f_start": 220.0, "f_end": 50.0, "tau_p": 0.04, "tau_a": 0.25, "click": 0.2, "seed": 11, "gain": 0.25},
]
# Derived variants: (name, source, operation)
DERIVED = [
    ("kick_trim10", "kick", {"trim": 2560}),          # 2560 samples at 44.1 kHz = 10 frames at hop 64 / 11025 Hz
    ("chord_48k", "chord", {"resample": [160, 147]}),  # 44.1 kHz -> 48 kHz with scipy.signal.resample_poly
]
PAIRS = [("kick", "kick_gain"), ("kick", "kick_trim10"), ("chord", "chord_48k"), ("hat", "hat_twin"), ("kick", "tone"),
         ("tone", "tone_22k"), ("chord", "tone"), ("hat", "chord")]


def pack(bits: np.ndarray) -> str:
    """bits [rows, frames] -> hex of frame-major, row-minor bits, least significant bit first."""
    return np.packbits(bits.T.astype(np.uint8).ravel(), bitorder="little").tobytes().hex()


def parity_audio(signals=SIGNALS) -> tuple[dict, dict]:
    audio, rates = {}, {}
    for s in signals:
        audio[s["name"]] = synth(s)
        rates[s["name"]] = s["sr"]
    for name, src, op in DERIVED:
        x = audio[src]
        if "trim" in op:
            audio[name], rates[name] = x[op["trim"]:], rates[src]
        else:
            up, down = op["resample"]
            audio[name] = resample_poly(x.astype(np.float64), up, down, axis=0).astype(np.float32)
            rates[name] = rates[src] * up // down
    return audio, rates


def fingerprint_fixture() -> dict:
    audio, rates = parity_audio()
    fps = {k: fpm.fingerprint(v, rates[k], fpm.DEFAULT) for k, v in audio.items()}
    out_fps = {k: {"rows": int(f.sign.shape[0]), "frames": int(f.sign.shape[1]), "duration": f.duration_s,
                   "sign": pack(f.sign), "mask": pack(f.mask)} for k, f in fps.items()}
    pairs = []
    for a, b in PAIRS:
        m = fpm.compare(fps[a], fps[b])
        pairs.append({"a": a, "b": b, "score": m.score, "offset": m.offset_frames, "comparable": m.comparable})
    # The resampler on its own: tone (mono, float64) to 11025 Hz from 44.1 and 48 kHz.
    tone = audio["tone"].astype(np.float64)
    res = []
    for up, down in ((1, 4), (147, 640), (160, 147)):
        y = resample_poly(tone, up, down)
        idx = np.linspace(0, len(y) - 1, 33).astype(int)
        res.append({"up": up, "down": down, "length": int(len(y)), "indices": idx.tolist(), "values": [float(y[i]) for i in idx],
                    "sum": float(np.sum(y))})
    return {"generator": "prototypes/similarity/make_cpp_fixtures.py", "method": fpm.METHOD_FINE,
            "signals": SIGNALS, "derived": [{"name": n, "source": s, **op} for n, s, op in DERIVED],
            "fingerprints": out_fps, "pairs": pairs, "resample": res}


# ---- pitch-invariant summary -------------------------------------------------------------------------

# 13 s, so the 11 s limit is exercised; generated only for this fixture.
PI_EXTRA = [{"name": "tone_long", "kind": "tone", "sr": 44100, "n": 573300, "freq": 220.0, "tau": 4.0}]


def pitch_invariant_fixture() -> dict:
    audio, rates = parity_audio(SIGNALS + PI_EXTRA)
    out = {}
    for name, x in audio.items():
        sr = rates[name]
        y = pi.analysis_signal(x, sr)
        L = pi.log_spectrum(y)
        si = pi.shift_invariant(L)
        shape, on, end, frames = pi.envelope_parts(y)
        v = pi.summary(y)
        np.testing.assert_array_equal(v, pi.summary_from_audio(x, sr))
        idx = np.linspace(0, len(y) - 1, 33).astype(int)
        lidx = np.linspace(0, len(L) - 1, 41).astype(int)
        out[name] = {"sr": sr, "channels": 1 if x.ndim == 1 else int(x.shape[1]), "frames": int(x.shape[0]),
                     "analysis_length": int(len(y)), "analysis_indices": idx.tolist(), "analysis_values": [float(y[i]) for i in idx],
                     "analysis_sum": float(np.sum(y.astype(np.float64))),
                     "log_spectrum_length": int(len(L)), "log_spectrum_indices": lidx.tolist(), "log_spectrum_values": [float(L[i]) for i in lidx],
                     "log_spectrum_sum": float(np.sum(L)),
                     "shift_invariant": [float(t) for t in si],
                     "envelope": [float(t) for t in shape], "onset_frame": int(on), "end_frame": int(end), "envelope_frames": int(frames),
                     "vector": [float(t) for t in v]}
    return {"generator": "prototypes/similarity/make_cpp_fixtures.py", "method": pi.METHOD, "dimension": pi.DIMENSION,
            "signals": SIGNALS + PI_EXTRA, "derived": [{"name": n, "source": s, **op} for n, s, op in DERIVED], "items": out}


# ---- pitch-variant check ----------------------------------------------------------------------------

def _varispeed_fraction(semitones: int) -> tuple[int, int]:
    """(up, down) for resample_poly so that the output plays `semitones` higher at the same rate."""
    f = Fraction(2.0 ** (-semitones / 12.0)).limit_denominator(200)
    return f.numerator, f.denominator


# Repitched copies both languages can make: resample_poly(x, up, down) played at the source rate.
PV_VARIANTS = [("kick_up2", "kick", 2), ("chord_down12", "chord", -12), ("tone_up1", "tone", 1), ("hat_up12", "hat", 12)]
PV_PAIRS = [("kick", "kick_up2"), ("kick_up2", "kick"), ("chord", "chord_down12"), ("tone", "tone_up1"), ("hat", "hat_up12"),
            ("kick", "kick_gain"), ("chord", "chord_48k"), ("kick", "tone"), ("tone", "tone_22k"), ("hat", "hat_twin")]


def pitch_variant_fixture() -> dict:
    audio, rates = parity_audio()
    variants = []
    for name, src, st in PV_VARIANTS:
        up, down = _varispeed_fraction(st)
        audio[name] = resample_poly(audio[src].astype(np.float64), up, down, axis=0).astype(np.float32)
        rates[name] = rates[src]
        variants.append({"name": name, "source": src, "semitones": st, "up": up, "down": down})
    items = {k: pv.prepare(x, rates[k]) for k, x in audio.items()}
    out_items = {}
    for k, it in items.items():
        lidx = np.linspace(0, len(it.logspec) - 1, 41).astype(int)
        out_items[k] = {"duration": it.duration_s, "analysis_length": int(len(it.y)), "log_spectrum_length": int(len(it.logspec)),
                        "log_spectrum_indices": lidx.tolist(), "log_spectrum_values": [float(it.logspec[i]) for i in lidx],
                        "fp_rows": int(it.fp.sign.shape[0]), "fp_frames": int(it.fp.sign.shape[1])}
    pairs = []
    for a, b in PV_PAIRS:
        A, B = items[a], items[b]
        cands = []
        for st, src in pv.shift_candidates(A, B):
            rho = pv.spectral_correlation(A, B, st)
            c = {"semitones": st, "source": src, "rho": rho, "kept": bool(rho >= pv.RHO_MIN)}
            if c["kept"]:
                r = 2.0 ** (st / 12.0)
                frac = Fraction(pv.FP.sr * r / pv.STORE_SR).limit_denominator(1000)
                fb = pv._fingerprint_restored(B.y.astype(np.float64), r)
                c.update(up=frac.numerator, down=frac.denominator, restored_frames=int(fb.sign.shape[1]),
                         varispeed_score=fpm.compare(A.fp, fb).score, keep_duration_score=fpm.compare(A.fp, pv._warp_frames(fb, r)).score)
            cands.append(c)
        m = pv.verify(A, B)
        pairs.append({"a": a, "b": b, "candidates": cands, "kept": m.kept, "score": m.score, "semitones": m.semitones, "mode": m.mode,
                      "matched_as": m.matched_as, "source": m.source, "rho": m.rho, "unshifted": m.unshifted, "effective": m.effective})
    return {"generator": "prototypes/similarity/make_cpp_fixtures.py", "method": pv.METHOD, "kind": pv.KIND,
            "signals": SIGNALS, "derived": [{"name": n, "source": s, **op} for n, s, op in DERIVED], "variants": variants,
            "items": out_items, "pairs": pairs}


# ---- spectral summary (fp-summary/0.1-proto) ----------------------------------------------------------

SILENT = [{"name": "silence", "kind": "tone", "sr": 48000, "n": 24000, "freq": 440.0, "tau": 0.5, "gain": 0.0}]


def spectral_summary_fixture() -> dict:
    audio, rates = parity_audio(SIGNALS + PI_EXTRA + SILENT)
    bank = fpm._mel_bank(fpm.PHILIPS)
    out = {}
    for name, x in audio.items():
        sr = rates[name]
        v = fpm.summary_vector(x, sr, fpm.PHILIPS)
        y = fpm.to_analysis_rate(x, sr, fpm.PHILIPS)
        E = fpm.power_spectrogram(x, sr, fpm.PHILIPS) @ bank.T
        out[name] = {"sr": sr, "analysis_length": int(len(y)), "frames": int(E.shape[0]),
                     "band_power_sum": float(np.sum(E)), "vector": [float(t) for t in v]}
    return {"generator": "prototypes/similarity/make_cpp_fixtures.py", "method": fpm.METHOD_SUMMARY,
            "signals": SIGNALS + PI_EXTRA + SILENT, "derived": [{"name": n, "source": s, **op} for n, s, op in DERIVED],
            "mel_bank_row_sums": [float(t) for t in bank.sum(axis=1)], "items": out}


def main():
    os.makedirs(OUT, exist_ok=True)
    wanted = set(sys.argv[1:])     # file names to write; all of them when none is given
    for name, fn in (("index_parity.json", index_fixture), ("fingerprint_parity.json", fingerprint_fixture),
                     ("pitch_invariant_parity.json", pitch_invariant_fixture), ("pitch_variant_parity.json", pitch_variant_fixture),
                     ("spectral_summary_parity.json", spectral_summary_fixture)):
        if wanted and name not in wanted:
            continue
        data = fn()
        with open(os.path.join(OUT, name), "w", encoding="utf-8") as f:
            json.dump(data, f, indent=None, separators=(",", ":"))
            f.write("\n")
        print(name, os.path.getsize(os.path.join(OUT, name)), "bytes")


if __name__ == "__main__":
    main()

"""D-52 root-cause study: why neighbouring notes of one timbre score as near duplicates (Stream E).

    OPENBLAS_NUM_THREADS=1 python3 -I prototypes/similarity/study_adjacent_notes.py --out FILE

DEVELOPMENT data only: the class set of fresh_sets.json (d52_near_duplicate_validation.class_set.development, seed 701).
The evaluation seed is refused. Generated audio: nothing here is real-world accuracy.

For every pair it records fingerprint/0.1-proto's score and, at that score's best time offset, what the score is made
of: the cells compared (masked in both), each item's masked cells inside the overlap, the cells masked in either, the
agreeing cells, and how many of each item's masked cells carry a positive sign. Classes:
  near_duplicate            original vs its gain, trim, resample, MP3, AAC, noise, EQ and combination copies
  repitched_copy            original vs itself played faster or slower (varispeed) by +/-1, +/-2, +/-12 semitones
  other_note                original vs the same patch rendered at another note (pitched families), by semitone distance
  similar_same_family       two different originals of one family
  unrelated_other_family    two originals of different families
Candidate scores, PROTOTYPES for the proposal only (nothing replaces 0.1):
  union     agreeing cells / cells masked in either item inside the overlap (0.1 divides by the cells masked in both)
  gate02    0.1's score, zero unless the durations are consistent (near-duplicate/0.2-proto's frozen gate)
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from collections import defaultdict
from fractions import Fraction

import numpy as np
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag            # noqa: E402
import fingerprint as fpm         # noqa: E402
from machine import environment   # noqa: E402

MEDIUM, HIGH = 0.8747609942638624, 0.9726329876212781
NOTE_OFFSETS = (-12, -7, -5, -3, -2, -1, 1, 2, 3, 5, 7, 12)
REPITCH = (-12, -2, -1, 1, 2, 12)
GATE02 = (0.70, 0.15)


def varispeed(o: ag.Sound, semitones: int) -> ag.Sound:
    frac = Fraction(2.0 ** (semitones / 12.0)).limit_denominator(200)
    x = resample_poly(np.asarray(o.x, dtype=np.float64), frac.denominator, frac.numerator, axis=0)
    return ag.Sound(f"{o.name}@varispeed{semitones:+d}", o.family, o.sr, x.astype(np.float32), {"semitones": semitones},
                    relation="repitched", source=o.name)


def parts(a: fpm.Fingerprint, b: fpm.Fingerprint) -> dict:
    """0.1's score and what it is made of at its best offset."""
    m = fpm.compare(a, b)
    out = {"score": m.score, "comparable": bool(m.comparable)}
    if not m.comparable:
        return {**out, "joint": 0, "union": 0, "agree": 0, "union_score": 0.0, "jaccard": 0.0}
    off = m.offset_frames                       # frame j of a lines up with frame j - off of b
    j0, j1 = max(0, off), min(a.frames, b.frames + off)
    sa, ma = a.sign[:, j0:j1], a.mask[:, j0:j1]
    sb, mb = b.sign[:, j0 - off:j1 - off], b.mask[:, j0 - off:j1 - off]
    joint = ma & mb
    union = ma | mb
    agree = int(((sa == sb) & joint).sum())
    nj, nu = int(joint.sum()), int(union.sum())
    return {**out, "joint": nj, "union": nu, "agree": agree, "union_score": agree / nu if nu else 0.0,
            "jaccard": nj / nu if nu else 0.0}


def consistent(da: float, db: float) -> bool:
    return abs(da - db) <= max(GATE02[1], (1.0 - GATE02[0]) * max(da, db))


def summary(rows: list[dict], key: str) -> dict:
    v = np.array([r[key] for r in rows], dtype=float)
    return {"n": len(rows), "p05": round(float(np.quantile(v, 0.05)), 4), "p50": round(float(np.quantile(v, 0.5)), 4),
            "p95": round(float(np.quantile(v, 0.95)), 4), "at_medium": round(float(np.mean(v >= MEDIUM)), 4),
            "at_high": round(float(np.mean(v >= HIGH)), 4)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    with open(os.path.join(HERE, "fresh_sets.json"), encoding="utf-8") as f:
        sets = json.load(f)["d52_near_duplicate_validation"]["class_set"]
    seed, per_family = sets["development"]["seed"], sets["development"]["per_family"]
    assert seed != sets["evaluation"]["seed"]
    if not ag.ffmpeg_available():
        print("ERROR: ffmpeg not found; no result is reported.", file=sys.stderr)
        return 2
    t0 = time.perf_counter()
    rng = np.random.default_rng([seed, 1])
    originals = ag.make_originals(seed, per_family)
    fp = {}
    dur = {}

    def add(s: ag.Sound):
        fp[s.name] = fpm.fingerprint(s.x, s.sr, fpm.DEFAULT)
        dur[s.name] = float(s.duration_s)
        return s.name

    pairs = []                                   # (a, b, class, detail, family)
    for o in originals:
        add(o)
        for rel in ag.MAIN_RELATIONS:
            pairs.append((o.name, add(ag.make_variant(o, rel, rng)), "near_duplicate", rel, o.family))
        for st in REPITCH:
            pairs.append((o.name, add(varispeed(o, st)), "repitched_copy", f"{abs(st)} st", o.family))
        if o.family in ag.PITCHED_FAMILIES:
            for st in NOTE_OFFSETS:
                pairs.append((o.name, add(ag.other_note(o, st, seed)), "other_note", f"{abs(st)} st", o.family))
    for i, x in enumerate(originals):
        for y in originals[i + 1:]:
            pairs.append((x.name, y.name, "similar_same_family" if x.family == y.family else "unrelated_other_family", x.family if x.family == y.family else "", x.family))

    rows = []
    for x, y, cls, detail, fam in pairs:
        p = parts(fp[x], fp[y])
        p.update({"class": cls, "detail": detail, "family": fam,
                  "gate02": p["score"] if consistent(dur[x], dur[y]) else 0.0})
        rows.append(p)

    # what a masked cell is: the share of masked cells with a positive sign (a local spectral peak), per family
    positive = defaultdict(list)
    density = defaultdict(list)
    for o in originals:
        f = fp[o.name]
        n = int(f.mask.sum())
        if n:
            positive[o.family].append(float((f.sign & f.mask).sum()) / n)
            density[o.family].append(n / f.mask.size)

    by = defaultdict(list)
    for r in rows:
        by[(r["class"], "")].append(r)
        if r["class"] in ("other_note", "repitched_copy", "near_duplicate"):
            by[(r["class"], r["detail"])].append(r)
        if r["class"] == "other_note":
            by[("other_note by family", r["family"])].append(r)
    table = []
    for (cls, detail), rs in sorted(by.items()):
        table.append({"class": cls, "detail": detail, "score_0.1": summary(rs, "score"), "union": summary(rs, "union_score"),
                      "gate02": summary(rs, "gate02"), "jaccard_p50": round(float(np.median([r["jaccard"] for r in rs])), 4),
                      "comparable": round(float(np.mean([r["comparable"] for r in rs])), 4)})

    pos = [r for r in rows if r["class"] == "near_duplicate"]
    neg = [r for r in rows if r["class"] != "near_duplicate"]

    def operating(key: str, fpr: float) -> dict:
        s = np.sort(np.array([r[key] for r in neg]))[::-1]
        t = float(np.nextafter(s[int(np.floor(fpr * len(s)))], np.inf))
        tp = sum(r[key] >= t for r in pos)
        fps = sum(r[key] >= t for r in neg)
        return {"threshold": round(t, 4), "recall": round(tp / len(pos), 4), "fp": int(fps), "negatives": len(neg),
                "precision_in_this_set": round(tp / (tp + fps), 4) if tp + fps else None}

    def fixed(key: str, t: float) -> dict:
        tp = sum(r[key] >= t for r in pos)
        out = {"threshold": t, "recall": round(tp / len(pos), 4), "tp": int(tp), "positives": len(pos)}
        for cls in ("other_note", "repitched_copy", "similar_same_family", "unrelated_other_family"):
            c = [r for r in neg if r["class"] == cls]
            out[f"fp_{cls}"] = f"{sum(r[key] >= t for r in c)}/{len(c)}"
        fps = sum(r[key] >= t for r in neg)
        out["precision_in_this_set"] = round(tp / (tp + fps), 4) if tp + fps else None
        return out

    result = {"environment": environment({"script": "study_adjacent_notes.py", "seed": seed, "per_family": per_family}),
              "set": "class set, DEVELOPMENT", "seed": seed, "originals": len(originals), "pairs": len(rows),
              "masked_cells": {f: {"positive_sign_share_median": round(float(np.median(v)), 4), "mask_density_median": round(float(np.median(density[f])), 4)}
                               for f, v in sorted(positive.items())},
              "table": table,
              "at_0.1_thresholds": {"score_0.1 medium": fixed("score", MEDIUM), "score_0.1 high": fixed("score", HIGH),
                                    "gate02 medium": fixed("gate02", MEDIUM)},
              "negatives_at_1pct_fpr": {k: operating(k, 0.01) for k in ("score", "union_score", "gate02")},
              "negatives_at_0.1pct_fpr": {k: operating(k, 0.001) for k in ("score", "union_score", "gate02")},
              "seconds": round(time.perf_counter() - t0, 1)}
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1)
    print(f"class set DEVELOPMENT seed {seed}: {len(originals)} originals, {len(rows)} pairs, {result['seconds']} s")
    print("masked cells (share with a positive sign; mask density):", json.dumps(result["masked_cells"]))
    for r in table:
        s, u = r["score_0.1"], r["union"]
        print(f"{r['class']:26s} {r['detail']:14s} n {s['n']:5d}  0.1 score p05/p50/p95 {s['p05']:.3f}/{s['p50']:.3f}/{s['p95']:.3f}  >=medium {s['at_medium']:.3f} >=high {s['at_high']:.3f}"
              f"  | union p05/p50/p95 {u['p05']:.3f}/{u['p50']:.3f}/{u['p95']:.3f}  | cells in both / in either (median) {r['jaccard_p50']:.3f}  comparable {r['comparable']:.2f}")
    for k, v in result["at_0.1_thresholds"].items():
        print(k, json.dumps(v))
    for name in ("negatives_at_1pct_fpr", "negatives_at_0.1pct_fpr"):
        for k, v in result[name].items():
            print(name, k, json.dumps(v))
    return 0


if __name__ == "__main__":
    sys.exit(main())

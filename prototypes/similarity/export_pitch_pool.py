"""Exports a generated pitch-candidate pool for the C++ index-path check (sv_similarity_bench pitchinv).

    OPENBLAS_NUM_THREADS=1 python3 prototypes/similarity/export_pitch_pool.py --seed 501 --out DIR

Generates the pool of eval_pitch_candidates.py for one split (the same items, in the same order) and
writes, in DIR (outside the repository; it is several hundred MB):
* pcm.f32: every item's audio, interleaved float32 frames exactly as generated, one item after another;
* pool.json: per item its sample rate, channels, frames and offset in pcm.f32 (in floats), its category
  and its origin's row; the pitch-variant queries with their mode and shift; and the Python figures:
  - "exact": strict recall@10 of the pitch-invariant vector computed as eval_pitch_candidates.py does
    (float32 vectors, float32 matrix product, stable sort), so it must equal results/pitch_candidates.json;
  - "float64": the same with the products in float64, to show how much rounding alone moves the figure;
  - "replica_f16": the same with the rows rounded to float16 and the float32 query, as BruteForceIndex
    stores and searches them (scores ordered descending, then row ascending);
* python_vectors.f32: the Python vectors (rows x 160, float32), from pitch_invariant.summary_from_audio.
* pairs.json (with --pairs): the pitch-variant check's pairs and Python's results for them
  (pitch_variants.verify), for sv_similarity_bench pitchvar (RESULTS.md section 4.3, P2): every pitch
  variant with its original (seeded random order), every pair of originals, CROSS_NEGATIVES random
  (original, pitch variant of another original) pairs, each original with its unshifted copies, and each
  original with its other notes (L6, reported apart).
Each query also lists its "related" rows: its original and the original's unshifted copies (gain, trim,
sample rate); "related" recall counts a query as found when any of them is among its 10 candidates.
Everything is generated; no file of any library is read, and nothing is written outside DIR.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from collections import defaultdict

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag                  # noqa: E402
import eval_pitch_candidates as ec      # noqa: E402
import pitch_invariant as pi            # noqa: E402
import pitch_variants as pv             # noqa: E402

FORMAT = "sv-e-pitch-pool/2"            # /2: per-query related rows and related recall; optional pairs.json
PV_THRESHOLD = ec.PV_THRESHOLD
CROSS_NEGATIVES = 3000


class ExportPool(ec.Pool):
    def __init__(self, seed: int, per_family: int, pcm_path: str):
        self.pcm = open(pcm_path, "wb")
        self.offset = 0
        self.audio: list[dict] = []
        try:
            super().__init__(seed, per_family)
        finally:
            self.pcm.close()

    def _add(self, s: ag.Sound, origin, category, summ, inv, true_st=None, mode=None):
        super()._add(s, origin, category, summ, inv, true_st=true_st, mode=mode)
        x = np.ascontiguousarray(s.x, dtype=np.float32)
        ch = 1 if x.ndim == 1 else int(x.shape[1])
        self.pcm.write(x.tobytes())
        self.audio.append({"sr": int(s.sr), "channels": ch, "frames": int(x.shape[0]), "offset": self.offset})
        self.offset += int(x.size)


def related_rows(pool: ec.Pool, q: str) -> list[int]:
    o = pool.meta[q]["origin"]
    return [pool.index[o]] + [pool.index[n] for n in pool.names if pool.meta[n]["origin"] == o and pool.meta[n]["category"] == "copy"]


def recall_by_cell(pool: ec.Pool, scores_of, related: bool = False) -> tuple[dict, list[bool]]:
    hit, cnt = defaultdict(int), defaultdict(int)
    per_query = []
    for q in pool.queries:
        m = pool.meta[q]
        key = f"{m['mode']} {abs(m['true_st'])}"
        s = scores_of(pool.index[q])
        s[pool.index[q]] = -np.inf
        top = np.argsort(-s, kind="stable")[:10]
        targets = related_rows(pool, q) if related else [pool.index[m["origin"]]]
        found = bool(any(t in top for t in targets))
        per_query.append(found)
        hit[key] += found
        cnt[key] += 1
    return {"overall": sum(hit.values()) / sum(cnt.values()), "hits": sum(hit.values()), "queries": sum(cnt.values()),
            "cells": {k: {"recall": hit[k] / cnt[k], "hits": hit[k], "queries": cnt[k]} for k in sorted(cnt)}}, per_query


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--seed", type=int, required=True)
    ap.add_argument("--per-family", type=int, default=8)
    ap.add_argument("--out", required=True)
    ap.add_argument("--pairs", action="store_true", help="also write pairs.json with Python's pitch-variant results")
    a = ap.parse_args(argv)
    os.makedirs(a.out, exist_ok=True)
    pool = ExportPool(a.seed, a.per_family, os.path.join(a.out, "pcm.f32"))
    X = pool.vectors["pitch-invariant"].astype(np.float32)
    # The reference entry point gives the same vectors as the evaluation (checked on every item here).
    data = np.memmap(os.path.join(a.out, "pcm.f32"), dtype="<f4", mode="r")
    for i, it in enumerate(pool.audio):
        x = data[it["offset"]: it["offset"] + it["frames"] * it["channels"]]
        x = x.reshape(-1, it["channels"]) if it["channels"] > 1 else x
        if not np.array_equal(pi.summary_from_audio(x, it["sr"]), X[i]):
            print(f"ERROR: item {i}: summary_from_audio differs from the evaluated vector", file=sys.stderr)
            return 2
    del data
    X.tofile(os.path.join(a.out, "python_vectors.f32"))
    X64 = X.astype(np.float64)
    R16 = X.astype(np.float16).astype(np.float64)
    exact, exact_q = recall_by_cell(pool, lambda i: X @ X[i])                      # as the evaluation
    wide, _ = recall_by_cell(pool, lambda i: X64 @ X64[i])
    replica, replica_q = recall_by_cell(pool, lambda i: R16 @ X64[i])
    rel_exact, rel_exact_q = recall_by_cell(pool, lambda i: X @ X[i], related=True)
    rel_wide, _ = recall_by_cell(pool, lambda i: X64 @ X64[i], related=True)
    rel_replica, rel_replica_q = recall_by_cell(pool, lambda i: R16 @ X64[i], related=True)
    names = pool.names
    meta = {"format": FORMAT, "seed": a.seed, "per_family": a.per_family, "dimension": int(X.shape[1]),
            "method": pi.METHOD,
            "items": [dict(pool.audio[i], category=pool.meta[n]["category"], origin=pool.index[pool.meta[n]["origin"]])
                      for i, n in enumerate(names)],
            "queries": [{"row": pool.index[q], "origin": pool.index[pool.meta[q]["origin"]],
                         "cell": f"{pool.meta[q]['mode']} {abs(pool.meta[q]['true_st'])}",
                         "exact_hit": exact_q[k], "replica_f16_hit": replica_q[k], "related": related_rows(pool, q),
                         "related_exact_hit": rel_exact_q[k], "related_replica_f16_hit": rel_replica_q[k]}
                        for k, q in enumerate(pool.queries)],
            "python": {"exact": exact, "float64": wide, "replica_f16": replica,
                       "related_exact": rel_exact, "related_float64": rel_wide, "related_replica_f16": rel_replica}}
    with open(os.path.join(a.out, "pool.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, separators=(",", ":"))
    summary = {"items": len(names), "queries": len(pool.queries), "pcm_bytes": 4 * pool.offset,
               "python_exact_recall_at_10": round(exact["overall"], 4), "python_float64_recall_at_10": round(wide["overall"], 4),
               "python_replica_f16_recall_at_10": round(replica["overall"], 4),
               "related_exact": round(rel_exact["overall"], 4), "related_float64": round(rel_wide["overall"], 4),
               "related_replica_f16": round(rel_replica["overall"], 4)}
    if a.pairs:
        summary.update(write_pairs(pool, a.seed, os.path.join(a.out, "pairs.json")))
    print(json.dumps(summary))
    return 0


def write_pairs(pool: ec.Pool, seed: int, path: str) -> dict:
    rng = np.random.default_rng([seed, 2])
    meta, idx = pool.meta, pool.index
    originals = [n for n in pool.names if meta[n]["category"] == "original"]
    pairs = []
    for q in pool.queries:
        o = meta[q]["origin"]
        a, b = (o, q) if rng.random() < 0.5 else (q, o)
        pairs.append((a, b, "positive", f"{meta[q]['mode']} {abs(meta[q]['true_st'])}"))
    for i, a in enumerate(originals):
        for b in originals[i + 1:]:
            pairs.append((a, b, "same_family" if meta[a]["family"] == meta[b]["family"] else "other_family", ""))
    possible = sum(1 for a in originals for v in pool.queries if meta[v]["origin"] != a)
    if possible < CROSS_NEGATIVES:
        raise SystemExit(f"ERROR: only {possible} distinct cross-variant pairs exist; use a larger pool")
    seen = set()
    while len(seen) < CROSS_NEGATIVES:
        a = originals[int(rng.integers(len(originals)))]
        v = pool.queries[int(rng.integers(len(pool.queries)))]
        if meta[v]["origin"] != a:
            seen.add((a, v))
    pairs += [(a, v, "cross_variant", "") for a, v in sorted(seen)]
    for n in pool.names:
        if meta[n]["category"] == "copy":
            pairs.append((meta[n]["origin"], n, "unshifted_copy", ""))
        elif meta[n]["category"] == "other_note":
            pairs.append((meta[n]["origin"], n, "other_note", ""))
    out = []
    for a, b, cat, cell in pairs:
        m = pv.verify(pool.items[a], pool.items[b])
        out.append({"a": idx[a], "b": idx[b], "category": cat, "cell": cell, "score": m.score, "effective": m.effective,
                    "semitones": m.semitones, "mode": m.mode, "matched_as": m.matched_as, "kept": m.kept, "candidates": m.candidates,
                    "unshifted": m.unshifted})
    pos = [p for p in out if p["category"] == "positive"]
    neg = [p for p in out if p["category"] in ("same_family", "other_family", "cross_variant", "unshifted_copy")]
    notes = [p for p in out if p["category"] == "other_note"]
    acc = lambda p: p["effective"] >= PV_THRESHOLD   # noqa: E731
    totals = {"threshold": PV_THRESHOLD, "positives": len(pos), "negatives": len(neg), "other_notes": len(notes),
              "recall": sum(map(acc, pos)) / len(pos), "fpr": sum(map(acc, neg)) / len(neg),
              "other_notes_accepted": sum(map(acc, notes))}
    with open(path, "w", encoding="utf-8") as f:
        json.dump({"format": "sv-e-pitch-pairs/1", "method": pv.METHOD, "seed": seed, "totals": totals, "pairs": out}, f, separators=(",", ":"))
    return {"pairs": len(out), "python_recall": round(totals["recall"], 4), "python_fpr": round(totals["fpr"], 5),
            "python_other_notes_accepted": totals["other_notes_accepted"]}


if __name__ == "__main__":
    sys.exit(main())

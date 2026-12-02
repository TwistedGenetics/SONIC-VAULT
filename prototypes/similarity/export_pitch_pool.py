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

FORMAT = "sv-e-pitch-pool/1"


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


def recall_by_cell(pool: ec.Pool, scores_of) -> tuple[dict, list[bool]]:
    hit, cnt = defaultdict(int), defaultdict(int)
    per_query = []
    for q in pool.queries:
        m = pool.meta[q]
        key = f"{m['mode']} {abs(m['true_st'])}"
        s = scores_of(pool.index[q])
        s[pool.index[q]] = -np.inf
        top = np.argsort(-s, kind="stable")[:10]
        found = bool(pool.index[m["origin"]] in top)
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
    names = pool.names
    meta = {"format": FORMAT, "seed": a.seed, "per_family": a.per_family, "dimension": int(X.shape[1]),
            "method": pi.METHOD,
            "items": [dict(pool.audio[i], category=pool.meta[n]["category"], origin=pool.index[pool.meta[n]["origin"]])
                      for i, n in enumerate(names)],
            "queries": [{"row": pool.index[q], "origin": pool.index[pool.meta[q]["origin"]],
                         "cell": f"{pool.meta[q]['mode']} {abs(pool.meta[q]['true_st'])}",
                         "exact_hit": exact_q[k], "replica_f16_hit": replica_q[k]} for k, q in enumerate(pool.queries)],
            "python": {"exact": exact, "float64": wide, "replica_f16": replica}}
    with open(os.path.join(a.out, "pool.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, separators=(",", ":"))
    print(json.dumps({"items": len(names), "queries": len(pool.queries), "pcm_bytes": 4 * pool.offset,
                      "python_exact_recall_at_10": round(exact["overall"], 4), "python_float64_recall_at_10": round(wide["overall"], 4),
                      "python_replica_f16_recall_at_10": round(replica["overall"], 4)}))
    return 0


if __name__ == "__main__":
    sys.exit(main())

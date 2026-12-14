"""Exports bench_index.py's synthetic vectors, queries and exact ground truth for the C++ measurement.

    python3 prototypes/similarity/export_vectors.py --n 100000 --queries 1000 --out /tmp/sv-e/vec-100k
    build/local/tests/sv_similarity_bench index --dir /tmp/sv-e/vec-100k ...

Same space (vectors.SyntheticSpace, default parameters), the same query ids (seed 7, as bench_index.py)
and the same exact float32 top 10, so the C++ figures can be set beside results/index_*.json.
Writes, in --out (outside the repository; the vectors are large): vectors.f16 (row-major float16, as the
product stores embeddings), query_ids.i64, query_vectors.f32, truth_top10.i64 and meta.json.
Streams chunk by chunk: the process stays small even at 1M (the vectors file is 1 GB on disk).
"""
from __future__ import annotations

import os
for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")

import argparse      # noqa: E402
import json          # noqa: E402
import sys           # noqa: E402
import time          # noqa: E402

import numpy as np   # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from machine import environment, peak_rss_mib            # noqa: E402
from vectors import BENCH_FORMAT, CHUNK, SpaceParams, SyntheticSpace, TopK   # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--n", type=int, required=True)
    ap.add_argument("--dim", type=int, default=512)
    ap.add_argument("--queries", type=int, default=1000)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    os.makedirs(a.out, exist_ok=True)
    t0 = time.perf_counter()
    space = SyntheticSpace(SpaceParams(dim=a.dim))
    rng = np.random.default_rng(a.seed)
    qids = np.sort(rng.choice(a.n, a.queries, replace=False)).astype(np.int64)    # as bench_index.py
    Q = np.empty((a.queries, a.dim), dtype=np.float32)
    for first, X, _ in space.chunks(a.n):
        inq = (qids >= first) & (qids < first + CHUNK)
        Q[inq] = X[qids[inq] - first]
    gt = TopK(qids, 100)                                                           # as bench_index.py
    with open(os.path.join(a.out, "vectors.f16"), "wb") as f:
        for first, X, _ in space.chunks(a.n):
            X.astype("<f2").tofile(f)
            gt.update(Q, first, X)
    truth = gt.result()[0][:, :10].astype("<i8")
    qids.astype("<i8").tofile(os.path.join(a.out, "query_ids.i64"))
    Q.astype("<f4").tofile(os.path.join(a.out, "query_vectors.f32"))
    truth.tofile(os.path.join(a.out, "truth_top10.i64"))
    meta = {"format": BENCH_FORMAT, "environment": environment({"script": "export_vectors.py", "args": vars(a)}), "space": space.p.__dict__,
            "n": a.n, "dim": a.dim, "queries": a.queries, "seconds": round(time.perf_counter() - t0, 1), "peak_rss_mib": round(peak_rss_mib(), 1)}
    with open(os.path.join(a.out, "meta.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=1, default=str)
    print(json.dumps({k: meta[k] for k in ("n", "queries", "seconds", "peak_rss_mib")}))
    return 0


if __name__ == "__main__":
    sys.exit(main())

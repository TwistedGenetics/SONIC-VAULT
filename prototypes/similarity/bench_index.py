"""Vector-index benchmark on synthetic unit vectors with planted near neighbours (deliverable 2b).

    python3 prototypes/similarity/bench_index.py --n 100000
    python3 prototypes/similarity/bench_index.py --n 1000000 --queries 500 --bf-latency-queries 30

Single-threaded BLAS by default (OPENBLAS_NUM_THREADS=1 unless already set), so figures are
per-core and less disturbed by the other agents on this machine. These are sandbox figures (shared
2-core x86-64 VM), not reference-Mac figures.

Method
* Vectors: vectors.SyntheticSpace (512-d by default, like the CLAP candidates in doc 07), generated
  chunk by chunk. Pass A collects the queries, a training sample and the planted-group ids; pass B
  assigns and PQ-encodes every vector and updates the exact ground truth (float32, streaming; the
  top 100, so the similarity gap between rank 10 and rank 100 is recorded);
  pass C fills the list-ordered float16 store (and, up to --bf32-max items, a float32 copy).
* Queries: `--queries` random library items ("find similar to this sample"); each search excludes
  the query itself. recall@10 = |approximate top 10 & exact float32 top 10| / 10, averaged.
  Planted recall = share of each query's planted group mates found in its top 10.
* Latency: wall time of one query at a time (perf_counter), p50/p95/mean in ms. For float16 brute
  force at large N only `--bf-latency-queries` are timed; its recall uses the batched path, which
  ranks identically.
* Memory: bytes of each index's arrays (exact), and the process's peak RSS (getrusage).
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

from ann_index import IVF, BruteForce                          # noqa: E402
from machine import current_rss_mib, environment, peak_rss_mib  # noqa: E402
from vectors import CHUNK, SpaceParams, SyntheticSpace, TopK   # noqa: E402

K = 10


def _stats(ms: list[float]) -> dict:
    a = np.asarray(ms)
    return {"n": int(a.size), "p50_ms": round(float(np.percentile(a, 50)), 3), "p95_ms": round(float(np.percentile(a, 95)), 3),
            "mean_ms": round(float(a.mean()), 3)}


class Bench:
    def __init__(self, args):
        self.a = args
        self.env = environment({"script": "bench_index.py", "args": vars(args)})
        self.space = SyntheticSpace(SpaceParams(dim=args.dim, structured=not args.uniform))
        self.res: dict = {"environment": self.env, "space": self.space.p.__dict__, "n": args.n, "dim": args.dim,
                          "rss_mib": {}, "generation_seconds": 0.0, "methods": []}

    def rss(self, label):
        self.res["rss_mib"][label] = {"current": round(current_rss_mib(), 1), "peak": round(peak_rss_mib(), 1)}

    def gen(self):
        t = time.perf_counter()
        for item in self.space.chunks(self.a.n):
            self.res["generation_seconds"] += time.perf_counter() - t
            yield item
            t = time.perf_counter()

    def build(self):
        a, n, d = self.a, self.a.n, self.a.dim
        rng = np.random.default_rng(a.seed)
        self.qids = np.sort(rng.choice(n, a.queries, replace=False)).astype(np.int64)
        self.Q = np.empty((a.queries, d), dtype=np.float32)
        self.base = np.empty(n, dtype=np.int64)
        per_chunk = int(np.ceil(a.train / (n // CHUNK)))
        train = []
        for first, X, b in self.gen():                                         # pass A
            self.base[first:first + CHUNK] = b
            inq = (self.qids >= first) & (self.qids < first + CHUNK)
            self.Q[inq] = X[self.qids[inq] - first]
            train.append(X[rng.choice(CHUNK, min(per_chunk, CHUNK), replace=False)])
        train = np.concatenate(train)[: a.train]
        self.rss("after_pass_A")
        self.ivf = IVF(d, a.nlist, tuple(a.pq_m), seed=a.seed)
        self.ivf.train(train, a.coarse_iters, a.pq_iters)
        del train
        self.ivf.begin(n)
        gt = TopK(self.qids, 100)
        gt_seconds = 0.0
        for first, X, _ in self.gen():                                         # pass B
            self.ivf.encode_chunk(first, X)
            t = time.perf_counter(); gt.update(self.Q, first, X); gt_seconds += time.perf_counter() - t
        gt_ids, gt_scores = gt.result()
        self.gt = gt_ids[:, :K]
        self.res["ground_truth_similarity"] = {f"rank_{r}": {"mean": round(float(gt_scores[:, r - 1].mean()), 4),
                                                             "p5": round(float(np.percentile(gt_scores[:, r - 1], 5)), 4),
                                                             "p95": round(float(np.percentile(gt_scores[:, r - 1], 95)), 4)}
                                               for r in (1, 2, 5, 10, 20, 50, 100)}
        self.res["ground_truth_seconds"] = round(gt_seconds, 2)
        self.ivf.finish_layout(with_store=True)
        self.store32 = np.empty((n, d), dtype=np.float32) if n <= a.bf32_max else None
        for first, X, _ in self.gen():                                         # pass C
            self.ivf.fill_chunk(first, X)
            if self.store32 is not None:
                self.store32[first:first + CHUNK] = X
        self.res["generation_seconds"] = round(self.res["generation_seconds"], 2)
        self.res["build_seconds"] = {k: round(v, 2) for k, v in self.ivf.times.seconds.items()}
        sizes = self.ivf.list_sizes
        self.res["list_sizes"] = {"nlist": int(len(sizes)), "min": int(sizes.min()), "median": int(np.median(sizes)), "max": int(sizes.max()),
                                  "empty": int((sizes == 0).sum())}
        self.rss("after_build")
        # planted group mates of each query (groups are contiguous id ranges starting at the base id)
        self.mates = []
        for q in self.qids:
            b0 = int(self.base[q]); ids = []
            i = b0
            while i < n and self.base[i] == b0:
                if i != q:
                    ids.append(i)
                i += 1
            self.mates.append(ids)
        self.res["queries_with_planted_mates"] = int(sum(1 for m in self.mates if m))

    def _quality(self, found: list[np.ndarray]) -> dict:
        rec = [len(set(f[:K].tolist()) & set(g.tolist())) / K for f, g in zip(found, self.gt)]
        pm = [len(set(f[:K].tolist()) & set(m)) / len(m) for f, m in zip(found, self.mates) if m]
        return {"recall_at_10": round(float(np.mean(rec)), 4), "planted_recall_at_10": round(float(np.mean(pm)), 4) if pm else None}

    def run_single(self, name, fn, params, memory, max_queries=None):
        lat, found = [], []
        nq = len(self.qids) if max_queries is None else min(max_queries, len(self.qids))
        for i in range(nq):
            t = time.perf_counter()
            ids, _ = fn(self.Q[i], int(self.qids[i]))
            lat.append(1000.0 * (time.perf_counter() - t))
            found.append(ids)
        q = self._quality(found) if nq == len(self.qids) else {}
        row = {"method": name, "params": params, "latency": _stats(lat), **q, "memory_bytes": memory,
               "memory_mib_total": round(sum(memory.values()) / 2 ** 20, 2)}
        self.res["methods"].append(row)
        print(json.dumps({k: row[k] for k in ("method", "params", "latency", "memory_mib_total")} | q), flush=True)
        return row

    def run(self):
        a = self.a
        if self.store32 is not None:
            bf = BruteForce(self.store32)
            row = self.run_single("bruteforce_f32", lambda q, x: bf.search(q, K, x), {}, {"vectors_f32": bf.nbytes},
                                  max_queries=a.bf_latency_queries)
            row.update(self._quality(list(bf.search_batch(self.Q, K, self.qids))))
            row["recall_source"] = "batched path"
        bf16 = BruteForce(self.ivf.store, self.ivf.pos2id.astype(np.int64))
        row = self.run_single("bruteforce_f16", lambda q, x: bf16.search(q, K, x), {}, {"vectors_f16": bf16.nbytes, "ids": self.ivf.pos2id.nbytes},
                              max_queries=a.bf_latency_queries)
        row.update(self._quality(list(bf16.search_batch(self.Q, K, self.qids))))
        row["recall_source"] = "batched path"
        self.rss("after_bruteforce")
        for npb in a.nprobe:
            self.run_single("ivf_flat_f16", lambda q, x, npb=npb: self.ivf.search_flat(q, K, npb, x),
                            {"nlist": a.nlist, "nprobe": npb}, self.ivf.nbytes("flat"))
        for m in a.pq_m:
            for npb in a.nprobe:
                for rr in a.rerank:
                    mem = self.ivf.nbytes("pq", m)
                    if rr:
                        mem = dict(mem, rerank_vectors_f16=self.ivf.store.nbytes)
                    self.run_single(f"ivf_pq{m}" + (f"_rerank{rr}" if rr else ""),
                                    lambda q, x, m=m, npb=npb, rr=rr: self.ivf.search_pq(q, K, npb, m, rr, x),
                                    {"nlist": a.nlist, "nprobe": npb, "m": m, "rerank": rr}, mem)
        self.rss("end")
        self.res["environment"]["load_average_at_end"] = os.getloadavg()


def main(argv=None):
    ap = argparse.ArgumentParser(description="Stream E vector-index benchmark (sandbox figures, not reference-Mac figures)")
    ap.add_argument("--n", type=int, default=100_000)
    ap.add_argument("--dim", type=int, default=512)
    ap.add_argument("--uniform", action="store_true", help="no families: uniform random bases (adversarial)")
    ap.add_argument("--queries", type=int, default=1000)
    ap.add_argument("--bf-latency-queries", type=int, default=200)
    ap.add_argument("--nlist", type=int, default=None)
    ap.add_argument("--pq-m", type=int, nargs="+", default=[64, 32])
    ap.add_argument("--nprobe", type=int, nargs="+", default=[1, 4, 8, 16, 32, 64])
    ap.add_argument("--rerank", type=int, nargs="+", default=[0, 100, 500])
    ap.add_argument("--train", type=int, default=100_000)
    ap.add_argument("--coarse-iters", type=int, default=15)
    ap.add_argument("--pq-iters", type=int, default=15)
    ap.add_argument("--bf32-max", type=int, default=200_000, help="largest N with a float32 brute-force copy")
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--out", default=None)
    a = ap.parse_args(argv)
    if a.nlist is None:
        a.nlist = int(2 ** round(np.log2(np.sqrt(a.n))))                  # about sqrt(N), a power of two
    a.train = min(a.train, a.n)
    out = a.out or os.path.join(HERE, "results", f"index_{'uniform' if a.uniform else 'clustered'}_{a.n}.json")
    b = Bench(a)
    t0 = time.perf_counter()
    b.build()
    b.run()
    b.res["total_seconds"] = round(time.perf_counter() - t0, 1)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(b.res, f, indent=1, default=lambda o: o.tolist() if hasattr(o, "tolist") else str(o))
    print(f"wrote {out}; peak RSS {peak_rss_mib():.1f} MiB; total {b.res['total_seconds']} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())

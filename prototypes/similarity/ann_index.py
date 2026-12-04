"""Vector indexes for the Stream E benchmark (prototype; own NumPy implementations).

All indexes rank by inner product on L2-normalised vectors (= cosine), as contract C2 specifies.
Every search excludes the query's own id, because "Find Similar Sounds" starts from a library sample.

* BruteForce: exact scan of a float32 or float16 matrix (float16 is the stored form of embeddings,
  doc 08; it is converted to float32 block by block, as NumPy has no float16 matrix product).
* IVF: a coarse spherical k-means quantiser (`nlist` lists) over a list-ordered float16 store.
  - IVF-Flat search: exact scores inside the `nprobe` nearest lists.
  - IVF-PQ search: product-quantised residuals (`m` sub-quantisers of 256 centroids, `m` bytes per
    vector), asymmetric distance tables, then optionally an exact re-rank of the best `rerank`
    candidates from the float16 store (in the product: the embeddings table or a float16 sidecar).
"""
from __future__ import annotations

import time
from dataclasses import dataclass, field

import numpy as np
import scipy.sparse as sp


def normalise_rows(X: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(X, axis=1, keepdims=True)
    n[n == 0] = 1.0
    return X / n


def _cluster_sums(X: np.ndarray, assign: np.ndarray, k: int) -> tuple[np.ndarray, np.ndarray]:
    n = X.shape[0]
    M = sp.csr_matrix((np.ones(n, dtype=np.float32), (assign, np.arange(n))), shape=(k, n))
    return np.asarray(M @ X), np.bincount(assign, minlength=k)


def assign_ip(X: np.ndarray, C: np.ndarray, batch: int = 8192) -> np.ndarray:
    out = np.empty(X.shape[0], dtype=np.int32)
    for i in range(0, X.shape[0], batch):
        out[i:i + batch] = np.argmax(X[i:i + batch] @ C.T, axis=1)
    return out


def assign_l2(X: np.ndarray, C: np.ndarray, batch: int = 16384) -> np.ndarray:
    cn = (C * C).sum(axis=1)
    out = np.empty(X.shape[0], dtype=np.uint8 if C.shape[0] <= 256 else np.int32)
    for i in range(0, X.shape[0], batch):
        out[i:i + batch] = np.argmin(cn[None, :] - 2.0 * (X[i:i + batch] @ C.T), axis=1)
    return out


def spherical_kmeans(X: np.ndarray, k: int, iters: int, rng: np.random.Generator) -> np.ndarray:
    C = X[rng.choice(X.shape[0], k, replace=False)].astype(np.float32).copy()
    for _ in range(iters):
        a = assign_ip(X, C)
        sums, counts = _cluster_sums(X, a, k)
        empty = counts == 0
        sums[empty] = X[rng.choice(X.shape[0], int(empty.sum()), replace=False)]
        C = normalise_rows(sums).astype(np.float32)
    return C


def l2_kmeans(X: np.ndarray, k: int, iters: int, rng: np.random.Generator) -> np.ndarray:
    C = X[rng.choice(X.shape[0], k, replace=False)].astype(np.float32).copy()
    for _ in range(iters):
        a = assign_l2(X, C).astype(np.int64)
        sums, counts = _cluster_sums(X, a, k)
        empty = counts == 0
        C = np.where(empty[:, None], X[rng.choice(X.shape[0], k, replace=False)], sums / np.maximum(counts, 1)[:, None]).astype(np.float32)
    return C


def _topk(scores: np.ndarray, ids: np.ndarray, k: int, exclude: int | None):
    if exclude is not None:
        keep = ids != exclude
        scores, ids = scores[keep], ids[keep]
    if len(scores) > k:
        part = np.argpartition(-scores, k - 1)[:k]
        scores, ids = scores[part], ids[part]
    order = np.argsort(-scores, kind="stable")
    return ids[order], scores[order]


class BruteForce:
    def __init__(self, store: np.ndarray, ids: np.ndarray | None = None, block: int = 32768):
        self.store = store                      # float32 or float16 [n, d]
        self.ids = np.arange(store.shape[0], dtype=np.int64) if ids is None else ids
        self.block = block

    @property
    def nbytes(self) -> int:
        return int(self.store.nbytes)

    def scores(self, q: np.ndarray) -> np.ndarray:
        if self.store.dtype == np.float32:
            return self.store @ q
        out = np.empty(self.store.shape[0], dtype=np.float32)
        for i in range(0, self.store.shape[0], self.block):
            out[i:i + self.block] = self.store[i:i + self.block].astype(np.float32) @ q
        return out

    def search(self, q: np.ndarray, k: int, exclude: int | None = None):
        return _topk(self.scores(q), self.ids, k, exclude)

    def search_batch(self, Q: np.ndarray, k: int, exclude: np.ndarray, budget_floats: int = 2 ** 24):
        """Same ranking as `search`, many queries per pass over the store (used to measure recall
        quickly). Queries are grouped so the score matrix stays within `budget_floats` (64 MiB)."""
        out = np.empty((Q.shape[0], k), dtype=np.int64)
        n = self.store.shape[0]
        group = max(1, budget_floats // n)
        block = min(self.block, 16384)
        for g0 in range(0, Q.shape[0], group):
            Qg = Q[g0:g0 + group]
            S = np.empty((Qg.shape[0], n), dtype=np.float32)
            for i in range(0, n, block):
                S[:, i:i + block] = Qg @ self.store[i:i + block].astype(np.float32).T
            for j in range(Qg.shape[0]):
                out[g0 + j] = _topk(S[j], self.ids, k, int(exclude[g0 + j]))[0]
        return out


@dataclass
class BuildTimes:
    seconds: dict = field(default_factory=dict)

    def add(self, key: str, t0: float):
        self.seconds[key] = self.seconds.get(key, 0.0) + (time.perf_counter() - t0)


class IVF:
    """Coarse quantiser + list-ordered float16 store (IVF-Flat) + optional PQ codes (IVF-PQ)."""

    def __init__(self, dim: int, nlist: int, pq_m: tuple[int, ...] = (64,), seed: int = 1):
        self.dim, self.nlist, self.pq_m = dim, nlist, tuple(pq_m)
        self.rng = np.random.default_rng(seed)
        self.times = BuildTimes()
        self.centroids: np.ndarray | None = None
        self.codebooks: dict[int, np.ndarray] = {}

    # -- training -------------------------------------------------------------------------------
    def train(self, sample: np.ndarray, coarse_iters: int = 15, pq_iters: int = 15):
        t = time.perf_counter()
        self.centroids = spherical_kmeans(sample, self.nlist, coarse_iters, self.rng)
        self.times.add("train_coarse", t)
        a = assign_ip(sample, self.centroids)
        R = sample - self.centroids[a]
        for m in self.pq_m:
            t = time.perf_counter()
            ds = self.dim // m
            self.codebooks[m] = np.stack([l2_kmeans(np.ascontiguousarray(R[:, j * ds:(j + 1) * ds]), 256, pq_iters, self.rng) for j in range(m)])
            self.times.add(f"train_pq{m}", t)

    # -- adding (two passes: assign and encode, then fill the store) ------------------------------
    def begin(self, n: int):
        self.n = n
        self.assign = np.empty(n, dtype=np.int32)
        self.codes_by_id = {m: np.empty((n, m), dtype=np.uint8) for m in self.pq_m}

    def encode_chunk(self, first_id: int, X: np.ndarray):
        t = time.perf_counter()
        a = assign_ip(X, self.centroids)
        self.assign[first_id:first_id + X.shape[0]] = a
        self.times.add("assign", t)
        R = X - self.centroids[a]
        for m in self.pq_m:
            t = time.perf_counter()
            ds = self.dim // m
            cb = self.codebooks[m]
            out = self.codes_by_id[m][first_id:first_id + X.shape[0]]
            for j in range(m):
                out[:, j] = assign_l2(np.ascontiguousarray(R[:, j * ds:(j + 1) * ds]), cb[j])
            self.times.add(f"encode_pq{m}", t)

    def finish_layout(self, with_store: bool = True):
        t = time.perf_counter()
        order = np.argsort(self.assign, kind="stable")
        counts = np.bincount(self.assign, minlength=self.nlist)
        self.offsets = np.concatenate([[0], np.cumsum(counts)]).astype(np.int64)
        self.pos2id = order.astype(np.int32)                       # position in list order -> id
        self.id2pos = np.empty(self.n, dtype=np.int32)
        self.id2pos[order] = np.arange(self.n, dtype=np.int32)
        self.codes = {m: c[order] for m, c in self.codes_by_id.items()}
        del self.codes_by_id
        self.store = np.empty((self.n, self.dim), dtype=np.float16) if with_store else None
        self.list_sizes = counts
        self.times.add("layout", t)

    def fill_chunk(self, first_id: int, X: np.ndarray):
        t = time.perf_counter()
        self.store[self.id2pos[first_id:first_id + X.shape[0]]] = X.astype(np.float16)
        self.times.add("fill_store", t)

    # -- memory -----------------------------------------------------------------------------------
    def nbytes(self, kind: str, m: int | None = None) -> dict:
        common = {"centroids": self.centroids.nbytes, "offsets": self.offsets.nbytes, "ids": self.pos2id.nbytes}
        if kind == "flat":
            return dict(common, vectors_f16=self.store.nbytes)
        d = dict(common, codes=self.codes[m].nbytes, codebooks=self.codebooks[m].nbytes)
        return d

    # -- search -----------------------------------------------------------------------------------
    def _probe(self, q: np.ndarray, nprobe: int):
        qc = self.centroids @ q
        probe = np.argpartition(-qc, nprobe - 1)[:nprobe] if nprobe < self.nlist else np.arange(self.nlist)
        return qc, probe

    def search_flat(self, q: np.ndarray, k: int, nprobe: int, exclude: int | None = None):
        _, probe = self._probe(q, nprobe)
        sc, pos = [], []
        for l in probe:
            a, b = self.offsets[l], self.offsets[l + 1]
            if b > a:
                sc.append(self.store[a:b].astype(np.float32) @ q)
                pos.append(np.arange(a, b))
        if not sc:
            return np.empty(0, np.int64), np.empty(0, np.float32)
        return _topk(np.concatenate(sc), self.pos2id[np.concatenate(pos)].astype(np.int64), k, exclude)

    def search_pq(self, q: np.ndarray, k: int, nprobe: int, m: int, rerank: int = 0, exclude: int | None = None):
        qc, probe = self._probe(q, nprobe)
        ds = self.dim // m
        lut = np.einsum("jkd,jd->jk", self.codebooks[m], q.reshape(m, ds))          # [m, 256]
        starts, ends = self.offsets[probe], self.offsets[probe + 1]
        sel = np.concatenate([np.arange(a, b) for a, b in zip(starts, ends)]) if len(probe) else np.empty(0, np.int64)
        if sel.size == 0:
            return np.empty(0, np.int64), np.empty(0, np.float32)
        codes = self.codes[m][sel]
        s = np.repeat(qc[probe], ends - starts).astype(np.float32)
        for j in range(m):
            s += lut[j][codes[:, j]]
        ids = self.pos2id[sel].astype(np.int64)
        if rerank <= 0:
            return _topk(s, ids, k, exclude)
        cand_ids, _ = _topk(s, ids, max(rerank, k + 1), exclude)
        exact = self.store[self.id2pos[cand_ids]].astype(np.float32) @ q
        return _topk(exact, cand_ids, k, None)

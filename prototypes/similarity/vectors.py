"""Synthetic embedding space with planted near neighbours (Stream E prototype, deliverable 2b).

A stand-in for contract C2's embeddings until Stream D provides a model. It is NOT a model of any
real embedding: recall measured here checks the index code and gives a first view of the trade-offs;
it must be measured again on real embeddings (Stream D) before any claim about the product.

Structure (deterministic, generated chunk by chunk so a million vectors never exist in float32):
* `n_clusters` "sound families": random unit centres, with Zipf-distributed sizes (a library has many
  more kicks than didgeridoos) and a per-family spread s, so an item's cosine to its centre is about
  1 / sqrt(1 + s^2) (0.78 to 0.53 for the default spreads).
* Planted near neighbours: a fraction of items belong to groups of 2 to 5 (a base and its variants,
  cosine to the base about 0.94 to 0.995), like near duplicates and alternative takes.
* `structured=False` drops the families (uniform random bases on the sphere, an adversarial case for
  any partitioning index) but keeps the planted groups.

Every chunk of CHUNK items depends only on (seed, chunk index), so any chunk can be regenerated.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np

CHUNK = 10_000
# The directory format sv_similarity_bench reads (vectors.f16, query_ids.i64, query_vectors.f32,
# truth_top10.i64, meta.json), written by export_vectors.py and export_embeddings.py.
BENCH_FORMAT = "sv-e-bench-vectors/1"


@dataclass(frozen=True)
class SpaceParams:
    dim: int = 512
    n_clusters: int = 1000
    zipf: float = 1.0
    spread: tuple[float, float] = (0.8, 1.6)
    planted_fraction: float = 0.2          # fraction of items that are in a planted group
    group_size: tuple[int, int] = (2, 5)
    variant_noise: tuple[float, float] = (0.1, 0.35)
    structured: bool = True
    seed: int = 20261201


def _normalise(X: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(X, axis=1, keepdims=True)
    n[n == 0] = 1.0
    return X / n


class SyntheticSpace:
    def __init__(self, p: SpaceParams = SpaceParams()):
        self.p = p
        rng = np.random.default_rng([p.seed, 1])
        self.centres = _normalise(rng.standard_normal((p.n_clusters, p.dim), dtype=np.float32))
        w = 1.0 / np.arange(1, p.n_clusters + 1) ** p.zipf
        self.weights = w / w.sum()
        self.spreads = rng.uniform(*p.spread, size=p.n_clusters).astype(np.float32)
        g_mean = (p.group_size[0] + p.group_size[1]) / 2.0
        f = p.planted_fraction
        self.group_probability = f / (g_mean - (g_mean - 1.0) * f) if f > 0 else 0.0

    def chunk(self, c: int) -> tuple[np.ndarray, np.ndarray]:
        """(X float32 [CHUNK, dim] unit rows, base_id int64 [CHUNK]). base_id is the global id of the
        item's group base (itself for a singleton or a base)."""
        p = self.p
        rng = np.random.default_rng([p.seed, 7, c])
        sizes = np.where(rng.random(CHUNK) < self.group_probability,
                         rng.integers(p.group_size[0], p.group_size[1] + 1, size=CHUNK), 1)
        ends = np.cumsum(sizes)
        n_groups = int(np.searchsorted(ends, CHUNK)) + 1
        sizes = sizes[:n_groups].copy()
        sizes[-1] -= int(ends[n_groups - 1] - CHUNK)            # the last group is cut at the chunk end
        starts = np.concatenate([[0], np.cumsum(sizes)[:-1]])
        group_of = np.repeat(np.arange(n_groups), sizes)
        pos_in_group = np.arange(CHUNK) - starts[group_of]
        g = rng.standard_normal((n_groups, p.dim), dtype=np.float32) / np.float32(np.sqrt(p.dim))
        if p.structured:
            k = rng.choice(p.n_clusters, size=n_groups, p=self.weights)
            bases = _normalise(self.centres[k] + self.spreads[k, None] * g)
        else:
            bases = _normalise(g)
        t = np.where(pos_in_group > 0, rng.uniform(*p.variant_noise, size=CHUNK), 0.0).astype(np.float32)
        noise = rng.standard_normal((CHUNK, p.dim), dtype=np.float32) / np.float32(np.sqrt(p.dim))
        X = _normalise(bases[group_of] + t[:, None] * noise).astype(np.float32)
        base_id = (c * CHUNK + starts[group_of]).astype(np.int64)
        return X, base_id

    def chunks(self, n: int):
        if n % CHUNK:
            raise ValueError(f"n must be a multiple of {CHUNK}")
        for c in range(n // CHUNK):
            X, b = self.chunk(c)
            yield c * CHUNK, X, b


class TopK:
    """Streaming exact top-k by inner product for a batch of queries, excluding each query's own id."""

    def __init__(self, query_ids: np.ndarray, k: int):
        self.qid = np.asarray(query_ids, dtype=np.int64)
        self.k = k
        self.scores = np.full((len(self.qid), k), -np.inf, dtype=np.float32)
        self.ids = np.full((len(self.qid), k), -1, dtype=np.int64)

    def update(self, Q: np.ndarray, first_id: int, X: np.ndarray):
        S = Q @ X.T                                           # [nq, chunk]
        ids = np.arange(first_id, first_id + X.shape[0], dtype=np.int64)
        own = (self.qid >= first_id) & (self.qid < first_id + X.shape[0])
        S[np.nonzero(own)[0], self.qid[own] - first_id] = -np.inf
        allS = np.concatenate([self.scores, S], axis=1)
        allI = np.concatenate([self.ids, np.broadcast_to(ids, S.shape)], axis=1)
        part = np.argpartition(-allS, self.k - 1, axis=1)[:, : self.k]
        self.scores = np.take_along_axis(allS, part, axis=1)
        self.ids = np.take_along_axis(allI, part, axis=1)

    def result(self) -> tuple[np.ndarray, np.ndarray]:
        order = np.argsort(-self.scores, axis=1, kind="stable")
        return np.take_along_axis(self.ids, order, axis=1), np.take_along_axis(self.scores, order, axis=1)

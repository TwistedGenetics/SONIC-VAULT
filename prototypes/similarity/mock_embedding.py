"""Reference implementation of Stream E's mock C2 embedding provider (contract `embedding/1.0`).

Specified in docs/research/similarity/MOCK-EMBEDDING-PROVIDER.md. A later C++ mock in
tests/streams/similarity/ must reproduce `vector()` bit for bit (golden values in
test_mock_embedding.py). It needs no model, weights or audio: the vector depends only on the
sample's content hash, the mock's model version and an optional plant map.

Only integer arithmetic, IEEE-754 double additions, multiplications, divisions and square roots
(all correctly rounded) are used, in a fixed order, so results do not depend on the platform's libm.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np

MASK64 = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15
DOMAIN_BASE = 0x53564D4F434B0001        # "SVMOCK" 00 01
DOMAIN_NOISE = 0x53564D4F434B0002
DOMAIN_FAMILY = 0x53564D4F434B0003
PREPROCESSING = "mock-preproc-1"   # no "/": C2 takes the preprocessing after the last "/" of inputHash


def splitmix64(state: int):
    """Yields 64-bit outputs of SplitMix64 starting from `state` (Steele, Lea and Flood 2014)."""
    while True:
        state = (state + GOLDEN) & MASK64
        z = state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
        yield z ^ (z >> 31)


def fnv1a64(text: str) -> int:
    h = 0xCBF29CE484222325
    for byte in text.encode("utf-8"):
        h = ((h ^ byte) * 0x100000001B3) & MASK64
    return h


def raw_direction(seed: int, dim: int) -> list[float]:
    """Unit vector (as Python floats = IEEE doubles): each component is the sum of four uniforms in
    [0, 1) minus 2 (Irwin-Hall, close to Gaussian), then divided by the Euclidean norm accumulated
    in index order."""
    g = splitmix64(seed & MASK64)
    comps = []
    for _ in range(dim):
        s = 0.0
        for _ in range(4):
            s += (next(g) >> 11) * (1.0 / 9007199254740992.0)       # 2**-53
        comps.append(s - 2.0)
    return _unit(comps)


def _unit(v: list[float]) -> list[float]:
    ss = 0.0
    for c in v:
        ss += c * c
    n = math.sqrt(ss)
    return [c / n for c in v]


def hash_seed(content_hash_hex: str) -> int:
    """First 16 hex digits of the content hash (xxh3-128 as written by sv_core) as an unsigned
    64-bit integer."""
    h = content_hash_hex.strip().lower()
    if len(h) < 16 or any(c not in "0123456789abcdef" for c in h):
        raise ValueError("content hash must be hexadecimal, at least 16 digits")
    return int(h[:16], 16)


@dataclass(frozen=True)
class Plant:
    """How a sample's vector is derived. `base`: content hash of the item this one is a near
    neighbour of (None: the item is its own base). `t`: noise level of the neighbour (cosine to the
    base about 1/sqrt(1+t^2)). `family` and `spread`: optional family centre and spread for the base."""
    base: str | None = None
    t: float = 0.0
    family: int | None = None
    spread: float = 1.0


@dataclass
class MockEmbeddingProvider:
    dim: int = 512
    version: str = "1.0"
    plants: dict[str, Plant] = field(default_factory=dict)
    fail_hashes: frozenset[str] = frozenset()

    @property
    def model(self) -> dict:
        return {"name": "sv-mock-embedding", "version": self.version, "weightsSha256": "0" * 64}

    def _version_key(self) -> int:
        return fnv1a64("sv-mock-embedding/" + self.version)

    def _base_unit(self, content_hash: str) -> list[float]:
        p = self.plants.get(content_hash, Plant())
        own = raw_direction(hash_seed(content_hash) ^ DOMAIN_BASE ^ self._version_key(), self.dim)
        if p.family is None:
            return own
        centre = raw_direction((p.family * GOLDEN) ^ DOMAIN_FAMILY ^ self._version_key(), self.dim)
        return _unit([c + p.spread * o for c, o in zip(centre, own)])

    def vector(self, content_hash: str) -> np.ndarray:
        """The L2-normalised float32 vector for this content hash."""
        if content_hash in self.fail_hashes:
            raise RuntimeError("mock embedding failure (requested by the fixture)")
        p = self.plants.get(content_hash, Plant())
        if p.base is None:
            v = self._base_unit(content_hash)
        else:
            b = self._base_unit(p.base)
            noise = raw_direction(hash_seed(content_hash) ^ DOMAIN_NOISE ^ self._version_key(), self.dim)
            v = _unit([x + p.t * y for x, y in zip(b, noise)])
        return np.asarray(v, dtype=np.float32)

    def embed(self, content_hash: str) -> dict:
        """The C2 `Embedding` record: model, values, inputHash."""
        return {"model": self.model, "values": self.vector(content_hash), "inputHash": f"{content_hash}/{PREPROCESSING}"}


def comparable(a: dict, b: dict) -> bool:
    """Contract C2: vectors are compared only when model and preprocessing are identical. inputHash is
    "<content hash>/<preprocessing version>" (Stream D's shape); the preprocessing is after the last '/'."""
    pa = a["inputHash"].rpartition("/")[2] if "/" in a["inputHash"] else ""
    pb = b["inputHash"].rpartition("/")[2] if "/" in b["inputHash"] else ""
    return a["model"] == b["model"] and pa != "" and pa == pb

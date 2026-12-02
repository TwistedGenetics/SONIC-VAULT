"""Tests for the mock C2 embedding provider. The golden bit patterns are what a C++ port must
reproduce exactly (docs/research/similarity/MOCK-EMBEDDING-PROVIDER.md)."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mock_embedding as me   # noqa: E402

A = "0123456789abcdef0123456789abcdef"
B = "00112233445566778899aabbccddeeff"     # planted near neighbour of A, t = 0.2
F = "aaaaaaaaaaaaaaaa0000000000000000"     # family 3, spread 1.0

GOLDEN = {   # float32 bit patterns of components 0, 1, 2 and 511 (dim 512, version "1.0")
    A: (0x3CA7C94D, 0x3CD8E668, 0xB9994E7D, 0xBC139A30),
    B: (0x3D0ED87F, 0x3CF3C935, 0xBB35F3F1, 0xBB67D5D8),
    F: (0xBD36C9F5, 0x3CD15EAD, 0xBC78DF73, 0x3BC03567),
}


def provider(**kw):
    return me.MockEmbeddingProvider(plants={B: me.Plant(base=A, t=0.2), F: me.Plant(family=3, spread=1.0)}, **kw)


class PrimitiveTests(unittest.TestCase):
    def test_published_reference_values(self):
        # SplitMix64 seeded with 0 and FNV-1a 64 test vectors, as published by their authors.
        self.assertEqual(next(me.splitmix64(0)), 0xE220A8397B1DCDAF)
        self.assertEqual(me.fnv1a64(""), 0xCBF29CE484222325)
        self.assertEqual(me.fnv1a64("a"), 0xAF63DC4C8601EC8C)

    def test_hash_seed(self):
        self.assertEqual(me.hash_seed(A), 0x0123456789ABCDEF)
        self.assertEqual(me.hash_seed("xxh3-128:" + A), 0x0123456789ABCDEF)      # C1 hash text
        with self.assertRaises(ValueError):
            me.hash_seed("not-hex-at-all-xx")


class ProviderTests(unittest.TestCase):
    def test_golden_values(self):
        # Unchanged by C2 1.1: the same bits from bare hex, from hash text and through embed().
        p = provider()
        for h, bits in GOLDEN.items():
            for v in (p.vector(h), p.vector("xxh3-128:" + h), p.embed("xxh3-128:" + h)["values"]):
                self.assertEqual(v.dtype, np.float32)
                self.assertEqual(tuple(int(x) for x in v[[0, 1, 2, 511]].view(np.uint32)), bits, h)

    def test_unit_norm_and_determinism(self):
        p = provider()
        for h in (A, B, F, "ffffffffffffffff1111111111111111"):
            v = p.vector(h)
            self.assertAlmostEqual(float(np.linalg.norm(v.astype(np.float64))), 1.0, places=6)
            np.testing.assert_array_equal(v, provider().vector(h))

    def test_planted_neighbour_and_unrelated(self):
        p = provider()
        a, b = p.vector(A), p.vector(B)
        self.assertAlmostEqual(float(a @ b), 1.0 / np.sqrt(1.0 + 0.2 ** 2), delta=0.02)
        others = [p.vector(f"{i:016x}{i:016x}") for i in range(1, 30)]
        self.assertLess(max(abs(float(a @ o)) for o in others), 0.25)       # 512-d random: |cos| ~ 0.04

    def test_family_members_share_a_centre(self):
        p = me.MockEmbeddingProvider(plants={f"{i:016x}{0:016x}": me.Plant(family=7, spread=1.0) for i in range(1, 6)})
        v = [p.vector(f"{i:016x}{0:016x}") for i in range(1, 6)]
        cos = [float(v[i] @ v[j]) for i in range(5) for j in range(i + 1, 5)]
        self.assertAlmostEqual(float(np.mean(cos)), 0.5, delta=0.1)          # 1 / (1 + spread^2)

    def test_model_versions_are_never_comparable(self):
        v1, v2 = provider(version="1.0"), provider(version="2.0")
        e1, e2 = v1.embed(A), v2.embed(A)
        self.assertFalse(me.comparable(e1, e2))
        self.assertTrue(me.comparable(e1, v1.embed(B)))
        # C2 1.1: inputHash = "<pcmHash as hash text>/<preprocessing>", split at the first '/'.
        self.assertEqual(e1["inputHash"], "xxh3-128:" + A + "/mock-preproc-1")
        slashy = {"model": e1["model"], "values": e1["values"], "inputHash": "xxh3-128:" + B + "/clap/1+fp16"}
        self.assertFalse(me.comparable(e1, slashy))
        self.assertTrue(me.comparable(slashy, dict(slashy, inputHash="xxh3-128:" + A + "/clap/1+fp16")))
        self.assertLess(abs(float(e1["values"] @ e2["values"])), 0.25)       # a new model gives new vectors

    def test_requested_failure(self):
        p = me.MockEmbeddingProvider(fail_hashes=frozenset({A}))
        with self.assertRaises(RuntimeError):
            p.vector(A)


if __name__ == "__main__":
    unittest.main()

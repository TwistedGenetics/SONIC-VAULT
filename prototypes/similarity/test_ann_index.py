"""Tests for the vector-index prototype. References are exact NumPy computations (full sort over all
vectors), independent of the index code under test."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from ann_index import IVF, BruteForce, spherical_kmeans   # noqa: E402
from vectors import CHUNK, SpaceParams, SyntheticSpace, TopK   # noqa: E402


def exact_topk(X, q, k, exclude):
    s = X @ q
    s[exclude] = -np.inf
    return np.argsort(-s, kind="stable")[:k]


class SpaceTests(unittest.TestCase):
    def test_chunks_are_deterministic_unit_and_planted(self):
        sp = SyntheticSpace(SpaceParams(dim=64, n_clusters=20))
        X1, b1 = sp.chunk(3)
        X2, b2 = sp.chunk(3)
        np.testing.assert_array_equal(X1, X2)
        np.testing.assert_array_equal(b1, b2)
        np.testing.assert_allclose(np.linalg.norm(X1, axis=1), 1.0, atol=1e-5)
        self.assertTrue(np.all((b1 >= 3 * CHUNK) & (b1 < 4 * CHUNK)))
        members = np.nonzero(b1 != np.arange(3 * CHUNK, 4 * CHUNK))[0]       # variants (not bases)
        self.assertGreater(len(members) / CHUNK, 0.1)
        cos = np.sum(X1[members] * X1[b1[members] - 3 * CHUNK], axis=1)
        self.assertGreater(cos.min(), 0.90)                                  # planted: about 0.94 to 0.995
        self.assertLess(cos.max(), 1.0)

    def test_streaming_topk_matches_full_sort(self):
        sp = SyntheticSpace(SpaceParams(dim=32, n_clusters=10))
        X = np.concatenate([sp.chunk(c)[0] for c in range(2)])
        qids = np.array([5, 9999, 10000, 15000])
        t = TopK(qids, 10)
        t.update(X[qids], 0, X[:CHUNK])
        t.update(X[qids], CHUNK, X[CHUNK:])
        ids, _ = t.result()
        for i, q in enumerate(qids):
            np.testing.assert_array_equal(ids[i], exact_topk(X, X[q], 10, q))


class IndexTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sp = SyntheticSpace(SpaceParams(dim=32, n_clusters=10))
        cls.X = sp.chunk(0)[0]
        cls.n = cls.X.shape[0]
        ivf = IVF(32, 16, pq_m=(8,), seed=3)
        ivf.train(cls.X[:4000], coarse_iters=5, pq_iters=5)
        ivf.begin(cls.n)
        ivf.encode_chunk(0, cls.X)
        ivf.finish_layout()
        ivf.fill_chunk(0, cls.X)
        cls.ivf = ivf
        cls.X16 = cls.X.astype(np.float16).astype(np.float32)

    def test_kmeans_centroids_are_unit(self):
        C = spherical_kmeans(self.X[:2000], 8, 3, np.random.default_rng(0))
        np.testing.assert_allclose(np.linalg.norm(C, axis=1), 1.0, atol=1e-5)

    def test_bruteforce_excludes_self_and_is_exact(self):
        bf = BruteForce(self.X)
        for q in (0, 17, 4321):
            ids, _ = bf.search(self.X[q], 10, q)
            self.assertNotIn(q, ids.tolist())
            np.testing.assert_array_equal(ids, exact_topk(self.X, self.X[q], 10, q))

    def test_f16_batch_equals_single(self):
        bf = BruteForce(self.X.astype(np.float16))
        qs = np.array([1, 2, 3, 500])
        batch = bf.search_batch(self.X[qs], 10, qs)
        for i, q in enumerate(qs):
            np.testing.assert_array_equal(batch[i], bf.search(self.X[q], 10, int(q))[0])

    def test_ivf_flat_with_all_lists_equals_bruteforce_on_the_same_store(self):
        for q in (3, 77, 9000):
            ids, _ = self.ivf.search_flat(self.X[q], 10, nprobe=16, exclude=q)
            self.assertEqual(set(ids.tolist()), set(exact_topk(self.X16, self.X[q], 10, q).tolist()))

    def test_ivf_pq_rerank_of_everything_is_exact(self):
        for q in (3, 77, 9000):
            ids, _ = self.ivf.search_pq(self.X[q], 10, nprobe=16, m=8, rerank=self.n, exclude=q)
            self.assertEqual(set(ids.tolist()), set(exact_topk(self.X16, self.X[q], 10, q).tolist()))

    def test_layout_is_a_permutation(self):
        self.assertEqual(sorted(self.ivf.pos2id.tolist()), list(range(self.n)))
        np.testing.assert_array_equal(self.ivf.pos2id[self.ivf.id2pos], np.arange(self.n))
        self.assertEqual(int(self.ivf.offsets[-1]), self.n)


if __name__ == "__main__":
    unittest.main()

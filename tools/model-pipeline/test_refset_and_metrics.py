"""Reference-set splits without leakage, and metrics against analytic cases."""
import json
import os
import tempfile
import unittest

import numpy as np

from svpipe import metrics as MX, refset as RS


def write_refset(path, items, pairs=()):
    with open(path, "w") as f:
        json.dump({"refset_version": 1, "items": items, "near_duplicates": [list(p) for p in pairs]}, f)


def item(i, group, label="a", h=None):
    return {"id": f"r{i:03d}", "content_hash": h or f"{i:032x}", "path": f"x/{i}.wav", "labels": {"category": label}, "group": group}


class TestRefSet(unittest.TestCase):
    def test_groups_and_duplicates_never_straddle_splits(self):
        items = [item(i, f"pack{i // 5}") for i in range(60)]
        items[59]["content_hash"] = items[0]["content_hash"]            # an exact duplicate across packs
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "r.json")
            write_refset(p, items, pairs=[("r010", "r030")])            # a near-duplicate pair across packs
            rs = RS.load(p)
            for seed in range(5):
                split = RS.grouped_split(rs, seed=seed)
                by_group = {}
                for it, s in zip(rs.items, split):
                    by_group.setdefault(it.group, set()).add(s)
                self.assertTrue(all(len(v) == 1 for v in by_group.values()))
                self.assertEqual(split[0], split[59])
                self.assertEqual(split[10], split[30])
                self.assertEqual(set(split), {"train", "val", "test"})
            self.assertEqual(RS.grouped_split(rs, seed=3), RS.grouped_split(rs, seed=3))
            self.assertEqual(len(rs.file_sha256), 64)

    def test_invalid_refsets(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "r.json")
            write_refset(p, [item(1, "g"), item(1, "g")])
            with self.assertRaises(ValueError):
                RS.load(p)
            bad = item(2, "g")
            bad["path"] = "/abs.wav"
            write_refset(p, [bad])
            with self.assertRaises(ValueError):
                RS.load(p)
            write_refset(p, [item(3, "g")], pairs=[("r003", "r999")])
            with self.assertRaises(ValueError):
                RS.load(p)


class TestMetrics(unittest.TestCase):
    def test_confusion_and_per_class(self):
        c = MX.confusion([0, 0, 1, 1, 2], [0, 1, 1, 1, 0], 3)
        self.assertEqual(c.tolist(), [[1, 1, 0], [0, 2, 0], [1, 0, 0]])
        pc = MX.per_class(c)
        self.assertEqual(pc[0][:2], (0.5, 0.5))
        self.assertAlmostEqual(pc[1][0], 2 / 3)
        self.assertEqual(pc[1][1], 1.0)
        self.assertEqual(pc[2], (0.0, 0.0, 0.0, 1))
        self.assertAlmostEqual(MX.macro_f1(c), (0.5 + 0.8 + 0.0) / 3)

    def test_probabilistic_metrics(self):
        y = [0, 1, 0, 1]
        perfect = np.array([[1, 0], [0, 1], [1, 0], [0, 1]], dtype=float)
        self.assertEqual(MX.ece(perfect, y)[0], 0.0)
        self.assertEqual(MX.brier(perfect, y), 0.0)
        wrong = perfect[:, ::-1].copy()
        self.assertEqual(MX.ece(wrong, y)[0], 1.0)
        self.assertEqual(MX.brier(wrong, y), 2.0)
        self.assertEqual(MX.top_k_accuracy(wrong, y, 2), 1.0)
        rc = MX.risk_coverage(np.array([[0.9, 0.1], [0.6, 0.4]]), [0, 1], thresholds=(0.5, 0.8, 0.95))
        self.assertEqual(rc, [(0.5, 1.0, 0.5), (0.8, 0.5, 1.0), (0.95, 0.0, None)])

    def test_recall_at_k(self):
        e = np.array([[1, 0], [0.99, 0.1], [0, 1], [-1, 0]], dtype=float)
        self.assertEqual(MX.recall_at_k(e, [(0, 1)], k=1), 1.0)
        self.assertEqual(MX.recall_at_k(e, [(0, 3)], k=1), 0.0)
        self.assertIsNone(MX.recall_at_k(e, [], k=1))


if __name__ == "__main__":
    unittest.main()

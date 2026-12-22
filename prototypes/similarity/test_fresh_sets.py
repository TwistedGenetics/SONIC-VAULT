"""The fresh validation sets of near-duplicate/0.2 (rule 13) use seeds that no earlier evaluation, design or
development run used. Committed with fresh_sets.json, before any 0.2 development."""
from __future__ import annotations

import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


class FreshSets(unittest.TestCase):
    def setUp(self):
        with open(os.path.join(HERE, "fresh_sets.json"), encoding="utf-8") as f:
            self.fresh = json.load(f)

    def test_fresh_seeds_are_new(self):
        import eval_near_duplicates as nd
        import eval_pitch_candidates as ec
        import eval_pitch_variants as ep
        earlier = {98, 99, nd.DEV_SEED, nd.TEST_SEED, ep.DEV_SEED, ep.TEST_SEED, 398, 399, *ec.EVAL_SEEDS, *ec.DESIGN_SEEDS, 20261215}
        self.assertTrue(earlier <= set(self.fresh["seeds_used_before"]))
        seeds = {s["seed"] for k, s in self.fresh["near_duplicate_v02"].items() if k in ("F1", "F2")}   # run once on 15 December
        self.assertEqual(len(seeds), 2)
        self.assertFalse(seeds & earlier)


    def test_d52_evaluation_seeds_are_new(self):
        d = self.fresh["d52_near_duplicate_validation"]
        evaluation = {d["class_set"]["evaluation"]["seed"], *d["tonal_library_set"]["evaluation"]["seeds"].values()}
        development = {d["class_set"]["development"]["seed"], *d["tonal_library_set"]["development"]["seeds"].values()}
        self.assertEqual(len(evaluation), 4)
        self.assertFalse(evaluation & (set(self.fresh["seeds_used_before"]) | development))


if __name__ == "__main__":
    unittest.main()

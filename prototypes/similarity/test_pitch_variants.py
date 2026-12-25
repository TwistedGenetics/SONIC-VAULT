"""Tests of the pitch-variant prototype (B-13) on generated audio only (design seed 398)."""
from __future__ import annotations

import os
import sys
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag                  # noqa: E402
import eval_pitch_variants as ev        # noqa: E402
import eval_near_duplicates as nd       # noqa: E402
import pitch_variants as pv             # noqa: E402


def peak_hz(x: np.ndarray, sr: int) -> float:
    n = 1 << 18
    S = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
    return float(np.argmax(S) * sr / n)


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        t = np.arange(ag.SR) / ag.SR
        self.x = np.sin(2 * np.pi * 440.0 * t) * np.hanning(ag.SR)

    def test_varispeed_changes_pitch_and_duration_together(self):
        for st in (-12, -1, 2, 12):
            r = 2.0 ** (st / 12.0)
            y = ag.varispeed_hermite(self.x, r)
            self.assertAlmostEqual(len(self.x) / len(y), r, delta=0.001)
            self.assertAlmostEqual(peak_hz(y, ag.SR), 440.0 * r, delta=0.5)

    def test_pitch_shift_keeps_the_duration(self):
        for st in (-12, -1, 2, 12):
            y = ag.pitch_shift_keep_duration(self.x, st)
            self.assertEqual(len(y), len(self.x))
            self.assertAlmostEqual(peak_hz(y, ag.SR), 440.0 * 2.0 ** (st / 12.0), delta=0.5)

    def test_stereo_is_kept(self):
        x2 = np.stack([self.x, 0.5 * self.x], axis=1)
        self.assertEqual(ag.pitch_shift_keep_duration(x2, 2).shape, x2.shape)
        self.assertEqual(ag.varispeed_hermite(x2, 2.0).shape[1], 2)


class VerifyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        originals = {o.family: o for o in ag.make_originals(398, 1)}
        cls.rng = np.random.default_rng(5)
        cls.pluck = originals["pluck"]
        cls.kick = originals["kick"]
        cls.items = {}

    def item(self, s: ag.Sound) -> pv.Item:
        if s.name not in self.items:
            self.items[s.name] = pv.prepare(s.x, s.sr)
        return self.items[s.name]

    def test_repitched_copies_are_found_with_their_shift_and_mode(self):
        for o in (self.pluck, self.kick):
            for st, mode in ((2, "varispeed"), (-1, "keep_duration"), (12, "varispeed")):
                with self.subTest(family=o.family, st=st, mode=mode):
                    v = ag.make_pitch_variant(o, st, mode, self.rng)
                    m = pv.verify(self.item(o), self.item(v))
                    self.assertGreater(m.effective, 0.8)
                    self.assertAlmostEqual(m.semitones, st, delta=0.1)
                    self.assertEqual(m.mode, mode)
                    back = pv.verify(self.item(v), self.item(o))          # the other order
                    self.assertAlmostEqual(back.semitones, -st, delta=0.1)
                    self.assertGreater(back.effective, 0.8)

    def test_unshifted_copies_and_unrelated_sounds_are_not_pitch_variants(self):
        for o in (self.pluck, self.kick):
            for rel in ("gain", "resample"):
                with self.subTest(family=o.family, relation=rel):
                    c = ag.make_variant(o, rel, self.rng)
                    self.assertEqual(pv.verify(self.item(o), self.item(c)).effective, 0.0)
        self.assertEqual(pv.verify(self.item(self.pluck), self.item(self.kick)).effective, 0.0)

    def test_a_suggestion_is_a_pair_for_review_never_a_group(self):
        v = ag.make_pitch_variant(self.pluck, 2, "varispeed", self.rng)
        m = pv.verify(self.item(self.pluck), self.item(v))
        s = pv.suggestion("a", "b", m, 0.5)
        self.assertEqual((s["kind"], s["method"], s["automatic_action"]), ("pitch_variant", "pitch-variant/0.1-proto", None))
        self.assertIsNone(pv.suggestion("a", "b", m, 1.01))
        self.assertNotIn(pv.KIND, ("exact", "audio", "near"))           # never a duplicate_groups kind
        self.assertFalse([n for n in dir(pv) if "group" in n.lower()])   # no grouping in the module


class VersionTests(unittest.TestCase):
    def test_v02_needs_a_margin_and_v01_is_frozen(self):
        # E-113: 0.1 decides a tie at 1.0 by rounding; 0.2 needs score - unshifted >= 0.001.
        self.assertEqual((pv.METHOD, pv.METHOD_V02, pv.TIE_MARGIN_V02), ("pitch-variant/0.1-proto", "pitch-variant/0.2-proto", 0.001))
        tie = pv.PitchMatch(score=1.0, semitones=2.0, mode="varispeed", matched_as="varispeed", source="spectrum", rho=0.99,
                            candidates=1, kept=1, unshifted=0.9999999999999999)
        self.assertEqual(tie.effective, 1.0)              # 0.1: rounding decides
        self.assertEqual(tie.effective_v02, 0.0)          # 0.2: a tie is not a pitch variant
        clear = pv.PitchMatch(score=0.95, semitones=-12.0, mode="keep_duration", matched_as="keep_duration", source="spectrum",
                              rho=0.95, candidates=1, kept=1, unshifted=0.6)
        self.assertEqual((clear.effective, clear.effective_v02), (0.95, 0.95))
        self.assertEqual(pv.effective_v02(0.9, 0.4, 0.5), 0.0)            # under half a semitone: never
        self.assertEqual(pv.effective_v02(0.601, 1.0, 0.6), 0.601)        # 0.001 better, as computed in doubles
        self.assertEqual(pv.effective_v02(0.9809, 1.0, 0.9808), 0.0)      # a near tie (a trimmed copy on the design seeds)
        self.assertEqual(pv.relation(0.95, "varispeed", 0.9), "repitched_copy")
        self.assertEqual(pv.relation(0.95, "unknown", 0.9), "same_sound_other_note")
        self.assertEqual(pv.relation(0.85, "varispeed", 0.9), "none")


class ProtocolTests(unittest.TestCase):
    def test_seeds_are_disjoint(self):
        design = {398, 399}
        evaluation = {ev.DEV_SEED, ev.TEST_SEED}
        near_duplicates = {98, 99, nd.DEV_SEED, nd.TEST_SEED}
        self.assertEqual(len(evaluation), 2)
        self.assertFalse(evaluation & design)
        self.assertFalse(evaluation & near_duplicates)
        self.assertFalse(design & near_duplicates)

    def test_threshold_at_fpr(self):
        neg = np.array([0.0] * 990 + [0.5] * 9 + [0.9])
        t = ev.threshold_at_fpr(neg, 0.01)                  # 10 may pass: every non-zero score does
        self.assertEqual(int(np.sum(neg >= t)), 10)
        self.assertGreater(t, 0.0)
        t = ev.threshold_at_fpr(neg, 0.001)                 # 1 may pass: only 0.9
        self.assertEqual(int(np.sum(neg >= t)), 1)
        self.assertGreater(t, 0.5)


if __name__ == "__main__":
    unittest.main()

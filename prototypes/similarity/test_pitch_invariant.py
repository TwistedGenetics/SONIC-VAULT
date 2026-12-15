"""Tests of the pitch-invariant summary vector and its evaluation protocol (generated audio, design seed 498)."""
from __future__ import annotations

import os
import sys
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import audio_gen as ag                  # noqa: E402
import eval_near_duplicates as nd       # noqa: E402
import eval_pitch_candidates as ec      # noqa: E402
import eval_pitch_variants as ep        # noqa: E402
import pitch_invariant as pi            # noqa: E402
import pitch_variants as pv             # noqa: E402


def peak_hz(x: np.ndarray, sr: int) -> float:
    n = 1 << 18
    S = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
    return float(np.argmax(S) * sr / n)


class VectorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.originals = {o.family: o for o in ag.make_originals(498, 1)}
        cls.vec = {f: pi.summary_from_audio(o.x, o.sr) for f, o in cls.originals.items()}

    def test_shape_unit_length_and_gain_invariance(self):
        o = self.originals["pad"]
        v = self.vec["pad"]
        self.assertEqual((v.shape, v.dtype), ((pi.DIMENSION,), np.float32))
        self.assertAlmostEqual(float(np.linalg.norm(v)), 1.0, places=5)
        self.assertGreater(float(v @ pi.summary_from_audio(0.25 * o.x, o.sr)), 0.99999)
        np.testing.assert_array_equal(v, pi.summary_from_audio(o.x, o.sr))          # deterministic

    def test_a_transposed_copy_stays_closer_than_any_other_family(self):
        # Tonal families only: the noise families (snare, hat, clap) lie close together in this vector
        # (cosines about 0.97-0.98 between them), so a phase-vocoder copy of a snare can rank below a hat.
        # The evaluation (eval_pitch_candidates.py) measures that; it is not asserted here.
        rng = np.random.default_rng(3)
        for fam in ("pluck", "bass", "fm"):
            o = self.originals[fam]
            others = max(float(self.vec[fam] @ self.vec[f]) for f in self.vec if f != fam)
            for st in (-12, -2, 1, 12):
                for mode in ag.PITCH_MODES:
                    with self.subTest(family=fam, st=st, mode=mode):
                        v = ag.make_pitch_variant(o, st, mode, rng)
                        c = float(self.vec[fam] @ pi.summary_from_audio(v.x, v.sr))
                        self.assertGreater(c, others)

    def test_the_audio_entry_point_equals_what_was_evaluated(self):
        # eval_pitch_candidates.py computed summary(pitch_variants.prepare(x, sr).y); summary_from_audio must
        # give the same bits (it is the reference for the C++ port).
        rng = np.random.default_rng(4)
        sounds = [self.originals["reese"], self.originals["hat"], ag.make_variant(self.originals["pad"], "resample", rng),
                  ag.make_pitch_variant(self.originals["loop"], -12, "varispeed", rng)]
        for s in sounds:
            with self.subTest(name=s.name, sr=s.sr):
                np.testing.assert_array_equal(pi.summary_from_audio(s.x, s.sr), pi.summary(pv.prepare(s.x, s.sr).y))

    def test_long_files_are_read_for_their_first_11_seconds(self):
        x = np.random.default_rng(5).standard_normal(ag.SR * 13).astype(np.float32)
        np.testing.assert_array_equal(pi.summary_from_audio(x, ag.SR), pi.summary_from_audio(x[: 11 * ag.SR], ag.SR))

    def test_the_spectral_part_is_invariant_to_a_translation(self):
        L = np.concatenate([np.zeros(200), np.hanning(101) * -40.0 + 0.0, np.zeros(200)]) - 60.0
        np.testing.assert_allclose(pi.shift_invariant(L), pi.shift_invariant(np.roll(L, 37)), atol=1e-12)


class OtherNoteTests(unittest.TestCase):
    def test_the_same_patch_at_another_note(self):
        o = [x for x in ag.make_originals(498, 1) if x.family == "tone"][0]
        n = ag.other_note(o, 4, 1)
        self.assertEqual((n.relation, n.source, len(n.x)), ("other_note", o.name, len(o.x)))
        self.assertAlmostEqual(peak_hz(n.x, n.sr), peak_hz(o.x, o.sr) * 2 ** (4 / 12), delta=1.0)
        again = [x for x in ag.make_originals(498, 1) if x.family == "tone"][0]
        np.testing.assert_array_equal(again.x, o.x)        # the offset does not leak into later sounds
        with self.assertRaises(ValueError):
            ag.other_note([x for x in ag.make_originals(498, 1) if x.family == "hat"][0], 2, 1)


class ProtocolTests(unittest.TestCase):
    def test_evaluation_seeds_are_fresh(self):
        earlier = {98, 99, nd.DEV_SEED, nd.TEST_SEED, ep.DEV_SEED, ep.TEST_SEED, 398, 399}
        self.assertFalse(set(ec.EVAL_SEEDS) & (set(ec.DESIGN_SEEDS) | earlier))
        self.assertFalse(set(ec.DESIGN_SEEDS) & earlier)
        self.assertEqual(ec.PV_THRESHOLD, 0.9043062200956938)

    def test_the_hybrid_takes_half_from_each_source(self):
        pool = object.__new__(ec.Pool)
        rng = np.random.default_rng(1)
        pool.names = [f"i{k}" for k in range(40)]
        pool.index = {n: k for k, n in enumerate(pool.names)}
        pool.vectors = {"fp-summary": rng.standard_normal((40, 8)), "pitch-invariant": rng.standard_normal((40, 8))}
        a = pool.ranked("fp-summary", "i0")[:10].tolist()
        b = pool.ranked("pitch-invariant", "i0")[:10].tolist()
        h = pool.top("hybrid", "i0", 10)
        self.assertEqual(len(h), len(set(h)))
        self.assertEqual(len(h), 10)
        self.assertTrue(set(a[:5]) <= set(h) and set(b[:5]) <= set(h))
        self.assertNotIn(0, h)                             # never the query itself


if __name__ == "__main__":
    unittest.main()

"""Tests for the near-duplicate fingerprint prototype (run: python -m unittest discover -s prototypes/similarity -p 'test_*.py').

Checks are against independent constructions (known transforms of generated audio, known offsets),
never against the fingerprint's own earlier output.
"""
import hashlib
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import audio_gen as ag                                   # noqa: E402
import fingerprint as fp                                 # noqa: E402
from eval_near_duplicates import threshold_at_fpr        # noqa: E402


def _digest(x: np.ndarray) -> str:
    return hashlib.sha256(np.ascontiguousarray(x).tobytes()).hexdigest()


class FingerprintTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pad = ag.make_sound("pad", 11, 12)
        cls.hat = ag.make_sound("hat", 21, 22)
        cls.loop = ag.make_sound("loop", 31, 32)
        cls.bass = ag.make_sound("bass", 41, 42)

    def test_deterministic_and_source_unchanged(self):
        before = _digest(self.pad.x)
        a = fp.fingerprint(self.pad.x, self.pad.sr)
        b = fp.fingerprint(self.pad.x, self.pad.sr)
        self.assertEqual(_digest(self.pad.x), before, "fingerprinting must not modify the source samples")
        np.testing.assert_array_equal(a.sign, b.sign)
        np.testing.assert_array_equal(a.mask, b.mask)
        self.assertAlmostEqual(fp.compare(a, b).score, 1.0)

    def test_gain_invariance(self):
        for p in (fp.DEFAULT, fp.PHILIPS):
            a = fp.fingerprint(self.loop.x, self.loop.sr, p)
            b = fp.fingerprint(self.loop.x * 0.125, self.loop.sr, p)        # -18 dB
            self.assertGreaterEqual(fp.compare(a, b).score, 0.999, p.method)

    def test_sample_rate_conversion(self):
        from scipy.signal import resample_poly
        y = resample_poly(self.pad.x, 160, 147, axis=0)                     # 44.1 kHz -> 48 kHz
        m = fp.compare(fp.fingerprint(self.pad.x, 44100), fp.fingerprint(y, 48000))
        self.assertGreaterEqual(m.score, 0.95)

    def test_trim_is_found_at_the_right_offset(self):
        hop_s = fp.DEFAULT.hop / fp.DEFAULT.sr
        cut = int(round(10 * hop_s * self.loop.sr))                          # exactly 10 frames
        a = fp.fingerprint(self.loop.x, self.loop.sr)
        b = fp.fingerprint(self.loop.x[cut:], self.loop.sr)
        m = fp.compare(a, b)
        self.assertGreaterEqual(m.score, 0.95)
        self.assertEqual(m.offset_frames, 10)                                # a[j] lines up with b[j - 10]

    def test_unrelated_and_noise_twin_score_low(self):
        a = fp.fingerprint(self.pad.x, self.pad.sr)
        for other in (self.hat, self.loop, self.bass):
            self.assertLess(fp.compare(a, fp.fingerprint(other.x, other.sr)).score, 0.75, other.name)
        h = ag.make_sound("hat", 21, 22)
        h.params["_seeds"] = (21, 22)
        twin = ag.noise_twin(h, 5)
        self.assertLess(fp.compare(fp.fingerprint(h.x, h.sr), fp.fingerprint(twin.x, twin.sr)).score, 0.8)

    def test_short_one_shot_and_silence(self):
        short = self.hat.x[: int(0.05 * self.hat.sr)]
        f = fp.fingerprint(short, self.hat.sr)
        self.assertGreater(f.frames, 8)
        self.assertTrue(fp.compare(f, f).comparable)
        z = fp.fingerprint(np.zeros(4410, np.float32), 44100)
        m = fp.compare(z, f)
        self.assertFalse(m.comparable)
        self.assertEqual(m.score, 0.0)

    def test_methods_are_never_compared_across_versions(self):
        a = fp.fingerprint(self.pad.x, self.pad.sr, fp.DEFAULT)
        b = fp.fingerprint(self.pad.x, self.pad.sr, fp.PHILIPS)
        with self.assertRaises(ValueError):
            fp.compare(a, b)

    def test_contained_tone_is_not_a_match(self):
        # A pure partial of the pad, alone, must not match the pad (coverage of the larger item).
        f0 = 440.0 * 2 ** ((self.pad.params["root"] - 69) / 12.0)
        t = np.arange(int(1.0 * 44100)) / 44100.0
        tone = (0.5 * np.sin(2 * np.pi * f0 * t) * np.exp(-t / 0.8)).astype(np.float32)
        self.assertLess(fp.compare(fp.fingerprint(self.pad.x, 44100), fp.fingerprint(tone, 44100)).score, 0.75)

    @unittest.skipUnless(ag.ffmpeg_available(), "ffmpeg not installed: the MP3 round trip cannot be tested here")
    def test_mp3_reencode(self):
        y = ag.ffmpeg_roundtrip(self.loop.x, self.loop.sr, "mp3", "128k")
        self.assertGreaterEqual(fp.compare(fp.fingerprint(self.loop.x, 44100), fp.fingerprint(y, 44100)).score, 0.85)

    def test_threshold_at_fpr(self):
        neg = np.array([0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 0.95])
        t = threshold_at_fpr(neg, 0.1)            # one false positive allowed out of ten
        self.assertEqual(int(np.sum(neg >= t)), 1)
        t0 = threshold_at_fpr(neg, 0.0)
        self.assertEqual(int(np.sum(neg >= t0)), 0)


class AudioGenTests(unittest.TestCase):
    def test_originals_reproducible(self):
        a = ag.make_originals(5, 1)
        b = ag.make_originals(5, 1)
        self.assertEqual([s.name for s in a], [s.name for s in b])
        for s, t in zip(a, b):
            np.testing.assert_array_equal(s.x, t.x)
            self.assertLessEqual(float(np.max(np.abs(s.x))), 1.0)

    def test_variants_do_not_modify_the_original(self):
        o = ag.make_sound("bass", 3, 4)
        before = _digest(o.x)
        rng = np.random.default_rng(0)
        for rel in ("gain", "trim", "resample", "noise", "eq", "pitch_up_1st", "lowpass_1k"):
            v = ag.make_variant(o, rel, rng)
            self.assertEqual(v.source, o.name)
            self.assertEqual(ag.SCHEMA_RELATION[rel] in ("gain", "trim", "resample", "processed", "pitch", "encoding"), True)
        self.assertEqual(_digest(o.x), before)


if __name__ == "__main__":
    unittest.main()

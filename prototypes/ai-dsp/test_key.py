"""key/0.1.0-proto on generated material with known keys (prototype tests; not an accuracy claim)."""
import unittest

import numpy as np

from svproto import key, signals as s


class TestKey(unittest.TestCase):
    def test_progressions_major_and_minor(self):
        for sr, timbre, cases in ((44100, "saw", ((0, "major"), (9, "minor"), (6, "major"))),
                                  (48000, "square", ((3, "minor"), (10, "major"), (4, "minor")))):
            for tonic, mode in cases:
                with self.subTest(sr=sr, tonic=tonic, mode=mode):
                    r = key.detect_key(s.progression(tonic, mode, sr, timbre=timbre), sr)
                    self.assertEqual(r.gate, "ok")
                    self.assertEqual((r.tonic, r.mode), (tonic, mode))
                    self.assertEqual(r.method, "key/0.1.0-proto")

    def test_detuned_material(self):
        r = key.detect_key(s.progression(7, "minor", 44100, detune_cents=30), 44100)
        self.assertEqual((r.gate, r.tonic, r.mode), ("ok", 7, "minor"))
        self.assertAlmostEqual(r.tuning_cents, 30.0, delta=5.0)

    def test_harmonic_minor_scale_over_saw_drone(self):
        # Without harmonic weighting the drone's 5th harmonic (a major third) makes this a tie.
        r = key.detect_key(s.scale_melody(9, "minor", 44100), 44100)
        self.assertEqual((r.gate, r.tonic, r.mode), ("ok", 9, "minor"))

    def test_no_key_for_drums_noise_single_chords_or_notes(self):
        sr = 44100
        cases = {
            "noise": s.white_noise(3.0, sr, 11),
            "drums": s.drum_loop(170, 2, sr, "break", seed=77),
            "four_floor": s.drum_loop(128, 2, sr, "four_floor", seed=78),
            "major_triad": s.chord([60, 64, 67], 3.0, sr),
            "minor_triad": s.chord([57, 60, 64], 3.0, sr),
            "single_note": s.tone(220.0, 3.0, sr),
            "reese": s.reese(55.0, 3.0, sr),
        }
        for name, x in cases.items():
            with self.subTest(name=name):
                r = key.detect_key(x, sr)
                self.assertNotEqual(r.gate, "ok")
                self.assertIsNone(r.tonic)

    def test_short_and_silent(self):
        self.assertEqual(key.detect_key(s.progression(0, "major", 44100)[:44100], 44100).gate, "too_short")
        self.assertEqual(key.detect_key(np.zeros(44100 * 3), 44100).gate, "silent")

    def test_mirex_weights(self):
        self.assertEqual(key.mirex_score(0, "major", 0, "major"), 1.0)
        self.assertEqual(key.mirex_score(0, "major", 7, "major"), 0.5)     # fifth above
        self.assertEqual(key.mirex_score(0, "major", 5, "major"), 0.5)     # fifth below
        self.assertEqual(key.mirex_score(0, "major", 9, "minor"), 0.3)     # relative minor
        self.assertEqual(key.mirex_score(9, "minor", 0, "major"), 0.3)     # relative major
        self.assertEqual(key.mirex_score(0, "major", 0, "minor"), 0.2)     # parallel
        self.assertEqual(key.mirex_score(0, "major", 2, "major"), 0.0)
        self.assertEqual(key.mirex_score(0, "major", None, None), 0.0)


if __name__ == "__main__":
    unittest.main()

"""Tests of the generators (independent textbook values) and of the validation records (DSP-Lab rules)."""
import json
import math
import unittest

import numpy as np

from svproto import signals as s
from svproto import validation as v


class TestNoteMath(unittest.TestCase):
    def test_textbook_values(self):
        # Independent constants (equal temperament, A4 = 440 Hz = MIDI 69).
        self.assertAlmostEqual(s.midi_to_hz(69), 440.0, places=12)
        self.assertAlmostEqual(s.midi_to_hz(60), 261.6255653005986, places=9)
        self.assertAlmostEqual(s.midi_to_hz(21), 27.5, places=12)
        self.assertAlmostEqual(s.midi_to_hz(81), 880.0, places=9)
        self.assertAlmostEqual(s.hz_to_midi(55.0), 33.0, places=12)
        self.assertAlmostEqual(s.cents(880.0, 440.0), 1200.0, places=9)
        self.assertAlmostEqual(s.cents(440.0 * 2 ** (1 / 1200), 440.0), 1.0, places=9)


class TestGenerators(unittest.TestCase):
    def test_deterministic(self):
        a = s.drum_loop(170, 2, 44100, "break", seed=5)
        b = s.drum_loop(170, 2, 44100, "break", seed=5)
        self.assertTrue(np.array_equal(a, b))
        self.assertFalse(np.array_equal(a, s.drum_loop(170, 2, 44100, "break", seed=6)))

    def test_loop_length_is_exact(self):
        for bpm, bars, sr in ((170, 2, 44100), (174, 4, 48000), (128, 1, 44100)):
            x = s.drum_loop(bpm, bars, sr)
            self.assertEqual(len(x), round(bars * 4 * 60.0 / bpm * sr))

    def test_band_limited(self):
        sr = 44100
        x = s.tone(1000.0, 0.5, sr, "saw", n_harm=60, env=False)
        spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
        f = np.fft.rfftfreq(len(x), 1 / sr)
        above = spec[f > 0.46 * sr].max() / spec.max()
        self.assertLess(above, 1e-3)

    def test_finite_and_bounded(self):
        for x in (s.reese(46.25, 0.5, 44100), s.glide(150, 49, 0.5, 44100), s.shepard(0, 0.5, 44100),
                  s.progression(3, "minor", 22050), s.clap(44100), s.hat(44100, open_hat=True)):
            self.assertTrue(np.all(np.isfinite(x)))
            self.assertLessEqual(float(np.max(np.abs(x))), 1.0)


class TestDnbGenerators(unittest.TestCase):
    def test_breaks_have_exact_length_and_are_deterministic(self):
        for pat in s.JUNGLE_PATTERNS:
            x = s.jungle_break(172, 2, 44100, pat, seed=3)
            self.assertEqual(len(x), round(2 * 4 * 60.0 / 172 * 44100))
            self.assertTrue(np.array_equal(x, s.jungle_break(172, 2, 44100, pat, seed=3)))
        chopped = s.jungle_break(170, 4, 44100, "jungle_a", seed=4, chop=True)
        self.assertEqual(len(chopped), round(4 * 4 * 60.0 / 170 * 44100))
        self.assertFalse(np.array_equal(chopped, s.jungle_break(170, 4, 44100, "jungle_a", seed=4)))
        with self.assertRaises(ValueError):
            s.jungle_break(170, 3, 44100)

    def test_rate_change_scales_length(self):
        x = np.zeros(44100)
        self.assertEqual(len(s.rate_change(x, 1.25)), round(44100 / 1.25))

    def test_saturation_kinds_and_chords(self):
        x = s.tone(55.0, 0.2, 44100)
        for kind, amt in (("tanh", 3), ("hardclip", 0.3), ("foldback", 0.5), ("bitcrush", 4), ("downsample", 4)):
            y = s.saturate(x, kind, amt)
            self.assertEqual(len(y), len(x))
            self.assertTrue(np.all(np.isfinite(y)))
        with self.assertRaises(ValueError):
            s.saturate(x, "fuzz", 1)
        self.assertEqual(s.chord_voicing(60, "maj", 1), [64, 67, 72])
        self.assertEqual(s.chord_voicing(57, "min7", 0), [57, 60, 64, 67])


class TestValidationRecords(unittest.TestCase):
    def test_missing_or_nonfinite_is_error(self):
        self.assertEqual(v.judge_numeric(1.0, None, 0.1)[0], "ERROR")
        self.assertEqual(v.judge_numeric(1.0, math.nan, 0.1)[0], "ERROR")
        self.assertEqual(v.judge_numeric(1.0, math.inf, 0.1)[0], "ERROR")
        self.assertEqual(v.judge_numeric(math.nan, 1.0, 0.1)[0], "ERROR")
        self.assertEqual(v.judge_equal("x", None)[0], "ERROR")
        self.assertEqual(v.judge_in(("a",), None)[0], "ERROR")

    def test_pass_and_fail(self):
        self.assertEqual(v.judge_numeric(1.0, 1.05, 0.1)[0], "PASS")
        self.assertEqual(v.judge_numeric(1.0, 1.2, 0.1)[0], "FAIL")
        self.assertEqual(v.judge_equal(3, 3)[0], "PASS")
        self.assertEqual(v.judge_equal(3, 4)[0], "FAIL")
        self.assertEqual(v.judge_in(("a", "b"), "b")[0], "PASS")
        self.assertEqual(v.judge_in(("a", "b"), "c")[0], "FAIL")

    def test_record_rejects_unknown_status(self):
        with self.assertRaises(ValueError):
            v.Record("T", "m", "s", {}, "r", 1, 1, "u", "t", "OK")
        with self.assertRaises(ValueError):
            v.Record("T", "m", "s", {}, "r", 1, 1, "u", "t", "PASS", role="gate")

    def test_report_gating(self):
        r = v.Report("t", "cmd", {})
        self.assertFalse(r.gating_ok())          # no self-check ran: not a pass
        r.add(v.Record("A", "m", "s", {}, "r", 1, 1, "u", "t", "PASS"))
        r.add(v.Record("B", "m", "s", {}, "r", 1, 9, "u", "t", "FAIL", role="characterisation"))
        self.assertTrue(r.gating_ok())           # characterisation never gates
        r.add(v.Record("C", "m", "s", {}, "r", 1, None, "u", "t", "ERROR"))
        self.assertFalse(r.gating_ok())

    def test_json_has_no_invalid_numbers(self):
        r = v.Report("t", "cmd", {})
        r.add(v.Record("A", "m", "s", {"x": math.inf}, "r", 1.0, math.nan, "u", "t", "ERROR"))
        text = r.to_json()
        self.assertNotIn("NaN", text)
        self.assertNotIn("Infinity", text)
        doc = json.loads(text)
        self.assertEqual(doc["records"][0]["measured"], {"status": "nan"})


if __name__ == "__main__":
    unittest.main()

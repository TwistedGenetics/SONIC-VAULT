"""tempo/0.1.0-proto on generated drum patterns at known tempi (prototype tests; not an accuracy claim)."""
import unittest

import numpy as np

from svproto import signals as s, tempo


class TestTempo(unittest.TestCase):
    def test_trimmed_loops_snap_to_the_exact_tempo(self):
        for sr, bpm, pattern, bars in ((44100, 174, "break", 2), (48000, 170, "two_step", 4),
                                       (44100, 128, "four_floor", 2), (48000, 95, "half_time", 4)):
            with self.subTest(sr=sr, bpm=bpm, pattern=pattern, bars=bars):
                r = tempo.estimate_tempo(s.drum_loop(bpm, bars, sr, pattern, seed=101), sr)
                self.assertEqual(r.gate, "ok")
                self.assertTrue(r.snapped)
                self.assertEqual(r.loop_beats, 4 * bars)
                # The loop length is rounded to whole samples: the exact tempo is within 0.01 BPM.
                self.assertAlmostEqual(r.bpm, bpm, delta=0.01)

    def test_excerpts_are_not_snapped(self):
        sr = 44100
        x = s.drum_loop(170, 8, sr, "break", seed=102)
        e = x[int(0.37 * sr): int(0.37 * sr) + int(5.1 * sr)]
        r = tempo.estimate_tempo(e, sr)
        self.assertEqual(r.gate, "ok")
        self.assertFalse(r.snapped)
        self.assertTrue(tempo.accuracy1(170, r.bpm))

    def test_metrical_level_is_the_preferred_octave(self):
        sr = 44100
        r = tempo.estimate_tempo(s.drum_loop(85, 4, sr, "two_step", seed=103), sr)
        self.assertAlmostEqual(r.bpm, 170.0, delta=0.01)          # policy: 88 <= BPM < 176
        self.assertTrue(tempo.accuracy2(85, r.bpm))
        self.assertFalse(tempo.accuracy1(85, r.bpm))
        self.assertIn(85.0, [round(b) for b, _ in r.candidates])  # the half is kept as a candidate
        r = tempo.estimate_tempo(s.drum_loop(85, 4, sr, "two_step", seed=103), sr, preferred_lo=70.0)
        self.assertAlmostEqual(r.bpm, 85.0, delta=0.01)

    def test_gates(self):
        sr = 44100
        self.assertEqual(tempo.estimate_tempo(s.kick(sr), sr).gate, "too_short")
        self.assertEqual(tempo.estimate_tempo(np.zeros(3 * sr), sr).gate, "silent")
        self.assertEqual(tempo.estimate_tempo(s.white_noise(4.0, sr, 5), sr).gate, "not_rhythmic")
        self.assertEqual(tempo.estimate_tempo(s.progression(0, "major", sr), sr).gate, "not_rhythmic")

    def test_wrong_sample_rate_is_detected_by_the_reference(self):
        # Injected defect: a 48 kHz loop analysed as 44.1 kHz reads 170 * 44.1 / 48 = 156.2 BPM. The
        # reference (the generator's tempo) must catch it.
        x = s.drum_loop(170, 4, 48000, "four_floor", seed=104)
        r = tempo.estimate_tempo(x, 44100)
        self.assertFalse(tempo.accuracy1(170, r.bpm))

    def test_f_d2_swung_break_family_gate(self):
        # Finding F-D2 (quick validation of 18bc853): refused by 0.1.0-proto, which stays frozen.
        x = s.drum_loop(174, 4, 44100, "break", swing=0.1, humanise_ms=3.0, seed=355)
        self.assertEqual(tempo.estimate_tempo(x, 44100, version=tempo.V010).gate, "not_rhythmic")
        r = tempo.estimate_tempo(x, 44100, version=tempo.V020)
        self.assertEqual(r.gate, "ok")
        self.assertTrue(tempo.accuracy1(174, r.bpm))
        # A four-chord pad has 4 onsets: the family gate does not apply and it stays refused.
        self.assertEqual(tempo.estimate_tempo(s.progression(5, "minor", 44100), 44100, version=tempo.V020).gate,
                         "not_rhythmic")
        with self.assertRaises(ValueError):
            tempo.estimate_tempo(x, 44100, version="tempo/9.9")

    def test_accuracy_measures(self):
        self.assertTrue(tempo.accuracy1(170, 176.0))
        self.assertFalse(tempo.accuracy1(170, 177.0))
        self.assertTrue(tempo.accuracy2(170, 85.5))
        self.assertTrue(tempo.accuracy2(90, 270.0))
        self.assertFalse(tempo.accuracy2(170, 120.0))
        self.assertFalse(tempo.accuracy1(170, None))


if __name__ == "__main__":
    unittest.main()


class TestFindingsVersion030(unittest.TestCase):
    """F-D7 and F-D14 (and the F-D17 edge case through loop-length evidence): tempo/0.3.0-proto; 0.2.0 frozen."""

    def test_f_d7_short_excerpt(self):
        rng = np.random.default_rng(6777)                  # the fresh-matrix stimulus TEMPOF-EXCERPT-05
        for i in range(6):
            bpm = float(rng.choice([96, 112, 128, 142, 155, 167, 171, 175]))
            pat = str(rng.choice(["four_floor", "two_step", "break", "half_time"]))
            sr = int(rng.choice([44100, 48000]))
            a, L = rng.uniform(0.05, 2.0), rng.uniform(2.5, 7.5)
        y = s.drum_loop(bpm, 8, sr, pat, seed=6700 + 5)[int(a * sr):int(a * sr) + int(L * sr)]
        old = tempo.estimate_tempo(y, sr, version=tempo.V020)
        new = tempo.estimate_tempo(y, sr, version=tempo.V030)
        self.assertAlmostEqual(old.bpm, 128.0, delta=0.1)
        self.assertTrue(new.half_beat)
        self.assertTrue(tempo.accuracy1(96.0, new.bpm))
        self.assertFalse(new.snapped)

    def test_f_d14_two_bar_half_time_break(self):
        x = s.jungle_break(174, 2, 44100, "halftime", seed=8039)     # dnb TEMPOD-BREAK-174-halftime-2bar-44100
        old = tempo.estimate_tempo(x, 44100, version=tempo.V020)
        new = tempo.estimate_tempo(x, 44100, version=tempo.V030)
        self.assertAlmostEqual(old.bpm, 99.39, delta=0.01)
        self.assertEqual((new.gate, new.snapped, new.loop_beats), ("ok", True, 8))
        self.assertAlmostEqual(new.bpm, 174.0, delta=0.01)

    def test_loop_length_evidence_at_the_range_edge(self):
        y = s.rate_change(s.jungle_break(160, 2, 44100, "jungle_b", seed=8000 + 96 + 10 + 5), 1.1)   # dnb TEMPOD-PITCHED-160x1.1
        truth = 60.0 * 8 * 44100 / len(y)
        old = tempo.estimate_tempo(y, 44100, version=tempo.V020)
        new = tempo.estimate_tempo(y, 44100, version=tempo.V030)
        self.assertEqual(old.bpm, 88.0)
        self.assertTrue(new.loop_evidence)
        self.assertAlmostEqual(new.bpm, truth, delta=0.01)
        self.assertLess(new.bpm, 176.0)                    # the preferred octave is unchanged

    def test_long_material_is_unchanged(self):
        for pat, bpm in (("break", 140), ("half_time", 96)):
            with self.subTest(pat=pat):
                x = s.drum_loop(bpm, 4, 44100, pat, seed=77)
                old = tempo.estimate_tempo(x, 44100, version=tempo.V020)
                new = tempo.estimate_tempo(x, 44100, version=tempo.V030)
                self.assertFalse(new.half_beat)
                self.assertEqual((new.bpm, new.score, new.gate), (old.bpm, old.score, old.gate))

    def test_version_030_is_selectable(self):
        self.assertIn(tempo.V030, tempo.VERSIONS)


class TestFindingVersion031(unittest.TestCase):
    """F-D20 (lead decision E-108): tempo/0.3.1-proto evaluates the rhythm gate at 0.2.0's estimate."""

    def test_f_d20_borderline_half_time_loop(self):
        x = s.jungle_break(175, 2, 44100, "ht_off_b", seed=12014, kit=s.FRESH4_KIT)   # fresh4 TEMPO4-HT2-ht_off_b-175-44100
        v030 = tempo.estimate_tempo(x, 44100, version=tempo.V030)
        v031 = tempo.estimate_tempo(x, 44100, version=tempo.V031)
        v020 = tempo.estimate_tempo(x, 44100, version=tempo.V020)
        self.assertEqual(v030.gate, "not_rhythmic")                     # 0.3.0 frozen
        self.assertEqual((v031.gate, v031.bpm, v031.snapped), ("ok", 175.0, True))
        self.assertEqual(v031.family_score, v020.family_score)

    def test_the_gate_decides_as_0_2_0_does(self):
        rng = np.random.default_rng(31)
        cases = [s.jungle_break(float(rng.choice([160, 168, 174])), 2, 44100, str(rng.choice(["jungle_a", "halftime", "ht_off_c"])),
                                seed=int(rng.integers(1, 10 ** 6)), kit=s.FRESH4_KIT if k % 2 else None) for k in range(6)]
        cases += [s.drum_loop(96, 8, 44100, "break", seed=5)[20000:20000 + 120000], s.progression(5, "minor", 44100), s.white_noise(3.0, 44100, 3)]
        for k, x in enumerate(cases):
            with self.subTest(k=k):
                a = tempo.estimate_tempo(x, 44100, version=tempo.V020)
                b = tempo.estimate_tempo(x, 44100, version=tempo.V031)
                self.assertEqual(a.gate == "not_rhythmic", b.gate == "not_rhythmic")
                if a.family_score is not None:
                    self.assertEqual(a.family_score, b.family_score)


class TestFindingsVersion040(unittest.TestCase):
    """F-D22 (sparse loops) and F-D23 (the low-onset gate): tempo/0.4.0-proto; 0.3.1 frozen."""

    def test_f_d22_sparse_half_time_loop(self):
        # fresh5 TEMPO5-HT4-ht5_d-171 (development material from the sixth increment on): 4-bar, kit 1.
        x = s.jungle_break(171, 4, 44100, "ht5_d", seed=14040, kit=s.FRESH5_KITS[1])
        old = tempo.estimate_tempo(x, 44100, version=tempo.V031)
        new = tempo.estimate_tempo(x, 44100, version=tempo.V040)
        self.assertEqual(old.gate, "not_rhythmic")
        self.assertEqual((new.gate, new.sparse_loop, new.snapped, new.loop_beats), ("ok", True, True, 16))
        self.assertAlmostEqual(new.bpm, 171.0, delta=0.01)
        self.assertGreaterEqual(new.grid_alignment, tempo.SPARSE_MIN_ALIGNMENT)
        self.assertGreaterEqual(new.bar_repeat, tempo.SPARSE_MIN_BAR_REPEAT)

    def test_random_hits_noise_pads_and_one_shots_stay_refused(self):
        rng = np.random.default_rng(99)                    # not the calibration seeds (4242, 9000-9059)
        sr = 44100
        voices = (s.kick(sr, seed=5), s.snare(sr, seed=6), s.hat(sr, seed=7))
        cases = []
        for _ in range(12):
            d = rng.uniform(2.2, 6.0)
            x = np.zeros(int(d * sr))
            for _ in range(int(rng.integers(8, 30))):
                v = voices[int(rng.integers(0, 3))]
                t = int(rng.uniform(0, d - 0.05) * sr)
                x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
            cases.append(x)
        cases += [s.white_noise(3.4, sr, 12), s.progression_varied(4, "minor", sr, 13, chord_seconds=0.8),
                  np.concatenate([s.snare(sr, seed=8), np.zeros(2 * sr)]), s.chord([50, 57, 62], 3.0, sr)]
        for k, x in enumerate(cases):
            with self.subTest(k=k):
                a = tempo.estimate_tempo(x, sr, version=tempo.V031)
                b = tempo.estimate_tempo(x, sr, version=tempo.V040)
                if a.gate != "ok":
                    self.assertEqual(b.gate, a.gate)
                    self.assertFalse(b.sparse_loop)

    def test_dense_material_is_unchanged(self):
        for x in (s.jungle_break(172, 2, 44100, "jungle_a", seed=3), s.drum_loop(128, 4, 44100, "four_floor", seed=4)):
            a = tempo.estimate_tempo(x, 44100, version=tempo.V031)
            b = tempo.estimate_tempo(x, 44100, version=tempo.V040)
            self.assertEqual((a.gate, a.bpm, a.snapped), (b.gate, b.bpm, b.snapped))
            self.assertFalse(b.sparse_loop)

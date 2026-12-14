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


class TestPoliciesVersion041(unittest.TestCase):
    """Review 02 policies (D-35, E-115): no tempo from three equally spaced hits (F-D21), and the half-time and
    double-time alternatives of the reported tempo. tempo/0.4.1-proto; 0.4.0 frozen."""

    def test_f_d21_three_cut_hits_are_not_a_tempo(self):
        # fresh4 TEMPO4-GATE-three-hits and fresh6 TEMPO6-THREEHITS-kicks-0.4s (development material now).
        sr = 44100
        x = np.concatenate([s.kick(sr, seed=16930)] * 3 + [np.zeros(2 * sr)])
        old = tempo.estimate_tempo(x, sr, version=tempo.V040)
        new = tempo.estimate_tempo(x, sr, version=tempo.V041)
        self.assertEqual((old.gate, old.onsets), ("ok", 4))          # frozen: 149.8 BPM from the cut
        self.assertAlmostEqual(old.bpm, 149.8, delta=0.05)
        self.assertEqual((new.gate, new.bpm, new.onsets, new.hits), ("not_rhythmic", None, 4, 3))

    def test_a_cut_into_silence_is_not_a_hit_but_a_hit_over_a_tail_is(self):
        sr = 44100
        k = s.kick(sr, seed=21)
        x = np.concatenate([np.zeros(sr // 2), k[: int(0.2 * sr)], np.zeros(2 * sr)])   # one kick, cut at 0.2 s
        env, fps = tempo.onset_strength(x, sr)
        from scipy.signal import find_peaks
        pk, _ = find_peaks(env, height=0.3 * float(np.percentile(env, 99)), distance=max(1, int(0.05 * fps)))
        self.assertEqual(len(pk), 2)                                  # the attack and the cut
        self.assertEqual(tempo.count_hits(x, sr, pk), 1)
        sn = s.snare(sr, seed=22)
        faded = k * np.linspace(1.0, 0.0, len(k)) ** 2                # no cut at the sample's end
        y = np.concatenate([np.zeros(sr // 2), faded, np.zeros(sr)])
        t = sr // 2 + int(0.09 * sr)                                  # a snare 90 ms into the kick's tail
        y[t:t + len(sn)] += 0.5 * sn
        env, fps = tempo.onset_strength(y, sr)
        pk, _ = find_peaks(env, height=0.3 * float(np.percentile(env, 99)), distance=max(1, int(0.05 * fps)))
        self.assertEqual((len(pk), tempo.count_hits(y, sr, pk)), (2, 2))

    def test_sparse_and_dense_loops_keep_their_tempo(self):
        for x, sr, bpm in ((s.jungle_break(171, 4, 44100, "ht5_d", seed=14040, kit=s.FRESH5_KITS[1]), 44100, 171.0),
                           (s.jungle_break(166, 2, 48000, "ks1h_a", seed=16003, kit=s.FRESH6_KITS[0]), 48000, 166.0),
                           (s.jungle_break(172, 2, 44100, "jungle_a", seed=3), 44100, 172.0)):
            a = tempo.estimate_tempo(x, sr, version=tempo.V040)
            b = tempo.estimate_tempo(x, sr, version=tempo.V041)
            self.assertEqual((a.gate, a.bpm, a.snapped), (b.gate, b.bpm, b.snapped))
            self.assertAlmostEqual(b.bpm, bpm, delta=0.01)
            self.assertGreaterEqual(b.hits, tempo.MIN_ONSETS)

    def test_alternatives_are_those_of_the_reported_tempo(self):
        x = s.jungle_break(166, 2, 48000, "ks1h_a", seed=16003, kit=s.FRESH6_KITS[0])
        old = tempo.estimate_tempo(x, 48000, version=tempo.V040)
        new = tempo.estimate_tempo(x, 48000, version=tempo.V041)
        self.assertTrue(new.snapped)
        self.assertAlmostEqual(old.candidates[0][0], old.unsnapped_bpm / 2, delta=0.001)   # 0.4.0: the estimate's
        levels = [c for c, _ in new.candidates]
        for f in (0.5, 1.0, 2.0):
            self.assertAlmostEqual(levels[(0.5, 1.0, 2.0).index(f)], f * new.bpm, delta=0.001)


class TestFindingVersion042(unittest.TestCase):
    """F-D22: the sparse-loop test's grid alignment over the hits only. tempo/0.4.2-proto; 0.4.1 frozen."""

    def test_f_d22_sparse_loop_with_off_grid_sample_ends(self):
        # fresh6 TEMPO6-SPARSE2-ks_b-174-kit0-44100 (development material since the seventh increment).
        x = s.jungle_break(174, 2, 44100, "ks_b", seed=16012, kit=s.FRESH6_KITS[0])
        old = tempo.estimate_tempo(x, 44100, version=tempo.V041)
        new = tempo.estimate_tempo(x, 44100, version=tempo.V042)
        self.assertEqual((old.gate, old.onsets, old.hits), ("not_rhythmic", 11, 5))
        self.assertAlmostEqual(old.grid_alignment, 6 / 11, places=9)
        self.assertEqual((new.gate, new.sparse_loop, new.snapped, new.loop_beats), ("ok", True, True, 8))
        self.assertAlmostEqual(new.bpm, 174.0, delta=0.01)
        self.assertEqual(new.grid_alignment, 1.0)

    def test_random_hits_noise_pads_and_three_hits_stay_refused(self):
        rng = np.random.default_rng(1234)                  # not the null-set seeds (30000-30119)
        sr = 44100
        voices = (s.kick(sr, seed=15), s.snare(sr, seed=16), s.hat(sr, seed=17))
        cases = []
        for _ in range(12):
            d = rng.uniform(2.2, 6.5)
            x = np.zeros(int(d * sr))
            for _ in range(int(rng.integers(8, 36))):
                v = voices[int(rng.integers(0, 3))]
                t = int(rng.uniform(0, d - 0.05) * sr)
                x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
            cases.append(x)
        cases += [s.white_noise(3.9, sr, 18), s.progression_varied(7, "major", sr, 19, chord_seconds=0.7),
                  np.concatenate([s.kick(sr, seed=20)] * 3 + [np.zeros(2 * sr)])]
        for k, x in enumerate(cases):
            with self.subTest(k=k):
                a = tempo.estimate_tempo(x, sr, version=tempo.V041)
                b = tempo.estimate_tempo(x, sr, version=tempo.V042)
                if a.gate != "ok":
                    self.assertEqual(b.gate, a.gate)
                    self.assertFalse(b.sparse_loop)

    def test_dense_loops_are_unchanged(self):
        for x in (s.jungle_break(172, 2, 44100, "jungle_a", seed=3), s.drum_loop(128, 4, 44100, "four_floor", seed=4)):
            a = tempo.estimate_tempo(x, 44100, version=tempo.V041)
            b = tempo.estimate_tempo(x, 44100, version=tempo.V042)
            self.assertEqual((a.gate, a.bpm, a.snapped, a.candidates), (b.gate, b.bpm, b.snapped, b.candidates))


class TestFindingsVersion050(unittest.TestCase):
    """F-D8 (pads get no confident tempo, E-116) and F-D22 (two different bars): tempo/0.5.0-proto; 0.4.2 frozen."""

    def test_f_d8_pads_get_no_tempo(self):
        sr = 44100
        for x in (s.progression_varied(5, "minor", sr, 17300, chord_seconds=0.65, timbre="saw"),        # fresh7 TEMPO7-PAD-F-minor
                  s.progression_varied(6, "major", sr, 18721, chord_seconds=0.55, timbre="saw")):       # fresh8 TEMPO8-PAD-F#-major
            old = tempo.estimate_tempo(x, sr, version=tempo.V042)
            new = tempo.estimate_tempo(x, sr, version=tempo.V050)
            self.assertEqual(old.gate, "ok")                                   # 0.4.2 frozen: a tempo
            self.assertEqual(new.gate, "not_rhythmic")
            self.assertLess(new.percussive_share, tempo.MIN_PERCUSSIVE)

    def test_low_onset_drums_keep_their_tempo(self):
        sr = 44100
        for cnt in (4, 5):                                                     # E-116: four or five hits keep a tempo for now
            x = np.concatenate([s.kick(sr, seed=62002)] * cnt + [np.zeros(2 * sr)])
            a = tempo.estimate_tempo(x, sr, version=tempo.V042)
            b = tempo.estimate_tempo(x, sr, version=tempo.V050)
            self.assertEqual((a.gate, a.bpm), (b.gate, b.bpm))
            self.assertGreaterEqual(b.percussive_share, tempo.MIN_PERCUSSIVE)

    def test_f_d22_two_different_bars(self):
        # fresh8 TEMPO8-SPARSE2-ksg8_a-168.5-kit2-48000 (development material since the checkpoint).
        x = s.jungle_break(168.5, 2, 48000, "ksg8_a", seed=18511, kit=s.FRESH8_KITS[2])
        old = tempo.estimate_tempo(x, 48000, version=tempo.V042)
        new = tempo.estimate_tempo(x, 48000, version=tempo.V050)
        self.assertEqual(old.gate, "not_rhythmic")
        self.assertLess(old.bar_repeat, tempo.SPARSE_MIN_BAR_REPEAT)
        self.assertEqual((new.gate, new.sparse_loop, new.snapped), ("ok", True, True))
        self.assertAlmostEqual(new.bpm, 168.5, delta=0.01)
        self.assertGreaterEqual(new.grid_alignment, tempo.SPARSE_STRONG_ALIGNMENT)

    def test_random_hits_noise_and_dense_loops(self):
        rng = np.random.default_rng(4321)
        sr = 44100
        voices = (s.kick(sr, seed=25), s.snare(sr, seed=26), s.hat(sr, seed=27))
        for _ in range(10):
            d = rng.uniform(2.2, 6.5)
            x = np.zeros(int(d * sr))
            for _ in range(int(rng.integers(8, 36))):
                v = voices[int(rng.integers(0, 3))]
                t = int(rng.uniform(0, d - 0.05) * sr)
                x[t:t + len(v)] += v[: len(x) - t] * rng.uniform(0.3, 1.0)
            a = tempo.estimate_tempo(x, sr, version=tempo.V042)
            b = tempo.estimate_tempo(x, sr, version=tempo.V050)
            if a.gate != "ok":
                self.assertEqual(b.gate, a.gate)
        for x in (s.jungle_break(172, 2, sr, "jungle_a", seed=3), s.drum_loop(128, 4, sr, "four_floor", seed=4)):
            a = tempo.estimate_tempo(x, sr, version=tempo.V042)
            b = tempo.estimate_tempo(x, sr, version=tempo.V050)
            self.assertEqual((a.gate, a.bpm, a.snapped), (b.gate, b.bpm, b.snapped))


class TestFindingsVersion060(unittest.TestCase):
    """F-D22's remaining cases (loops whose two bars differ were not snapped): tempo/0.6.0-proto, the phrase-level seam
    test; 0.5.0 frozen. The loops are fresh9's (development material since 14 December 2026)."""

    def test_four_bar_loop_snaps_on_the_phrase_seam(self):
        x = s.jungle_break(160, 4, 44100, "kdg9_a", seed=19525, kit=s.FRESH9_KITS[1])     # TEMPO9-SPARSE4-kdg9_a-160-kit1
        old = tempo.estimate_tempo(x, 44100, version=tempo.V050)
        new = tempo.estimate_tempo(x, 44100, version=tempo.V060)
        self.assertEqual((old.gate, old.snapped), ("ok", False))
        self.assertLess(old.seam_correlation, tempo.SEAM_MIN_CORRELATION)
        self.assertEqual((new.gate, new.snapped, new.loop_beats, new.phrase_evidence), ("ok", True, 16, "phrase_seam"))
        self.assertAlmostEqual(new.bpm, 160.0, delta=0.01)
        self.assertGreaterEqual(new.phrase_seam, tempo.PHRASE_MIN_CORRELATION)

    def test_one_phrase_loops_stay_as_050(self):
        # A loop that is exactly one phrase (8 beats) has no earlier phrase boundary, and no rule of 0.6.0 applies to it:
        # F-D22 stays open for it (fresh9's 2-bar loop kdg9_a at 163 BPM is still not snapped).
        x = s.jungle_break(163, 2, 44100, "kdg9_a", seed=19512, kit=s.FRESH9_KITS[0])     # TEMPO9-SPARSE2-kdg9_a-163-kit0-44100
        old = tempo.estimate_tempo(x, 44100, version=tempo.V050)
        new = tempo.estimate_tempo(x, 44100, version=tempo.V060)
        self.assertEqual((new.gate, new.bpm, new.snapped), (old.gate, old.bpm, old.snapped))
        self.assertIsNone(new.phrase_evidence)
        self.assertIsNone(new.phrase_seam)

    def test_the_phrase_rule_gives_excerpts_no_wrong_exact_tempo(self):
        # Cut from an 8-bar loop at the downbeat or elsewhere, a whole number of beats long within 0.3 to 1.5 %: a snap
        # would report the wrong tempo as exact. The phrase rule must add no such snap. (The bar-level seam test of every
        # version since 0.1.0 does snap one of these, jungle_a at -0.3 %: finding F-D28, open; 0.6.0 leaves it as 0.5.0.)
        sr = 44100
        for k, (pat, bpm, nb, e, off) in enumerate((("kdg9_a", 166.0, 8, 0.003, 0.0), ("kd9_a", 171.0, 8, -0.005, 0.0),
                                                    ("ks8_b", 162.0, 16, 0.004, 0.0), ("jungle_a", 170.0, 8, -0.003, 0.61),
                                                    ("halftime", 165.0, 16, 0.008, 1.1), ("kdg9_a", 159.0, 16, -0.012, 0.0))):
            with self.subTest(pat=pat, e=e, off=off):
                loop = s.jungle_break(bpm, 8, sr, pat, seed=68000 + k)
                L = nb * 60.0 / bpm * (1 + e)
                x = loop[int(off * sr): int(off * sr) + int(L * sr)]
                r = tempo.estimate_tempo(x, sr, version=tempo.V060)
                if r.gate == "ok" and r.snapped and abs(r.bpm - bpm) > 0.01:
                    old = tempo.estimate_tempo(x, sr, version=tempo.V050)
                    self.assertIsNone(r.phrase_evidence)
                    self.assertEqual((old.gate, old.bpm, old.snapped), (r.gate, r.bpm, r.snapped))

    def test_unchanged_where_the_bar_seam_holds(self):
        sr = 44100
        for x in (s.jungle_break(172, 2, sr, "jungle_a", seed=3), s.drum_loop(128, 4, sr, "four_floor", seed=4),
                  s.jungle_break(165.5, 4, sr, "st9_kd", seed=19534, kit=s.FRESH9_KITS[0])):
            a = tempo.estimate_tempo(x, sr, version=tempo.V050)
            b = tempo.estimate_tempo(x, sr, version=tempo.V060)
            self.assertEqual((a.gate, a.bpm, a.snapped, a.loop_beats), (b.gate, b.bpm, b.snapped, b.loop_beats))
            self.assertIsNone(b.phrase_evidence)


class TestFindingVersion070(unittest.TestCase):
    """F-D28 (excerpts snapped to a wrong exact tempo): tempo/0.7.0-proto, the grid phase of the hits; 0.6.0 frozen.
    Development draws only (seeds 72000+, development patterns); never fresh11."""

    def excerpt(self, pat, bpm, nb, e, off, seed, sr=44100):
        loop = s.jungle_break(bpm, 8, sr, pat, seed=seed)
        x = loop[int(off * sr): int(off * sr) + int(nb * 60.0 / bpm * (1 + e) * sr)]
        return x, sr

    def test_excerpts_off_the_grid_lose_their_wrong_exact_snap(self):
        found = 0
        for k, (pat, bpm, nb, e, off) in enumerate((("jungle_a", 170.0, 8, -0.003, 0.61), ("rolled", 166.0, 16, -0.002, 0.43),
                                                    ("kd9_b", 161.0, 16, 0.001, 0.52), ("ks8_b", 168.0, 8, 0.002, 0.71),
                                                    ("jungle_b", 172.0, 16, -0.001, 0.35), ("break_c", 164.0, 16, 0.0005, 0.47))):
            with self.subTest(pat=pat, off=off):
                x, sr = self.excerpt(pat, bpm, nb, e, off, 72000 + k)
                old = tempo.estimate_tempo(x, sr, version=tempo.V060)
                new = tempo.estimate_tempo(x, sr, version=tempo.V070)
                if new.gate == "ok" and new.snapped:
                    # a snap 0.7.0 keeps is one 0.6.0 made too, and its hits are on the grid
                    self.assertEqual((old.snapped, old.bpm), (True, new.bpm))
                    self.assertLessEqual(abs(new.grid_phase), tempo.PHASE_TOLERANCE)
                if old.gate == "ok" and old.snapped and abs(old.bpm - bpm) > 0.01 and not new.snapped:
                    found += 1
                    self.assertTrue(new.snap_vetoed)
                    self.assertGreater(abs(new.grid_phase), tempo.PHASE_TOLERANCE)
                    self.assertAlmostEqual(new.bpm, old.unsnapped_bpm, delta=1e-9)
        self.assertGreater(found, 0)

    def test_loops_keep_their_exact_snap(self):
        for x, sr, bpm in ((s.jungle_break(172, 2, 44100, "jungle_a", seed=3), 44100, 172.0),
                           (s.drum_loop(128, 4, 44100, "four_floor", seed=4), 44100, 128.0),
                           (s.jungle_break(160, 4, 44100, "kdg9_a", seed=19525, kit=s.FRESH9_KITS[1]), 44100, 160.0),
                           (s.jungle_break(165.5, 4, 48000, "st9_kd", seed=19534, kit=s.FRESH9_KITS[0]), 48000, 165.5)):
            with self.subTest(bpm=bpm):
                a = tempo.estimate_tempo(x, sr, version=tempo.V060)
                b = tempo.estimate_tempo(x, sr, version=tempo.V070)
                self.assertEqual((a.gate, a.bpm, a.snapped, a.loop_beats), (b.gate, b.bpm, b.snapped, b.loop_beats))
                self.assertTrue(b.snapped)
                self.assertFalse(b.snap_vetoed)
                self.assertLessEqual(abs(b.grid_phase), tempo.PHASE_TOLERANCE)

    def test_no_snap_is_added(self):
        rng = np.random.default_rng(72100)
        for k in range(12):
            pat = ("jungle_a", "rolled", "kd9_b", "ks8_b", "halftime", "ht5_b")[k % 6]
            bpm = float(rng.uniform(156, 175))
            x, sr = self.excerpt(pat, bpm, int(rng.choice([8, 16])), float(rng.choice([-1, 1]) * rng.choice([0.001, 0.003, 0.008])),
                                 0.0 if k % 3 == 0 else float(rng.uniform(0.05, 1.2)), 72100 + k)
            with self.subTest(k=k):
                a = tempo.estimate_tempo(x, sr, version=tempo.V060)
                b = tempo.estimate_tempo(x, sr, version=tempo.V070)
                if b.snapped:
                    self.assertEqual((a.snapped, a.bpm), (True, b.bpm))
                else:
                    self.assertEqual(b.gate == "ok", a.gate == "ok" or (a.sparse_loop and b.snap_vetoed))

    def test_default_and_frozen_versions(self):
        self.assertEqual(tempo.METHOD_VERSION, tempo.V070)
        r = tempo.estimate_tempo(s.jungle_break(172, 2, 44100, "jungle_a", seed=3), 44100, version=tempo.V060)
        self.assertEqual((r.grid_phase, r.snap_vetoed), (None, False))

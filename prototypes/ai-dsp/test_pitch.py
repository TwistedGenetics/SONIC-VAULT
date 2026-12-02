"""Pitch track, polyphony, octave check and root note on generated material (prototype tests)."""
import unittest

import numpy as np

from svproto import pitch, signals as s


class TestRootNote(unittest.TestCase):
    sr = 44100

    def check_root(self, x, midi):
        r = pitch.root_note(x, self.sr)
        self.assertEqual(r.gate, "ok")
        self.assertEqual(r.root_midi, midi)
        return r

    def test_sv_r04_cases_phase1_refused(self):
        # Phase 1 reported no pitch for these (SV-R04): a 46.25 Hz Reese and an 808 drop to G1.
        self.check_root(s.reese(46.25, 1.0, self.sr), 30)
        r = self.check_root(s.glide(150.0, s.midi_to_hz(31), 1.0, self.sr), 31)
        # The attack is reported above the settled pitch; an 80 ms frame (needed to reach 30 Hz) averages
        # the fastest part of the glide, so the attack value is not its true start (150 Hz).
        self.assertGreater(r.glide_cents, 300.0)
        self.assertLess(abs(r.cents), 10.0)

    def test_tonal_cases(self):
        sr = self.sr
        self.check_root(s.fm_tone(55.0, 1.0, sr), 33)
        self.check_root(s.tone(41.2, 0.3, sr, "sine"), 28)
        self.check_root(s.normalise(s.additive(110.0, 1.0, sr, [0, 1, 1, 1, 1, 1])), 45)   # missing fundamental
        self.check_root(s.distorted_saw(55.0, 1.0, sr), 33)
        self.check_root(s.reese(110.0, 1.0, sr, detune_cents=20, n_saws=7), 45)
        self.check_root(s.vibrato(220.0, 1.0, sr), 57)

    def test_chord_is_not_a_single_pitch(self):
        # Phase 1 reported C2 (65.5 Hz) with confidence 0.99 for this triad (SV-R04).
        r = pitch.root_note(s.chord([60, 64, 67], 1.0, self.sr), self.sr)
        self.assertEqual(r.gate, "not_single_pitch")
        self.assertIsNone(r.root_midi)
        self.assertEqual(r.poly.verdict, "chord_suspected")

    def test_non_tonal_and_short(self):
        for x in (s.snare(self.sr), s.hat(self.sr), s.white_noise(1.0, self.sr, 3)):
            r = pitch.root_note(x, self.sr)
            self.assertNotEqual(r.gate, "ok")
            self.assertIsNone(r.root_midi)
        self.assertEqual(pitch.root_note(s.tone(220.0, 0.06, self.sr, "sine"), self.sr).gate, "too_short")
        self.assertEqual(pitch.root_note(np.zeros(self.sr), self.sr).gate, "silent")

    def test_shepard_tone_has_a_pitch_class_but_no_octave(self):
        r = pitch.root_note(s.shepard(0, 1.0, self.sr), self.sr)
        self.assertEqual(r.gate, "octave_ambiguous")
        self.assertIsNone(r.root_midi)
        self.assertEqual(r.pitch_class, 0)

    def test_off_grid_and_sample_rates(self):
        for sr in (44100, 48000):
            for midi, timbre in ((24, "saw"), (47, "square"), (71, "sine")):
                with self.subTest(sr=sr, midi=midi):
                    x = s.tone(s.midi_to_hz(midi + 0.23), 0.6, sr, timbre)
                    r = pitch.root_note(x, sr)
                    self.assertEqual((r.gate, r.root_midi), ("ok", midi))
                    self.assertAlmostEqual(r.cents, 23.0, delta=5.0)


class TestFindingsVersion020(unittest.TestCase):
    """F-D3 to F-D6: 0.1.0-proto stays frozen (pinned here), 0.2.0-proto fixes them."""
    sr = 44100

    def both(self, x):
        return (pitch.root_note(x, self.sr, version=pitch.ROOT_V010), pitch.root_note(x, self.sr, version=pitch.ROOT_V020))

    def test_f_d3_cents_near_1_khz(self):
        old, new = self.both(s.tone(s.midi_to_hz(84 - 0.1777), 0.5, self.sr, "saw"))
        self.assertGreater(abs(old.cents + 17.77), 5.0)
        self.assertEqual(new.root_midi, 84)
        self.assertAlmostEqual(new.cents, -17.77, delta=1.0)

    def test_f_d4_weak_fundamental_is_flagged_not_guessed(self):
        old, new = self.both(s.normalise(s.additive(41.2, 1.0, self.sr, [0.1, 1.0])))   # fundamental 20 dB under
        self.assertEqual((old.gate, old.root_midi), ("ok", 40))
        self.assertEqual((new.gate, new.root_midi, new.pitch_class), ("octave_ambiguous", None, 4))
        self.assertEqual(new.octave.verdict, "weak_fundamental")
        self.assertLess(new.octave.evidence["sub_octave_db"], -10.0)
        # Within 12 dB the fundamental is found directly, as before.
        _, ok = self.both(s.normalise(s.additive(41.2, 1.0, self.sr, [0.25, 1.0])))
        self.assertEqual((ok.gate, ok.root_midi), ("ok", 28))

    def test_f_d5_fifth_dyad_is_not_a_single_pitch(self):
        old, new = self.both(s.chord([48, 55], 1.0, self.sr))
        self.assertEqual((old.gate, old.root_midi), ("ok", 36))
        self.assertEqual(new.gate, "not_single_pitch")
        self.assertEqual(new.poly.verdict, "chord_suspected")
        # A missing-fundamental tone keeps its 5th harmonic and stays a single pitch.
        _, mf = self.both(s.normalise(s.additive(110.0, 1.0, self.sr, [0, 1, 1, 1, 1, 1])))
        self.assertEqual((mf.gate, mf.root_midi), ("ok", 45))

    def test_f_d6_floor_25_hz(self):
        old, new = self.both(s.tone(27.5, 1.0, self.sr, "saw"))
        self.assertEqual(old.gate, "atonal")
        self.assertEqual((new.gate, new.root_midi), ("ok", 21))

    def test_written_note_weak_fundamental_is_undetermined(self):
        oc = pitch.OctaveCheck(pitch.OCT_V020, "weak_fundamental", None)
        self.assertEqual(pitch.compare_with_written(54.0, oc, 6, 3)["relation"], "octave_undetermined")

    def test_unknown_versions_are_refused(self):
        x = s.tone(110.0, 0.5, self.sr)
        for call in (lambda: pitch.root_note(x, self.sr, version="root-note/9.9"),
                     lambda: pitch.track(x, self.sr, version="pitch-track/9.9"),
                     lambda: pitch.polyphony(x, self.sr, 110.0, version="polyphony/9.9"),
                     lambda: pitch.octave_check(x, self.sr, 110.0, version="octave-check/9.9")):
            with self.assertRaises(ValueError):
                call()


class TestOctaveCheck(unittest.TestCase):
    sr = 44100

    def test_injected_octave_errors_are_detected(self):
        for timbre in ("sine", "saw", "square"):
            for midi in (28, 45, 69):
                f = s.midi_to_hz(midi)
                x = s.tone(f, 0.5, self.sr, timbre)
                with self.subTest(timbre=timbre, midi=midi):
                    self.assertEqual(pitch.octave_check(x, self.sr, f).verdict, "consistent")
                    hi = pitch.octave_check(x, self.sr, 2 * f)
                    self.assertEqual((hi.verdict, hi.shift_semitones), ("suspect_high", -12))
                    lo = pitch.octave_check(x, self.sr, f / 2)
                    self.assertEqual((lo.verdict, lo.shift_semitones), ("suspect_low", 12))

    def test_missing_fundamental_is_not_an_octave_error(self):
        x = s.normalise(s.additive(110.0, 0.5, self.sr, [0, 1, 1, 1, 1, 1]))
        self.assertEqual(pitch.octave_check(x, self.sr, 110.0).verdict, "consistent")
        self.assertEqual(pitch.octave_check(x, self.sr, 220.0).verdict, "suspect_high")

    def test_octave_stack_is_ambiguous(self):
        self.assertEqual(pitch.octave_check(s.shepard(0, 0.5, self.sr), self.sr, s.midi_to_hz(60)).verdict, "ambiguous")


class TestWrittenNoteComparison(unittest.TestCase):
    def oc(self, verdict, shift):
        return pitch.OctaveCheck("octave-check/0.1.0-proto", verdict, shift)

    def test_conventions(self):
        self.assertEqual(pitch.written_note_midi(0, 3, True), 60)    # C3 = 60
        self.assertEqual(pitch.written_note_midi(0, 4, False), 60)   # C4 = 60
        self.assertEqual(pitch.written_note_midi(6, 0, True), 30)    # F#0 = 30 (SV-R34)

    def test_decision_table(self):
        c = pitch.compare_with_written
        ok = self.oc("consistent", 0)
        # "Bass_F#3" (C3 = 60 reads 66; C4 = 60 reads 54).
        self.assertEqual(c(66.1, ok, 6, 3)["relation"], "agree")
        self.assertEqual(c(54.0, ok, 6, 3)["relation"], "other_convention")
        self.assertEqual(c(30.0, ok, 6, 3)["relation"], "octave_conflict")
        self.assertEqual(c(31.0, ok, 6, 3)["relation"], "pitch_class_conflict")
        self.assertEqual(c(30.0, ok, 6, None)["relation"], "pitch_class_agrees")
        # KI-64: a measured octave error equal to the other convention's reading is no longer taken as
        # that convention when the octave check points at the written note.
        self.assertEqual(c(54.0, self.oc("suspect_low", 12), 6, 3)["relation"], "measurement_octave_error")
        self.assertEqual(c(54.0, self.oc("ambiguous", None), 6, 3)["relation"], "octave_undetermined")
        self.assertEqual(c(54.0, None, 6, 3)["relation"], "octave_undetermined")
        self.assertEqual(c(78.0, self.oc("suspect_high", -12), 6, 3)["relation"], "measurement_octave_error")
        self.assertEqual(c(54.0, self.oc("suspect_high", -12), 6, 3)["relation"], "octave_undetermined")
        # C4 = 60 preference: "F#3" reads 54; 66 is the other convention.
        self.assertEqual(c(54.0, ok, 6, 3, c3_is_middle_c=False)["relation"], "agree")
        self.assertEqual(c(66.0, ok, 6, 3, c3_is_middle_c=False)["relation"], "other_convention")


if __name__ == "__main__":
    unittest.main()

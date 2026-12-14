"""Pitch track, polyphony, octave check and root note on generated material (prototype tests)."""
import math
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


class TestFindingsVersion030(unittest.TestCase):
    """F-D15: root-note/0.3.0-proto skips harmonic locks; 0.1.0 and 0.2.0 stay frozen (pinned here)."""
    sr = 44100

    def test_f_d15_release_tail_harmonic_lock(self):
        # The dnb-matrix stimulus of finding F-D15: a 70 ms lock on the 7th harmonic in the release tail.
        x = s.lowpass(s.reese(s.midi_to_hz(24), 1.0, self.sr, detune_cents=15, n_saws=7), self.sr, 400.0)
        old = pitch.root_note(x, self.sr, version=pitch.ROOT_V020)
        new = pitch.root_note(x, self.sr, version=pitch.ROOT_V030)
        self.assertEqual(old.root_midi, 58)
        self.assertEqual((new.gate, new.root_midi), ("ok", 24))
        self.assertEqual(len(new.harmonic_locks), 1)
        self.assertEqual(old.harmonic_locks, [])

    def test_settled_run_rule(self):
        runs = [[0], [1]]
        cases = (([50.0, 100.0], [10.0, 1.0], 0),    # later, weaker run on harmonic 2: a lock, skipped
                 ([50.0, 150.5], [10.0, 1.0], 0),    # harmonic 3, 5.8 cents off: skipped
                 ([50.0, 100.0], [1.0, 10.0], 1),    # the later run is the stronger one: kept
                 ([100.0, 50.0], [10.0, 1.0], 1),    # a later, lower pitch (an 808 settling): kept
                 ([50.0, 75.0], [10.0, 1.0], 1),     # ratio 1.5 is not a harmonic: kept
                 ([50.0, 104.0], [10.0, 1.0], 1))    # 68 cents from harmonic 2: kept
        for med, energy, want in cases:
            with self.subTest(med=med, energy=energy):
                self.assertEqual(pitch._settled_index(runs, med, energy, pitch.ROOT_V030)[0], want)
                self.assertEqual(pitch._settled_index(runs, med, energy, pitch.ROOT_V020)[0], 1)

    def test_808_drop_still_gives_the_held_note(self):
        for up, tau in ((12, 0.03), (24, 0.12)):
            with self.subTest(up=up, tau=tau):
                x = s.glide(s.midi_to_hz(31 + up), s.midi_to_hz(31), 1.4, self.sr, tau)
                r = pitch.root_note(x, self.sr, version=pitch.ROOT_V030)
                self.assertEqual((r.gate, r.root_midi), ("ok", 31))

    def test_versions_and_what_they_use(self):
        # The default became root-note/0.4.0-proto in the seventh increment (Review 02), root-note/0.5.0-proto on
        # 14 December 2026 (F-D27) and root-note/0.6.0-proto later that day (F-D29); the earlier versions stay selectable
        # with the same components.
        self.assertEqual(pitch.ROOT_VERSION, pitch.ROOT_V060)
        for v in (pitch.ROOT_V030, pitch.ROOT_V040, pitch.ROOT_V050, pitch.ROOT_V060):
            self.assertEqual(pitch.ROOT_USES[v], (pitch.TRACK_V020, pitch.POLY_V020, pitch.OCT_V020))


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


class TestPolicyRootVersion040(unittest.TestCase):
    """Review 02 policy (D-35, E-115): alternative octave candidates are kept for weak-fundamental and Reese basses.
    root-note/0.4.0-proto adds them as evidence; every decision is 0.3.0's (frozen)."""
    sr = 44100

    def test_candidates_hold_the_note_and_both_neighbouring_octaves(self):
        for name, x, m in (("weak fundamental", s.weak_fundamental_tone(s.midi_to_hz(41), 0.8, self.sr, -14.0, 2), 41),
                           ("Reese", s.reese(s.midi_to_hz(28), 0.8, self.sr, detune_cents=15, n_saws=5), 28),
                           ("low-passed Reese", s.lowpass(s.reese(s.midi_to_hz(30), 0.8, self.sr, detune_cents=20, n_saws=6), self.sr, 300.0), 30)):
            with self.subTest(name):
                old = pitch.root_note(x, self.sr, version=pitch.ROOT_V030)
                new = pitch.root_note(x, self.sr, version=pitch.ROOT_V040)
                self.assertEqual((old.gate, old.root_midi, old.pitch_class), (new.gate, new.root_midi, new.pitch_class))
                self.assertEqual(old.octave_candidates, [])
                notes = [c[0] for c in new.octave_candidates]
                self.assertIn(m, notes)
                self.assertEqual(len(notes), 3)
                self.assertEqual([n - notes[0] for n in notes], [0, 12, 24])

    def test_weak_fundamental_evidence_names_the_weak_partial(self):
        x = s.weak_fundamental_tone(s.midi_to_hz(41), 0.8, self.sr, -14.0, 2)
        r = pitch.root_note(x, self.sr, version=pitch.ROOT_V040)
        self.assertEqual(r.gate, "octave_ambiguous")
        level = {c[0]: c[2] for c in r.octave_candidates}
        self.assertAlmostEqual(level[41], -14.0, delta=0.5)
        self.assertAlmostEqual(level[53], 0.0, delta=0.5)

    def test_no_candidates_without_a_pitch(self):
        r = pitch.root_note(s.white_noise(1.0, self.sr, 3), self.sr, version=pitch.ROOT_V040)
        self.assertNotIn(r.gate, ("ok", "octave_ambiguous"))
        self.assertEqual(r.octave_candidates, [])


class TestWrittenNoteWithCandidates(unittest.TestCase):
    """KI-64 refinement, written-compare/0.2.0-proto: root-note/0.4.0-proto's octave candidates support a written
    octave that is physically present; 0.1.0 (no candidates) is unchanged."""
    sr = 44100

    def test_weak_fundamental_written_at_its_true_octave(self):
        # A tone at MIDI 41 ("F1" with C3 = 60) whose fundamental is 14 dB under its 2nd harmonic; the tracker
        # settles on the 2nd harmonic (MIDI 53, "F2").
        x = s.weak_fundamental_tone(s.midi_to_hz(41), 0.8, self.sr, -14.0, 2)
        r = pitch.root_note(x, self.sr, version=pitch.ROOT_V040)
        self.assertEqual((r.gate, r.octave.verdict), ("octave_ambiguous", "weak_fundamental"))
        measured = 69.0 + 12.0 * math.log2(r.settled_hz / 440.0)
        self.assertEqual(round(measured), 53)
        old = pitch.compare_with_written(measured, r.octave, 5, 1)
        new = pitch.compare_with_written(measured, r.octave, 5, 1, candidates=r.octave_candidates)
        self.assertEqual((old["relation"], old["method"]), ("octave_undetermined", pitch.WRITTEN_V010))
        self.assertEqual((new["relation"], new["method"]), ("written_octave_supported", pitch.WRITTEN_V020))
        self.assertAlmostEqual(new["evidence_db"], -14.0, delta=0.5)
        # Written "F0" (MIDI 29), below every partial: not supported, still undetermined.
        low = pitch.compare_with_written(measured, r.octave, 5, 0, candidates=r.octave_candidates)
        self.assertEqual(low["relation"], "octave_undetermined")
        # Written "F2" (MIDI 53): the measurement itself.
        self.assertEqual(pitch.compare_with_written(measured, r.octave, 5, 2, candidates=r.octave_candidates)["relation"], "agree")

    def test_other_convention_is_never_chosen_from_candidates(self):
        oc = pitch.OctaveCheck(pitch.OCT_V020, "ambiguous", None)
        cands = [(42, 1.0, None), (54, 1.0, -3.0), (66, 0.5, -6.0)]
        # "F#3": mine 66 (C3 = 60), other 54. Measured 54 with an ambiguous check: the written note 66 has a partial.
        self.assertEqual(pitch.compare_with_written(54.0, oc, 6, 3, candidates=cands)["relation"], "written_octave_supported")
        # Without a partial at 66, the other convention (54) is not taken: undetermined.
        cands2 = [(42, 1.0, None), (54, 1.0, -3.0), (66, 0.5, None)]
        self.assertEqual(pitch.compare_with_written(54.0, oc, 6, 3, candidates=cands2)["relation"], "octave_undetermined")
        # A consistent check keeps the 0.1.0 relations.
        ok = pitch.OctaveCheck(pitch.OCT_V020, "consistent", 0)
        self.assertEqual(pitch.compare_with_written(54.0, ok, 6, 3, candidates=cands)["relation"], "other_convention")


class TestFindingRootVersion050(unittest.TestCase):
    """F-D27: root-note/0.5.0-proto gives octave candidates when it refuses one detuned harmonic series; 0.4.0 frozen."""
    sr = 48000

    def reese(self, m, n, det, lp, sr):
        x = s.reese_release(s.midi_to_hz(m), 0.95, sr, det, n, 0.1)
        return s.lowpass(x, sr, float(lp)) if lp else x

    def test_f_d27_refused_wide_reese_get_candidates(self):
        # fresh9's five failing cases (development material since 14 December 2026).
        for m, n, det, lp, sr in ((40, 11, 36, None, 44100), (45, 7, 26, 350, 48000), (45, 9, 30, 350, 44100),
                                  (45, 11, 36, None, 48000), (45, 11, 36, 350, 48000)):
            with self.subTest(m=m, n=n, lp=lp):
                x = self.reese(m, n, det, lp, sr)
                old = pitch.root_note(x, sr, version=pitch.ROOT_V040)
                new = pitch.root_note(x, sr, version=pitch.ROOT_V050)
                self.assertIn(old.gate, ("atonal", "not_single_pitch"))
                self.assertEqual(old.octave_candidates, [])
                self.assertEqual((new.gate, new.root_midi), (old.gate, None))       # still refused, no root
                cands = [c[0] for c in new.octave_candidates]
                self.assertEqual(cands, [m - 12, m, m + 12])
                self.assertGreaterEqual(new.series_explained, pitch.SERIES_MIN_EXPLAINED)
                self.assertLess(new.spectral_flatness, pitch.SERIES_MAX_FLATNESS)

    def test_chords_and_noise_get_no_candidates(self):
        sr = 44100
        for name, x in (("noise", s.white_noise(1.0, sr, 66001)), ("minor chord", s.chord([45, 48, 52], 1.0, sr)),
                        ("major chord, octave doubled", s.chord([36, 40, 43, 48], 1.2, sr)),
                        ("detuned D-A-D", s.normalise(sum(s.reese_release(s.midi_to_hz(n), 1.0, sr, 17, 3, 0.2) for n in (38, 45, 50)))),
                        ("fifth dyad", s.chord([38, 45], 1.0, sr))):
            with self.subTest(name=name):
                r = pitch.root_note(x, sr, version=pitch.ROOT_V050)
                if r.gate in ("atonal", "not_single_pitch"):
                    self.assertEqual(r.octave_candidates, [])

    def test_decisions_and_candidates_as_040_when_a_pitch_is_found(self):
        for m, n, det, lp in ((30, 9, 30, None), (25, 11, 36, None), (35, 11, 36, 350), (33, 5, 12, None)):
            with self.subTest(m=m):
                x = self.reese(m, n, det, lp, self.sr)
                a = pitch.root_note(x, self.sr, version=pitch.ROOT_V040)
                b = pitch.root_note(x, self.sr, version=pitch.ROOT_V050)
                self.assertEqual((a.gate, a.root_midi, a.pitch_class, a.octave_candidates),
                                 (b.gate, b.root_midi, b.pitch_class, b.octave_candidates))
                self.assertIsNone(b.series_hz)


class TestFindingRootVersion060(unittest.TestCase):
    """F-D29: root-note/0.6.0-proto withdraws a measured pitch that is a harmonic of one detuned series; 0.5.0 frozen.
    fresh10's designs (development material since its single run on 14 December 2026), other notes; never fresh11."""

    def test_f_d29_third_harmonic_is_refused_with_the_centre_candidates(self):
        sr = 44100
        x = s.reese_release(s.midi_to_hz(37), 1.1, sr, 40, 12, 0.15)          # fresh10 ROOT10-WIDE-37-12saws-40c
        old = pitch.root_note(x, sr, version=pitch.ROOT_V050)
        new = pitch.root_note(x, sr, version=pitch.ROOT_V060)
        self.assertEqual((old.gate, old.root_midi), ("ok", 56))                # 0.5.0 frozen: the third harmonic
        self.assertEqual((new.gate, new.root_midi, new.pitch_class), ("series_harmonic", None, None))
        self.assertEqual([c[0] for c in new.octave_candidates], [25, 37, 49])
        self.assertAlmostEqual(new.series_hz, s.midi_to_hz(37), delta=s.midi_to_hz(37) * (2 ** (30 / 1200) - 1))

    def test_an_octave_of_the_centre_keeps_the_pitch_class_only(self):
        sr = 48000
        x = s.reese_release(s.midi_to_hz(48), 1.1, sr, 40, 12, 0.15)
        r = pitch.root_note(x, sr, version=pitch.ROOT_V060)
        self.assertEqual((r.gate, r.root_midi, r.pitch_class), ("octave_ambiguous", None, 0))
        self.assertEqual([c[0] for c in r.octave_candidates], [36, 48, 60])

    def test_notes_read_correctly_are_unchanged(self):
        for name, x, sr in (("saw-35", s.tone(s.midi_to_hz(35), 1.1, 48000, "saw"), 48000),
                            ("square-45", s.tone(s.midi_to_hz(45), 1.1, 44100, "square"), 44100),
                            ("reese-36-8saws-33c", s.reese_release(s.midi_to_hz(36), 1.1, 44100, 33, 8, 0.15), 44100),
                            ("reese-37-12saws-40c-lp300", s.lowpass(s.reese_release(s.midi_to_hz(37), 1.1, 44100, 40, 12, 0.15), 44100, 300.0), 44100),
                            ("808", s.glide(s.midi_to_hz(55), s.midi_to_hz(31), 1.4, 44100, 0.05), 44100)):
            with self.subTest(name=name):
                a = pitch.root_note(x, sr, version=pitch.ROOT_V050)
                b = pitch.root_note(x, sr, version=pitch.ROOT_V060)
                self.assertEqual((a.gate, a.root_midi, a.pitch_class, a.octave_candidates),
                                 (b.gate, b.root_midi, b.pitch_class, b.octave_candidates))

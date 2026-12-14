"""key/0.1.0-proto to 0.3.0-proto on generated material with known keys (prototype tests; not an accuracy claim)."""
import unittest

import numpy as np

from svproto import key, signals as s


class TestKey(unittest.TestCase):
    def test_progressions_major_and_minor(self):
        for sr, timbre, cases in ((44100, "saw", ((0, "major"), (9, "minor"), (6, "major"))),
                                  (48000, "square", ((3, "minor"), (10, "major"), (4, "minor")))):
            for tonic, mode in cases:
                for version in key.VERSIONS:
                    with self.subTest(sr=sr, tonic=tonic, mode=mode, version=version):
                        r = key.detect_key(s.progression(tonic, mode, sr, timbre=timbre), sr, version=version)
                        self.assertEqual(r.gate, "ok")
                        self.assertEqual((r.tonic, r.mode), (tonic, mode))
                        self.assertEqual(r.method, version)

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

    def test_f_d1_square_wave_progression(self):
        # Finding F-D1 (validation of 18bc853): 0.1.0-proto read this as G major; it stays frozen.
        x = s.progression(0, "major", 44100, chord_seconds=0.6, timbre="square", n_harm=16)
        old = key.detect_key(x, 44100, version=key.V010)
        self.assertEqual((old.tonic, old.mode), (7, "major"))
        new = key.detect_key(x, 44100, version=key.V020)
        self.assertEqual((new.gate, new.tonic, new.mode), ("ok", 0, "major"))
        self.assertGreater(new.margin, old.margin)

    def test_f_d11_natural_minor_from_the_opening_bass(self):
        # The dnb-matrix stimulus of finding F-D11 (A minor, i-VI-III-VII): 0.2.0 reads C major and stays frozen.
        chords = [(9, "min"), (5, "maj"), (0, "maj"), (7, "maj")]
        x = s.progression_chords(chords, 44100, 8509, timbre="saw")
        old = key.detect_key(x, 44100, version=key.V020)
        new = key.detect_key(x, 44100, version=key.V030)
        self.assertEqual((old.tonic, old.mode), (0, "major"))
        self.assertEqual((new.gate, new.tonic, new.mode, new.tonic_evidence, new.opening_bass), ("ok", 9, "minor", "opening_bass", 9))

    def test_major_loops_starting_on_the_tonic_are_not_moved(self):
        for tonic in (0, 7):
            with self.subTest(tonic=tonic):
                r = key.detect_key(s.progression(tonic, "major", 44100), 44100, version=key.V030)
                self.assertEqual((r.gate, r.tonic, r.mode, r.tonic_evidence), ("ok", tonic, "major", "profile"))

    def test_f_d12_single_reese_note_has_no_key(self):
        x = s.reese(s.midi_to_hz(29), 3.0, 44100, detune_cents=20, n_saws=5)
        old = key.detect_key(x, 44100, version=key.V020)
        new = key.detect_key(x, 44100, version=key.V030)
        self.assertEqual(old.name, "F major")                  # 0.2.0 frozen
        self.assertEqual((new.gate, new.single_series), ("static_harmony", True))
        self.assertIsNone(new.tonic)
        prog = key.detect_key(s.progression(5, "major", 44100), 44100, version=key.V030)
        self.assertFalse(prog.single_series)

    def test_unknown_version_is_refused(self):
        with self.assertRaises(ValueError):
            key.detect_key(s.progression(0, "major", 44100), 44100, version="key/9.9")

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


class TestPoliciesKeyVersion040(unittest.TestCase):
    """Review 02 policies (D-35, E-115): the first chord does not establish the key; relative major/minor ambiguity
    is reported with both keys. key/0.4.0-proto; 0.3.0 frozen (its opening-bass rule is kept there)."""

    def test_the_first_chord_decides_nothing(self):
        # The same four chords from two starting points: the F-D11 loop (A minor from i) and its rotation from the
        # relative major's I. 0.3.0 answers from the opening bass; 0.4.0 answers the same for both.
        loops = ([(9, "min"), (5, "maj"), (0, "maj"), (7, "maj")], [(0, "maj"), (7, "maj"), (9, "min"), (5, "maj")])
        new = [key.detect_key(s.progression_chords(c, 44100, 8509, timbre="saw"), 44100, version=key.V040) for c in loops]
        old = [key.detect_key(s.progression_chords(c, 44100, 8509, timbre="saw"), 44100, version=key.V030) for c in loops]
        self.assertEqual([o.name for o in old], ["A minor", "C major"])
        self.assertEqual([n.gate for n in new], ["relative_ambiguous"] * 2)
        for n in new:
            self.assertIsNone(n.tonic)
            self.assertEqual([(t, m) for t, m, _ in n.relative_pair], [(0, "major"), (9, "minor")])

    def test_evidence_that_decides_the_pair(self):
        sr = 44100
        cases = ((s.progression_chords([(9, "min"), (5, "maj"), (9, "min"), (7, "maj")], sr, 31), (9, "minor"), "bass"),
                 (s.progression_chords([(5, "maj"), (7, "maj"), (0, "maj"), (0, "maj")], sr, 32), (0, "major"), "bass"),
                 # D minor III-iv-V-i (F, Gm, A, Dm): C# (the raised 7th) carries 0.27 of the strongest chroma value,
                 # and the bass does not decide (F and D once each).
                 (s.progression_chords([(5, "maj"), (7, "min"), (9, "maj"), (2, "min")], sr, 41), (2, "minor"), "leading_tone"))
        for x, want, why in cases:
            with self.subTest(want=want):
                r = key.detect_key(x, sr, version=key.V040)
                self.assertEqual((r.gate, r.tonic, r.mode), ("ok",) + want)
                self.assertEqual(r.tonic_evidence, why)
                self.assertEqual(r.relative_pair, [])
                self.assertEqual(len(r.bass_chroma), 12)

    def test_single_notes_and_drums_keep_their_gates(self):
        sr = 44100
        for x in (s.reese(s.midi_to_hz(29), 3.0, sr, detune_cents=20, n_saws=5), s.drum_loop(168, 2, sr, "break", seed=5),
                  s.white_noise(3.0, sr, 6)):
            self.assertNotIn(key.detect_key(x, sr, version=key.V040).gate, ("ok", "relative_ambiguous"))

    def test_040_is_selectable_and_030_is_frozen(self):
        # The default became key/0.5.0-proto at the engineering checkpoint; 0.4.0 stays selectable.
        self.assertIn(key.V040, key.VERSIONS)
        x = s.progression_chords([(9, "min"), (5, "maj"), (0, "maj"), (7, "maj")], 44100, 8509, timbre="saw")
        r = key.detect_key(x, 44100, version=key.V030)
        self.assertEqual((r.tonic_evidence, r.relative_pair, r.bass_chroma), ("opening_bass", [], []))


def cpp_detuned_saws(f0, seconds, rate, cents, n_saws, harmonics=40):
    """Python copy of the C++ test generator syn::detunedSaws (tests/streams/ai-dsp/Synth.h), float32-quantised."""
    n = int(round(seconds * rate))
    i = np.arange(n, dtype=np.float64)
    x = np.zeros(n)
    for v in range(n_saws):
        c = -cents + 2.0 * cents * v / (n_saws - 1) if n_saws > 1 else 0.0
        f = f0 * 2.0 ** (c / 1200.0)
        for k in range(1, harmonics + 1):
            if k * f >= 0.45 * rate:
                break
            x += np.sin(2 * np.pi * k * f / rate * i + 0.7 * v * k) / k
    env = np.minimum(np.minimum(1.0, i / (0.005 * rate)), (n - i) / (0.05 * rate))
    x = (x * env).astype(np.float32).astype(np.float64)
    return x * (0.8 / np.max(np.abs(x)))


class TestFindingsKeyVersion050(unittest.TestCase):
    """F-D12 (full segments only), F-D24 and F-D25 (scale fit): key/0.5.0-proto; 0.4.0 frozen. Development cases only."""

    def test_f_d12_single_notes_and_a_detuned_chord_get_no_key(self):
        sr = 44100
        cases = (cpp_detuned_saws(s.midi_to_hz(29), 3.0, sr, 20, 5),                              # the C++ report's failing note
                 s.reese(s.midi_to_hz(31), 3.0, sr, detune_cents=35, n_saws=6),                     # fresh3 KEY3-SINGLE-reese-31-6saws-35c
                 s.normalise(sum(s.reese(s.midi_to_hz(n), 3.0, sr, detune_cents=15, n_saws=3)      # fresh3 detuned-chord-45-maj
                                 for n in s.chord_voicing(45, "maj"))))
        for k, x in enumerate(cases):
            with self.subTest(k=k):
                old = key.detect_key(x, sr, version=key.V040)
                new = key.detect_key(x, sr, version=key.V050)
                self.assertEqual(old.gate, "ok")                                # 0.4.0 frozen: a key
                self.assertNotIn(new.gate, ("ok", "relative_ambiguous"))

    def test_f_d24_chords_held_longer_do_not_move_the_key(self):
        sr = 44100
        deg = lambda t, ch: [((t + i) % 12, q) for i, q in ch]  # noqa: E731
        for t, mode, chords in ((0, "minor", [(0, "min"), (10, "maj"), (10, "maj"), (8, "maj")]),   # fresh8 VII-HEAVY design
                                (5, "major", [(0, "maj"), (5, "maj"), (5, "maj"), (7, "maj")])):   # fresh8 IV-V-HEAVY design
            with self.subTest(t=t, mode=mode):
                x = s.progression_chords(deg(t, chords), sr, 70 + t)
                old = key.detect_key(x, sr, version=key.V040)
                new = key.detect_key(x, sr, version=key.V050)
                self.assertNotEqual((old.tonic, old.mode), (t, mode))           # 0.4.0 frozen: another key
                rel = ((t + 9) % 12, "minor") if mode == "major" else ((t + 3) % 12, "major")
                self.assertIn(new.gate, ("ok", "relative_ambiguous"))
                if new.gate == "ok":
                    self.assertEqual((new.tonic, new.mode), (t, mode), new.tonic_evidence)
                else:
                    self.assertIn((t, mode), [(a, b) for a, b, _ in new.relative_pair])
                    self.assertIn(rel, [(a, b) for a, b, _ in new.relative_pair])

    def test_plain_progressions_and_relative_pairs_are_unchanged(self):
        sr = 44100
        for x, want in ((s.progression(0, "major", sr), ("ok", 0, "major")), (s.progression(9, "minor", sr), ("ok", 9, "minor"))):
            r = key.detect_key(x, sr, version=key.V050)
            self.assertEqual((r.gate, r.tonic, r.mode), want)
        x = s.progression_chords([(9, "min"), (5, "maj"), (0, "maj"), (7, "maj")], sr, 8509, timbre="saw")
        r = key.detect_key(x, sr, version=key.V050)
        self.assertEqual((r.gate, [(t, m) for t, m, _ in r.relative_pair]), ("relative_ambiguous", [(0, "major"), (9, "minor")]))


class TestFindingsKeyVersion060(unittest.TestCase):
    """F-D24 (chords that fit two scales) and F-D12 (detuned chords): key/0.6.0-proto; 0.5.0 frozen. fresh10's designs,
    development material since its single run on 14 December 2026, at other tonics and seeds; never fresh11."""

    deg = staticmethod(lambda t, ch: [((t + i) % 12, q) for i, q in ch])

    def test_f_d24_loops_that_fit_two_scales_get_no_key(self):
        for t, mode, chords, timbre, cs, sr, bass in (
                (2, "minor", [(3, "maj"), (3, "maj"), (10, "maj"), (0, "min")], "saw", 1.05, 48000, False),       # III-III-VII-i
                (9, "major", [(0, "maj"), (7, "maj"), (0, "maj"), (7, "maj")], "square", 0.8, 48000, True),       # I-V-I-V
                (6, "major", [(0, "maj"), (7, "maj"), (0, "maj"), (7, "maj")], "triangle", 0.7, 44100, True)):
            with self.subTest(t=t, chords=chords, timbre=timbre):
                x = s.progression_chords(self.deg(t, chords), sr, 71000 + t, chord_seconds=cs, timbre=timbre, bass=bass)
                old = key.detect_key(x, sr, version=key.V050)
                new = key.detect_key(x, sr, version=key.V060)
                self.assertEqual(old.gate, "ok")
                self.assertNotEqual((old.tonic, old.mode), (t, mode))           # 0.5.0 frozen: a wrong key
                # no key; the scale ambiguity holds whichever refusal comes first (a vamp whose segments all hold both
                # chords can also pass the one-chord test: static_harmony)
                self.assertIn(new.gate, ("scale_ambiguous", "static_harmony"))
                self.assertIsNone(new.tonic)
                self.assertGreaterEqual(len(new.scale_pairs), 2)
                self.assertIn((t if mode == "major" else (t + 3) % 12), [M for M, _, _ in new.scale_pairs])

    def test_f_d12_detuned_chords_are_one_chord(self):
        for root, kind in ((45, "maj7"), (40, "sus4"), (51, "min")):
            with self.subTest(kind=kind):
                x = s.normalise(sum(s.reese_release(s.midi_to_hz(n), 3.4, 48000, 13, 4, 0.25) for n in s.chord_voicing(root, kind)))
                r = key.detect_key(x, 48000, version=key.V060)
                self.assertNotIn(r.gate, ("ok", "relative_ambiguous"))
                self.assertTrue(r.one_chord)

    def test_seven_pitch_class_loops_keep_their_key(self):
        for x, sr, want in ((s.progression(0, "major", 44100), 44100, (0, "major")), (s.progression(9, "minor", 44100), 44100, (9, "minor")),
                            (s.progression_chords(self.deg(5, [(2, "min"), (2, "min"), (7, "maj"), (0, "maj")]), 48000, 71100,
                                                  chord_seconds=1.05, timbre="saw", bass=False), 48000, (5, "major"))):
            r = key.detect_key(x, sr, version=key.V060)
            self.assertEqual((r.gate, r.tonic, r.mode), ("ok",) + want)
            self.assertEqual(len(r.scale_pairs), 1)
            self.assertFalse(r.one_chord)

    def test_default_and_frozen_versions(self):
        # The default became key/0.6.0-proto on 14 December 2026; 0.5.0 stays selectable and unchanged.
        self.assertEqual(key.METHOD_VERSION, key.V060)
        self.assertIn(key.V050, key.VERSIONS)
        r = key.detect_key(s.progression(0, "major", 44100), 44100, version=key.V050)
        self.assertEqual((r.scale_pairs, r.one_chord), ([], None))

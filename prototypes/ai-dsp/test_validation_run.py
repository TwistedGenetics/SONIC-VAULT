"""The validation harness itself: the quick matrices run end to end, every record has a verdict, nothing is
missing (no ERROR), the JSON is valid, the Markdown report is written, and 0.1.0-proto reproduces. Whether the self-checks all pass
is reported by run_validation.py's exit status and in the committed report, not asserted here, so a known
FAIL stays visible instead of being hidden by a weakened test."""
import json
import os
import tempfile
import unittest

import run_validation
from svproto import validation as v


class TestValidationRun(unittest.TestCase):
    def test_quick_original_matrix_reproduces_version_010(self):
        # 0.1.0-proto must never change silently: the quick original matrix run with the 0.1.0 methods must
        # reproduce the committed record (numbers within 1e-9 relative, to allow last-bit differences of
        # other CPUs' SIMD paths; verdicts, stimuli and method versions exactly).
        committed = os.path.join(os.path.dirname(__file__), "..", "..", "docs", "research", "ai-dsp", "validation",
                                 "quick", "validation.json")
        with tempfile.TemporaryDirectory() as d:
            rep = run_validation.run(quick=True, out=d, command="unittest", version="0.1.0", matrix="original")
            self.assertEqual(rep.counts()["ERROR"], 0)
            diffs = run_validation.reproduce(rep, committed, rel_tol=1e-9)
            self.assertEqual(diffs, [], "\n".join(diffs[:20]))
            doc = json.load(open(os.path.join(d, "validation.json")))
            self.assertEqual(len(doc["records"]), len(rep.records))
            md = open(os.path.join(d, "validation.md")).read()
            self.assertIn("## Limitations", md)
            self.assertIn("Synthetic material only", md)

    def test_quick_fresh_matrix_runs_without_errors(self):
        with tempfile.TemporaryDirectory() as d:
            rep = run_validation.run(quick=True, out=d, command="unittest", version="0.2.0", matrix="fresh")
            self.assertGreater(rep.counts("self-check")["PASS"], 250)
            self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
            for r in rep.records:
                self.assertIn(r.verdict, v.VERDICTS)
                self.assertTrue(r.reference)
                self.assertTrue(r.method.endswith("0.2.0-proto"), r.method)
            for section in ("key", "tempo", "pitch"):
                self.assertIn(section, rep.summaries)

    def test_quick_dnb_matrix_runs_without_errors(self):
        rep = run_validation.run(quick=True, version="0.2.0", matrix="dnb", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        self.assertGreater(rep.counts("self-check")["PASS"], 50)
        groups = {r.test_id.split("-")[0] + "-" + r.test_id.split("-")[1] for r in rep.records}
        for g in ("TEMPOD-BREAK", "TEMPOD-PITCHED", "TEMPOD-LEVEL", "KEYD-AEOLIAN", "ROOTD-808", "ROOTD-REESE", "ROOTD-FM",
                  "ROOTD-DIST", "ROOTD-UNSTABLE", "ROOTD-KICK", "ROOTD-POLY", "OCTD-reese"):
            self.assertIn(g, groups)

    def test_quick_fresh3_matrix_runs_without_errors(self):
        rep = run_validation.run(quick=True, version="0.3.0", matrix="fresh3", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        self.assertGreater(rep.counts("self-check")["PASS"], 15)
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY3-MINOR", "KEY3-MAJOR", "KEY3-HARMMINOR", "KEY3-SINGLE", "ROOT3-REESE", "ROOT3-RELEASE", "ROOT3-808", "ROOT3-UNSTABLE"):
            self.assertIn(g, groups)
        for r in rep.records:
            self.assertTrue(r.method.endswith("0.3.0-proto"), r.method)

    def test_quick_fresh4_matrix_runs_without_errors(self):
        # Structure only: fresh4 is validation material, so this test never looks at its verdicts.
        rep = run_validation.run(quick=True, version="0.3.0", matrix="fresh4", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("TEMPO4-HT2", "TEMPO4-HT4", "TEMPO4-LOOP", "TEMPO4-EXC", "TEMPO4-EXCLONG", "TEMPO4-CHOP", "TEMPO4-EDGE", "TEMPO4-GATE"):
            self.assertIn(g, groups)

    def test_quick_fresh5_matrix_runs_without_errors(self):
        # Structure only: fresh5 is validation material, so this test never looks at its verdicts.
        rep = run_validation.run(quick=True, matrix="fresh5", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("TEMPO5-HT2", "TEMPO5-HT4", "TEMPO5-LOOP", "TEMPO5-EXC", "TEMPO5-EXCLONG", "TEMPO5-GATE"):
            self.assertIn(g, groups)

    def test_quick_fresh6_matrix_runs_without_errors(self):
        # Structure only: fresh6 is validation material, so this test never looks at its verdicts.
        rep = run_validation.run(quick=True, matrix="fresh6", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("TEMPO6-SPARSE2", "TEMPO6-SPARSE4", "TEMPO6-STRAIGHT", "TEMPO6-COUNTER"):
            self.assertIn(g, groups)

    def test_quick_fresh7_matrix_runs_without_errors(self):
        # Structure only: fresh7 is validation material, so this test never looks at its verdicts.
        rep = run_validation.run(quick=True, matrix="fresh7", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY7-MINOR", "KEY7-MAJOR", "KEY7-HARMMINOR", "KEY7-SINGLE", "TEMPO7-THREEHITS", "TEMPO7-LOOP",
                  "TEMPO7-ALT", "TEMPO7-PAD", "ROOT7-WEAKFUND", "ROOT7-REESE", "ROOT7-CLEAN"):
            self.assertIn(g, groups)

    def test_quick_fresh8_matrix_runs_without_errors(self):
        # Structure only: fresh8 is validation material, so this test never looks at its verdicts.
        rep = run_validation.run(quick=True, matrix="fresh8", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY8-VII", "KEY8-IV", "KEY8-I", "KEY8-TONIC", "KEY8-CONTROL", "TEMPO8-SPARSE2", "TEMPO8-SPARSE4",
                  "TEMPO8-STRAIGHT", "TEMPO8-NULL", "TEMPO8-PAD", "TEMPO8-THREEHITS", "TEMPO8-FOURHITS"):
            self.assertIn(g, groups)

    def test_quick_fresh9_matrix_runs_without_errors(self):
        # Structure only, with STUB methods (owner direction D-49: fresh9 stays untouched until its single run per
        # version set). No real method sees a fresh9 stimulus here.
        from unittest import mock
        from svproto import key as K, pitch as P, tempo as T
        with mock.patch.object(K, "detect_key", lambda x, sr, **k: K.KeyResult("stub", "stub", candidates=[])), \
                mock.patch.object(T, "estimate_tempo", lambda x, sr, **k: T.TempoResult("stub", "stub")), \
                mock.patch.object(P, "root_note", lambda x, sr, **k: P.RootResult("stub", "stub")):
            rep = run_validation.run(quick=True, matrix="fresh9", command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY9-NONTONIC", "KEY9-I", "KEY9-CONTROL", "KEY9-SINGLE", "TEMPO9-SPARSE2", "TEMPO9-SPARSE4", "TEMPO9-STRAIGHT",
                  "TEMPO9-DENSE", "TEMPO9-NULL", "TEMPO9-PAD", "TEMPO9-THREEHITS", "ROOT9-WIDE", "ROOT9-CLEAN"):
            self.assertIn(g, groups)

    def test_quick_fresh10_structure_only_uses_stubs(self):
        # fresh10 judges the revision after set 0.5.0 (rule 13). Structure only: run() replaces every method by a
        # checking stub, so no real method sees a fresh10 stimulus, and the report says so.
        rep = run_validation.run(quick=True, matrix="fresh10", version="0.5.0", structure_only=True, command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [(r.test_id, r.reason) for r in rep.records if r.verdict == "ERROR"])
        self.assertEqual({r.method for r in rep.records}, {"stub"})
        self.assertIn("STRUCTURE ONLY", rep.title)
        self.assertIn("structure_only", rep.env)
        self.assertTrue(rep.env["stimulus_fingerprint"].startswith("sha256:"))
        ids = [r.test_id for r in rep.records]
        self.assertEqual(len(ids), len(set(ids)))
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY10-NONTONIC", "KEY10-VAMP", "KEY10-I", "KEY10-CONTROL", "KEY10-SINGLE", "TEMPO10-SPARSE2", "TEMPO10-SPARSE4",
                  "TEMPO10-STRAIGHT", "TEMPO10-DENSE", "TEMPO10-NULL", "TEMPO10-PAD", "TEMPO10-THREEHITS", "ROOT10-WIDE", "ROOT10-CLEAN"):
            self.assertIn(g, groups)

    def test_fresh10_is_refused_for_the_sets_it_does_not_judge(self):
        # Every version set that existed at fresh10's commit is refused before any stimulus is made.
        self.assertTrue(set(run_validation.FRESH10_NOT_FOR) <= set(run_validation.VERSION_SETS))
        self.assertIn("0.5.0", run_validation.FRESH10_NOT_FOR)
        for version in run_validation.FRESH10_NOT_FOR:
            with self.subTest(version=version), self.assertRaises(ValueError):
                run_validation.run(quick=True, matrix="fresh10", version=version)

    def test_quick_fresh11_structure_only_uses_stubs(self):
        # fresh11 judges the revision after set 0.6.0 (rule 13). Structure only, with checking stubs.
        rep = run_validation.run(quick=True, matrix="fresh11", version="0.6.0", structure_only=True, command="unittest")
        self.assertEqual(rep.counts()["ERROR"], 0, [(r.test_id, r.reason) for r in rep.records if r.verdict == "ERROR"])
        self.assertEqual({r.method for r in rep.records}, {"stub"})
        self.assertIn("STRUCTURE ONLY", rep.title)
        ids = [r.test_id for r in rep.records]
        self.assertEqual(len(ids), len(set(ids)))
        groups = {"-".join(r.test_id.split("-")[:2]) for r in rep.records}
        for g in ("KEY11-SCALE", "KEY11-VAMP", "KEY11-I", "KEY11-CONTROL", "KEY11-SINGLE", "TEMPO11-SPARSE2", "TEMPO11-SPARSE4",
                  "TEMPO11-STRAIGHT", "TEMPO11-DENSE", "TEMPO11-EXCERPT", "TEMPO11-NULL", "TEMPO11-PAD", "TEMPO11-THREEHITS",
                  "ROOT11-WIDE", "ROOT11-CLEAN"):
            self.assertIn(g, groups)

    def test_fresh11_is_refused_for_the_sets_it_does_not_judge(self):
        self.assertTrue(set(run_validation.FRESH11_NOT_FOR) <= set(run_validation.VERSION_SETS))
        self.assertTrue(set(run_validation.FRESH10_NOT_FOR) < set(run_validation.FRESH11_NOT_FOR))
        self.assertIn("0.6.0", run_validation.FRESH11_NOT_FOR)
        for version in run_validation.FRESH11_NOT_FOR:
            with self.subTest(version=version), self.assertRaises(ValueError):
                run_validation.run(quick=True, matrix="fresh11", version=version)

    def test_reproduce_detects_a_change(self):
        rep = v.Report("t", "c", {})
        rep.add(v.Record("X-1", "m/0.1.0-proto", "s", {}, "r", 1, 2.0, "u", "t", "FAIL"))
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "a.json")
            open(path, "w").write(rep.to_json())
            self.assertEqual(run_validation.reproduce(rep, path), [])
            rep.records[0].measured = 2.0 + 1e-12
            self.assertEqual(len(run_validation.reproduce(rep, path)), 1)          # strict
            self.assertEqual(run_validation.reproduce(rep, path, rel_tol=1e-9), [])  # tolerant
            rep.records[0].verdict = "PASS"
            self.assertEqual(len(run_validation.reproduce(rep, path, rel_tol=1e-9)), 1)


if __name__ == "__main__":
    unittest.main()

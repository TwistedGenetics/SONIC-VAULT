"""The validation harness itself: the quick matrix runs end to end, every record has a verdict, nothing is
missing (no ERROR), the JSON is valid and the Markdown report is written. Whether the self-checks all pass
is reported by run_validation.py's exit status and in the committed report, not asserted here, so a known
FAIL stays visible instead of being hidden by a weakened test."""
import json
import os
import tempfile
import unittest

import run_validation
from svproto import validation as v


class TestValidationRun(unittest.TestCase):
    def test_quick_matrix(self):
        with tempfile.TemporaryDirectory() as d:
            rep = run_validation.run(quick=True, out=d, command="unittest")
            self.assertGreater(rep.counts("self-check")["PASS"], 300)
            self.assertEqual(rep.counts()["ERROR"], 0, [r.test_id for r in rep.records if r.verdict == "ERROR"])
            for r in rep.records:
                self.assertIn(r.verdict, v.VERDICTS)
                self.assertTrue(r.reference)
                self.assertTrue(r.method)
            doc = json.load(open(os.path.join(d, "validation.json")))
            self.assertEqual(len(doc["records"]), len(rep.records))
            md = open(os.path.join(d, "validation.md")).read()
            self.assertIn("## Limitations", md)
            self.assertIn("Synthetic material only", md)
            for section in ("key", "tempo", "pitch", "classifier"):
                self.assertIn(section, rep.summaries)


if __name__ == "__main__":
    unittest.main()

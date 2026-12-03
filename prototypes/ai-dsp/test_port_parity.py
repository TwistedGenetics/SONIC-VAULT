"""Parity of the C++ ports with the Python references, quick fixture set. Needs the built runner:
    SV_AI_DSP_CLI=build/local/tests/sv_ai_dsp_cli python -m unittest discover -s prototypes/ai-dsp -p 'test_port*.py'
Without it the test is SKIPPED with that reason (the stream CI's Python job has no C++ build)."""
import os
import unittest

import port_parity

CLI = os.environ.get("SV_AI_DSP_CLI")


@unittest.skipUnless(CLI and os.path.exists(CLI), "SV_AI_DSP_CLI is not set to a built sv_ai_dsp_cli")
class TestPortParity(unittest.TestCase):
    def test_quick_fixtures_agree(self):
        rep = port_parity.run(CLI, quick=True)
        bad = [f"{r.test_id}: {r.verdict} {r.reason}" for r in rep.records if r.verdict != "PASS"]
        self.assertTrue(rep.records)
        self.assertEqual(bad, [])
        self.assertTrue({"TEMPO", "TEMPO31", "TEMPO40", "KEY", "KEY3", "OCT", "ROOT", "POLY"} <= {r.test_id.split("-")[1] for r in rep.records})


if __name__ == "__main__":
    unittest.main()

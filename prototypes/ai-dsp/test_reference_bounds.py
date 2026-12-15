"""The independent reference measurements behind the two revised C++ resampling bounds stay inside those bounds
and equal to the committed record (Review 02: the bounds are provisional tolerances, kept only with their
reference measurements). The C++ port is checked too when SV_AI_DSP_CLI names the runner."""
import json
import os
import unittest

import reference_bounds as RB

HERE = os.path.dirname(os.path.abspath(__file__))
RECORD = os.path.join(HERE, "..", "..", "docs", "research", "ai-dsp", "validation", "port", "resample-reference.json")


class TestReferenceBounds(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = {r["rate"]: r for r in RB.run(os.environ.get("SV_AI_DSP_CLI"))}
        with open(RECORD) as f:
            cls.recorded = {r["rate"]: r for r in json.load(f)["rows"]}

    def test_references_lie_inside_the_test_bounds(self):
        for rate, r in self.rows.items():
            self.assertTrue(RB.within(r["scipy"]), f"SciPy at {rate} Hz outside the C++ test's bounds: {r['scipy']}")
            self.assertLess(abs(r["design"]["response_1050_db"]), RB.PASSBAND_BOUND_DB)

    def test_references_match_the_committed_record(self):
        for rate, r in self.rows.items():
            rec = self.recorded[rate]
            self.assertAlmostEqual(r["scipy"]["tone1050_gain_db"], rec["scipy"]["tone1050_gain_db"], places=4)
            self.assertAlmostEqual(r["design"]["response_1050_db"], rec["design"]["response_1050_db"], places=4)
            if rate == 48000:
                self.assertAlmostEqual(r["scipy"]["dc_deviation_db"], rec["scipy"]["dc_deviation_db"], places=1)
                self.assertAlmostEqual(r["design"]["branch_dc_worst_db"], rec["design"]["branch_dc_worst_db"], places=1)

    def test_port_inside_the_bounds_when_the_runner_is_given(self):
        if not os.environ.get("SV_AI_DSP_CLI"):
            self.skipTest("SV_AI_DSP_CLI not set (the C++ runner is built by CMake)")
        for rate, r in self.rows.items():
            self.assertTrue(RB.within(r["port"]), f"port at {rate} Hz: {r['port']}")


if __name__ == "__main__":
    unittest.main()

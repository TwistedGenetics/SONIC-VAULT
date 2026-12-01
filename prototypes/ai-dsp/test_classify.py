"""classifier/0.1.0-proto evaluation machinery: calibration maths against analytic cases, grouped splits."""
import math
import unittest

import numpy as np

from svproto import classify as C


class TestCalibrationMaths(unittest.TestCase):
    def test_ece_analytic_cases(self):
        y = np.array([0, 1, 0, 1])
        perfect = np.array([[1.0, 0.0], [0.0, 1.0], [1.0, 0.0], [0.0, 1.0]])
        self.assertAlmostEqual(C.ece(perfect, y), 0.0)
        wrong = np.array([[0.0, 1.0], [1.0, 0.0], [0.0, 1.0], [1.0, 0.0]])
        self.assertAlmostEqual(C.ece(wrong, y), 1.0)                 # confident and always wrong
        half = np.full((4, 2), 0.5)
        half[:, 0] += 1e-9                                           # predicts class 0 at confidence 0.5
        self.assertAlmostEqual(C.ece(half, y), 0.0, places=6)        # right half of the time

    def test_temperature_recovers_a_known_value(self):
        rng = np.random.default_rng(3)
        z = rng.normal(0, 3, size=(20000, 5))
        t_true = 2.5
        p = C._softmax(z / t_true)
        y = np.array([rng.choice(5, p=row) for row in p])
        self.assertAlmostEqual(C.fit_temperature(z, y), t_true, delta=0.1)


class TestClassifierPipeline(unittest.TestCase):
    def test_features_are_finite_and_deterministic(self):
        for cls in C.CLASSES:
            a = C.features(C.generate(cls, 0, 0))
            b = C.features(C.generate(cls, 0, 0))
            self.assertEqual(len(a), len(C.FEATURE_NAMES))
            self.assertTrue(np.all(np.isfinite(a)), cls)
            self.assertTrue(np.array_equal(a, b), cls)

    def test_grouped_evaluation_has_no_family_leakage(self):
        X, y, g = C.dataset(families=3, members=2)
        r = C.evaluate(X, y, g, folds=3)
        self.assertTrue(r.leakage_free)
        self.assertTrue(r.probabilities_valid)
        self.assertEqual(r.n, len(C.CLASSES) * 6)
        self.assertEqual(len(r.confusion), len(C.CLASSES))
        self.assertEqual(sum(map(sum, r.confusion)), r.n)
        self.assertTrue(all(t > 0 for t in r.temperatures))
        self.assertTrue(0.0 <= r.ece_raw <= 1.0 and 0.0 <= r.ece_temperature <= 1.0)
        self.assertFalse(math.isnan(r.macro_f1))


if __name__ == "__main__":
    unittest.main()

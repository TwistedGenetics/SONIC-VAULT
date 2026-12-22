"""SV-BETA-007: the untouched set stays the committed one and shares nothing with development; no method is run here."""
import json
import unittest

import short_loops as L


class ShortLoopSets(unittest.TestCase):
    def test_the_sets_are_the_committed_ones(self):
        m = json.load(open(L.MANIFEST))
        for w in ("dev12", "fresh12"):
            self.assertEqual(L.fingerprint(w), m[w], w)

    def test_fresh12_shares_no_pattern_kit_or_tempo_with_development(self):
        self.assertFalse(set(L.DEV_PATTERNS) & set(L.FRESH_PATTERNS))
        self.assertFalse(set(map(str, L.DEV_PATTERNS.values())) & set(map(str, L.FRESH_PATTERNS.values())))
        self.assertFalse(set(map(str, L.DEV_KITS)) & set(map(str, L.FRESH_KITS)))
        self.assertFalse({r[2] for r in L.DEV_ROWS} & {r[2] for r in L.FRESH_ROWS})


if __name__ == "__main__":
    unittest.main()

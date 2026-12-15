"""Tests of the conservative carry-over rule (carry_over.py; DECODER-CHANGE-CARRY-OVER.md version 2)."""
from __future__ import annotations

import copy
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import carry_over as co   # noqa: E402

A, B, C = "xxh3-128:" + "a" * 32, "xxh3-128:" + "b" * 32, "xxh3-128:" + "c" * 32
A2, B2, A3 = "xxh3-128:" + "1" * 32, "xxh3-128:" + "2" * 32, "xxh3-128:" + "3" * 32
SAME = co.FRAMES_IDENTICAL


def apply(decisions, actions, start_id=100):
    out = list(decisions)
    for k, (src, a, b) in enumerate(actions.carry):
        d = next(x for x in decisions if x.id == src)
        out.append(co.Decision(start_id + k, a, b, d.decision, carried_from=src))
    ended = {i for i, _ in actions.end}
    return [d for d in out if d.id not in ended]


class CarryOverTests(unittest.TestCase):
    def test_only_bit_identical_frames_are_carried(self):
        d = [co.Decision(1, A, B, "not_duplicate")]
        # The hash method changed, the frames did not: carried over, the old row ends (no sample has it).
        acts = co.plan(d, [co.Succession(A, A2, SAME), co.Succession(B, B2, SAME)], {A2, B2})
        self.assertEqual(acts.carry, [(1, A2, B2)])
        self.assertEqual(acts.end, [(1, "carried_over")])
        self.assertEqual(acts.review, [])
        # The decoder's output changed (or nobody checked): nothing carried, nothing ended; listed for review.
        for ev in ("frames_differ", "not_checked"):
            acts = co.plan(d, [co.Succession(A, A2, ev), co.Succession(B, B2, SAME)], {A2, B2})
            self.assertEqual((acts.carry, acts.end), ([], []))
            self.assertEqual(acts.review, [(1, "earlier_decoding")])

    def test_one_side_unchanged(self):
        d = [co.Decision(1, A, B, "confirmed_duplicate")]
        acts = co.plan(d, [co.Succession(A, A2, SAME)], {A2, B})
        self.assertEqual(acts.carry, [(1, A2, B)])
        self.assertEqual(acts.end, [])                 # B is still in use, so the old row stays active
        self.assertEqual(acts.review, [])

    def test_old_hash_still_in_use_keeps_the_old_decision_active(self):
        d = [co.Decision(1, A, B, "not_duplicate")]
        acts = co.plan(d, [co.Succession(A, A2, SAME), co.Succession(B, B2, SAME)], {A, A2, B2})   # A not yet re-decoded elsewhere
        self.assertEqual(acts.carry, [(1, A2, B2)])
        self.assertEqual(acts.end, [])

    def test_split_identical_and_changed_bytes_go_to_review(self):
        d = [co.Decision(1, A, B, "not_duplicate")]
        acts = co.plan(d, [co.Succession(A, A2, SAME), co.Succession(A, A3, SAME)], {A2, A3, B})
        self.assertEqual((acts.carry, acts.review), ([], [(1, "decoder_split")]))
        acts = co.plan(d, [co.Succession(A, C, SAME), co.Succession(B, C, SAME)], {C})
        self.assertEqual(acts.carry, [])
        self.assertEqual(acts.end, [(1, "now_audio_identical")])
        self.assertEqual(acts.review, [(1, "now_audio_identical")])
        acts = co.plan(d, [], {B})                     # A's bytes changed: no succession, A gone
        self.assertEqual((acts.carry, acts.end, acts.review), ([], [], [(1, "source_changed")]))
        acts = co.plan(d, [co.Succession(B, B2, SAME)], {B2})    # one side carried, the other changed: no carry
        self.assertEqual((acts.carry, acts.review), ([], [(1, "source_changed")]))

    def test_idempotent_and_nothing_edited(self):
        d = [co.Decision(1, A, B, "not_duplicate"), co.Decision(2, A, C, "confirmed_duplicate")]
        snapshot = copy.deepcopy(d)
        s = [co.Succession(A, A2, SAME)]
        first = co.plan(d, s, {A2, B, C})
        self.assertEqual(d, snapshot)                 # the input decisions are never changed
        self.assertEqual(sorted(first.carry), [(1, A2, B), (2, A2, C)])
        after = apply(d, first)
        second = co.plan(after, s, {A2, B, C})
        self.assertEqual(second.carry, [])
        self.assertEqual(second.end, [])
        # The carried decisions keep the decision and point at their origin.
        carried = [x for x in after if x.carried_from is not None]
        self.assertEqual({(x.carried_from, x.decision) for x in carried}, {(1, "not_duplicate"), (2, "confirmed_duplicate")})

    def test_unknown_evidence_is_refused(self):
        with self.assertRaises(ValueError):
            co.Succession(A, A2, "close_enough")


if __name__ == "__main__":
    unittest.main()

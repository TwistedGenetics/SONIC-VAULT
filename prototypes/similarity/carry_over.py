"""Conservative carry-over of your pair decisions across a decoder change (prototype of the rule only).

docs/research/similarity/DECODER-CHANGE-CARRY-OVER.md, version 2 (Review 02 item 6; E-104). A pair decision is
keyed by the two sides' audio hashes (C1 pcmHash). When a decoder or the PCM-hash method changes, a file's
audio hash can change although its bytes did not. The rule:

* A decision is carried over automatically ONLY with audio-identical evidence for every side that changed:
  the scanner recomputed the OLD hash method over the NEW decode and got the OLD audio hash, so the decoded
  frames are bit-identical and only the hash representation changed (evidence "frames_identical").
* Without that evidence ("frames_differ" or "not_checked"), nothing is carried. The decision is kept,
  unchanged, as history, and listed for your review ("made on an earlier decoding"); only your own action
  records a decision for the new hashes.
* A side whose bytes changed has no succession at all: the decision lapses ("source_changed", for review).
* Several successors for one old hash ("decoder_split"), or both sides now with the same audio hash
  ("now_audio_identical"), go to review; nothing is carried.
* Nothing is deleted or edited: a carried decision is a new row pointing at the old one (carried_from); the
  old row ends with end_reason "carried_over" only when no sample still has either old hash.
* Pure and idempotent: (decisions, successions, current hashes) -> actions; applying the actions and running
  again gives no new action.
Only user decisions are considered; derived data (embeddings, fingerprints, groups) is recomputed, never
carried.
"""
from __future__ import annotations

from dataclasses import dataclass, field

FRAMES_IDENTICAL = "frames_identical"
EVIDENCE = (FRAMES_IDENTICAL, "frames_differ", "not_checked")


@dataclass(frozen=True)
class Decision:
    id: int
    a: str                      # audio hash text of one side (the pair is unordered)
    b: str
    decision: str               # "not_duplicate" or "confirmed_duplicate"
    carried_from: int | None = None


@dataclass(frozen=True)
class Succession:
    old: str                    # old audio hash
    new: str                    # new audio hash of the same file bytes
    evidence: str               # one of EVIDENCE

    def __post_init__(self):
        if self.evidence not in EVIDENCE:
            raise ValueError(f"unknown evidence {self.evidence!r}")


@dataclass
class Actions:
    carry: list[tuple[int, str, str]] = field(default_factory=list)       # (from decision id, new a, new b)
    end: list[tuple[int, str]] = field(default_factory=list)              # (decision id, end_reason)
    review: list[tuple[int, str]] = field(default_factory=list)           # (decision id, review_reason)


def plan(decisions: list[Decision], successions: list[Succession], current: set[str]) -> Actions:
    """`decisions`: the active decisions; `current`: every audio hash some sample has now."""
    succ: dict[str, list[Succession]] = {}
    for s in successions:
        succ.setdefault(s.old, []).append(s)
    active_pairs = {frozenset((d.a, d.b)) for d in decisions}
    carried = {d.carried_from for d in decisions if d.carried_from is not None}
    out = Actions()
    for d in decisions:
        sides = {}
        reason = None
        for x in (d.a, d.b):
            s = succ.get(x, [])
            if not s:
                if x not in current:
                    reason = reason or "source_changed"
                sides[x] = x                              # unchanged side
                continue
            news = sorted({t.new for t in s})
            if len(news) > 1:
                reason = "decoder_split"
                continue
            if any(t.evidence != FRAMES_IDENTICAL for t in s):
                reason = reason or "earlier_decoding"
                continue
            sides[x] = news[0]
        if reason is None and (d.a in succ or d.b in succ):
            na, nb = sides[d.a], sides[d.b]
            if na == nb:
                reason = "now_audio_identical"
            elif d.id not in carried and frozenset((na, nb)) not in active_pairs:
                out.carry.append((d.id, na, nb))
            if reason is None and d.a not in current and d.b not in current:
                out.end.append((d.id, "carried_over"))
        if reason == "now_audio_identical":
            out.end.append((d.id, "now_audio_identical"))
        if reason is not None:
            out.review.append((d.id, reason))
    return out

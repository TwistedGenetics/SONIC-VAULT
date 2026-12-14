# Keeping your pair decisions when a decoder changes (version 3: a confirmed action, D-46)

**Status.** Version 3 implements owner decision D-46 (2 December 2026): a confirmed **"Keep my earlier decisions"** action after decoder updates. Its requirements, as given:
- verify original file identities and provenance;
- keep a decision only where correspondence is reliably established;
- flag ambiguous matches for manual review;
- preview and undo;
- an audit trail;
- never delete, move or merge samples.

**What changed from version 2.**
- **Version 2's rule is kept as the test of "reliably established":** bit-identical decoded frames (§2, §3.2).
- **Nothing is carried automatically any more.** Even proven keeps are listed in a preview and applied only on your confirmation, and they can be undone (§6).
- **Status of the parts:**
  - the engine is implemented in C++: `sv::similarity::keep` (`KeepDecisions.h`, rule `keep-decisions/0.1-proto`), tested in `test_keep_decisions.cpp`;
  - the data model is proposed for migration 11 section 6, through the lead;
  - there is no interface until a design is approved.

**History.** Version 2 was the conservative strategy Review 02 asked for (item 6), building on E-104. Version 1 carried a decision over whenever a file's bytes were unchanged; version 2 carried a decision over only on audio-identical evidence.
- **Implemented:** a prototype of the rule, `prototypes/similarity/carry_over.py`, with tests (`test_carry_over.py`, generated hashes only).
- **Not implemented:** no scanner code, no schema migration.
- **Owners.** The scanner hook belongs to Stream A, the rule to Stream E (`sv_similarity`), and the schema to the lead.

## 1. The problem

Your pair decisions are stored per pair of decoded-audio hashes: "not a duplicate", "confirmed duplicate", and later the pitch relationships (`near_duplicate_decisions`, migration 11 section 2). They follow the audio, not the file path.

The audio hash is the hash of the decoder's output (`sv-pcm-f32le/1`, C1's `pcmHash`). Two things can change it while the file's bytes stay the same:
- **The decoder's output changes:** an MP3 or Vorbis decoder update rounds differently, or Core Audio changes. The decoded audio is then genuinely different, however slightly.
- **Only the hash method changes** (a future `sv-pcm-f32le/2`). The decoded frames are then the same.

A decision then stops matching any sample. It is never deleted, but it silently stops applying.

## 2. The rule (conservative)

1. **Carry a decision over automatically only with audio-identical evidence for every side that changed:** the new decode's frames must be bit-identical to the old ones. See §3.1 for how that is shown.
2. **Without that evidence, carry nothing.** The decision stays as it was, as history. It is listed for your review as "made on an earlier decoding". A decision for the new hashes is recorded only by your own action: one click per decision, or one confirmed bulk action that lists them.
3. **Changed bytes:** the audio really is different. The decision lapses and is listed for review ("source changed"), as D-27 does for acknowledgements.
4. **Ambiguity goes to review**, never decided for you:
   - one old audio decodes to several new ones ("decoder split");
   - both sides now have the same audio hash ("now audio-identical"; kind 2 then applies from the hashes, and your earlier "not a duplicate" conflicts with that).
5. **Nothing is deleted or edited.** A carried decision is a new row pointing at the old one (`carried_from`). The old row ends with `end_reason = 'carried_over'` only when no sample still has either old hash. Until then it still applies to samples not yet re-decoded, for example on an offline drive.
6. **Only your decisions are considered.** Embeddings, fingerprints, groups and pitch relationships are derived data: they are recomputed for the new hashes, and nothing about them is carried.
7. **Pure, idempotent, resumable.** The rule maps (active decisions, successions, current hashes) to (decisions to add, rows to end, review items). Running it again adds nothing. An interrupted scan or an offline drive is completed later.

## 3. Design

### 3.1 The scanner records successions and their evidence (Stream A; a proposed hook)

When a re-decode leaves `content_hash` unchanged but changes `audio_hash`, the scanner writes one row, in the same transaction as the new hash:

```sql
CREATE TABLE audio_hash_successions (
    id                  INTEGER PRIMARY KEY,
    sample_id           INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    content_hash        BLOB    NOT NULL CHECK (length(content_hash) = 16),   -- unchanged bytes
    old_audio_hash      BLOB    NOT NULL CHECK (length(old_audio_hash) = 16),
    new_audio_hash      BLOB    NOT NULL CHECK (length(new_audio_hash) = 16),
    old_hash_method     TEXT    NOT NULL,                                     -- e.g. sv-pcm-f32le/1
    new_hash_method     TEXT    NOT NULL,
    old_decode_version  TEXT,                                                -- decode/x.y (method-version register)
    new_decode_version  TEXT    NOT NULL,
    evidence            TEXT    NOT NULL CHECK (evidence IN ('frames_identical', 'frames_differ', 'not_checked')),
    recorded_at         TEXT    NOT NULL
);
CREATE INDEX idx_succession_old ON audio_hash_successions(old_audio_hash);
```

**The evidence**, computed in the same decode pass, at the cost of hashing the frames a second time:
- **`frames_identical`:** the **old** hash method recomputed over the **new** decode gives the **old** audio hash. The frames are therefore bit-identical, up to the hash's collision probability; only the hash method changed.
- **`frames_differ`:** the old method gives a different hash. The decoder's output changed.
- **`not_checked`:** the old method is not available. That should never happen; it is treated like `frames_differ`.

**Requirement for the lead and Stream A:**
- every PCM-hash method that ever shipped stays computable in the scanner;
- each sample row records the method of its `audio_hash`.

Without both, no evidence can be produced, and nothing is ever carried. That is safe, but every decision would then need review.

**What the evidence does not cover.** A real decoder change, where the frames differ, is never carried automatically, however small the difference. The review list can show supporting information: a near-duplicate fingerprint score between the old audio's cached fingerprint, if it is still in the cache, and the new decode. That information never makes the carry-over automatic.

### 3.2 The rule (Stream E; prototype `carry_over.plan`)

For each active decision `(A, B)` and each side:

| Situation | What happens |
|---|---|
| Neither side has a succession | nothing |
| Every changed side has exactly one successor with `frames_identical`; the other side is unchanged or also carried | insert the decision for the new pair, with the same decision and `decided_at`, and `carried_from` = the old row. The old row ends with `carried_over` once no sample has either old hash |
| A changed side's evidence is `frames_differ` or `not_checked` | nothing carried, nothing ended; review "made on an earlier decoding" |
| A side has several successors | nothing carried; review "decoder split" |
| Both sides now have the same audio hash | nothing carried; the old row ends with `now_audio_identical`; review |
| A side has no succession and its old hash is gone (bytes changed) | nothing carried; review "source changed" |

`current` means the audio hashes of every sample row, online or offline: Phase 1 never deletes sample rows.

### 3.3 Schema needs, for the lead

**Already in migration 11:** `carried_from`, and the `end_reason` values `carried_over` and `now_audio_identical`.

**New, with Stream A's hook:**
- `audio_hash_successions` with `evidence` and both hash methods (§3.1);
- the hash method per sample row.

**Derived review state:** `near_duplicate_decision_state` could gain `review_reason` (`earlier_decoding`, `decoder_split`, `now_audio_identical`, `source_changed`), as `warning_acknowledgement_state` has.

## 4. What you would see

- **Library Health,** after a decoder update: "N pair decisions apply unchanged (the decoded audio is identical); M were made on an earlier decoding and need your confirmation".
- **The review list** shows each decision with its two samples and, where available, how closely the new decoding matches the old one. You keep or drop each decision, one at a time or with one confirmed bulk action. Nothing is decided for you, and nothing is deleted, moved or merged.

## 5. Tests

**Prototype tests** (`test_carry_over.py`, 6 tests, generated hashes):
- only `frames_identical` is carried, and `frames_differ` or `not_checked` goes to review;
- one side unchanged;
- an old hash still in use keeps the old row active;
- split, now-identical and changed bytes go to review;
- running twice adds nothing, and the input decisions are never changed;
- an unknown evidence value is refused.

**Still to come, with the implementation:**
- the scanner's evidence on generated audio: a hash-method change with identical frames, and a decoder change;
- an offline sample re-decoded later;
- the history chain complete after several decoder changes;
- the step reads and writes no audio file and no sample row.

## 6. Version 3: the confirmed action (D-46)

**The three steps.** All are pure: no database, file or audio access in the engine.
1. **Preview** (`keep::preview`). The decisions considered are those whose audio was decoded anew on at least one side.
   - **keep:** only when every changed side is proven:
     - **Identity.** The succession's sample still has the same file bytes and now has the succession's new audio hash. No old audio hash other than the decision's two sides leads to the same new hash (the two sides converging is `now_audio_identical`).
     - **Frames.** The evidence is `frames_identical`.
     - **No split.** Each old hash leads to one new hash.
     - **Still a pair.** The two sides are still different, and there is no active decision for the new pair already.
   - **review:** everything else, with the first reason that applies, in this order:
     `identity_unverified`, `decoder_split`, `earlier_decoding`, `source_changed`, `now_audio_identical`, `conflicting_decision` (including several decisions leading to one new pair), `already_decided`.
   - The preview records a digest of everything it was computed from.
2. **Apply** (`keep::apply`), only with your confirmation and only if the inputs still match the preview's digest. Otherwise it fails with `stale_preview`, and you preview again.
   - **What it records.** For each kept decision, a new decision row on the new pair, with the same decision, suggestion, score and decision time, and `carried_from` pointing to the old row.
   - **Nothing is ended.** The old decision keeps applying to any copy not yet re-decoded, for example on an offline drive.
   - **Nothing is recorded for a review item.**
3. **Undo** (`keep::undo`). It ends exactly the rows the run recorded that are still active, with `end_reason = 'undone'`. A row you have since withdrawn or replaced is left as it is, and listed.

**Idempotent.** Previewing after applying lists nothing new, because a decision with an active row carried from it is skipped.

**Audit trail** (migration 11 section 6, proposed):
- **`decision_keep_runs`:** one row per action, with the rule version, the input digest, the preview, confirmation and undo times, and the counts. Its state moves only forward: previewed → applied → undone, or previewed → abandoned.
- **`decision_keep_items`:** every decision in the preview, with its outcome, its reason, the evidence as JSON (succession ids, content hashes, hash methods, decoders), and the new decision row once applied.
- **Never deleted or edited.** Both tables refuse deletion, and the evidence cannot be edited (triggers, tested in `test_schema_proposal.py`).

**Provenance.** C1 and C2 1.2 (E-116) give each decision the decoder of each side when you decided (`decoder_lo`, `decoder_hi`, proposed). The scanner's successions record the old and new decoder and hash method.

**Limitation.** A file decoded anew twice since your decision goes to review (`identity_unverified`). Its chain is never followed. Running the action after each update avoids this.

**What the engine never does:** delete, move, merge or rename samples or files, or touch derived data. Embeddings, fingerprints and groups are recomputed, never carried.

## 7. Open questions

**Engineering:**
1. Should successions be recorded for every audio-hash change with unchanged bytes, or only when the decode or hash version changed? Every change is safer: a nondeterministic decoder would show up.
2. Should successions be kept for good? They are history, and small.

**Owner:**
- ~~whether a bulk "keep all my earlier decisions" action is wanted~~: answered by D-46 (yes, confirmed, with preview and undo).
- **Still open:** should a pure hash-method change (`frames_identical` on every side) still wait for your confirmation, as version 3 does, or apply on its own? Version 3 waits, being the more conservative.

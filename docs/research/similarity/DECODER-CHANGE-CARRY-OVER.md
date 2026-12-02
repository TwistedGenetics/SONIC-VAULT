# Carrying your near-duplicate decisions over a decoder change (design proposal)

**Status.** A design proposal only, as the lead asked (2 December 2026), for review by the lead, Stream A and ChatGPT.
- **Not implemented:** no scanner code, no schema migration.
- **Owners.** The scanner belongs to Stream A. The carry-over step would belong to Stream E (`sv_similarity`).

## 1. The problem

Your near-duplicate decisions ("not a duplicate", "confirmed duplicate") are stored per pair of decoded-audio hashes (`near_duplicate_decisions`, migration 11). They follow the audio, not the file, so a move, a rename of the file by you, or a relink keeps them.

The audio hash is the hash of the **decoder's output** (`sv-pcm-f32le/1`, C1's `pcmHash`). When a decoder changes, the audio hash of a file whose bytes did not change can change too. That happens when:
- an updated MP3 or Vorbis decoder rounds differently;
- Core Audio changes on a macOS update;
- the PCM-hash method itself changes.

Every decision about such a file then stops matching any sample. It is kept as history, so nothing is deleted, but it **silently stops applying**: a pair you marked "not a duplicate" comes back as a suggestion.

That breaks the spirit of rule 4 (user data wins). The same audio has not changed; only its decoding did.

## 2. Goals and rules

1. **Carry a decision over** when the audio it described is the same file bytes, decoded differently.
2. **Never carry it to audio that changed.** If the file's bytes changed (`content_hash` differs), the audio really is different. The decision lapses and is shown for review, as D-27 does for acknowledgements.
3. **Never delete history, never edit a decision.** A carried-over decision is a new row that points at the one it came from. The old row ends with a reason.
4. **Never guess.** When the mapping is ambiguous, the decision is carried to every candidate and marked for review. It is not dropped.
5. **Idempotent and resumable.** Running the step twice changes nothing. An interrupted scan or an offline drive is completed later.
6. **Only user data is carried.** Embeddings, fingerprints and near-duplicate groups are derived data; they are recomputed under the new hash, and nothing about them is carried over.

## 3. Design

### 3.1 The scanner records successions (Stream A; a proposed hook)

When the scanner re-decodes a sample, its `content_hash` is unchanged, and its `audio_hash` changes, it writes one row in the same transaction as the new hash:

```sql
CREATE TABLE audio_hash_successions (
    id                  INTEGER PRIMARY KEY,
    sample_id           INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    content_hash        BLOB    NOT NULL CHECK (length(content_hash) = 16),   -- unchanged bytes
    old_audio_hash      BLOB    NOT NULL CHECK (length(old_audio_hash) = 16),
    new_audio_hash      BLOB    NOT NULL CHECK (length(new_audio_hash) = 16),
    old_decode_version  TEXT,                                                -- decode/x.y (method-version register)
    new_decode_version  TEXT    NOT NULL,
    recorded_at         TEXT    NOT NULL
);
CREATE INDEX idx_succession_old ON audio_hash_successions(old_audio_hash);
```

When the bytes changed, no succession is written. The sample simply has new audio.

### 3.2 The carry-over step (Stream E)

**Shape.** A pure function in `sv_similarity`, so it can be tested without a database: (active decisions, successions, current samples) → (new decisions, decisions to end). The single DB writer applies the result in one short transaction, with no I/O inside (SV-R26). It runs after each scan's writes.

For each active decision `(A, B)`, where A and B are audio hashes, and each side `X`:
- **`now(X)`:** the audio hashes of the samples that had `X` before and now carry a successor, found through `audio_hash_successions`.
- **`still(X)`:** whether any sample still has `X`. It may not have been re-decoded yet, or its drive may be offline.

| Case | What happens |
|---|---|
| Neither side has a successor | nothing |
| Each side has **exactly one** successor (`A'`, `B'`; one may be unchanged) | insert `(A', B')` with the same decision and score, `decided_at` kept, `carried_from` = the old row. The old row stays **active while `still(A)` or `still(B)`**, because it still applies to samples not yet re-decoded. It ends with `end_reason = 'carried_over'` once no sample has either old hash |
| A side has **several** successors (samples that shared one audio now decode differently) | insert one carried decision per combination, each marked for review (derived state `review_reason = 'decoder_split'`) |
| Both sides now have the **same** audio hash | the pair is now audio-identical (kind 2, from hashes). No near-duplicate decision is carried. The old one ends with `end_reason = 'now_audio_identical'` and appears in the review list, since your "not a duplicate" now conflicts with hash identity |
| A side's bytes changed (no succession, and no sample has the old hash any more) | the decision lapses: it stays active but matches nothing, and is listed as "source changed" for review, as acknowledgements are (D-27) |

**Idempotence.** The unique index on active pairs already prevents a second active row for a pair. A carried decision is recognised by `carried_from`, so a second run adds nothing.

### 3.3 Schema needs, for the lead

**Done in migration 11** (the lead's decision, fourth increment): `carried_from`, and the `end_reason` values `carried_over` and `now_audio_identical`. Its SQL comments mark the carry-over logic as a proposal not yet reviewed, which nothing writes until it is. These columns are cheapest now: SQLite cannot widen a `CHECK` later without rebuilding the table.

```sql
-- in near_duplicate_decisions (migration 11):
carried_from INTEGER REFERENCES near_duplicate_decisions(id),
end_reason   TEXT CHECK (end_reason IS NULL OR end_reason IN ('withdrawn', 'replaced', 'carried_over', 'now_audio_identical')),
```

`audio_hash_successions` (§3.1) belongs with Stream A's scanner hook: in the same migration as that hook, or in migration 11 if the lead prefers one place.

The carry-over can also rebuild `near_duplicate_decision_state` with a `review_reason` column (`decoder_split`, `now_audio_identical`, `source_changed`), as `warning_acknowledgement_state` does.

## 4. What you would see

- **Library Health.** After a decoder update, it would say: "N near-duplicate decisions carried over to the new decoder's output; M need your review".
- **The review list** holds the split, now-identical and source-changed cases. Nothing is decided for you.

## 5. Tests, when it is implemented

All on generated material:
- each case of §3.2, including an offline sample that is re-decoded later;
- running the step twice;
- nothing deleted or edited (the history chain is complete);
- a byte change never carried over;
- the step reads and writes no audio file, and no sample row.

## 6. Open questions

1. **Successions table.** Should the scanner record successions for every audio-hash change with unchanged bytes, or only when the decode version changed? The latter would miss a nondeterministic decoder; the former is safer.
2. **Acknowledgements.** Should "carried over" also apply to D-27 acknowledgements? They are keyed by content hash, so a decoder change does not affect them today.
3. **Old successions.** How long are successions kept? They are needed until no sample carries an old hash; afterwards they are history.

-- Stream E proposal (D-29): near-duplicate provenance and the user's pair decisions.
-- Written as a migration on top of schema 1 + migrations 0002..0007. The lead assigns the number at
-- integration (docs/registers/migration-register.md). Tested by prototypes/similarity/test_schema_proposal.py.
-- The lead has allocated it migration 11 (migration register); it stays here until the lead integrates it.
-- Nothing here changes exact or audio duplicate groups, sample rows or audio.
--
-- Four kinds, never blurred (Independent Review 01; docs/research/similarity/ARCHITECTURE.md section 3):
--   exact   same bytes (content_hash)                      -> duplicate_groups.kind = 'exact'
--   audio   same decoded audio (audio_hash)                -> duplicate_groups.kind = 'audio'
--   near    same source, transformed (fingerprint verified) -> duplicate_groups.kind = 'near'
--   musically similar (embeddings)                          -> never stored in duplicate_groups; its kind
--                                                              CHECK rejects any other value
-- Invariant: nothing here deletes, moves or merges a sample, a file or a group automatically. Groups are
-- suggestions; the triggers below only protect your decisions; no statement deletes or updates
-- sample_files. Tested by prototypes/similarity/test_schema_proposal.py.

-- 1. Provenance of automatic groups (CLAUDE.md rule 5, contract C5). For kind 'near': the method
--    version and score threshold that produced the group, and the member the others were verified
--    against (star groups: no chaining). NULL for groups made from hashes (kind 'exact' or 'audio').
ALTER TABLE duplicate_groups ADD COLUMN method_version TEXT;
ALTER TABLE duplicate_groups ADD COLUMN threshold REAL;
ALTER TABLE duplicate_groups ADD COLUMN representative_id INTEGER REFERENCES sample_files(id);

-- 2. Your decisions about suggested pairs (CLAUDE.md rule 4: user data wins). Groups are derived and
--    are recomputed when the method changes; these decisions are not, and every recomputation honours
--    them. A decision is about two pieces of audio, so it is keyed by decoded-audio hash: moving,
--    renaming or relinking a file keeps it; changed audio (a new audio_hash) no longer matches it
--    (the same idea as D-27's source fingerprint). History is kept: a decision is withdrawn or
--    replaced, never deleted or edited (as warning_acknowledgements, migration 0005).
CREATE TABLE near_duplicate_decisions (
    id              INTEGER PRIMARY KEY,
    audio_hash_lo   BLOB    NOT NULL CHECK (length(audio_hash_lo) = 16),
    audio_hash_hi   BLOB    NOT NULL CHECK (length(audio_hash_hi) = 16),
    decision        TEXT    NOT NULL CHECK (decision IN ('not_duplicate', 'confirmed_duplicate')),
    suggested_by    TEXT    NOT NULL,     -- method version of the suggestion answered, e.g. near-duplicate/1.0
    score           REAL,                 -- the score shown when you decided
    decided_at      TEXT    NOT NULL,
    ended_at        TEXT,
    end_reason      TEXT    CHECK (end_reason IS NULL OR end_reason IN ('withdrawn', 'replaced')),
    CHECK (audio_hash_lo < audio_hash_hi),
    CHECK ((ended_at IS NULL) = (end_reason IS NULL))
);
CREATE UNIQUE INDEX idx_ndd_active ON near_duplicate_decisions(audio_hash_lo, audio_hash_hi) WHERE ended_at IS NULL;
CREATE INDEX idx_ndd_hi ON near_duplicate_decisions(audio_hash_hi);

CREATE TRIGGER trg_ndd_keep_history BEFORE DELETE ON near_duplicate_decisions
BEGIN
    SELECT RAISE(ABORT, 'near-duplicate decisions are history: withdraw or replace, never delete');
END;

CREATE TRIGGER trg_ndd_immutable BEFORE UPDATE OF audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at
ON near_duplicate_decisions
BEGIN
    SELECT RAISE(ABORT, 'a near-duplicate decision is not edited: record a new one');
END;

CREATE TRIGGER trg_ndd_end_once BEFORE UPDATE OF ended_at, end_reason ON near_duplicate_decisions
WHEN OLD.ended_at IS NOT NULL
BEGIN
    SELECT RAISE(ABORT, 'a near-duplicate decision ends once');
END;

-- The decision that applies to each pair of library samples now (derived, never stored).
CREATE VIEW near_duplicate_decision_state AS
SELECT a.id AS sample_a, b.id AS sample_b, d.decision, d.suggested_by, d.score, d.decided_at
FROM near_duplicate_decisions d
JOIN sample_files a ON a.audio_hash = d.audio_hash_lo
JOIN sample_files b ON b.audio_hash = d.audio_hash_hi
WHERE d.ended_at IS NULL;

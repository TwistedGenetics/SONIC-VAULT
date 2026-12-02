-- Stream E proposal (D-29): near-duplicate provenance, the user's pair decisions, and embeddings stored per
-- distinct decoded audio (the lead's decision of 2 December 2026).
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
-- sample_files. The only tables dropped are the old per-sample embeddings table, and only while it is
-- empty (section 3), and a temporary guard. Tested by prototypes/similarity/test_schema_proposal.py.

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
--    Carry-over over a decoder change (docs/research/similarity/DECODER-CHANGE-CARRY-OVER.md): PROPOSAL,
--    NOT YET REVIEWED. Only its columns are added now, while migration 11 is unshipped, because SQLite
--    cannot widen a CHECK later without rebuilding the table (the lead's decision, 2 December 2026):
--    carried_from names the decision a carried one came from; 'carried_over' ends a decision whose audio
--    was re-decoded to new hashes; 'now_audio_identical' ends one whose two sides now decode to the same
--    audio. No code writes them until the carry-over logic is reviewed.
CREATE TABLE near_duplicate_decisions (
    id              INTEGER PRIMARY KEY,
    audio_hash_lo   BLOB    NOT NULL CHECK (length(audio_hash_lo) = 16),
    audio_hash_hi   BLOB    NOT NULL CHECK (length(audio_hash_hi) = 16),
    decision        TEXT    NOT NULL CHECK (decision IN ('not_duplicate', 'confirmed_duplicate')),
    suggested_by    TEXT    NOT NULL,     -- method version of the suggestion answered, e.g. near-duplicate/1.0
    score           REAL,                 -- the score shown when you decided
    decided_at      TEXT    NOT NULL,
    ended_at        TEXT,
    end_reason      TEXT    CHECK (end_reason IS NULL OR end_reason IN ('withdrawn', 'replaced', 'carried_over', 'now_audio_identical')),
    carried_from    INTEGER REFERENCES near_duplicate_decisions(id),   -- carry-over (proposal, not yet reviewed)
    CHECK (audio_hash_lo < audio_hash_hi),
    CHECK ((ended_at IS NULL) = (end_reason IS NULL))
);
CREATE UNIQUE INDEX idx_ndd_active ON near_duplicate_decisions(audio_hash_lo, audio_hash_hi) WHERE ended_at IS NULL;
CREATE INDEX idx_ndd_hi ON near_duplicate_decisions(audio_hash_hi);
CREATE INDEX idx_ndd_carried_from ON near_duplicate_decisions(carried_from) WHERE carried_from IS NOT NULL;

CREATE TRIGGER trg_ndd_keep_history BEFORE DELETE ON near_duplicate_decisions
BEGIN
    SELECT RAISE(ABORT, 'near-duplicate decisions are history: withdraw or replace, never delete');
END;

CREATE TRIGGER trg_ndd_immutable BEFORE UPDATE OF audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, carried_from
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
SELECT a.id AS sample_a, b.id AS sample_b, d.decision, d.suggested_by, d.score, d.decided_at, d.carried_from
FROM near_duplicate_decisions d
JOIN sample_files a ON a.audio_hash = d.audio_hash_lo
JOIN sample_files b ON b.audio_hash = d.audio_hash_hi
WHERE d.ended_at IS NULL;

-- 3. Embeddings per distinct decoded audio, not per sample (the lead's decision, 2 December 2026; contract
--    C2 embedding/1.1, whose inputHash is the PCM hash). Audio-identical files (kind 'audio': same
--    sample_files.audio_hash) share one embedding, and the vector index holds one row per distinct audio:
--    "Find Similar" results are expanded to the samples that share it when shown (the view below), so
--    copies never fill a result list. The id of an embedding row is the vector index's item id.
--    Schema 1's per-sample table has never been written by any build (no provider exists before Stream
--    D's model). The guard makes the whole migration fail, and roll back, if it ever holds a row, instead
--    of dropping data. Embeddings whose audio no longer belongs to any sample are derived data; removing
--    them is a later maintenance step, not part of this migration.
CREATE TEMP TABLE e_embeddings_guard (n INTEGER NOT NULL CHECK (n = 0));
INSERT INTO e_embeddings_guard (n) SELECT count(*) FROM embeddings;
DROP TABLE e_embeddings_guard;
DROP TABLE embeddings;
CREATE TABLE embeddings (
    id                    INTEGER PRIMARY KEY,         -- the vector index's item id
    audio_hash            BLOB    NOT NULL CHECK (length(audio_hash) = 16),   -- C1 pcmHash = sample_files.audio_hash
    model_id              INTEGER NOT NULL REFERENCES ml_models(id),
    preprocessing_version TEXT    NOT NULL CHECK (length(preprocessing_version) > 0),   -- C2 preprocessingVersion()
    segment               INTEGER NOT NULL DEFAULT -1, -- -1 = whole file (pooled); >= 0 window/bar index
    dtype                 TEXT    NOT NULL CHECK (dtype IN ('f16','f32','i8')),
    vector                BLOB    NOT NULL,
    created_at            TEXT    NOT NULL,
    UNIQUE (audio_hash, model_id, preprocessing_version, segment)
);
CREATE INDEX idx_embeddings_model ON embeddings(model_id, preprocessing_version, segment);

-- The samples an embedding stands for (results are expanded through this view; it uses
-- idx_samples_audio_hash).
CREATE VIEW embedding_samples AS
SELECT e.id AS embedding_id, s.id AS sample_id
FROM embeddings e
JOIN sample_files s ON s.audio_hash = e.audio_hash;

-- 4. An index file serves one model and one preprocessing version (C2: vectors are compared only when
--    both are equal), so its state record names the preprocessing as well as the model.
ALTER TABLE ann_indexes ADD COLUMN preprocessing_version TEXT;

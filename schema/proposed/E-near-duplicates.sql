-- Stream E proposal (D-29): near-duplicate provenance, the user's pair decisions, and embeddings stored per
-- distinct decoded audio (the lead's decision of 2 December 2026).
-- Written as a migration on top of schema 1 + migrations 0002..0008, and it REQUIRES Stream D's migration 10
-- (ml_models.state, read by the verified-model trigger below): the chain is applied in the order 9, 10, 11,
-- 12 (the lead's decision, 14 December 2026). The lead assigns the number at integration
-- (docs/registers/migration-register.md). Tested by prototypes/similarity/test_schema_proposal.py.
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
-- sample_files. The only tables dropped are the old per-sample embeddings and feature_vectors tables, each
-- only while it is empty (sections 3 and 5), and their temporary guards. Tested by prototypes/similarity/test_schema_proposal.py.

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
--    audio. No code writes them until the carry-over logic is reviewed. 'undone' ends a decision that the
--    "Keep my earlier decisions" action (section 6, D-46) recorded and you then undid. decoder_lo and
--    decoder_hi record the decoder of each side's audio when you decided (C1 1.2, E-116).
CREATE TABLE near_duplicate_decisions (
    id              INTEGER PRIMARY KEY,
    audio_hash_lo   BLOB    NOT NULL CHECK (length(audio_hash_lo) = 16),
    audio_hash_hi   BLOB    NOT NULL CHECK (length(audio_hash_hi) = 16),
    decision        TEXT    NOT NULL CHECK (decision IN ('not_duplicate', 'confirmed_duplicate')),
    suggested_by    TEXT    NOT NULL,     -- method version of the suggestion answered, e.g. near-duplicate/1.0
    score           REAL,                 -- the score shown when you decided
    decided_at      TEXT    NOT NULL,
    ended_at        TEXT,
    end_reason      TEXT    CHECK (end_reason IS NULL OR end_reason IN ('withdrawn', 'replaced', 'carried_over', 'now_audio_identical', 'undone')),
    carried_from    INTEGER REFERENCES near_duplicate_decisions(id),   -- carry-over (proposal, not yet reviewed)
    decoder_lo      TEXT,                 -- C1 1.2 PcmInfo::decoder of each side when you decided (provenance
    decoder_hi      TEXT,                 -- for D-46's identity check); NULL = not recorded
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

CREATE TRIGGER trg_ndd_immutable BEFORE UPDATE OF audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, carried_from, decoder_lo, decoder_hi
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
--    C2 embedding/1.1, whose inputHash is the PCM hash). C2 1.2 (E-116): an input is (inputHash, region),
--    as sameInput() compares it, so the region is part of the row's identity; the decoder is recorded beside
--    the vector and is not. Audio-identical files (kind 'audio': same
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
    id                    INTEGER PRIMARY KEY AUTOINCREMENT,   -- the vector index's item id; never reused for
                                                       -- other audio (E-106 c), so an index file on disk cannot
                                                       -- name the wrong vector after a row is removed
    audio_hash            BLOB    NOT NULL CHECK (length(audio_hash) = 16),   -- C1 pcmHash = sample_files.audio_hash
    model_id              INTEGER NOT NULL REFERENCES ml_models(id),
    preprocessing_version TEXT    NOT NULL CHECK (length(preprocessing_version) > 0),   -- C2 preprocessingVersion()
    segment               INTEGER NOT NULL DEFAULT -1, -- -1 = whole file (pooled); >= 0 window/bar index
    region_start          INTEGER NOT NULL DEFAULT -1, -- C2 1.2 EmbeddingRegion in source frames; -1 and 0 =
    region_frames         INTEGER NOT NULL DEFAULT 0,  -- no region (the whole source). Part of the input's identity
    decoder               TEXT    NOT NULL DEFAULT '', -- C2 1.2 Embedding::decoder (C1 PcmInfo::decoder): provenance,
                                                       -- recorded, not part of the identity ('' = no file decoder)
    dtype                 TEXT    NOT NULL CHECK (dtype IN ('f16','f32','i8')),
    vector                BLOB    NOT NULL,
    created_at            TEXT    NOT NULL,
    CHECK ((region_start = -1 AND region_frames = 0) OR (region_start >= 0 AND region_frames > 0)),
    UNIQUE (audio_hash, model_id, preprocessing_version, segment, region_start, region_frames)
);
CREATE INDEX idx_embeddings_model ON embeddings(model_id, preprocessing_version, segment);

-- Embeddings are written only for a model in state 'verified' (E-106 d; ml_models.state comes from Stream
-- D's migration 10). So 11 requires 10 and is applied after it. Applied before 10, it would create the
-- triggers, but any later ALTER TABLE ... RENAME (Stream B's migration 9 has one) re-parses every trigger
-- and fails with "no such column: state" (found by the lead with D's order test, 14 December 2026). Tested
-- in the order 10 then 11 only.
CREATE TRIGGER trg_embeddings_verified_model BEFORE INSERT ON embeddings
WHEN (SELECT state FROM ml_models WHERE id = NEW.model_id) IS NOT 'verified'
BEGIN
    SELECT RAISE(ABORT, 'embeddings are written only for a verified model (ml_models.state)');
END;
CREATE TRIGGER trg_embeddings_verified_model_update BEFORE UPDATE OF model_id ON embeddings
WHEN (SELECT state FROM ml_models WHERE id = NEW.model_id) IS NOT 'verified'
BEGIN
    SELECT RAISE(ABORT, 'embeddings are written only for a verified model (ml_models.state)');
END;

-- The samples an embedding stands for (results are expanded through this view; it uses
-- idx_samples_audio_hash), and the embedding's C2 inputHash: "<pcmHash>/<preprocessing version>", where
-- pcmHash is C1 hash text, "xxh3-128:" + lower-case hex (SQLite's hex() is upper case; E-106 b).
CREATE VIEW embedding_samples AS
SELECT e.id AS embedding_id, s.id AS sample_id,
       'xxh3-128:' || lower(hex(e.audio_hash)) || '/' || e.preprocessing_version AS input_hash,
       e.region_start, e.region_frames, e.decoder
FROM embeddings e
JOIN sample_files s ON s.audio_hash = e.audio_hash;

-- 4. An index file serves one model and one preprocessing version (C2: vectors are compared only when
--    both are equal), so its state record names the preprocessing as well as the model.
ALTER TABLE ann_indexes ADD COLUMN preprocessing_version TEXT;

-- 5. Feature vectors (the specialised similarity modes, doc 08 section 10) per distinct decoded audio too
--    (E-106), keyed (audio_hash, mode, algo_version, segment), with the same guard, id rule and view as
--    embeddings. A mode that depends on a per-sample value stays per sample instead (sample_id set):
--      per audio (computed from the decoded audio alone): spectral, transient, tonal, envelope, timbre,
--        pitch_invariant. They never read a confirmed root note, key or tempo; a later version that does
--        would move to the per-sample rule under a new algo_version.
--      per sample: rhythmic, which depends on a loop's confirmed tempo and beat grid (user data, per sample).
--    Every row records the audio it was computed from, so a per-sample row whose sample has new audio is
--    stale (the view leaves it out). Schema 1's per-sample table has never been written; the guard makes
--    the migration fail and roll back if it ever holds a row.
CREATE TEMP TABLE e_feature_vectors_guard (n INTEGER NOT NULL CHECK (n = 0));
INSERT INTO e_feature_vectors_guard (n) SELECT count(*) FROM feature_vectors;
DROP TABLE e_feature_vectors_guard;
DROP TABLE feature_vectors;
CREATE TABLE feature_vectors (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,   -- the vector index's item id; never reused
    audio_hash    BLOB    NOT NULL CHECK (length(audio_hash) = 16),   -- the decoded audio it was computed from
    sample_id     INTEGER REFERENCES sample_files(id) ON DELETE CASCADE,   -- set only for a per-sample mode
    mode          TEXT    NOT NULL CHECK (mode IN ('spectral','transient','tonal','rhythmic','envelope','timbre','pitch_invariant')),
    algo_version  TEXT    NOT NULL CHECK (length(algo_version) > 0),
    segment       INTEGER NOT NULL DEFAULT -1,         -- -1 = whole file; >= 0 window/bar index
    decoder       TEXT    NOT NULL DEFAULT '',         -- C1 1.2 PcmInfo::decoder of the input (provenance)
    vector        BLOB    NOT NULL,                    -- float16 array
    created_at    TEXT    NOT NULL,
    CHECK ((mode = 'rhythmic') = (sample_id IS NOT NULL))
);
CREATE UNIQUE INDEX idx_feature_vectors_per_audio ON feature_vectors(audio_hash, mode, algo_version, segment) WHERE sample_id IS NULL;
CREATE UNIQUE INDEX idx_feature_vectors_per_sample ON feature_vectors(sample_id, mode, algo_version, segment) WHERE sample_id IS NOT NULL;

-- The samples a feature vector stands for: every sample with that audio for a per-audio mode; the sample
-- itself for a per-sample mode, while it still has the audio the vector was computed from.
CREATE VIEW feature_vector_samples AS
SELECT f.id AS feature_vector_id, s.id AS sample_id
FROM feature_vectors f
JOIN sample_files s ON s.audio_hash = f.audio_hash
WHERE f.sample_id IS NULL
UNION ALL
SELECT f.id, s.id
FROM feature_vectors f
JOIN sample_files s ON s.id = f.sample_id AND s.audio_hash = f.audio_hash
WHERE f.sample_id IS NOT NULL;

-- 6. "Keep my earlier decisions" after a decoder update (owner decision D-46; docs/research/similarity/
--    DECODER-CHANGE-CARRY-OVER.md version 3; engine sv::similarity::previewKeepDecisions). PROPOSAL through
--    the lead for migration 11. A run is one confirmed action: it is previewed (every decision with its
--    outcome and evidence), then applied only on your confirmation, and can be undone. A decision is kept
--    only where the correspondence is proven (frames_identical: the old hash method over the new decode
--    gives the old audio hash, for every changed side, with the file bytes unchanged); every other case is
--    listed for manual review and nothing is recorded for it. The runs and items are the audit trail: never
--    deleted, the evidence never edited, and a run moves only forward (previewed -> applied -> undone, or
--    previewed -> abandoned). Applying records new near_duplicate_decisions rows (carried_from = the old
--    one) and ends nothing; undoing ends exactly those rows with end_reason 'undone'. Nothing here touches
--    sample_files, files or groups.
CREATE TABLE decision_keep_runs (
    id            INTEGER PRIMARY KEY,
    rule_version  TEXT    NOT NULL,                                   -- e.g. keep-decisions/0.1-proto
    input_digest  BLOB    NOT NULL CHECK (length(input_digest) = 16),  -- what the preview was computed from;
                                                                      -- applying refuses a stale preview
    previewed_at  TEXT    NOT NULL,
    state         TEXT    NOT NULL DEFAULT 'previewed' CHECK (state IN ('previewed', 'applied', 'undone', 'abandoned')),
    confirmed_at  TEXT,
    undone_at     TEXT,
    kept          INTEGER NOT NULL CHECK (kept >= 0),
    to_review     INTEGER NOT NULL CHECK (to_review >= 0),
    CHECK ((state IN ('applied', 'undone')) = (confirmed_at IS NOT NULL)),
    CHECK ((state = 'undone') = (undone_at IS NOT NULL))
);
CREATE TABLE decision_keep_items (
    run_id          INTEGER NOT NULL REFERENCES decision_keep_runs(id),
    decision_id     INTEGER NOT NULL REFERENCES near_duplicate_decisions(id),
    outcome         TEXT    NOT NULL CHECK (outcome IN ('keep', 'review')),
    reason          TEXT    NOT NULL CHECK (reason IN ('frames_identical', 'earlier_decoding', 'decoder_split',
                        'now_audio_identical', 'source_changed', 'identity_unverified', 'already_decided', 'conflicting_decision')),
    new_hash_lo     BLOB    CHECK (new_hash_lo IS NULL OR length(new_hash_lo) = 16),
    new_hash_hi     BLOB    CHECK (new_hash_hi IS NULL OR length(new_hash_hi) = 16),
    evidence        TEXT    NOT NULL,     -- JSON: succession ids, content hashes, hash methods, decoders
    new_decision_id INTEGER REFERENCES near_duplicate_decisions(id),   -- set once, when the run is applied
    PRIMARY KEY (run_id, decision_id),
    CHECK ((outcome = 'keep') = (reason = 'frames_identical')),
    CHECK ((outcome = 'keep') = (new_hash_lo IS NOT NULL AND new_hash_hi IS NOT NULL)),
    CHECK (outcome = 'keep' OR new_decision_id IS NULL)
);
CREATE INDEX idx_dki_new_decision ON decision_keep_items(new_decision_id) WHERE new_decision_id IS NOT NULL;

CREATE TRIGGER trg_dkr_keep_history BEFORE DELETE ON decision_keep_runs
BEGIN
    SELECT RAISE(ABORT, 'keep-decision runs are an audit trail: never deleted');
END;
CREATE TRIGGER trg_dki_keep_history BEFORE DELETE ON decision_keep_items
BEGIN
    SELECT RAISE(ABORT, 'keep-decision items are an audit trail: never deleted');
END;
CREATE TRIGGER trg_dkr_immutable BEFORE UPDATE OF rule_version, input_digest, previewed_at, kept, to_review ON decision_keep_runs
BEGIN
    SELECT RAISE(ABORT, 'a keep-decision run is not edited');
END;
CREATE TRIGGER trg_dkr_forward BEFORE UPDATE OF state ON decision_keep_runs
WHEN NOT ((OLD.state = 'previewed' AND NEW.state IN ('applied', 'abandoned')) OR (OLD.state = 'applied' AND NEW.state = 'undone'))
BEGIN
    SELECT RAISE(ABORT, 'a keep-decision run moves only forward: previewed -> applied -> undone, or previewed -> abandoned');
END;
CREATE TRIGGER trg_dki_immutable BEFORE UPDATE OF run_id, decision_id, outcome, reason, new_hash_lo, new_hash_hi, evidence ON decision_keep_items
BEGIN
    SELECT RAISE(ABORT, 'a keep-decision item is not edited');
END;
CREATE TRIGGER trg_dki_link_once BEFORE UPDATE OF new_decision_id ON decision_keep_items
WHEN OLD.new_decision_id IS NOT NULL
BEGIN
    SELECT RAISE(ABORT, 'a kept decision is linked once');
END;

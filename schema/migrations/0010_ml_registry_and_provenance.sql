-- PROPOSED by Stream D (phase-4/ai-dsp). NOT a migration yet: the lead has allocated it migration number 10
-- (after Stream A's 0008 for SV-R44 and Stream B's 0009) and will merge the analysis_stages rebuild below with
-- other streams' stage needs. It touches only ml_models, two new ml_* tables and analysis_stages. With Stream B's
-- proposal (B-organisation.sql at 1450e9b, migration 9) and Stream E's (E-near-duplicates.sql at 567fd3f, migration 11)
-- in the assigned order 9, 10, 11 the result passes integrity_check and foreign_key_check
-- (prototypes/ai-dsp/test_schema_proposal.py, TestWithOtherProposals).
-- Dependency (the lead's decision of 14 December 2026): migration 11 depends on this one. Its trigger
-- trg_embeddings_verified_model reads ml_models.state, added below, so 11 cannot be applied before 10 when a table
-- rename in between (B's collection_nodes rebuild in 9) makes SQLite re-parse that trigger: the order 11, 9, 10 fails
-- with "no such column: state" (tested); the other orders apply. The chain is applied in its numbered order. Written to apply on top of
-- schema 1 plus migrations 0002-0007, the way sv_db applies migrations (foreign keys off, one
-- transaction, then a foreign key check). Tested by prototypes/ai-dsp/test_schema_proposal.py.
-- Design: docs/research/ai-dsp/ARCHITECTURE.md sections 4, 5, 8 and 9.
--
-- Nothing here touches user values: no UPDATE of sample_attributes, sample_labels, assertions or
-- user tables, and the user-protection triggers are unchanged.
--
-- embeddings: NOT touched here (the lead's decision, 14 December 2026). C2 1.2 identity columns live in
-- migration 11's embeddings table, stream E: region_start, region_frames (part of the row's identity, as
-- sameInput() compares it), decoder (provenance, not identity), with their CHECK. Migration 11 is the single
-- definition of that table; the provider's tests use the C2 contract and mock storage, not schema-10 columns.

-- 1. Model registry state (D-17: user-installed, checksummed, no automatic download).
--    ml_models.licence (schema 1) stays as the weights licence summary; code and weights licences are
--    now recorded separately. personal_only marks a model the owner approved for personal use only
--    (ADR-0007), for example a non-commercial one; the model manager shows it.
ALTER TABLE ml_models ADD COLUMN state TEXT NOT NULL DEFAULT 'installed'
    CHECK (state IN ('installed', 'verified', 'failed_checksum', 'refused_licence', 'removed'));
ALTER TABLE ml_models ADD COLUMN origin TEXT NOT NULL DEFAULT 'user_file'
    CHECK (origin IN ('user_file', 'user_download', 'trained_locally'));
ALTER TABLE ml_models ADD COLUMN code_licence TEXT;
ALTER TABLE ml_models ADD COLUMN weights_licence TEXT;
ALTER TABLE ml_models ADD COLUMN personal_only INTEGER NOT NULL DEFAULT 0 CHECK (personal_only IN (0, 1));
-- declared_preprocessing is the preprocessing version the model's manifest declares (manifest field
-- preprocessing_version). It is NOT the authority for any stored vector: the version actually used is
-- recorded per row (embeddings.preprocessing_version and ann_indexes.preprocessing_version, migration 11),
-- because under the proposed rule (ARCHITECTURE.md section 6) it also names the execution provider and
-- precision, which can differ between runs of one installed model. C2 1.1 builds every inputHash as
-- '<pcmHash>/<that per-row version>' (pcmHash = C1 hash text of the canonical PCM, never the file's bytes).
ALTER TABLE ml_models ADD COLUMN declared_preprocessing TEXT;
ALTER TABLE ml_models ADD COLUMN manifest_json TEXT CHECK (manifest_json IS NULL OR json_valid(manifest_json));
ALTER TABLE ml_models ADD COLUMN verified_at TEXT;                    -- last full SHA-256 verification

-- 2. Calibrators (ARCHITECTURE.md section 5). A confidence is written as a probability only when an
--    active calibrator exists for its producer; otherwise assertions.confidence stays NULL and the
--    evidence says "calibrated": false.
CREATE TABLE ml_calibrations (
    id           INTEGER PRIMARY KEY,
    target       TEXT    NOT NULL,                 -- producer calibrated, e.g. 'head/category/2027.01'
    method       TEXT    NOT NULL CHECK (method IN ('temperature', 'platt', 'isotonic', 'dirichlet')),
    version      TEXT    NOT NULL,                 -- 'calibration/<target>/<version>'
    params_json  TEXT    NOT NULL CHECK (json_valid(params_json)),
    fitted_on    TEXT    NOT NULL,                 -- split description and hash; never file paths or names
    n_items      INTEGER,
    ece_before   REAL CHECK (ece_before IS NULL OR (ece_before >= 0 AND ece_before <= 1)),
    ece_after    REAL CHECK (ece_after IS NULL OR (ece_after >= 0 AND ece_after <= 1)),
    model_id     INTEGER REFERENCES ml_models(id),
    active       INTEGER NOT NULL DEFAULT 0 CHECK (active IN (0, 1)),
    created_at   TEXT    NOT NULL,
    UNIQUE (target, version)
);
CREATE UNIQUE INDEX idx_calibration_active ON ml_calibrations(target) WHERE active = 1;

-- 3. Personal-head training runs (D-15). Each run that completes produces a new ml_models row
--    (role 'personal_head', parent_id = the version it replaces); label_feedback.used_in_model
--    (schema 1) records which feedback each version used. Only user-confirmed and user-overridden
--    feedback is eligible.
CREATE TABLE ml_training_runs (
    id               INTEGER PRIMARY KEY,
    model_id         INTEGER REFERENCES ml_models(id) ON DELETE SET NULL,   -- produced version (NULL until done or if failed)
    parent_model_id  INTEGER REFERENCES ml_models(id) ON DELETE SET NULL,   -- replaced version
    state            TEXT    NOT NULL CHECK (state IN ('running', 'completed', 'failed', 'cancelled', 'declined')),
    feedback_max_id  INTEGER,                                               -- label_feedback ids up to this were eligible
    n_examples       INTEGER,
    metrics_json     TEXT CHECK (metrics_json IS NULL OR json_valid(metrics_json)),   -- held-out per-class metrics
    detail           TEXT,
    started_at       TEXT    NOT NULL,
    finished_at      TEXT
);
CREATE INDEX idx_training_runs_started ON ml_training_runs(started_at);

-- 4. Analysis stages for the new methods (SV-R22 stage table). SQLite cannot widen a CHECK in place,
--    so the table is rebuilt with the same columns, rows and index. Other streams may need more
--    stage names: the lead should merge them into one rebuild.
CREATE TABLE analysis_stages_new (
    sample_id   INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    stage       TEXT    NOT NULL CHECK (stage IN ('decode', 'filename', 'folder', 'content_type', 'pitch',
                                                  'clipping', 'dc', 'loudness', 'peaks', 'ai',
                                                  'key', 'tempo', 'root_note', 'octave_check', 'polyphony',
                                                  'embedding', 'classify')),
    version     TEXT    NOT NULL,
    state       TEXT    NOT NULL CHECK (state IN ('complete', 'failed', 'unavailable')),
    detail      TEXT,
    updated_at  TEXT    NOT NULL,
    PRIMARY KEY (sample_id, stage)
) WITHOUT ROWID;
INSERT INTO analysis_stages_new (sample_id, stage, version, state, detail, updated_at)
    SELECT sample_id, stage, version, state, detail, updated_at FROM analysis_stages;
DROP TABLE analysis_stages;
ALTER TABLE analysis_stages_new RENAME TO analysis_stages;
CREATE INDEX idx_stages_stage_version ON analysis_stages(stage, version);

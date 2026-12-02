-- 0004: per-stage analysis versions (SV-R22), and the measurements added for the round 4
-- engineering answers (clipping Q1, DC offset Q2).
--
-- Each derived result records the algorithm version that produced it, so an older result is shown
-- as outdated (and queued while a scan runs) instead of current, and a change to one algorithm
-- invalidates only the results it produces. Original audio, user metadata, locked values,
-- collections and recipes are not touched.

CREATE TABLE analysis_stages (
    sample_id   INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    stage       TEXT    NOT NULL CHECK (stage IN ('decode', 'filename', 'folder', 'content_type', 'pitch',
                                                  'clipping', 'dc', 'loudness', 'peaks', 'ai')),
    version     TEXT    NOT NULL,
    state       TEXT    NOT NULL CHECK (state IN ('complete', 'failed', 'unavailable')),
    detail      TEXT,
    updated_at  TEXT    NOT NULL,
    PRIMARY KEY (sample_id, stage)
) WITHOUT ROWID;
CREATE INDEX idx_stages_stage_version ON analysis_stages(stage, version);

-- Backfill from what each file was actually measured with. Releases before this migration ran one
-- decode pass: features/1.0.0 (85407a4, the first test build) or features/1.1.0 (d57332e).
-- Pitch and loudness algorithms did not change between them. Name, folder and content-type stages
-- are not backfilled: every file is reclassified once, without decoding, by the next scan.
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT sample_id, 'decode', CASE algo_version WHEN 'features/1.0.0' THEN 'decode/1.0' ELSE 'decode/1.1' END, 'complete', analysed_at
    FROM sample_features;
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT sample_id, 'pitch', 'pitch/1.0', CASE WHEN pitch_gate IN ('too_short', 'silent') THEN 'unavailable' ELSE 'complete' END, analysed_at
    FROM sample_features;
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT sample_id, 'loudness', 'loudness/1.0', CASE WHEN loudness_lufs IS NULL THEN 'unavailable' ELSE 'complete' END, analysed_at
    FROM sample_features;
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT sample_id, 'clipping', CASE algo_version WHEN 'features/1.0.0' THEN 'clipping/1.0' ELSE 'clipping/1.1' END, 'complete', analysed_at
    FROM sample_features;
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT sample_id, 'dc', 'dc/1.0', 'complete', analysed_at FROM sample_features;
INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at)
    SELECT id, 'peaks', 'peaks/' || peaks_version, 'complete', COALESCE(last_analysed_at, last_seen_at)
    FROM sample_files WHERE peaks_version IS NOT NULL AND status = 'analysed';
-- Failures: 'decode_open' was only written by the first test build.
INSERT INTO analysis_stages (sample_id, stage, version, state, detail, updated_at)
    SELECT id, 'decode', CASE WHEN error_code = 'decode_open' THEN 'decode/1.0' ELSE 'decode/1.1' END, 'failed',
           COALESCE(error_code, '') || CASE WHEN error_detail IS NULL THEN '' ELSE ': ' || error_detail END, COALESCE(last_probed_at, last_seen_at)
    FROM sample_files WHERE status IN ('corrupt', 'unsupported')
    ON CONFLICT (sample_id, stage) DO NOTHING;

-- Round 4, Q1 and Q2: clipping density, share and plateau length; DC uncertainty and method.
-- Per-channel values are in sample_features.extra_json ("channels").
ALTER TABLE sample_features ADD COLUMN clip_event_density REAL;    -- flat tops per second
ALTER TABLE sample_features ADD COLUMN clip_affected_pct REAL;     -- % of samples inside flat tops
ALTER TABLE sample_features ADD COLUMN clip_longest_ms REAL;       -- longest same-polarity plateau
ALTER TABLE sample_features ADD COLUMN dc_uncertainty REAL;        -- +/- on dc_offset (now signed)
ALTER TABLE sample_features ADD COLUMN dc_method TEXT CHECK (dc_method IS NULL OR dc_method IN ('quiet_passages', 'whole_file'));

-- Round 4, Q3: long recordings are not music by default; music types are track and dj_mix.
-- (Content types are recomputed by the reclassification the stage table triggers.)

-- SV-R21: "amen" and "think" name particular breaks. They still classify files as breakbeats, but a
-- search for "amen" means Amen breaks, not every breakbeat ('=' marks a named instance).
UPDATE taxonomy SET synonyms = '["break","brk","=amen","=think"]' WHERE slug = 'loop.break' AND builtin = 1;

-- 0005 (round 5): explicit "no category" (SV-R24) and acknowledged audio-quality warnings (SV-R29).
--
-- SV-R24: a field can be automatic, set by you, or cleared by you, and the three have distinct
-- provenance. Root note, tempo and key already store "cleared by you" as a user row with value_state
-- 'not_applicable'. The category gets the same: a 'category' attribute row exists only as "no
-- category, set by you"; while it exists, automation adds no category labels and chooses no primary
-- category. Without the row, the automatic category applies. Nothing else changes: existing labels,
-- user values, ratings, tags, notes, collections and recipes are kept.
INSERT OR IGNORE INTO attribute_defs (key, value_type, description) VALUES
 ('category', 'text', 'Present only as "no category, set by you" (value_state not_applicable); absent = the automatic category applies (SV-R24)');

-- SV-R29 and D-27 (round 6): a warning you have listened to and accepted. The measurements are
-- never changed. Each acknowledgement records your verdict, the method version that produced the
-- warning, the finding it acknowledged and a fingerprint of the source file. History is kept:
-- withdrawing or replacing one sets ended_at and end_reason; no row is deleted (except with the
-- sample, when you remove a library). One acknowledgement per sample and warning is active.
CREATE TABLE warning_acknowledgements (
    id                 INTEGER PRIMARY KEY,
    sample_id          INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    warning            TEXT    NOT NULL CHECK (warning IN ('clipping', 'float_over', 'dc_offset', 'truncated')),
    verdict            TEXT    NOT NULL CHECK (verdict IN ('acceptable', 'intentional')),
    measured_with      TEXT    NOT NULL,     -- method version of the finding, e.g. clipping/2.0
    finding            TEXT    NOT NULL,     -- the finding acknowledged, e.g. suspected_hard_clipping
    source_fingerprint TEXT    NOT NULL,     -- content hash of the file, or size and modification time
    acknowledged_at    TEXT    NOT NULL,
    ended_at           TEXT,
    end_reason         TEXT    CHECK (end_reason IS NULL OR end_reason IN ('withdrawn', 'replaced'))
);
CREATE UNIQUE INDEX idx_ack_active ON warning_acknowledgements(sample_id, warning) WHERE ended_at IS NULL;
CREATE INDEX idx_ack_sample ON warning_acknowledgements(sample_id);

-- The state of each active acknowledgement, derived (never stored): it needs your review when the
-- file has changed, or when the current finding differs from the one you acknowledged (for example
-- a new method version classifies the file differently). A new method version that reaches the same
-- finding leaves it current; measured_with still shows the version you acknowledged.
CREATE VIEW warning_acknowledgement_state AS
SELECT w.id, w.sample_id, w.warning, w.verdict, w.measured_with, w.finding, w.acknowledged_at,
       CASE
         WHEN w.source_fingerprint <> COALESCE(hex(s.content_hash), 'size:' || s.size_bytes || ';mtime:' || s.mtime_ns) THEN 'source_changed'
         WHEN w.finding <> CASE WHEN w.warning IN ('clipping', 'float_over') THEN COALESCE(f.clip_status, 'not_measured') ELSE 'present' END THEN 'finding_changed'
       END AS review_reason
FROM warning_acknowledgements w
JOIN sample_files s ON s.id = w.sample_id
LEFT JOIN sample_features f ON f.sample_id = w.sample_id
WHERE w.ended_at IS NULL;

-- SV-R25 (round 6): every scan has a reason, a lifecycle and an outcome, kept in the database. A scan
-- still marked running when the app starts was interrupted (the app quit or stopped during it).
ALTER TABLE scan_jobs ADD COLUMN reason TEXT;
ALTER TABLE scan_jobs ADD COLUMN ended_by TEXT CHECK (ended_by IS NULL OR ended_by IN ('completed', 'cancelled', 'failed', 'offline', 'interrupted'));

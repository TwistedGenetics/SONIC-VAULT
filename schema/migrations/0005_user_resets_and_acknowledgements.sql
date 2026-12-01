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

-- SV-R29: a warning you have listened to and accepted. The measurements are never changed; the
-- acknowledgement records your verdict and the method that produced the warning. Removing it shows
-- the warning again.
CREATE TABLE warning_acknowledgements (
    sample_id       INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    warning         TEXT    NOT NULL CHECK (warning IN ('clipping', 'float_over', 'dc_offset', 'truncated')),
    verdict         TEXT    NOT NULL CHECK (verdict IN ('acceptable', 'intentional')),
    measured_with   TEXT,
    acknowledged_at TEXT    NOT NULL,
    PRIMARY KEY (sample_id, warning)
) WITHOUT ROWID;

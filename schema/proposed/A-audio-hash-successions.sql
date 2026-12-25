-- Stream A proposal (15 December 2026), for D-46 ("Keep my earlier decisions"): the scanner records audio-hash
-- successions. docs/research/similarity/DECODER-CHANGE-CARRY-OVER.md sections 3.1 and 3.3 (Stream E) give the design;
-- the lead assigns the migration number (schema/proposed/README.md). Applies on top of schema 13.
--
-- 1. Each sample row records how its audio_hash was made: the PCM-hash method (C1, PcmAccess.h: sv-pcm-f32le/1 is the
--    only method that ever shipped, so every existing hash is marked with it) and the decoder whose output it hashes
--    (C1 PcmInfo::decoder; not known for hashes made before this migration: NULL).
-- 2. audio_hash_successions: one row each time a scan decodes a file again with its bytes unchanged (same content_hash)
--    and gets a different audio_hash, written in the scanner's transaction with the new hash. evidence:
--    - frames_identical: the old row's hash method, computed over the new decode, gives the old audio_hash, so the
--      decoded frames are bit-identical (only the hash method changed);
--    - frames_differ: the decoded frames changed (the same method gives a new hash, or the old method does);
--    - not_checked: the old method is not computable by this build (never expected: every shipped method stays
--      computable). Treated as frames_differ by the rule.
--    The rows are history: never updated. They go only with their sample row (ON DELETE CASCADE), as the sample's
--    other records do when a library is removed. Nothing here changes a decision: Stream E's rule reads them.
ALTER TABLE sample_files ADD COLUMN audio_hash_method TEXT;
ALTER TABLE sample_files ADD COLUMN audio_hash_decoder TEXT;
UPDATE sample_files SET audio_hash_method = 'sv-pcm-f32le/1' WHERE audio_hash IS NOT NULL;

CREATE TABLE audio_hash_successions (
    id                  INTEGER PRIMARY KEY,
    sample_id           INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    content_hash        BLOB    NOT NULL CHECK (length(content_hash) = 16),     -- the unchanged bytes
    old_audio_hash      BLOB    NOT NULL CHECK (length(old_audio_hash) = 16),
    new_audio_hash      BLOB    NOT NULL CHECK (length(new_audio_hash) = 16),
    old_hash_method     TEXT,                                                  -- NULL: not recorded
    new_hash_method     TEXT    NOT NULL,
    old_decoder         TEXT,                                                  -- NULL: not recorded
    new_decoder         TEXT    NOT NULL,
    old_decode_version  TEXT,                                                  -- decode/x.y of the old decode, when known
    new_decode_version  TEXT    NOT NULL,
    evidence            TEXT    NOT NULL CHECK (evidence IN ('frames_identical', 'frames_differ', 'not_checked')),
    recorded_at         TEXT    NOT NULL,
    CHECK (old_audio_hash <> new_audio_hash)
);
CREATE INDEX idx_succession_old ON audio_hash_successions(old_audio_hash);
CREATE INDEX idx_succession_sample ON audio_hash_successions(sample_id);

CREATE TRIGGER trg_succession_immutable BEFORE UPDATE ON audio_hash_successions
BEGIN
    SELECT RAISE(ABORT, 'audio-hash successions are history: never updated');
END;

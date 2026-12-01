-- 0006 (final Phase 1 corrective cycle): pitch class kept apart from the root note (SV-R34) and the
-- kind of storage a volume is on (SV-R38).
--
-- SV-R34: a note in a filename without an octave ("AKOV_Bass_F# (6)") is evidence of a pitch class,
-- not of an absolute root note. The pitch class is its own attribute; the root note (a MIDI number)
-- is set only from sampler metadata, a measured pitch, an octave written in the name, or you.
-- Existing root notes are kept until the metadata pass that follows this upgrade re-resolves the
-- automatic ones from their evidence; values you set are never touched.
INSERT OR IGNORE INTO attribute_defs (key, value_type, description) VALUES
 ('pitch_class', 'int', 'Pitch class 0-11 (0 = C) from every pitch evidence, kept apart from the octave (SV-R34)');

-- SV-R38: internal, external, network or unknown, from the operating system's description of the
-- device (never assumed). Rows from earlier versions are 'unknown' until the volume is next seen
-- mounted; unknown is never reported as internal. storage_evidence records what the system said.
ALTER TABLE volumes ADD COLUMN storage_kind TEXT NOT NULL DEFAULT 'unknown'
    CHECK (storage_kind IN ('internal', 'external', 'network', 'unknown'));
ALTER TABLE volumes ADD COLUMN storage_evidence TEXT;

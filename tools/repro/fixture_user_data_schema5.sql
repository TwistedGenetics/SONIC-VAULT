-- User data that only schema 5 (build c7b7b5f7, the owner's Phase 1 acceptance build) can hold,
-- added after that build has migrated and scanned the fixture (make_schema_fixtures.sh), written
-- exactly as c7b7b5f7's own code writes it (modules/sv_library/src/Edits.cpp at c7b7b5f7):
--  - sample 3: category cleared by you ("no category, set by you", SV-R24);
--  - sample 2: root note cleared by you (value_state 'not_applicable');
--  - sample 1: a clipping acknowledgement replaced by a second one (D-27 history: one ended row and
--    one active row);
--  - sample 12: content type set by you (a track you marked as a loop).
DELETE FROM sample_labels WHERE sample_id = 3 AND state = 'active' AND taxon_id IN (SELECT id FROM taxonomy WHERE kind = 'category');
INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)
  VALUES (3, 'category', NULL, NULL, 'not_applicable', 'user_override', 1.0, 0, 0, '2026-12-01T12:00:00Z')
  ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_state = 'not_applicable', source = 'user_override', updated_at = excluded.updated_at;
INSERT INTO label_feedback (sample_id, subject, taxon_id, new_value, action, created_at) VALUES (3, 'label', NULL, 'none', 'override', '2026-12-01T12:00:00Z');
INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)
  VALUES (2, 'root_note', NULL, NULL, 'not_applicable', 'user_override', 1.0, 0, 0, '2026-12-01T12:00:01Z')
  ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = NULL, value_state = 'not_applicable', source = 'user_override', updated_at = excluded.updated_at;
INSERT INTO warning_acknowledgements (sample_id, warning, verdict, measured_with, finding, source_fingerprint, acknowledged_at)
  SELECT s.id, 'clipping', 'acceptable', 'clipping/2.0', COALESCE(f.clip_status, 'not_measured'),
         COALESCE(hex(s.content_hash), 'size:' || s.size_bytes || ';mtime:' || s.mtime_ns), '2026-12-01T12:00:02Z'
  FROM sample_files s LEFT JOIN sample_features f ON f.sample_id = s.id WHERE s.id = 1;
UPDATE warning_acknowledgements SET ended_at = '2026-12-01T12:00:03Z', end_reason = 'replaced' WHERE sample_id = 1 AND warning = 'clipping' AND ended_at IS NULL;
INSERT INTO warning_acknowledgements (sample_id, warning, verdict, measured_with, finding, source_fingerprint, acknowledged_at)
  SELECT s.id, 'clipping', 'intentional', 'clipping/2.0', COALESCE(f.clip_status, 'not_measured'),
         COALESCE(hex(s.content_hash), 'size:' || s.size_bytes || ';mtime:' || s.mtime_ns), '2026-12-01T12:00:03Z'
  FROM sample_files s LEFT JOIN sample_features f ON f.sample_id = s.id WHERE s.id = 1;
UPDATE sample_files SET content_type_user = 'loop' WHERE id = 12;

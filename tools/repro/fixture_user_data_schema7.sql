-- State added to the schema 7 fixture after the schema 7 code has migrated and scanned it
-- (make_schema_fixtures.sh, 6th argument). Schema 7 adds no new kind of data you can edit (its
-- folder-walk record, scan_jobs.discovery_json, is written by the scan itself), so this file adds the
-- state SV-R44 is about: a file found through a Finder alias to a folder and recorded under the
-- alias's name ("Breaks alias/Apache.wav"), analysed (schema 7 builds read it through the resolved
-- path while scanning), carrying user data: a rating, notes, a tag of yours, a locked tempo and a
-- type set by you. Schema 7 builds could not open it afterwards (KI-67); schema 8 must keep the row,
-- its id and all of that data, and open it by the alias's target.
-- A constructed state (Finder aliases cannot be made on Linux, where the fixtures are generated), not
-- data from the owner's library. Sample id 13; every count the generic upgrade test checks for the
-- earlier fixtures (favourites, collection items, the locked root note, rejected labels) is unchanged.
INSERT INTO folders (library_id, parent_id, name, rel_path, depth)
    SELECT 1, id, 'Breaks alias', 'Breaks alias', 1 FROM folders WHERE library_id = 1 AND rel_path = '';

INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns,
                          content_hash, audio_hash, container, codec, sample_rate, bit_depth, is_float, channels, frames,
                          duration_ms, status, scan_stage, first_seen_at, last_seen_at, last_probed_at, last_analysed_at,
                          peaks_version, content_type, content_type_confidence, content_type_reason, content_type_user)
    SELECT 13, '13131313-1313-4313-8313-131313131313', library_id,
           (SELECT id FROM folders WHERE library_id = 1 AND rel_path = 'Breaks alias'),
           'Breaks alias/Apache.wav', 'Apache.wav', extension, size_bytes, mtime_ns,
           X'5345564152343400000000000000000D', X'5345564152343400000000000000001D', container, codec, sample_rate,
           bit_depth, is_float, channels, frames, duration_ms, status, scan_stage, first_seen_at, last_seen_at,
           last_probed_at, last_analysed_at, peaks_version, content_type, content_type_confidence, content_type_reason, 'break'
      FROM sample_files WHERE id = 2;

INSERT INTO sample_features (sample_id, algo_version, analysed_at, peak_dbfs, true_peak_dbtp, rms_dbfs, loudness_lufs,
                             loudness_max_momentary, loudness_range_lu, crest_factor_db, dc_offset, clipped_samples,
                             lead_silence_ms, tail_silence_ms, f0_hz, f0_confidence, pitch_stability_cents, detected_midi,
                             pitch_gate, extra_json, clip_status, full_scale_samples, max_full_scale_run, hard_clip_events,
                             clip_event_density, clip_affected_pct, clip_longest_ms, dc_uncertainty, dc_method)
    SELECT 13, algo_version, analysed_at, peak_dbfs, true_peak_dbtp, rms_dbfs, loudness_lufs, loudness_max_momentary,
           loudness_range_lu, crest_factor_db, dc_offset, clipped_samples, lead_silence_ms, tail_silence_ms, f0_hz,
           f0_confidence, pitch_stability_cents, detected_midi, pitch_gate, extra_json, clip_status, full_scale_samples,
           max_full_scale_run, hard_clip_events, clip_event_density, clip_affected_pct, clip_longest_ms, dc_uncertainty, dc_method
      FROM sample_features WHERE sample_id = 2;

INSERT INTO analysis_stages (sample_id, stage, version, state, detail, updated_at)
    SELECT 13, stage, version, state, detail, updated_at FROM analysis_stages WHERE sample_id = 2;

-- Your data on it.
INSERT INTO sample_user (sample_id, rating, favourite, notes, updated_at) VALUES (13, 5, 0, 'found through an alias', '2026-12-01T21:00:00Z');
INSERT INTO tags (name) SELECT 'aliased' WHERE NOT EXISTS (SELECT 1 FROM tags WHERE name = 'aliased');
INSERT INTO sample_tags (sample_id, tag_id, source) SELECT 13, id, 'user' FROM tags WHERE name = 'aliased';
INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, confidence, locked, has_conflict, updated_at)
    VALUES (13, 'bpm', 136, 'known', 'user_override', 1.0, 1, 0, '2026-12-01T21:00:00Z');
INSERT INTO sample_fts (rowid, name, folders, pack, labels, tags, notes)
    VALUES (13, 'Apache apache', 'Breaks alias breaks alias', '', '', 'aliased', 'found through an alias');

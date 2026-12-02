-- User data added to the first test build's fixture (library-85407a4.sqlite, schema 2) before it is
-- migrated and scanned by an older build (tools/repro/make_schema_fixtures.sh), so that every
-- released schema's fixture carries the kinds of user data an upgrade must keep (round 6, SV-R22):
-- favourites, tags, virtual collections with original and virtual items, a recipe and a virtual
-- sample. Valid for schemas 2 to 4. The existing fixture already has a locked root note of the
-- user's own, a rating and a note, a rejected label and a confirmed category.
INSERT INTO sample_user (sample_id, rating, favourite, notes, updated_at) VALUES (1, 4, 1, 'main reese', '2026-11-20T10:00:00Z')
  ON CONFLICT (sample_id) DO UPDATE SET favourite = 1, rating = 4, notes = 'main reese';
INSERT INTO sample_user (sample_id, rating, favourite, updated_at) VALUES (2, 3, 1, '2026-11-20T10:00:00Z')
  ON CONFLICT (sample_id) DO UPDATE SET favourite = 1, rating = 3;
INSERT INTO tags (name) VALUES ('dark'), ('rollers');
INSERT INTO sample_tags (sample_id, tag_id, source) SELECT 1, id, 'user' FROM tags WHERE name IN ('dark', 'rollers');
INSERT INTO collection_nodes (uuid, parent_id, kind, name, sort_key, created_at, updated_at)
  VALUES ('11111111-1111-4111-8111-111111111111', NULL, 'folder', 'Jungle project', 'a0', '2026-11-20T10:00:00Z', '2026-11-20T10:00:00Z');
INSERT INTO collection_nodes (uuid, parent_id, kind, name, sort_key, tempo_bpm, key_text, created_at, updated_at)
  SELECT '22222222-2222-4222-8222-222222222222', id, 'song_project', 'Rollers 174', 'a0', 174, 'F minor', '2026-11-20T10:00:00Z', '2026-11-20T10:00:00Z'
  FROM collection_nodes WHERE uuid = '11111111-1111-4111-8111-111111111111';
INSERT INTO recipes (hash, schema_version, render_version, json, created_at)
  VALUES (zeroblob(32), '1.0.0', 'render/1.0', '{"source":1,"pitch_semitones":-2}', '2026-11-20T10:00:00Z');
INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, out_root_midi, rating, favourite, created_at, updated_at)
  SELECT '33333333-3333-4333-8333-333333333333', 1, id, 'Reese_E', 40, 5, 1, '2026-11-20T10:00:00Z', '2026-11-20T10:00:00Z' FROM recipes;
INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at)
  SELECT n.id, 'original', s.id, 'a' || s.id, '2026-11-20T10:00:00Z' FROM collection_nodes n, sample_files s
  WHERE n.uuid = '22222222-2222-4222-8222-222222222222' AND s.id IN (1, 2);
INSERT INTO collection_items (node_id, item_kind, virtual_id, sort_key, added_at)
  SELECT n.id, 'virtual', v.id, 'b0', '2026-11-20T10:00:00Z' FROM collection_nodes n, virtual_samples v
  WHERE n.uuid = '22222222-2222-4222-8222-222222222222';

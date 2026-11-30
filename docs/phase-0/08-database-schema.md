# 08 — Proposed database schema

The full, loadable DDL is [`schema/sonic_vault.sql`](../../schema/sonic_vault.sql) (migration 0001, proposal). The built-in taxonomy is [`schema/taxonomy.json`](../../schema/taxonomy.json) (88 categories, 26 characteristics, 12 genres). Both are exercised by [`tools/phase0/check_schemas.py`](../../tools/phase0/check_schemas.py).

## 1. Entity overview

```mermaid
erDiagram
  volumes ||--o{ libraries : hosts
  libraries ||--o{ folders : mirrors
  folders ||--o{ sample_files : contains
  packs ||--o{ sample_files : "source pack"
  sample_files ||--o| sample_features : "DSP measurements"
  sample_files ||--o{ assertions : "evidence (audit trail)"
  sample_files ||--o{ sample_attributes : "resolved single values"
  sample_files ||--o{ sample_labels : "resolved categories/characteristics/genres"
  taxonomy ||--o{ sample_labels : ""
  sample_files ||--o{ sample_tags : ""
  sample_files ||--o| sample_user : "rating, favourite, notes"
  sample_files ||--o{ embeddings : ""
  ml_models ||--o{ embeddings : ""
  sample_files ||--o{ virtual_samples : "source of"
  recipes ||--o{ virtual_samples : "current recipe"
  virtual_samples ||--o{ virtual_recipe_history : ""
  collection_nodes ||--o{ collection_nodes : "nested"
  collection_nodes ||--o{ collection_items : ""
  collection_items }o--o| sample_files : "original ref"
  collection_items }o--o| virtual_samples : "virtual ref"
  collection_nodes ||--o| pack_projects : ""
  collection_nodes ||--o| saved_queries : "smart folder"
  export_jobs ||--o{ export_items : ""
  duplicate_groups ||--o{ duplicate_members : ""
```

## 2. Table groups

| Group | Tables | Purpose |
|---|---|---|
| Meta | `schema_migrations`, `app_meta` | Migration history with checksums; database UUID, created-by version, last integrity check. |
| Storage | `volumes`, `libraries`, `folders`, `packs`, `manufacturers` | Where things are. Folders mirror the disk so the tree is browsable while a drive is offline (§4, §23). |
| Originals | `sample_files` | One row per audio file: identity (UUID, bookmark, file ID, size+mtime, content hash, decoded-audio hash), format, scan stage and status. Rows are never deleted automatically. |
| Measurements | `sample_features` | Typed, indexed DSP measurements (levels, loudness, spectral, envelope, pitch, key, tempo, stereo) each with its meaningfulness gate (`pitch_gate`, `key_gate`, `bpm_gate` = `ok` or a reason). `extra_json` for the long tail. |
| Classification | `assertions`, `sample_attributes`, `sample_labels`, `taxonomy`, `attribute_defs`, `tags`, `sample_tags`, `label_feedback` | Evidence vs. resolved values; provenance and confidence on everything; user corrections recorded for the personal classifier (§7). |
| User data | `sample_user` | Rating, favourite, colour, notes, licence note. |
| ML | `ml_models`, `embeddings`, `feature_vectors`, `ann_indexes` | Model registry (SHA-256, licence, version lineage for rollback), embeddings as float16 BLOBs, specialised similarity vectors, pointers to rebuildable ANN index files. |
| Cache registry | `cache_entries` | Peaks, spectrograms, preview and drag-out renders on disk; LRU eviction except **pinned** drag-out renders (B-04). |
| Virtual layer | `recipes`, `virtual_samples`, `virtual_recipe_history`, `virtual_labels`, `virtual_tags` | Immutable content-addressed recipes; virtual samples pointing at a source + current recipe; full save history. |
| Collections | `collection_nodes`, `collection_items`, `saved_queries`, `pack_projects` | Nested folders, song projects, pack projects, smart folders; items reference originals or virtual samples, never audio. |
| Export & files | `export_jobs`, `export_items`, `file_operations` | Per-item export status with pinned recipe hash and output hash; audit log of confirmed physical file operations. |
| Duplicates | `duplicate_groups`, `duplicate_members` | Exact / audio / near groups, always suggestions. |
| Activity | `scan_jobs`, `scan_errors`, `play_history`, `command_journal` | Scan progress and failures (library health), recently played, app-wide undo journal. |
| Search | `sample_fts` (FTS5, contentless) | Pre-tokenised names, folders, pack, labels, tags, notes. |

## 3. How provenance works (spec §7)

1. Every producer (name parser, DSP analysers, ML heads, the user) writes **assertions**: value, source, confidence, producer version, evidence.
2. The **fusion service** turns live assertions into one **resolved** row per attribute (`sample_attributes`) or label (`sample_labels`), records the winning source, the fused confidence and a `has_conflict` flag when strong sources disagree.
3. Precedence: `user_override` > `user_confirmed` > (`embedded` for format facts such as loop points) > `fused` (DSP + AI + name evidence, weighted) > single automatic source. Unknown is a value (`value_state = 'unknown'`) with a reason, never a guess.
4. Protection: automatic writers can never replace a user value, a locked value, or re-activate a label the user rejected — enforced in code and by triggers `trg_attr_protect_user` and `trg_label_protect_user` (tested).
5. Rescans supersede the producer's own older assertions (`superseded_at`) but leave user assertions alone.

## 4. Key design choices

- **Typed columns for searchable measurements** (not an entity-attribute-value table for everything): range queries such as "attack < 5 ms and centroid > 3 kHz" stay index-friendly at 1M rows.
- **Single-valued vs. multi-valued:** single-valued attributes (root note, key, BPM, one-shot…) in `sample_attributes`; multi-valued taxonomy labels in `sample_labels`.
- **Recipes are immutable** (trigger `trg_recipes_immutable`); `recipes.hash` is the SHA-256 of the canonical JSON, so identical edits deduplicate automatically.
- **Deletion semantics:** deleting a collection cascades only to collection rows; virtual samples are soft-deleted (`trashed_at`); originals use `status` (`missing`, `trashed`) rather than row deletion, so offline drives and undo keep working. `ON DELETE RESTRICT` from collection items and virtual samples to originals makes accidental hard deletes fail loudly.
- **Sort order:** fractional `sort_key` strings make reordering a one-row update.
- **Note numbering:** root notes are stored as MIDI numbers; the display convention (C3 = 60 as in Ableton/Logic, or C4 = 60 scientific) is a preference (decision D-12).

## 5. Index strategy and what was measured

`tools/phase0/check_schemas.py --scale N` builds a synthetic library and runs the specification's example searches, asserting that each uses an index (no full scan of `sample_files`) and reporting time. These are **indicative only** — Linux build sandbox, synthetic uniform data, in-memory database, all matching rows materialised (the browser will page) — not a performance claim for the product:

| Search (spec §9) | 1,000,000 synthetic samples: rows, time |
|---|---|
| Drum loops between 165 and 180 BPM | 31,466 rows, 100 ms |
| Dark Reese bass in F# | 3,045 rows, 64 ms |
| Short punchy kicks under 300 ms | 2,196 rows, 77 ms |
| All 24-bit WAV files | 300,693 rows, 128 ms |
| Samples containing clipping | 20,005 rows, 11 ms |
| Low-confidence review queue (first 200) | 200 rows, 1 ms |

Phase 1 repeats this on the reference Mac with an on-disk database, realistic skewed data and the real query builder, and records results in `docs/test-results/`.

## 6. Migrations, backup and recovery

- Forward-only numbered migrations (`schema/migrations/NNNN_name.sql`), each recorded with its SHA-256 in `schema_migrations`; the app refuses to open a database with an unknown newer migration.
- Before every migration and on a schedule (default daily, keep 7 daily + 4 weekly): `sqlite3_backup` online copy to `Backups/`, verified with `PRAGMA integrity_check` on the copy.
- After an unclean shutdown: `PRAGMA quick_check`; on failure, offer restore from the newest verified backup, and keep the damaged file for diagnosis.
- Exportable metadata-only backup (database + preferences) vs. self-contained archive (database subset + source audio) are separate commands (§28).

# Migration register

The lead is the single database schema and migration owner (D-29, E-93). Streams propose schema
changes under `schema/proposed/`; the lead assigns the number when the change is integrated into
`develop`. A number is **final only once it ships in a beta**; before that the lead may renumber at
integration (recorded below). Every migration backs the database up first and is tested from every
released schema (A-12).

## Released

| # | File | Content | First shipped |
|---|---|---|---|
| 1 | `schema/sonic_vault.sql` | initial schema (all Phase 0 tables, including recipes, virtual samples, collections, saved queries, pack projects, export jobs, embeddings, ANN indexes) | Phase 1 test builds |
| 2 | `0002_groups_and_icons.sql` | named groups, collapsible state, icons | Phase 1 |
| 3 | `0003_content_type_and_library_management.sql` | content type, library management (SV-R13, SV-R14, SV-R16, SV-R19) | Phase 1 round 4 |
| 4 | `0004_analysis_stages.sql` | per-stage analysis versions (SV-R22) | Phase 1 round 4 |
| 5 | `0005_user_resets_and_acknowledgements.sql` | explicit "no category", acknowledgements (SV-R24, SV-R29) | `c7b7b5f7` |
| 6 | `0006_pitch_class_and_storage_kind.sql` | pitch class, storage kind (SV-R34, SV-R38) | `8a1adc45b0ef` |
| 7 | `0007_discovery_record.sql` | folder-walk record per scan (SV-R42) | `cd65325d`, `862e9c3d77d9` (the owner's library was at schema 7 on 1 December; he has since used builds with schema 14, runs 283 to 287) |

## Allocated, not yet integrated

Allocated by the lead on 2 December 2026 (branch `lead/contracts-1`), from the streams' first-increment
reports. Numbers are applied in this order; each proposal is rewritten onto the one before it when it
is integrated, and is tested from every released schema (A-12).

| # | Stream | Proposed file | Content | Status |
|---|---|---|---|---|
| 8 | A | `schema/migrations/0008_library_links.sql` (applied, not a proposal) | `library_links`: the Finder aliases and folder links each library's walk follows, with bookmark, target path and volume, state and reason; index `idx_library_links_volume`; no existing row or column changed (SV-R44, D-30, ADR-0010) | **integrated** into `phase-1/final-closeout` (`67f5412`, run 46788238474 green), `phase-1/core-library` and `develop` on 2 December 2026. Tested: upgrades from schemas 2 to 7, failure inside 0008 leaves the file unchanged and the backup restores, a schema 9 library is refused unchanged. Not in a beta yet, so final only once it ships |
| 9 | B | `schema/proposed/B-organisation.sql` | `collection` node kind (rebuild of `collection_nodes` as in 0002), trigger guards for the kind rules, `saved_queries.sort_key`, `collection_pending_items` | **integrated on `integration/2026-12-14`** (`f49a59b`, file `schema/migrations/0009_organisation.sql`, byte-identical to the proposal; PR #15, not on `develop`). Every released schema 2 to 7 migrates to 12 through the app (A's whole-chain test, `84c36dd`). B: 7→9 and 8→9 tests, undo across 9 (`14da2c8`, `692a60c`), tests both ways (`ab75328`) |
| 10 | D | `schema/proposed/D-ml-registry-and-provenance.sql` | model registry state and licences, calibrators, training runs, new analysis stages | **integrated on `integration/2026-12-14`** (`f49a59b`, file `schema/migrations/0010_ml_registry_and_provenance.sql`, byte-identical to the proposal; PR #15, not on `develop`). Every released schema 2 to 7 migrates to 12 through the app (A's whole-chain test, `84c36dd`). Does not touch `embeddings` (lead, 14 Dec; the table is 11's) |
| 11 | E | `schema/proposed/E-near-duplicates.sql` | near-duplicate provenance on `duplicate_groups`, the user's pair decisions | **integrated on `integration/2026-12-14`** (`f49a59b`, file `schema/migrations/0011_near_duplicates.sql`, byte-identical to the proposal; PR #15, not on `develop`). Every released schema 2 to 7 migrates to 12 through the app (A's whole-chain test, `84c36dd`). Defines `embeddings` with the C2 1.2 identity (region, decoder). **Requires 10** (`trg_embeddings_verified_model` reads `ml_models.state`; lead, 14 Dec) |
| 12 | F | `schema/proposed/F-render-cache.sql` | `cache_pins` (per-owner pins, contract C6) | **integrated on `integration/2026-12-14`** (`f49a59b`, file `schema/migrations/0012_render_cache.sql`, byte-identical to the proposal; PR #15, not on `develop`). Every released schema 2 to 7 migrates to 12 through the app (A's whole-chain test, `84c36dd`). Export renders are `preview_render` held by pins (ADR-0028); no `cache_entries` rebuild |
| 13 | C | `schema/proposed/C-slice-markers.sql` | `virtual_slices`: slice markers of a virtual sample (D-40; not render input), each linked to the virtual sample made from it | **integrated on `integration/2026-12-14`** (ADR-0031, proposed; file `schema/migrations/0013_slice_markers.sql`, byte-identical to the proposal; writes by B's `sv_virtual`; not on `develop`) |
| 14 | A | `schema/proposed/A-audio-hash-successions.sql` | `sample_files.audio_hash_method`/`audio_hash_decoder`; `audio_hash_successions` (history of audio-hash changes while the bytes stay the same; for D-46) | **integrated on `integration/2026-12-14`** (ADR-0033, proposed; file `schema/migrations/0014_audio_hash_successions.sql`, byte-identical to the proposal; not on `develop`) |

## Renumbering log

| Date | Change | Why |
|---|---|---|
| 2 December 2026 | 10 was C and 11 was D (provisional). Now 10 is D, 11 is E and 12 is F | C needs no schema change in its first increment; E and F proposed schema in theirs. No number had shipped |

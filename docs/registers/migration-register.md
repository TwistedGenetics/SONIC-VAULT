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
| 7 | `0007_discovery_record.sql` | folder-walk record per scan (SV-R42) | `cd65325d`, `862e9c3d77d9` (owner's library is at schema 7) |

## Allocated, not yet integrated

| # | Stream | Proposed file | Content | Status |
|---|---|---|---|---|
| 8 | A | (none yet) | SV-R44: resolved path of files found through a Finder alias | reserved; only if the owner approves correcting SV-R44 in Phase 1 |
| 9 | B | `schema/proposed/B-*.sql` | organisation (groups, nested folders, collections, smart folders, saved searches, order, colours, icon references) | allocated |
| 10 | C | `schema/proposed/C-*.sql` | recipes, virtual samples and edit history, if schema 1's tables need changes | allocated |
| 11 | D | `schema/proposed/D-*.sql` | model registry, provenance and personalisation, if schema 1's tables need changes | allocated |
| 12+ | E, F | `schema/proposed/E-*.sql`, `F-*.sql` | similarity indexes; export, packs and render cache | not allocated until their production work starts |

## Renumbering log

None yet.

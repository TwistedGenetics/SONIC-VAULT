# ADR-0031 — Slice markers are stored in `virtual_slices` (migration 13); slices are ordinary virtual samples

Status: **Proposed** 2026-12-14 by the lead (single schema and migration owner, D-29), on Stream C's storage proposal for
D-40. Implemented now on the integration branch (streams B and C); accepted when the owner approves (ADR README).

## Context

D-40 (owner, 2 December 2026): "breakbeat slices become independent, non-destructive virtual samples." The editor detects
and shows slices, but its "Slices → N virtual samples…" command is dimmed (GUI-DEVIATIONS S-7) because where the markers
are stored was left to the lead (lead note, 2 December, 11:40). Stream C proposed the storage in
`docs/research/editor/SLICE-STORAGE.md` and `schema/proposed/C-slice-markers.sql`, with three questions. Breakbeat
slicing is in the owner's Phase 3 scope and is needed for the integrated beta.

Checked by the lead on 14 December 2026: the proposal applies on top of schema 1 and migrations 2 to 12 as integrated on
`integration/2026-12-14` (`tests/streams/editor/tools/check_slice_storage.py`, Python's SQLite, 14 checks, 0 failed). No
table in migrations 9 to 12 refers to `virtual_samples` in a way that conflicts with it.

## Decision

1. **The table is accepted as proposed**, name, columns and checks unchanged (including the `GLOB` check for versioned
   method ids). It becomes **migration 13, `schema/migrations/0013_slice_markers.sql`, byte-identical to the proposal**,
   after 9 (B), 10 (D), 11 (E) and 12 (F). It adds objects only; no existing table, row or index changes.
2. **Lineage:** each slice is an ordinary `virtual_samples` row with its own recipe (region = the slice, every other stage as
   the sliced sample, `EditSession::sliceRecipes`), and `variation_of_id` = the sliced sample. No new relation. Deleting the
   sliced sample deletes its markers and leaves the slices (independent, D-40).
3. **Who writes:** Stream B's `sv_virtual` owns the writes (it owns virtual sample rows), in one transaction per command:
   saving a sample's markers, and making slices from them (the recipes, the virtual samples and the marker links). Stream C's
   editor calls that interface and never writes the database itself. Each command is undoable in the same way as B's
   other library commands.
4. **User data wins (rule 4):** automatic detection (`tg.onset.flux/n`, `beat_grid`, `equal`) never removes or moves a
   `user` marker, and never removes a marker that already has a slice. Moving a marker that has a slice does not rewrite
   that slice: the editor offers to save a new version of it (a new recipe and a `virtual_recipe_history` row), as in
   SLICE-STORAGE.md.
5. **Making slices twice** does not duplicate: markers that already have a slice are skipped, and the command says how many
   new slices it makes.

## Consequences

- Opening an existing library in the beta migrates it to schema 13 (it is at 7 on the owner's Mac; every released schema is
  tested to the newest, A-12). The backup taken before migrating is unchanged.
- The sliced sample's recipe and hash do not change when markers are edited (ADR proposal P-7).
- Stream C's proposal file stays in `schema/proposed/` for its own tests; the checker verifies that migration 13 has the
  same bytes.
- Nothing here changes the approved editor design: the command and its count are in the approved mockup (variant A, D-34
  to D-42). Any dialog the design does not draw is recorded in GUI-DEVIATIONS for approval.

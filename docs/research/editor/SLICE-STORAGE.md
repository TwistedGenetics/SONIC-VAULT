# Slice markers: storage proposal for D-40 (Stream C, for the lead)

D-40 (owner, D5): "breakbeat slices become independent, non-destructive virtual samples." The lead
(11:40): "Where slice markers are stored is still a lead decision: propose the storage (no schema change
without me; I own migrations)." This is that proposal. **No migration is added and `modules/sv_db` is not
touched**; the SQL is in `schema/proposed/C-slice-markers.sql` for the lead to number, change or refuse.

## What is stored where

| Thing | Where | Why |
|---|---|---|
| Each slice, once made | an ordinary row in `virtual_samples` with its own recipe in `recipes` (region = the slice, every other stage as the sliced sample, `EditSession::sliceRecipes()`); `variation_of_id` = the sliced sample | D-40: an independent virtual sample. Existing tables; no change. |
| The slice markers of a sample | **new table `virtual_slices`** (one row per marker) | They are not render input, they exist before any slice is made, and the app has to know which marker made which slice. |
| The sliced sample's own recipe | unchanged | Moving a marker does not change its recipe or its hash (ADR proposal P-7). |

`virtual_slices` (full text in `schema/proposed/C-slice-markers.sql`):

- `virtual_id`, `seq`: the sliced sample and the marker's 0-based position in source order (primary key).
- `start_frame`: in source frames (C1), unique per sample. A slice ends at the next marker, or at the
  sliced sample's region end for the last one.
- `detector`: `tg.onset.flux/1` (or another versioned method id), `beat_grid`, `equal` or `user`;
  `sensitivity` and `strength` when detected (0..1). This keeps analysis provenance (CLAUDE.md rule 4:
  a user-placed marker is `user` and automatic detection must not overwrite it).
- `slice_virtual_id`: the virtual sample made from this marker (unique; `ON DELETE SET NULL`, so deleting
  a slice keeps its marker).
- Deleting the sliced sample deletes its markers (`ON DELETE CASCADE`); it does not delete the slices,
  which are independent (`variation_of_id` is `ON DELETE SET NULL` already).

## Workflow it supports (non-destructive)

1. The editor detects or places markers; they are saved with the sample (no recipe change).
2. "Slices → N virtual samples…" creates N virtual samples (one recipe each) and links each marker to its
   slice. The sliced sample's recipe is not changed.
3. Moving a marker later offers to save a **new version** of the linked slice (a new recipe and a
   `virtual_recipe_history` row); the slice's earlier versions stay. Nothing is rewritten in place.

## Checked

`python3 tests/streams/editor/tools/check_slice_storage.py .` applies 0001 (`sonic_vault.sql`) and
0002 .. 0008 to a fresh in-memory database (Python's SQLite 3.53.1 here), then the proposal, and checks
with synthetic rows: the proposal applies; foreign keys stay consistent; markers are stored before and
after their slices exist; `seq` and `start_frame` are unique per sample; the detector, sensitivity and
start-frame rules hold; one virtual sample per marker at most; moving a marker changes no recipe row;
deleting a slice keeps its marker and clears the link; deleting the sliced sample deletes its markers.
Result on 2 December 2026: 14 checks, 0 failed. The app's own migration test (sv_db) does not exist for
it, because the lead owns migrations.

## Alternatives considered

| Alternative | Why not proposed |
|---|---|
| A `slices` member in the recipe | Moving a marker would change the sliced sample's recipe hash although its audio does not change; recipe schema 1.1 needed (P-7). |
| No table: derive markers from the slices' regions | Loses markers before slices are made, the detector and sensitivity, and markers whose slice was deleted. |
| A JSON array in a new view-state column of `virtual_samples` | Also a schema change; markers are edited one by one and can be 64+; no constraints (unique positions, links) and no provenance per marker. |
| Per-slice overrides in the marker row (P-8's first draft) | Not needed after D-40: each slice is an independent virtual sample with its own recipe, so overrides are edits of that recipe. |

## Questions for the lead

1. Accept `virtual_slices` as proposed (name, columns, the GLOB check for method ids)?
2. Lineage: `variation_of_id` = the sliced sample for each slice (proposed), or a separate relation?
3. Which stream writes the rows: Stream B's library layer (proposed, with the editor emitting the action)
   or the editor through a C-owned repository?

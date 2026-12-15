# ADR-0032 — Organisation undo records, version 2: row groups, created recipes and new recipe versions

Status: **Proposed** 2026-12-14 by the lead, on Stream B's draft for D-40 (`docs/streams/B-library-organisation.md`, ninth
increment). Implemented on `integration-work/B-slices` (`9ef35ca9`); accepted when the owner approves (ADR README). Extends
ADR-0011 (organisation undo by row images, proposed and reserved).

## Context

ADR-0011's undo records the before and after image of every row an organisation step touches, keyed by rowid. The slice
commands of ADR-0031 change rows that this cannot record:

- `virtual_slices` and `virtual_recipe_history` are `WITHOUT ROWID` tables;
- making a slice creates `recipes` rows (content-addressed and immutable);
- saving a new version of a slice changes that virtual sample's recipe.

## Decision

1. **Row groups.** Rows of `virtual_slices` and `virtual_recipe_history` are recorded per virtual sample, as the whole group
   before and after. Applying a record replaces the group as a whole, after checking that it is exactly as recorded.
2. **Created recipes.** `recipes` rows appear in a record only as created by that step. They are never changed or removed
   otherwise, because recipes are immutable (rule 2).
3. **New recipe versions.** A virtual sample's new recipe version is recorded as its `recipe_id`, its `out_*` fields and
   `updated_at` only.
4. **Rules checked on read and on apply.** History rows are only appended, group rows belong to their virtual sample, and
   recipes appear only as created. A step that deletes a row is still refused when anything outside it refers to that row.
5. **Version 2 records.** A record that holds any of the above is written as version 2. A build without this support
   refuses it (`newer_version`) rather than applying part of it. Every other step keeps its version-1 text byte for byte, so
   existing records and older builds are unaffected.

## Consequences

- Making slices, saving markers, replacing detected markers and saving a slice version are each one transaction and one
  undo step, refused while the SV-R26 write guard gives a reason.
- Undo is refused, changing nothing, when a slice has since had a new version, been put in a folder, been auditioned or
  been renamed, or when a marker has been added. These are B's tests (`[slices]`, 11 cases, `8b298b51`).
- An undo history written by the beta cannot be replayed by an older build. This is intended: it is refused, never
  applied in part.

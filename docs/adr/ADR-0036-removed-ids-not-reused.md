# ADR-0036 — The id of a removed sample is never given out again

Status: **Proposed** 2026-12-22 by workstream A (SV-ENG-005), with the lead's (schema owner's) agreement to the mechanism.
Implemented on `integration-work/fix-A3`; accepted when the owner approves it (ADR README).

## Context

`sample_files.id` is a plain `INTEGER PRIMARY KEY`: SQLite gives a new row the highest id plus one, so once the newest rows are
deleted their ids go to the next files added. The organisation undo history (`command_journal`, kept between launches) names a
sample of a collection by that id alone. Take a sample out of a collection, remove its library, add another folder, Undo: an
unrelated file could appear in the collection, in the same session or a later one. The recorded row has no uuid or path of the
sample, so the step itself cannot tell. `virtual_samples.id` has the same property.

## Decision

1. `app_meta` holds two floors, `sample_id_floor` and `virtual_sample_id_floor`: the highest id ever known to be in use.
2. Every deletion raises the floor first, in its own transaction (`db::keepIdsBack`).
3. Every insertion gives the id explicitly, above the highest row and the floor (`db::nextRowId`). The scanner asks once per
   write transaction (at most 200 files) and counts on.
4. A library that has no floor gets one when it is opened (`db::ensureIdFloors`): the highest id among the rows and in the
   stored undo steps.
5. A stored step is also refused when the row it would update has another uuid than the recorded one.

No schema change; the schema stays 14. An earlier build ignores the keys.

## Consequences

- A step about a removed sample is refused (the reference would point to nothing), as it already was when nothing reused the id.
- Ids can have gaps. Nothing in the application counts on them being consecutive.
- A backup made before a removal has the floor as it was then, and its own undo history, so the two agree.
- **Not covered:** an id already given to another file before this build first opened the library; the recorded step has no uuid
  of the sample, so Undo cannot see it. Nor a removal and an addition both made by an earlier build after this one set the floor.

## Alternatives

- `AUTOINCREMENT` does the same inside SQLite, but needs `sample_files` and `virtual_samples` to be rebuilt by a migration.
- The sample's uuid in each stored step: changes the version 1 text of ADR-0032 and does not help steps already stored.
- Dropping the steps that name removed samples: loses the person's history, and leaves every other holder of an id exposed.

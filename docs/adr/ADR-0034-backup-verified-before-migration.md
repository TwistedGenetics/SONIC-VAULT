# ADR-0034 — The pre-migration backup is verified before anything is migrated; a failed backup is not left behind

Status: **Proposed** 2026-12-22 by the lead (single schema and migration owner, D-29), on Stream 1's change made while testing
migration failure paths for the beta (D-53 P0-2, D-54). Implemented on `integration-work/A-d52` (`51e8cd76`, corrected in
`6e19d737`); not yet on the integration branch and not yet run on macOS, Windows or SQLite 3.55.0. It is for the independent
reviewer (Review 04) and is accepted when the owner approves it (ADR README).

## Context

Upgrading a library writes `backups/library-v<old>-<UTC>.sqlite` first and then runs the migrations. The failure-path tests
found two weaknesses: a backup that failed part-way left a 0-byte file with a backup's name, which a person or a later
recovery step would take for a backup; and nothing confirmed that a backup reported as written could actually be opened
before the library was changed.

## Decision

1. `Database::backupTo` removes its target (and a `-journal` beside it) when the backup does not complete, then reports the error.
2. `migrate()` reads the backup back before the first migration: it must open, be at the schema version being left, and pass
   SQLite's `integrity_check`. Otherwise the backup is removed, the upgrade stops with "the backup made before upgrading could
   not be verified … nothing was changed", and the library is left as it was.
3. The read-back opens the copy read-write and writes nothing. The copy is in WAL mode as the library is, and only a
   connection that may write removes the `-wal` and `-shm` files it creates on close; a read-only open left them beside the
   backup (the first version of this change, which failed four upgrade tests).

## Consequences

- An upgrade costs one extra open and integrity check of the backup (time not measured on a large library; to be measured).
- A library on a volume where the backup cannot be written or verified is not upgraded; the app must say so plainly.
- Not decided here: verifying the backup's content against the library row for row, and what the app offers the user when
  verification fails (retry, another folder).

## Evidence (implementation-reported)

Stream 1's migration-safety tests on Linux: kill inside each of migrations 8 to 14, disk too full for the backup, the backup
failing three ways, a device error at every one of 197 writes, read-only at the VFS layer and by folder permission, an
altered checksum: 59 of 59 migration, upgrade, backup and schema tests, one skipped in the workspace (the permission test,
which cannot fail as root). Details and commands: `docs/parallel/review-04/stream-1.md`.

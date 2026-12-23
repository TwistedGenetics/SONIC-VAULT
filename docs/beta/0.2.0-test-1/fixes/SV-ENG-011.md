# SV-ENG-011: one file that could not be updated stopped the update of all the others

**Found** while correcting [SV-ENG-010](SV-ENG-010.md). The code comments and tests carry that number.

**Cause.** `updateMetadata` (`modules/sv_library/src/Stages.cpp`) let an error on one file end the whole update, and `Scanner::run` then ended the folder scan too. The file stayed due, so every later start stopped at the same place.

**Change.**
- Each file is written whole or not at all (a savepoint for each). A file that fails keeps everything it had, and the others go on.
- The status line says how many were not updated. The log names each one with the exact reason.
- It is not marked as current: the next start tries it once more.
- Trouble of the whole library (disk full, I/O error, locked, read-only, damaged, out of memory) still ends the update and is reported, and so does any error not known to belong to one file (`db::belongsToOneRow`).
- An edit made by the person still reports its own failure, as before.

**Results** (implementation-reported, development workspace, Linux).
- A file refused in the middle of a batch: the 15 others, all later files and the folder scan complete, and nothing half-written is left, search text included. This test fails without the correction (13 assertions).
- Full disk, I/O error and read-only: the update ends, no file is counted as failed, and the next run completes. This passes without the correction too; it guards what already worked.
- 13,012 files, three runs each: 12.46 to 12.71 s before, 12.80 to 13.32 s after.

**In the app.** To follow, from the combined build.

**Commit.** c90fa0e6.

**Not verified.** Anything on a Mac.

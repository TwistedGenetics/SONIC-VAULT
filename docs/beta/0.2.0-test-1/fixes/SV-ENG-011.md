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

**In the app** (a library in which the test refuses one of 12 files).
- 11 files are updated, the log names the refused one with the reason, and the next start tries that file alone. Once it is repaired, the next start updates it and the line says "Library up to date" again.
- The first text was cut off in the status line. It is now "1 file not updated (see log)". When a message would be cut, "CPU" and then "No MIDI device" give up their room; the name of a connected device never does. What still does not fit is meant to show whole under the pointer; that hover text has not been seen yet.
- Whole at normal size, in the smallest window (1200 wide) and with "Larger interface (115 %)". At 150 % on a screen 1600 wide it is still cut ("1 file not updat...").
- 44 reference screens without such a message are pixel for pixel the same as on 7dd0096f.

![The line: before; after at normal size and in the smallest window; after at 115 % and 150 %](images/SV-ENG-011-status-line.png)

**Commits.** c90fa0e6, 2618c193.

**Raw output.** `evidence/C-ENG-011-tests-and-times.txt`, `evidence/C-ENG-011-app-7dd0096f.txt`, `evidence/C-reference-screens-7dd0096f-6f1e1c64.txt`.

**Not verified.** Anything on a Mac.

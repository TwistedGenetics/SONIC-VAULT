# Does the owner's existing library survive the corrective build? (D-57 section 9, delivery item 6)

**Yes, for the library made here, on Linux.** Commit `7dd0096f`, complete run of 23 December 2026, 02:04 to 02:07 UTC: all five phases end with
"0 failed". Implementation-reported, for the independent reviewer. The author of these checks wrote none of the corrections they check.

Figures come from that run: its log (`migration-raw/complete-7dd0096f.txt`) or, where marked °, its saved databases
(`migration-raw/explained-7dd0096f.txt`). Only section 1 also quotes earlier runs.

## 1. What failed on the way

| # | Fault | How it showed | State at `7dd0096f` |
|---:|---|---|---|
| 1 | **SV-ENG-009.** A stored search changed its meaning | On `750bb397` the saved search "vocal fx" went from 1,501 files to 1,519. The new code alone, on the old names, already listed 19 more: files the person had rejected as Vocal effect | Corrected. The new code lists the same 1,501 on the old names |
| 2 | **SV-ENG-010.** The note derived from a root note could freeze | After a reset, a file named "..._F" stayed under G. **The owner's present build has this fault too** | Corrected, and notes frozen earlier are put right at the first start |
| 3 | **The first correction of SV-ENG-010 (`2c4c5923`) stopped the one-time update** at the first frozen note | "automatic update of a user-set or locked attribute refused": the library's own guard. 2,830 of 3,038 names stayed unread | Corrected (`138c4aa8`). The update ends with four frozen notes in the library, and again after going back |

**My runner had hidden fault 3.** The repeat on `2c4c5923` met it after going back to the old build, but the log had only the line "the app did not
settle", with no FAIL. C found the fault with his own test. Since then, an update that does not end is a FAIL that quotes the app's error, and the
library holds frozen notes from the start. The changed check was run against `2c4c5923` and caught the fault (`frozen-notes-2c4c5923.txt`).

**Still open: the build's name.** The tested app calls itself commit `59022a025b63`, not `7dd0096f`: the build folder keeps an older name. That it is
the later code shows in its behaviour, since faults 1 and 2 are gone. The build for the owner must carry the right name.

## 2. How it was done
- **Old side:** `36039673`, the build the owner has. **New side:** `7dd0096f`. Both compiled for Linux.
- **The library:** 3,042 audio files with generated sound, in three libraries: one connected, one on a drive that is then taken away, one turned
  off. It was made with the functions the old build's commands call, not by clicking in its windows.
- **The app** was started normally, with no test switch, by both builds, and ended with a normal quit or `kill -9`.
- **The comparison** reads the database with Python's SQLite, row by row, without the app's code.
- **In the library:** names of the reported kinds; ratings, favourites, notes, tags; categories chosen, rejected and cleared; root notes, tempos and
  keys set, cleared, locked and reset; four frozen derived notes; an acknowledged warning; a "not a duplicate" answer; collections with an icon; 9
  smart folders and 5 saved searches; edited samples with a loop, a transposition, width, versions, markers and slices; one in Recently Deleted; 22
  export jobs and their cached renders. Values a person set are spread through all the files.

## 3. Results

| # | Question | Result |
|---:|---|---|
| 1 | Schema | 14 before and after; no migration, no backup needed; integrity and foreign keys sound. Opening alone adds only the two id floors of SV-ENG-005 |
| 2 | Values a person set | Identical, row for row, in all 26 tables or parts of tables checked, after the first start and after going back |
| 3 | Source files | Every path and SHA-256 unchanged |
| 4 | `kill -9` during the name update | At 16, 176, 912, 1,824, 2,736 and 3,024 of 3,038 names. Sound each time; the next start reached the same state as an uninterrupted run |
| 5 | Smart folders and saved searches | All 14 as they should be (section 4) |
| 6 | Stored edits | 11 exports: every part of the old build's files is bit for bit the same. The looped sound gained its loop (19000 to 58999), the one with a root note its root (35). Those two were rendered again; the other six edits came from the old cache |
| 7 | Going back to the old build | It opens the library, and every value a person set is identical (section 6). It refuses the version 3 search: "the stored query was written by a newer version (query version 3; this version reads 2)" |
| 8 | Starting twice | Changes nothing but the time of the duplicate groups, which are made again at each start |
| 9 | Frozen notes | After the first start, after every interruption and after going back and forward: none left, all 763 derived notes are what the app's own evidence gives, and the person's root notes are untouched |

## 4. The 14 lists

| List | Before | After | Why |
|---|---:|---:|---|
| Folder: Vocal effects | 1,486 | 774 | Lost exactly the 712 files that are no longer Vocal effect (SV-BETA-009) |
| Search: vocal fx | 1,501 | 789 | Lost exactly the same 712 files. The new code changes nothing on the old names |
| Folder: Reese or F | 733 | 734 | One file is found again: its frozen note had hidden it |
| Search: bass F | 715 | 716 | The same file |
| Folder: Sound effects | 1,484 | 1,484 | |
| Folder: Name with a note in it | 26 | 26 | |
| Search: 808_Bass_01_F | 26 | 26 | |
| Folder: Favourites | 3 | 3 | |
| Folder: Three stars and up | 3 | 3 | |
| Folder: Breaks 165-180 | 2 | 2 | |
| Folder: Duplicates | 2 | 2 | |
| Folder: Name with a number in it | 1 | 1 | |
| Search: Test123 | 1 | 1 | |
| Search: amen 170 | 1 | 1 | |

Files that stay are in the same order in every list. **The 712 files:** none has a voice word in its name or folders; none was set, rejected or
locked by a person; no file became a Vocal effect.

## 5. Rows that changed at the first start
None is a value a person set.

| Table | Rows | Why |
|---|---:|---|
| `assertions` | 9,885 changed, 9,118 new | The names were read again with the new rules; old answers are kept as history |
| `analysis_stages` | 9,114 changed | Version and time of the three name steps, for 3,038 files. The 4 files of the library that is turned off were left alone |
| `sample_labels` | 712 gone | No longer Vocal effect |
| `sample_labels` | 7,360 changed | 6,630 only their time°. 730 became the main category° |
| `sample_attributes` | 1,553 changed, 1 gone | 1,550 only their time°. Three frozen notes went from G back to F°. The fourth is gone: that file's name has no note, and nothing else gives one° |
| `app_meta` | 2 new | The id floors of SV-ENG-005 |
| `scan_jobs` | 2 new | The start's own scan; the drive that is away is recorded as "failed, offline"° |
| `libraries`, `duplicate_groups` | 1 each | The time of the last full scan; the time the group was made |

## 6. After going back: every table that differs from before the new build
The log gives, for each table, rows only before / rows only after. **None of them is a value a person set.** Those were compared by themselves and are
identical.

| Table | Before / after | What it is |
|---|---:|---|
| `assertions` | 0 / 18,963 | History. All 10,042 earlier rows are still there, unchanged but for being retired°. 19,003 rows were added by reading the names twice, all from file names, folders or measurement, none from a person°. The log counts 18,963 because equal rows count once |
| `command_journal` | 0 / 1 | The undo step of the search this test saved, to see how the old build meets a version 3 search° |
| `saved_queries` | 0 / 1 | That search, "Exact Test123"° |
| `sample_labels` | 19 / 19 | One mark on 19 files: Impact, which the app had given them, is now the main category. The person had rejected Vocal effect there, which had left no main category; reading the names again fills the gap°. The rejections are unchanged |
| `sample_attributes` | 4 / 3 | Only derived notes, explained below |

**The derived notes.** The old build freezes a note wherever a person has set a root note, so it did so again on four files.

| File | Before the new build° | After going back | In the count |
|---|---|---|---|
| `808_Bass_0006_F` (root note reset) | G, frozen | F, right | 1 / 1 |
| `Riser FX 03` (root note reset) | G, frozen | none, right | 1 / 0 |
| `808_Bass_01_F` | F, from measurement | F, frozen | 1 / 1 |
| `Offline 808_Bass_03_D` | D, from measurement | D, frozen | 1 / 1 |
| `808_Bass_0010_F` (root note now A) | G, frozen | G, frozen | same |
| `808_Bass_0014_F` (root note G) | G, frozen | G, frozen | same |

While a root note of the person's is set, that is what is searched, so the frozen note underneath is hidden until the root note is reset. In
`808_Bass_0010_F` it is G although the person's note is now A: the old build still counts the earlier answer°. **Going forward again puts all of them
right**, and the state is the same as before going back, plus 19,003 rows of history.

## 7. Expectations changed between the runs
Each has its reason beside it in `tests/migration-d57/run.py`; the earlier outputs are kept.
- The derived note is checked by itself. The first run had counted it as a value the person set.
- "Vocal effects" and "vocal fx" must lose exactly the files that moved, and the two lists for F must gain exactly the file with the freed note.
- The time of the duplicate groups may move, retired history may grow, and the id floors may be written.
- The old build must still show SV-ENG-010: it cannot be corrected.

## 8. Not covered
- **macOS.** Everything here ran on Linux.
- **The owner's real library.** This one was invented to resemble it, with generated sound.
- **A file that cannot be updated** (SV-ENG-011, in this build): no file in this library fails, so that path was not used here.
- Clicking through the old app's windows.
- Tables that were empty: pack details, tags and labels of edited samples, items waiting in a collection. Imported icons too; the one icon is built in.
- A library older than schema 14.

## 9. Commands and raw results
`tests/migration-d57/`: `make_audio.py`, `d57_library.cpp` (compiled against both builds), `run.py old`, `new`, `kill`, `back`, `note`, then `explain.py`.

In `migration-raw/`:

| File | Run |
|---|---|
| `complete-7dd0096f.txt`, `explained-7dd0096f.txt`, `lists-7dd0096f.sha256` | The complete run this document rests on |
| `old.txt`, `new.txt`, `kill.txt`, `back.txt`, `note.txt`, `probe.txt`, `vocal-fx-search.txt`, `lists.sha256` | The first run, on `750bb397` (faults 1 and 2) |
| `repeat-2c4c5923.txt`, `frozen-notes-2c4c5923.txt` | The repeat with the hidden fault, and the changed check that catches it |
| `files-that-left-vocal-effect.txt`, `labels-after-going-back.txt` | The 712 and the 19 files |

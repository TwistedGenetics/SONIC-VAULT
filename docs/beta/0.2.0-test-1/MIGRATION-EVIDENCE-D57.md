# Does the owner's existing library survive the corrective build? (D-57 section 9, delivery item 6)

**DRAFT until the complete repeat.** Implementation-reported, Linux workspace, 22 and 23 December 2026. The complete repeat, on a build with the corrections of
SV-ENG-009 and SV-ENG-010, is still to come. The author of these checks wrote none of the corrections checked here (names, search, loop points).

## 1. What failed

| # | Finding | Evidence | Who corrects it |
|---:|---|---|---|
| 1 | **SV-ENG-009. A stored search changed its meaning.** The saved search "vocal fx" listed 1,501 files with the owner's build and 1,519 with the new one: 19 joined, 1 left | The new code on the **old** database, before any name is updated, already lists 19 more. "fx" was a word for Vocal effect and is now only a word for Sound effects, so the search went from "Vocals" to "Vocals or Sound effects". All 19 are files the person had rejected as Vocal effect | C (`Vocabulary::load`, `parseQueryText`) |
| 2 | **SV-ENG-010. The note derived from a root note can freeze.** | **Both builds have it, the owner's present one too.** Test on a file named "..._F": root note set to G, names read again, root note reset. The file is then still found under G, not F, also after the names are read once more. The derived row takes the person's source, and rows with that source are never derived again. The new build's one-time name update puts every file with a root note set by a person into this state; two here | C (`Resolve.cpp`, `resolveSample`) |

| 3 | **SV-ENG-010, first correction (`2c4c5923`): the one-time update stops** at the first file whose derived note was frozen before | "automatic update of a user-set or locked attribute refused": the library's own guard (`trg_attr_protect_user`). With four frozen notes in the library, 2,830 of 3,038 names were still unread after two minutes | C, corrected in `138c4aa8`; **not yet run here** |

Nothing a person set was lost or altered in any run.

**The repeat on `2c4c5923` had already met finding 3, and my runner did not say so.** After going back to the old build, which freezes two notes, the
start of the new build never finished. The log has only the line "the app did not settle", without FAIL. An update that does not end is now a FAIL and
prints the app's own error.

## 2. How it was done
- **Old side:** build `36039673`, the build the owner has, compiled for Linux. **New side:** `750bb397`. The frozen-note test on the new side
  used the libraries of `59022a02`.
- **The library:** 3,042 real audio files with generated sound, in three libraries: one connected, one on a drive that is then taken away, one
  turned off. It was made with the old build's own functions, the ones its commands call, and not by clicking in its windows.
- **The app itself** was then started normally, with no test switch, by both builds. It was ended with a normal quit or `kill -9`.
- **The comparison** reads the database with Python's SQLite, row by row, without the app's code.
- **In the library:** names of the reported kinds; ratings, favourites, notes, tags; categories chosen, rejected and cleared; root notes, tempos and
  keys set, cleared, locked and reset; a sound type; an acknowledged warning; a "not a duplicate" answer; collections, a pack, 9 smart folders, 5
  saved searches; 10 edited samples with a loop, a transposition, width, versions, markers and slices; one in Recently Deleted; 22 export
  jobs and their cached renders.
- Every ninth of 3,000 generated files also carries something a person set, so that the name update meets it throughout.

## 3. Results

| # | Question | Result |
|---:|---|---|
| 1 | Schema | 14 before and after. No migration ran, no backup was needed, integrity and foreign keys are sound. Opening alone changed no row |
| 2 | Values a person set | Identical, row for row, in every table that holds them (section 4) |
| 3 | Source files | Every SHA-256 unchanged, after rendering, scanning and all starts |
| 4 | Stopped with `kill -9` during the name update | At 16, 160, 928, 1,840, 2,752 and 3,024 of 3,038 names. Each time the database was sound, and the next start reached the same state as an uninterrupted run |
| 5 | Smart folders and saved searches | 12 of 14 list the same files in the same order. "Vocal effects" lost 712 files, as intended (section 4). "vocal fx" is finding 1 |
| 6 | Stored edits | 11 exports: all audio is bit for bit that of the old build. The looped sound gained its loop (19000 to 58999) and the one with a root note its root (35). Those two were rendered again; the other six edits came from the old cache |
| 7 | Going back to the old build (done twice) | It opens the library, and every value a person set is identical. It refuses the version 3 search: "the stored query was written by a newer version (query version 3; this version reads 2)". The other lists are as before the new build |
| 8 | Starting twice | Adds nothing. Only the time of the duplicate groups moves, because they are made again at each start |

## 4. Rows that changed at the first start, and why

| Table | Rows | Why |
|---|---:|---|
| `assertions` | 9,885 retired, 9,118 new | The names were read again with the new rules. Old answers are kept as history |
| `analysis_stages` | 9,114 | The version and time of the three name steps, for 3,038 files. The 4 files of the library that is turned off were left alone, as intended |
| `sample_labels` | 712 gone | FX that are no longer Vocal effect (SV-BETA-009) |
| `sample_labels` | 7,360 changed | 6,630 only their time. 730 became the main category in place of Vocal effect |
| `sample_attributes` | 1,553 changed | 1,551 only their time. 2 derived notes took the source of the person's root note, with the same value: finding 2 |
| `scan_jobs` | 2 new | The start's own scan. The drive that is away is recorded as "failed, offline" |
| `libraries`, `duplicate_groups` | 1 each | Times |

**The 712 files:** none has a voice word in its name or folders. Every label was automatic, and none was set, rejected or locked by a person. No file
became a Vocal effect. All 137 rows for that category that a person had set or rejected are unchanged.

**Each change of build** retires about 9,100 assertions and writes them again. Going to the old build and forward again added 19,003 rows of history
in all. The answers in force were the same. After going back, 19 files have a main category (Impact) that they
lacked before: the person had rejected their Vocal effect, and reading the names again fills the gap.

## 5. Expectations changed after the first run
Its output is kept. Each change has its reason beside it in `tests/migration-d57/run.py`.
- The derived note is checked by itself. The first run counted it as a value the person had set, which gave one FAIL there and one after each of the
  six interruptions.
- "Vocal effects" must lose exactly the files that lost the label. "vocal fx" still FAILS.
- The time of the duplicate groups may move at a start.
- After going back and forward, the retired answers may grow; the answers in force may not differ.
- Opening may write the two id floors of SV-ENG-005, for builds that have them.

- **From the second round:** the library now holds four notes frozen by the old build. On files whose names say F, one root note was then reset, one changed
  and one left. The fourth was reset too, on a file with no note in its name. The checks: the update ends; no derived note carries the person's source; every derived
  note is what the app's own evidence gives; the person's root notes are untouched.
- "vocal fx" must now list exactly the old files less the 712 that moved (1,501 to 789), and the new code must change nothing on the old names. On
  `2c4c5923` both hold: SV-ENG-009 is corrected there.
- One file whose frozen note hid it from searches for F must come back in the two lists that ask for F.
- The old build keeps the frozen note, as known; it cannot be corrected, so the check expects it.

## 6. Not covered
- **macOS**, and the owner's real library. This one was invented to resemble it.
- Clicking through the old app's windows; its functions were called instead.
- Tables that were empty here: imported icons, pack details, and tags and labels of edited samples.
- A library from before schema 14.

## 7. Commands and raw results
`tests/migration-d57/`: `make_audio.py`, `d57_library.cpp` (compiled against both builds), and `run.py old`, `new`, `kill`, `back`, `note`. Raw outputs are in
`migration-raw/`. 

The tested app calls itself commit `53828544`, not `750bb397`: the build folder had kept an older name. It does hold the later code, since all four
longer texts added between the two commits are in the program. **The build for the owner must carry the right name.**

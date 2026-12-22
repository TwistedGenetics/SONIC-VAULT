# SV-ENG-005 — Undo after a library was removed

Found by the lead in review (22 December 2026); workstream A, `integration-work/fix-A3` from `750bb397`. Implementation-reported.

## Symptom

- **A.** Rate samples of the library added last, remove that library, add another folder, Undo: the old values are written over unrelated files.
- **B.** The same without adding a folder: Undo fails, and every earlier Undo is blocked behind it.
- **C.** Take a sample out of a collection, remove its library, add another folder, Undo: an unrelated file appears in the collection. The organisation history is kept between launches, so this one also happens after a restart.

## Cause

`AppModel::removeLibrary` (`app/gui/AppModel.cpp:2684` at `750bb397`) deleted the rows but left the undo steps and the selection holding their ids, and `metadataUndo`/`metadataRedo` restored by id alone. `sample_files.id` is a plain `INTEGER PRIMARY KEY`, so SQLite gives the ids of the newest rows out again. The stored organisation steps (`command_journal`) name a collection's sample by id only (`modules/sv_virtual/src/ChangeSet.cpp`).

What the stored history can write: collections, groups, saved searches, icons, and virtual samples' own name, rating, favourite, colour, notes and version. **Never** a rating, category or tag of a library file; those are only in the session's history.

## Change

1. An undo step carries each sample's uuid. Undo and Redo write only to samples that are still the ones the step changed; the status line says how many were left out; a step with none left is dropped.
2. Removing a library takes its samples out of the selection and its steps out of both histories at once, wherever they are; the order of all other steps, organisation steps included, stays.
3. A chosen row carries its sample's uuid; batch commands take the samples from a check of id and uuid. Going back to a tab leaves out samples and libraries that are gone.
4. Ids of removed samples and deleted virtual samples are never given out again (ADR-0036). No schema change.
5. Removal also clears decoded sounds and paths kept by id, reads the list again at once, and refreshes Library Health, Review Duplicates and Similar when they are open.
6. An open editor refuses to save when its sample is no longer in the library, and is not brought forward for another file.

## Every place that deletes or inserts these rows

Found with `grep -rnE "DELETE FROM (sample_files|virtual_samples)|INSERT INTO (sample_files|virtual_samples)"` over the tree.

| Table | Deletes | Inserts |
|---|---|---|
| `sample_files` | `library::removeLibrary` only; no foreign key cascades into the table (`library_id` and `folder_id` have no delete action) | `Scanner.cpp` (one statement, used for every file); `tools/svault/Synthetic.cpp` (made-up rows for tests and measurements), changed too |
| `virtual_samples` | `deleteVirtualSamplesNow`; Undo of a step that created one (`ChangeSet.cpp` `apply`) | `RecipeStore::create`; Undo or Redo putting a row back under its own id; `app/Main.cpp` (one demonstration row in a new showcase library, left as it was) |

Restoring an organisation backup or importing a collection (`Backup.cpp`, `Collection.cpp`) neither inserts nor deletes a row of either table: it matches the samples that are there, and keeps the rest as "not found". Three statements build the table's name at run time, all in `ChangeSet.cpp` `apply`: one deletes groups of rows (`virtual_slices`, `virtual_recipe_history`), and the other two are the Undo and Redo above; that code refuses `sample_files`.

Tests, prototypes and `tools/phase0`, `tools/repro` and `tools/model-pipeline` write their own rows into databases of their own; they are not changed.

`collection_nodes`, `saved_queries` and `collection_items` ids can be given out again by SQLite too, but every insertion and deletion of them is itself a step of the stored history, undone strictly newest first, so a step always meets the rows it recorded; a node is now compared by uuid as well.

## Other places that keep a sample id

| Place | State |
|---|---|
| Waveform peaks, similarity results, duplicate notes | keyed by the audio's hash, or by size and time: safe |
| Decoded sounds, paths, alias check | by id, in memory: cleared at a removal |
| Library Health, Review Duplicates, Similar | by id, in windows: read again at a removal |
| Menus and questions already open (Add Tag, Category, Add to, Analyse Selected) | hold ids checked when opened; a removed id finds no row and is left out, and cannot belong to another file |
| Export sheet, kit builder | hold ids while they cover the sidebar; a library cannot be removed meanwhile |
| Audition history | ids in the report only; nothing is played or written from it |
| Relocating a library, Recently Deleted | keep rows and ids; nothing to correct |
| A sound already playing | plays to its end from memory after its library is removed |

## Limits

- An id already given to another file before this build first opened the library: the stored step cannot show it (no uuid or path in it).
- An earlier build used afterwards on the same library does not keep ids back: it can give a removed file's id to a new file, and a file it adds and removes itself leaves no trace. This build, used again, gives out no id at or below the floor.
- **The first start with this build** reads the stored organisation history once, before the window opens. During it the person sees what every start shows before the window: the application starting, without a window or a message. With generated steps at the history's 64 MB limit the queries took about 1.0 s together (SQLite 3.53.1 from Python in the cloud workspace, 22 December, shared machine; script `evidence/SV-ENG-005-journal_floor_bench.py`); an ordinary history is far smaller. Later starts read two values.

## Commits

`7728a68a`, `303b5874` (tests, failing first), `42b9ac1c` (correction), `4638351c` (more tests, ADR-0036, this record). The two correction commits say NOT YET BUILT; the results below are of `4638351c`.

## Tests

Linux cloud workspace, shared machine, 22 December 2026. Logs in `evidence/SV-ENG-005-*`.

| Run | Before (`303b5874` = `750bb397` plus the tests) | After (`4638351c`) |
|---|---|---|
| Selection self-test, small library | A and B fail (2 of 52 checks) | 0 of 57 fail |
| Selection self-test, 3,012 real files and 10,000 rows without files | not run | 0 of 60 fail |
| Stored history and ids (`[removed]` in `sv_tests_organisation`) | all 6 cases fail; the unrelated file appears in the collection, in the same session and after a restart | pass, with 4 cases added later (27 cases with `[undo]`, 1,199 assertions) |
| Selection by identity; editor refusing to save | new, not run before | pass |
| Integration self-test | not run | exit 0 |
| Full suite | not run | 818 tests; 4 fail, the four intended gating failures (key/0.3.0, the S-5 harness, its finding H1, `ai_dsp_port_validation_report`) |

Times, one run each, on the message thread, 13,012 samples; "before" is the previous correction's last run:

| | Before (ms) | After (ms) |
|---|---|---|
| Select all | 74 | 87 |
| Rating: edit, Undo, Redo | 49, 27, 28 | 48, 33, 33 |
| Tag: edit, Undo, Redo | 673, 566, 631 | 652, 545, 601 |
| Category: edit, Undo, Redo | 810, 3,496, 871 | 781, 3,393, 860 |
| Scan of 1,000 short files after a removal | 16,474 | 16,015 |

## Not verified

- macOS, and a person using it. The windows left open during a removal (Library Health, Review Duplicates, Similar, an editor being brought forward) were read in the code, not tested; the editor's refusal to save is tested without its window.
- The first-start time with a stored history made by real use.
- The real earlier build on the same library: the test writes what it would write.

## Owner retest

1. Add a small folder as a second library, rate two of its samples and one from your first library, then remove the second library.
2. Press Undo: the rating in your first library goes back; nothing else changes.
3. Add another folder: none of its samples has a rating you did not give.

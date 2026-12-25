# SV-BETA-013: search turned names into filters

**Symptom.** Typing "Test123" set Tempo 118–128 and listed nothing. "808_Bass_01_F" set Note F and hid the file with that name.

**Cause.** `search::parseQueryText` (`modules/sv_search/src/Search.cpp`) split the text into tokens before looking for filters, so "Test123" became "test" and "123" (a tempo) and "808_Bass_01_F" gave "F" (a note). Every filter is required, and most files have no measured tempo or note, so the file itself was hidden.

**Change.**
- The search field is read by a new function, `search::parseTyped` (`TypedQuery.h`). Only whole words become filters. A word that mixes letters and digits, or is joined by "_" or ".", is a name.
- A file whose name is what was typed is never hidden by a filter the text made, and is listed first (`Engine::withExactNames`). What is browsed (library, folder, collection, favourites) still applies.
- Two modes, at the right end of the search field: **Smart** and **Text** (nothing becomes a filter). Quoted text is literal in both.
- Each filter has its own remove mark; its words are then searched as text.
- List view marks results on a drive that is away; "Hide files that are offline" is in the same menu. The other views dim them, as before.
- Typing inside a smart folder narrows it. Before, the words were added to the folder's rules, which could widen it.
- Existing smart folders and saved searches are still read by the old function. Its reading changed in one word, "fx" ([SV-ENG-009](SV-ENG-009.md)); nothing they listed is dropped because of that. New ones that need it are stored as version 3 ([ADR-0035](../../../adr/ADR-0035-stored-query-text-mode.md)).

**What stays a filter.** A number typed as its own word ("amen 170"), a range, "170 bpm", a note typed as its own word ("bass F#"), and category and genre words. Each can be removed.

**A saved "vocal fx" lists fewer files after the first start.** This comes from the corrected categories, not from the search: a plain "FX" is no longer filed under Vocals ([SV-BETA-009](SV-BETA-009.md)). On the test library the saved search goes from 1,501 files to 789.

**Not covered.** A collection shown in its saved order lists offline files (marked) even with "Hide files that are offline" on.

**Screenshots that change.** Every main-window baseline: the search field has the mode control at its right end. The search baseline also has one chip per category and remove marks. None re-captured.

**Commits.** 64fb9a62, 65ad6114, 4f643c40.

**Tests.** `test_typed_query.cpp`: 8 tests (every file found first by its name in both modes; explicit filters still work; removable filters; stored rules list exactly as before). `test_backup_acceptance.cpp`: stored rules of every version written back byte for byte, and a backup with a version 3 rule restored. The reader of 69787c12 refuses version 3 with "the stored query was written by a newer version (query version 3; this version reads 2)". Self-test: 12 of 12 files listed first by name. Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** Anything on a Mac. Speed on the owner's library.

**Owner retest.**
1. Type Test123, then 808_Bass_01_F. The file with that name is first in the list each time.
2. Type "amen 170". Remove the tempo filter with its x; the word is then searched as text.
3. Click Smart at the right end of the search field and choose Text. Nothing you type becomes a filter.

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
- Existing smart folders and saved searches are still read by the old function, unchanged. New ones that need it are stored as version 3 ([ADR-0035](../../../adr/ADR-0035-stored-query-text-mode.md)).

**What stays a filter.** A number typed as its own word ("amen 170"), a range, "170 bpm", a note typed as its own word ("bass F#"), and category and genre words. Each can be removed.

**Not covered.** A collection shown in its saved order lists offline files (marked) even with "Hide files that are offline" on.

**Screenshots that change.** Every main-window baseline: the search field has the mode control at its right end. The search baseline also has one chip per category and remove marks. None re-captured.

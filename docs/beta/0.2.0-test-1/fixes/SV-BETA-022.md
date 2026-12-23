# SV-BETA-022: selecting several samples

State: FIXED on the branch, tests pass on Linux (22 December 2026); not yet run on macOS. Branch `integration-work/fix-A`. Everything here is implementation-reported.

**Symptom (owner).** Shift-click and Command-click did not select. No count, no command on several samples.

**Cause.** Never built. The browser held one row number (`AppModel::selected`), and every command used that row. A row number
names another sample as soon as the list is searched, sorted, rescanned or edited, so it could not be extended safely.

**Change.**
- The selection is a set of sample identities (`app/gui/Selection.h`; the "selection" block of `AppModel.h`), kept through a
  search, a sort, another view, a refresh and the tabs. Browsing something else in the sidebar clears it.
- Click selects one. Command-click adds or takes out. Shift-click selects the range from the last row clicked. Command-A
  selects every result while the browser has the keyboard. Escape clears. Shift with an arrow extends.
- "3 selected" is shown above the list, with how many a search hides ("3 selected, 2 not in this list").
- The row shown in the inspector but not selected by you (the first result of a search, for example) has a thin outline,
  not the selected look. No command on the selection touches it.
- Right-click on the selection: Rating, Favourite, Category, Add Tag, Remove Tag, Add to (a new or existing collection, folder
  or project), Move to / Copy to / Remove in a saved order, Export. Each edit is one transaction and one Undo.
- An edit that also reaches selected samples the list hides says how many it changes and asks first.
- A drag from a selected sample offers all the selected files.

**The outlined row** (shown in the inspector, not selected: at the first launch, or when a search hides the selection). Command-E, Space and
Return act on it, because the inspector shows it. The Pack builder, Export Selection and the right-click edits act on the
selected samples and name or count them. Delete does nothing to it. At the first launch Command-E opens the first sample, as in
the build the owner tested.

**Kept as it was.** A click still selects and plays one sample; arrows, Return, Space, scrolling, the five views, and a drag of
one file. Command-click and Shift-click do not play.

**Commits.** `b45439a1` (model), `8e32fa32` (browser, menu), `977c4fde` (menus, self-test), `276bc20b` (tabs, question before a
hidden edit), `3fd0e4fe`.

**Tests.** The app's `--selection-selftest` (real main window, mouse and key events) and two unit tests, "Selection: ..." in
`tests/unit/test_layout.cpp`. At `8d27fb33` (Linux gui build, 19:42 UTC): the self-test
44 of 44 checks, both unit tests passed, the integration self-test 0 failed. Output: `evidence/A-selftests-8d27fb33.txt`,
`evidence/A-integration-selftest-8d27fb33.txt`.

**Not verified.** Anything on macOS. A drag of several files into Ableton or the Finder (the test checks which files are
offered, not the system's drag). The inspector still edits only the one sample it shows.

**Very large edits: corrected on `integration-work/fix-A2`; one limitation left.** The first version held the window for 1.8 s (a tag) and
3.4 s (a category) on 10,012 samples. This record also said that Undo "takes a similar time". **That was wrong:** I had only timed
the Undo of a rating. Undo of a category on 13,012 samples took 32 to 34 s.

Data path alone, 13,012 synthetic rows, Linux cloud machine, 22 December, `35cccc04` (`sv_tests "Batch edit measurement*"`, with
`SV_BATCH_OLD=1` for the first figures; `evidence/A2-batch-edits-measured.txt`), in ms:

| | Edit, before | Edit, now | Undo, before | Undo, now | Redo, before | Redo, now |
|---|---|---|---|---|---|---|
| Rating | 286 | 41 | 163 | 20 | 164 | 21 |
| Tag | 2,831 | 300 | 2,253 | 232 | 2,465 | 275 |
| Category | 4,248 | 465 | 31,690 | **3,046** | 3,653 | 523 |

In the app, with the window's own refresh, 3,012 real files and 10,000 synthetic rows, `5bae1a1b` (edit / Undo / Redo, ms): rating 49 / 27 / 28,
tag 673 / 566 / 631, category 810 / **3,496** / 871. After each edit's Undo, Redo and Undo, all 3,012 real files had the rating,
favourite, category and tags they had before (53 of 53 checks, `evidence/A2-selection-selftest-5bae1a1b-3012-real-files.txt`).

The run before it (`aec845c3`) failed one check, 1 of 51: 3,242 synthetic rows came back from the category Undo with another category, for example
Dark_Clap_3.wav, percussion before and clap after. No real file did. Undo of a category that was automatic reads the name again, before this change
and now, and the generator gives its rows a category without reading their names. The check now asks this of real files and shows the count for
synthetic rows. For a real library it means: if the naming rules have changed since a file was last read, Undo gives the
category of the present rules.

- **Where the time went.** SQLite wrote the search index out for every sample, at each sample's savepoint and before each statement that can
  abort. Every statement was compiled again for every sample. Undo of a category loaded the vocabulary and searched the
  whole file table once for each sample.
- **What changed.** `db::Batch` (`modules/sv_db`): one transaction, each statement compiled once, no savepoint for each sample, the search
  text written once at the end. Undo of a category reads all the names in one pass. No other thread, no schema change.
- **Same result.** "Batch edits store exactly what editing one sample after another stored: ..." compares every table and every word of
  the search index with a frozen copy of the old code, after edit, Undo, Redo and Undo, with values you set, locked, rejected
  and cleared, in an online, offline, disabled and reference library. "A batch is one transaction: ..." covers failures.
- **Limitation that stays:** Undo of a category change on about 13,000 samples takes 3 to 3.5 s, because it reads all those names again. In
  that time the window does not react and shows no progress. Nothing is lost: it is one transaction, done whole or not at all.
- A category over a locked automatic label is refused by the database, before and now. Nothing in the app locks a label today;
  a test pins that such an edit is refused whole.

In the first measuring run (`8d27fb33`) 9 of the 44 checks failed. They open, drag or export files, and the run's own database shows why: of the first
nine rows, which the test clicks, only the first was a real file; the other eight were synthetic rows in an offline library.
The same self-test, now 50 checks, was then run at `ea7e600a` on 3,012 real files (copies of the 12 generated ones) together with
the 10,000 synthetic rows: **50 of 50**, all 3,012 files unchanged. Times there, on 13,012 rows: select all 86 ms, rating 362 ms, tag 1.9 s,
category 4.1 s. `evidence/A-selection-selftest-ea7e600a-showcase-and-3012-real-files.txt`.

**Screens, for the owner to see.** Seven Phase 1 baselines compared: six identical, all seven within the comparison's limit. One does look
different, `main-grid-search`: a search that hides the sample you selected. Before, the first result took over the selected
look. Now it has only an outline, and "1 selected, not in this list" stands above the list. That is the rule of this correction
(what looks selected is what a command acts on). Before and after: `images/SV-BETA-022-search-baseline-before-after.png`. The
baseline was not re-captured. A selection with its count: `images/SV-BETA-022-two-selected.png`.

**Full suite after the large-edit correction**, `aec845c3` (Linux gui build): 804 tests, the only failures the four intended ones
(`evidence/A2-full-suite-aec845c3.txt`); later commits change only the self-test and records.

**Full suite** at `8d27fb33` (Linux gui build): the only failures are the four intended gating ones. `evidence/A-full-suite-8d27fb33.txt`.

**An unreliable check, corrected (23 December 2026).** "In that state Space and Return play the sample shown" failed in 14 of C's 16
runs on a library of 13,012 real files. The app is right and the check was wrong: in 4 traced failing runs each key started exactly one
sound, the sample shown (`Hit_00006.wav`, 100 ms long), within 20 ms of the key. The check looked at whether something *is playing*, every
100 ms, so the sound had started and ended between two looks. It now asks the engine how many sounds each key started and which, and says
so in its line. No product behaviour changed. Order of events: `evidence/A4-space-return-trace.txt`.
In the combined build `2c4c5923` it passed 8 of 8 times on that library and once on the showcase library, all 69 checks each time. A
changed copy, in which Space played a hidden selected sample and Return played nothing, failed as it must. `evidence/A4-space-return-after.txt`.

**Owner retest.**
1. In All Samples click one sample, Command-click two others: "3 selected" appears. Type a search that hides them, then clear it: the
   same three are still selected.
2. Right-click one of them, choose Rating, five stars: only those three change. Choose Edit > Undo once.
3. Drag one of the three to a Finder folder: all three files are copied.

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

**Known limitation: very large edits stop the window for seconds.** Measured on 10,012 rows (10,000 of them synthetic; one run, the cloud
machine's two shared cores, `8d27fb33`), all on the interface thread: select all 70 ms, rating 312 ms, its Undo 183 ms, a tag 1.8 s,
a category 3.4 s. That is about 0.3 ms a sample for a category, so a few hundred samples are not felt. It is against the aim of
SV-R26 (the window never waits) for thousands.
- What you see in that time: the window does not react and shows no progress; macOS may show its waiting cursor. Then the list
  is redrawn with the change made. Clicks made meanwhile are handled afterwards.
- Nothing is lost: the edit is one database transaction. If it fails, or the app is ended in the middle, no sample is changed.
  When it is done, one Undo takes it all back (which takes a similar time).
- Proposal, not built: edits of more than about 300 samples on a worker, with progress.

In that measuring run 9 of the 44 checks failed. They open, drag or export files, and the run's own database shows why: of the first
nine rows, which the test clicks, only the first was a real file; the other eight were synthetic rows in an offline library.
The same self-test, now 50 checks, was then run at `ea7e600a` on 3,012 real files (copies of the 12 generated ones) together with
the 10,000 synthetic rows: **50 of 50**, all 3,012 files unchanged. Times there, on 13,012 rows: select all 86 ms, rating 362 ms, tag 1.9 s,
category 4.1 s. `evidence/A-selection-selftest-ea7e600a-showcase-and-3012-real-files.txt`.

**Screens, for the owner to see.** Seven Phase 1 baselines compared: six identical, all seven within the comparison's limit. One does look
different, `main-grid-search`: a search that hides the sample you selected. Before, the first result took over the selected
look. Now it has only an outline, and "1 selected, not in this list" stands above the list. That is the rule of this correction
(what looks selected is what a command acts on). Before and after: `images/SV-BETA-022-search-baseline-before-after.png`. The
baseline was not re-captured. A selection with its count: `images/SV-BETA-022-two-selected.png`.

**Full suite** at `8d27fb33` (Linux gui build): the only failures are the four intended gating ones. `evidence/A-full-suite-8d27fb33.txt`.

**Owner retest.**
1. In All Samples click one sample, Command-click two others: "3 selected" appears. Type a search that hides them, then clear it: the
   same three are still selected.
2. Right-click one of them, choose Rating, five stars: only those three change. Choose Edit > Undo once.
3. Drag one of the three to a Finder folder: all three files are copied.

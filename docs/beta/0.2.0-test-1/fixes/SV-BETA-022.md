# SV-BETA-022: selecting several samples

State: RESULT-022. Branch `integration-work/fix-A`. Everything here is implementation-reported.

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

**Kept as it was.** A click still selects and plays one sample; arrows, Return, Space, scrolling, the five views, and a drag of
one file. Command-click and Shift-click do not play.

**Commits.** `b45439a1` (model), `8e32fa32` (browser, menu), `977c4fde` (menus, self-test), `276bc20b` (tabs, question before a
hidden edit).

**Tests.** The app's `--selection-selftest` (real main window, mouse and key events) and two unit tests, "Selection: ..." in
`tests/unit/test_layout.cpp`. Counts: COUNTS-022

**Not verified.** Anything on macOS. A drag of several files into Ableton or the Finder (the test checks which files are
offered, not the system's drag). The time a batch edit takes on thousands of samples: TIME-022. The inspector still
edits only the one sample it shows.

**Screens.** No Phase 1 baseline should change (they show one selected sample): BASELINES-022.

**Owner retest.**
1. In All Samples click one sample, Command-click two others: "3 selected" appears. Type a search that hides them, then clear it: the
   same three are still selected.
2. Right-click one of them, choose Rating, five stars: only those three change. Choose Edit > Undo once.
3. Drag one of the three to a Finder folder: all three files are copied.

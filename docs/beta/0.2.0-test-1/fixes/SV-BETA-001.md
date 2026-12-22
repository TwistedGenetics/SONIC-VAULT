# SV-BETA-001: making groups and collections in a library that has none

State: FIXED on the branch, tests pass on Linux (22 December 2026); not yet run on macOS. Branch `integration-work/fix-A`. Implementation-reported.

**Symptom (owner).** The migrated library showed only the physical libraries; there was no way to make a group, collection or project.

**Cause.** The sidebar's only control for making one was the "+" on a group's heading (`app/gui/Panels.cpp:648` at `69787c12`), and
`AppModel::createNode` needed a parent group. A real library starts with no group; only the demonstration data makes some. The
migration is not at fault: the database and the organisation model always allowed the top level.

**Change.**
- A row that is always in the sidebar, above Libraries: "New group or collection...". It offers Group,
  Collection, Folder, Song project, Sample pack project and Smart folder, and asks for the name in place. Whatever is not a group is placed before the first group: after one it would look like part of it.
- File > New offers the same. A right-click on a sample has Add to > New Collection.
- Nothing is made for you. Opening the app adds no group, so no launch can make a duplicate. No schema change.

**Commits.** `18a431bd` (failing test), `b45439a1`, `8e32fa32`, `977c4fde`, `1ecd0478`, `9ad99295` (migration test), `8d27fb33` (what an empty
collection says).

**Tests.** `--selection-selftest` on a library with no groups: every kind made at the top level, 3 samples dropped on the new
collection, a slice added, the library opened twice more with nothing added. "organisation: SV-BETA-001: ..." on the migrated library of
five released builds (schemas 2, 4, 5, 6, 7). The migration test checks that every old
row is there exactly as before, in the same order, with exactly the added rows beside them. It also alters the name, colour and order key of
an old row and deletes one, on each library that has any, and requires the comparison to report each. (The first version of
the check compared the texts wrongly and failed; no data was lost.) It passed at `8d27fb33`
("organisation: SV-BETA-001: a migrated library of every released schema takes groups, collections, folders, projects and smart folders at the top
level; reopening adds none"), as did every SV-BETA-001 check of the self-test (`evidence/A-selftests-8d27fb33.txt`).

**Not verified.** macOS. A library as large as the owner's.

**Proposal, not built.** A first group named "My projects" could be made on request from an empty sidebar. Not recommended now: the
row does the same without adding anything you did not ask for.

**Screens.** The New row is an addition to the approved organisation sidebar (screen 01): `images/SV-BETA-001-new-row.png`.

**At the size of a real library:** all 50 checks of the self-test passed at `ea7e600a` with 3,012 real files and 10,000 synthetic rows
(`evidence/A-selection-selftest-ea7e600a-showcase-and-3012-real-files.txt`).

**Full suite** at `8d27fb33` (Linux gui build): the only failures are the four intended gating ones. `evidence/A-full-suite-8d27fb33.txt`.

**Owner retest.**
1. In the sidebar click "New group or collection...", choose Collection, type a name.
2. Drag two samples from the browser onto it.
3. Quit and open the app: the collection is there once, with its two samples.

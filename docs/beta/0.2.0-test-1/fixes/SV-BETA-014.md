# SV-BETA-014: double-click opens the sample editor

State: FIXED on the branch, tests pass on Linux (22 December 2026); not yet run on macOS. Branch `integration-work/fix-A`. Implementation-reported.

**Symptom (owner).** Double-clicking a sample did not open the editor.

**Cause.** `Browser::mouseDoubleClick` (`app/gui/Panels.cpp:2171` at `69787c12`) opened the editor only for a virtual sample's row; for a
catalogue sample it deliberately kept Phase 1's behaviour.

**Change.** A double-click on any sample or slice, in every view, opens the editor, as Command-E does. Two quick double-clicks
open one editor. Single click, Space, right-click and drag are unchanged. A missing file gives the same message as Command-E.

**Commits.** `18a431bd` (failing test), `8e32fa32`, `977c4fde`; test corrected in `1ecd0478`.

**Tests.** `--selection-selftest`: a double-click in each of the five views on five different samples, and on a slice in a collection; each
opens one editor on the right sample; single clicks open none. All passed at `d061f7e0` and at `8d27fb33` (`evidence/A-selftests-8d27fb33.txt`).

**The slice check failed in the first run** (19:08 UTC, `3fd0e4fe`, `evidence/A-selection-selftest-3fd0e4fe-first-run.txt`). The fault was in the
test. It made the slice from a sample it had just opened from the browser. Opening a sample that already has a virtual sample
opens that virtual sample (`EditorDocument::open`, as with Command-E), so the slice was already open, and the double-click brought its
window forward instead of opening a sixth. `1ecd0478` makes the slice from a sample no other step opens; the application's code
for double-click was not changed.

**Not verified.** macOS. The first click still plays the sample, as every click does, and it goes on playing when the
editor opens, as with Command-E.

**At the size of a real library:** all 50 checks of the self-test passed at `ea7e600a` with 3,012 real files and 10,000 synthetic rows
(`evidence/A-selection-selftest-ea7e600a-showcase-and-3012-real-files.txt`). An earlier run made only for timing, at `8d27fb33`, failed checks of this entry because the rows it clicked were synthetic, without files
(`SV-BETA-022.md`).

**Full suite** at `8d27fb33` (Linux gui build): the only failures are the four intended gating ones. `evidence/A-full-suite-8d27fb33.txt`.

**Owner retest.**
1. Double-click a sample in List view: the editor opens on it.
2. Do the same in Grid view with another sample.

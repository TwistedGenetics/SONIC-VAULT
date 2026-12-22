# SV-BETA-014: double-click opens the sample editor

State: RESULT-014. Branch `integration-work/fix-A`. Implementation-reported.

**Symptom (owner).** Double-clicking a sample did not open the editor.

**Cause.** `Browser::mouseDoubleClick` (`app/gui/Panels.cpp:2171` at `69787c12`) opened the editor only for a virtual sample's row; for a
catalogue sample it deliberately kept Phase 1's behaviour.

**Change.** A double-click on any sample or slice, in every view, opens the editor, as Command-E does. Two quick double-clicks
open one editor. Single click, Space, right-click and drag are unchanged. A missing file gives the same message as Command-E.

**Commits.** `18a431bd` (failing test), `8e32fa32`, `977c4fde`.

**Tests.** `--selection-selftest`: a double-click in each of the five views on five different samples, and on a slice in a collection; each
opens one editor on the right sample; single clicks open none. COUNTS-014

**Not verified.** macOS. The first click still plays the sample, as every click does, and it goes on playing when the
editor opens, as with Command-E.

**Owner retest.**
1. Double-click a sample in List view: the editor opens on it.
2. Do the same in Grid view with another sample.

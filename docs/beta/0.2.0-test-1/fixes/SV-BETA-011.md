# SV-BETA-011: the pack builder showed the wrong sample

State: FIXED on the branch, tests pass on Linux (22 December 2026); not yet run on macOS. Branch `integration-work/fix-A`. Implementation-reported.

**Symptom (owner).** The Pack builder kept offering 002_FOUND_SOUND_CRACKLE when another sample (26.E.wav) was selected.

**Cause.** Opening the Pack builder tab reset the browser. `MainComponent::showTab` (`app/gui/MainComponent.cpp:128`, the call at 136, at
`69787c12`) called `model.setSource (Source())` for every tab; that ran the All Samples query again and put the selection on its
first row (`AppModel::runQuery`, `AppModel.cpp:397`). The panel then asked for the selected row and got the first sample of the
library. The register suspected a row number in place of an identity; that was so too, but the reset is what made it always
the same sample.

**Change.**
- The tabs no longer change what Browse lists, what is selected or where it is scrolled.
- The export of a selection takes the selected samples by identity. With nothing selected there is nothing to export.
- The panel lists the selected samples by their real file names and folders, says how many will be exported, and has: take one out,
  Clear, and Add or change in Browse. What is listed is what is exported.
- The panel scrolls when it is taller than its place; its list of pack projects was cut off before.

**Commits.** `18a431bd` (failing test), `8e32fa32`, `977c4fde`, `276bc20b`, `3fd0e4fe`, `1ecd0478`.

**Tests.** The owner's case reproduced on the old code: at `18a431bd` (Linux, 22 December 18:59 UTC, `evidence/A-reproduction-18a431bd.txt`) the self-test selects the last sample, opens the tab, and the export is of the first
sample of All Samples: FAIL. On the new code, `--selection-selftest`: the same case; two selected, one added,
one taken out; a real export of two whose files are compared byte for byte with the originals; a cleared selection. All passed at
`8d27fb33` (`evidence/A-selftests-8d27fb33.txt`).

**Not verified.** macOS. ZIP and rate conversion of several samples were not run here.

**At the size of a real library:** all 50 checks of the self-test passed at `ea7e600a` with 3,012 real files and 10,000 synthetic rows
(`evidence/A-selection-selftest-ea7e600a-showcase-and-3012-real-files.txt`). An earlier run made only for timing, at `8d27fb33`, failed checks of this entry because the rows it clicked were synthetic, without files
(`SV-BETA-022.md`).

**Full suite** at `8d27fb33` (Linux gui build): the only failures are the four intended gating ones. `evidence/A-full-suite-8d27fb33.txt`.

**Owner retest.**
1. Select 26.E.wav, open Pack builder: it names 26.E.wav and says 1 sample.
2. Click "Add or change in Browse", Command-click another sample, open Pack builder again: both names are listed.
3. Export: the folder holds those two files.

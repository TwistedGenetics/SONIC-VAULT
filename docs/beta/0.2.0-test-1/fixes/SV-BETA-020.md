# SV-BETA-020: Fit did not show both handles

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** After Fit, a handle at the edge of the sample could not be seen or reached.

**Cause.** With the whole sample in view the End tab was drawn to the right of the End line, outside the view (`WaveformView`, `EditorGui.cpp`).

**Change.** Fit shows the whole sample with a small margin; a tab with no room outside is drawn inside, and one whose line is outside the view waits at the edge ("‹ Start", "End ›"). Fit never changes the region.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** App checks: Fit shows the whole sample with both tabs in view and the region unchanged; at 12 combinations of zoom and place both tabs are in view and can be taken hold of.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS.

**Owner retest.**
1. Zoom in and press Fit: the whole sample and both tabs are visible, and Start and End have the same values as before.

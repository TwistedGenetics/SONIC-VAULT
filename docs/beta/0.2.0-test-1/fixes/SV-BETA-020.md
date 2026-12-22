# SV-BETA-020: Fit did not show both handles

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** After Fit, a handle at the edge of the sample could not be seen or reached.

**Cause.** With the whole sample in view the End tab was drawn to the right of the End line, outside the view (`WaveformView`, `EditorGui.cpp`).

**Change.** Fit shows the whole sample with a small margin; a tab with no room outside is drawn inside, and one whose line is outside the view waits at the edge ("‹ Start", "End ›"). Fit never changes the region.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** PENDING-COUNTS

**Not verified.** macOS.

**Owner retest.**
1. Zoom in and press Fit: the whole sample and both tabs are visible, and Start and End have the same values as before.

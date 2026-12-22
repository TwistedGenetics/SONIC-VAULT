# SV-BETA-006: equal slicing had no count of its own, and sensitivity seemed to do nothing

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Equal slices could not be set to a number, and moving Sensitivity did not visibly change the markers.

**Cause.** At `69787c12` Equal made "as many slices as now" (`modules/sv_editor/gui/EditorWindowA.cpp:1227`): there was no way to give a number. The Sensitivity slider was shown for every method but acted only for Transients (`EditorWindowA.cpp:825`), so with Equal or Beat grid it moved and nothing happened.

**Change.** Equal has 4, 8, 16, 32, 64 and a field for any other number. Sensitivity is shown only for Transients, where the markers follow it. The pads show the page of 16 that holds the selected slice.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** PENDING-COUNTS

**Not verified.** macOS; the choice of transients on the owner's own material.

**Note.** Hand-placed markers are kept, so the total can be more than the number asked for.

**Owner retest.**
1. In Slice choose Equal and click 8, then 32; type 12: the markers match each number.
2. Choose Transients and move Sensitivity: markers appear and disappear.

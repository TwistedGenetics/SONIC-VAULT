# SV-BETA-006: equal slicing had no count of its own, and sensitivity seemed to do nothing

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Equal slices could not be set to a number, and moving Sensitivity did not visibly change the markers.

**Cause.** At `69787c12` Equal made "as many slices as now" (`modules/sv_editor/gui/EditorWindowA.cpp:1227`): there was no way to give a number. The Sensitivity slider was shown for every method but acted only for Transients (`EditorWindowA.cpp:825`), so with Equal or Beat grid it moved and nothing happened. With Transients the value reaches the detector, but the detector's range is narrow (from 4 % to 0.5 % of the strongest hit): in 16 of 24 generated breaks the count is the same at 0 and at 100. That is not corrected here; a wider range is a method question, submitted in `docs/research/slicing/SENSITIVITY-SUBMISSION.md`.

**Change.** Equal has 4, 8, 16, 32, 64 and a field for any other number. Sensitivity is shown only for Transients. When it finds the same transients at 0, 50 and 100, the slicer says "same at any setting". A hit closer than 30 ms to the region start no longer makes a first slice of a frame or two (new detections only). The pads show the page of 16 that holds the selected slice.

**Commits.** `31e72c7b`, `2b7041bd`, `cefe3b04`, `28b8d2fc`, `145848d1`, `042f0bdc`

**Tests.** App checks: 4, 8, 16, 32 and 64 equal slices, 12 typed, 0 refused, one undo step each (`images/fix-equal-64.png`); on generated hits from 0 to -30 dB more sensitivity finds more slices; on the showcase break the window says "same at any setting" (`images/fix-same-at-any-setting.png`). First slice: a hit 0 frames, 1 frame or 29 ms after the region start stays in the first slice, at 30 and 31 ms it starts its own; stored and hand-placed markers do not move, and a stored edit opens with exactly its stored markers.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS; the choice of transients on the owner's own material.

**Note.** Hand-placed markers are kept, so the total can be more than the number asked for.

**Owner retest.**
1. In Slice choose Equal and click 8, then 32; type 12: the markers match each number.
2. Choose Transients and move Sensitivity: markers appear or disappear, or the slicer says "same at any setting".

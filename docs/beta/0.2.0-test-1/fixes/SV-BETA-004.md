# SV-BETA-004: slice markers could not be edited on the waveform

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Slice markers could not be added, moved or removed with the mouse, and the numbers were hard to read.

**Cause.** The markers were only drawn; no mouse action was connected to them (`WaveformView`, `EditorGui.cpp`), and the controller had no command to move one.

**Change.** Double-click adds a marker, drag moves it between its neighbours, right-click offers Remove and Play. Numbers are larger and thinned when crowded, the selected slice is highlighted, and each action is one undo step.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** App checks: add by double-click, move by number and by line, stop at the neighbour, Remove, Undo and Redo (`images/fix-slices.png`). The right-click menu's action is tested, not the opening of the menu.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS.

**Note.** Markers placed by hand are kept when slices are found again, so the total can be more than the number asked for.

**Owner retest.**
1. In Slice, double-click the waveform: a marker appears. Drag it: it moves.
2. Right-click it and choose Remove. Press Command-Z: it is back.

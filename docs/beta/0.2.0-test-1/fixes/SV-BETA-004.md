# SV-BETA-004: slice markers could not be edited on the waveform

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Slice markers could not be added, moved or removed with the mouse, and the numbers were hard to read.

**Cause.** The markers were only drawn; no mouse action was connected to them (`WaveformView`, `EditorGui.cpp`), and the controller had no command to move one.

**Change.** Double-click adds a marker, drag moves it between its neighbours, right-click offers Remove and Play. Numbers are larger and thinned when crowded, the selected slice is highlighted, and each action is one undo step.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** PENDING-COUNTS

**Not verified.** macOS.

**Note.** Markers placed by hand are kept when slices are found again, so the total can be more than the number asked for.

**Owner retest.**
1. In Slice, double-click the waveform: a marker appears. Drag it: it moves.
2. Right-click it and choose Remove. Press Command-Z: it is back.

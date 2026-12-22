# SV-BETA-003: the white Start and End tabs could not be dragged

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** The white tabs did not react to the mouse.

**Cause.** At `69787c12` only the line could be grabbed, within 4 pixels (`WaveformView::mouseDown`, `modules/sv_editor/gui/EditorGui.cpp:519`); the tabs beside it were drawn (`paintTags`) but did not take the mouse.

**Change.** The whole tab and the line are the handle, with a resize cursor and highlight. The point grabbed stays under the mouse; zero-crossing Snap and sample accuracy are unchanged, but the sample's own first and last positions can be reached with Snap on. One drag is one undo step.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** PENDING-COUNTS

**Not verified.** macOS; a trackpad.

**Owner retest.**
1. Drag the white Start tab, then the End tab: each follows the mouse.
2. Press Command-Z once: the last drag is undone.

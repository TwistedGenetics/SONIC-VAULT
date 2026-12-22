# SV-BETA-003: the white Start and End tabs could not be dragged

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** The white tabs did not react to the mouse.

**Cause.** At `69787c12` only the line could be grabbed, within 4 pixels (`WaveformView::mouseDown`, `modules/sv_editor/gui/EditorGui.cpp:519`); the tabs beside it were drawn (`paintTags`) but did not take the mouse.

**Change.** The whole tab and the line are the handle, with a resize cursor and highlight. The point grabbed stays under the mouse; zero-crossing Snap and sample accuracy are unchanged, but the sample's own first and last positions can be reached with Snap on. One drag is one undo step.

**Commits.** `31e72c7b`, `2b7041bd`

**Tests.** App checks: the End tab dragged by its corner, back to the last frame, Start with Snap on a zero crossing, 7 pixels = 7 frames when zoomed in, the resize cursor, one undo step for each drag.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS; a trackpad.

**Owner retest.**
1. Drag the white Start tab, then the End tab: each follows the mouse.
2. Press Command-Z once: the last drag is undone.

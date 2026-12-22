# SV-BETA-016: drag the edited sound out of the editor

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** The edited sound could not be dragged to Finder or a DAW.

**Cause.** Not built: at `69787c12` the tile's drag was an in-app one to the sidebar (`app/gui/EditorHost.cpp:120`); nothing turned it into a file.

**Change.** The tile, dragged out of the app, hands over a finished 24-bit WAV of the current edits, unsaved ones included. With a refused stage there is no file, and the stage is named.

**Commits.** `d67ceecc`

**Tests.** App checks: the file handed over has the unsaved edits at 24 bit; a newer edit is another file; closing the editor deletes nothing. It uses the same renderer and writer as Export Audio.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** The drag itself outside the app, on macOS and in every DAW: it cannot be tested here. No compatibility with any DAW is claimed.

**What is kept.** The files are made in the app's own folder, "Dragged Audio". The app never deletes them, because a DAW may keep using the file from there. Export Audio… is the way to choose the place.

**Owner retest.**
1. Change a sample, do not save, and drag the tile to the Desktop: a WAV appears and sounds like the edit.
2. Drag it to a track in your DAW and say what happens.

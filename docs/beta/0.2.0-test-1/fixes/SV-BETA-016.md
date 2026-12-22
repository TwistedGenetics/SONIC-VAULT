# SV-BETA-016: drag the edited sound out of the editor

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** The edited sound could not be dragged to Finder or a DAW.

**Cause.** Not built: at `69787c12` the tile's drag was an in-app one to the sidebar (`app/gui/EditorHost.cpp:120`); nothing turned it into a file.

**Change.** The tile, dragged out of the app, hands over a finished 24-bit WAV of the current edits, unsaved ones included. With a refused stage there is no file, and the stage is named.

**Commits.** `d67ceecc`

**Tests.** PENDING-COUNTS

**Not verified.** The drag itself outside the app, on macOS and in every DAW: it cannot be tested here. No compatibility with any DAW is claimed.

**What is kept.** The files are made in the app's own folder, "Dragged Audio". The app never deletes them, because a DAW may keep using the file from there. Export Audio… is the way to choose the place.

**Owner retest.**
1. Change a sample, do not save, and drag the tile to the Desktop: a WAV appears and sounds like the edit.
2. Drag it to a track in your DAW and say what happens.

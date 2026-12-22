# SV-BETA-002: stereo width was not heard

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Changing Width made no audible difference in the editor.

**Cause.** The width calculation itself is right (measured below). Two faults hid it. (a) `EditorHost` rendered a sound only when Play was pressed: moving Width, or switching between A and B, while playing changed nothing until the next Play. (b) When a stage was refused, as width is on a mono sample, Play fell back to the untouched original without saying so on the transport; after the refused stage was removed the window stayed on "B Original". Adding the stage starts at 100 %, which is no change. That these are what the owner heard is likely, not proven.

**Change.** Edits and A/B are heard while playing (after a pause of 0.12 s in the movement). Width at 100 % says "no change". A refused stage is named for as long as it is refused, with the sentence that Play and the keys give the ORIGINAL until it is switched off; the transport's position line says "original" or "processed". Export, Save As and dragging out are refused with the stage named.

**Commits.** `31e72c7b`, `2b7041bd`, `3f523e12`

**Tests.** PENDING-COUNTS `test_width_paths.cpp`: four signals of known mid and side (mid only, side only, both, uncorrelated) at 0, 50, 100, 150 and 200 % and bypassed, through the editor's commands, the preview and the exported 32-bit float file.

**Not verified.** macOS; listening. DSP-Lab's independent measurement of the same files is workstream D's.

**Owner retest.**
1. Open a stereo sample, add Width, press Play and move Width to 0 % and to 200 % while it plays: the image narrows to the middle and widens.
2. Switch A/B while it plays: the change is heard at once and the position line says original or processed.
3. Add Width to a mono sample: the window says that it cannot be applied, and that you hear the original.

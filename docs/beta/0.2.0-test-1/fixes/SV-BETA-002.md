# SV-BETA-002: stereo width was not heard

> **Correction, 23 December 2026 (D-59).** The owner still heard no significant difference in `3e40c8d6`. One statement below was **false**: "Edits and
> A/B are heard while playing (after a pause of 0.12 s in the movement)".
> - **What was wrong:** while the Width box was dragged with the mouse, the sound did not change at all. The value was set only when the mouse was
>   let go. The same held for every box of the rack: gain, fades, tension, equaliser, vintage and pitch.
> - **Why the test did not see it:** it sent the finished command `width 0` and never dragged the box. The pause of 0.12 s was real, but nothing reached it
>   during a drag. A check in the window gallery even required the old behaviour ("sets 4,410 frames once, on release").
> - **"A/B are heard" was also incomplete:** with the keys playing slices, B (Original) played the processed slice.
> - **Our first correction (`05d7b15f`) was itself not enough:** a drag without a stop was still silent until it stopped. The sound now follows about eight
>   times a second, and the exchange of the sound no longer swells it (ADR-0038).
> - **What holds:** the calculation, the preview, the export, bypass and the refusal on one channel. They are now measured at the device's two channels.
>
> Cause, correction, numbers and limits: [STEREO-WIDTH-ROOT-CAUSE.md](../STEREO-WIDTH-ROOT-CAUSE.md). **Not closed:** it waits for the reviewer and
> for the owner's retest.

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Changing Width made no audible difference in the editor.

**Cause.** The width calculation itself is right (measured below). Two faults hid it. (a) `EditorHost` rendered a sound only when Play was pressed: moving Width, or switching between A and B, while playing changed nothing until the next Play. (b) When a stage was refused, as width is on a mono sample, Play fell back to the untouched original without saying so on the transport; after the refused stage was removed the window stayed on "B Original". Adding the stage starts at 100 %, which is no change. That these are what the owner heard is likely, not proven.

**Change.** Edits and A/B are heard while playing (after a pause of 0.12 s in the movement). Width at 100 % says "no change". A refused stage is named for as long as it is refused, with the sentence that Play and the keys give the ORIGINAL until it is switched off; the transport's position line says "original" or "processed". Export, Save As and dragging out are refused with the stage named.

**Commits.** `31e72c7b`, `2b7041bd`, `3f523e12`, `cefe3b04`, `c55ad8c4`

**Tests.** `test_width_paths.cpp`, four signals of known mid and side at 0, 50, 100, 150 and 200 %: side energy -infinity, -6.0206, 0, +3.5218 and +6.0206 dB, mid 0.0000 dB, as expected; the preview and the exported 32-bit float file are the same sample for sample; bypass gives the input back. At a 48 kHz device the side keeps its level within 0.01 dB at 1, 10 and 20 kHz, and is 3 dB down (within 0.1 dB) at 21,609 Hz, where the converter documents it. App checks on a generated stereo sample: a width set while playing is heard in place, A plays the edit, B the original. On a mono sample: refused by name in play, keys and export, and the window says ORIGINAL (`images/fix-refused-stage.png`). First run, 19:35: 7 app checks and 4 assertions failed (`evidence/B-first-run-failures-1935.txt`): the showcase has no stereo sample, one 48 kHz check assumed no loss at the band's edge, two checks of 006 were wrong. The tests were corrected; the edge is now tested against the converter's documented response.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS; listening. DSP-Lab's independent measurement of the same files is workstream D's.

**Owner retest.**
1. Open a stereo sample, add Width, press Play and move Width to 0 % and to 200 % while it plays: the image narrows to the middle and widens.
2. Switch A/B while it plays: the change is heard at once and the position line says original or processed.
3. Add Width to a mono sample: the window says that it cannot be applied, and that you hear the original.

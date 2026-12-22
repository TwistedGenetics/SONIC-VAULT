# SV-BETA-018: a root note could not be set when the field was empty

**Symptom.** Changing C3 to F1 worked; setting a root note on an FX sample with an empty field did not.

**Cause.** Found by reading the code; the test results below say what was reproduced.
1. `Inspector.cpp` `commit()` refused a note without an octave ("F") in silence: it emptied the field and said nothing. An empty field often shows a hint such as "F, octave not known", which invites typing just "F".
2. `setSample()` kept the text of a field that still had the focus when another sample was selected, and a later commit saved it to the new sample.

"F1" typed in an empty field was accepted by the old code as far as it can be read. If the owner typed "F1" exactly, this correction may not be the whole answer: please say so in the retest.

**Change.** `NoteEntry.h` reads the note or returns the reason. The reason is shown under the field and the text stays. Notes outside the MIDI range are refused instead of being moved to the nearest one. Text typed before choosing another sample is saved for the sample it was typed for. Escape puts the stored value back. Clear and Reset are in the field's menu, as before.

**Commits.** c8e6dd1d.

**Tests.** `test_owner_findings.cpp`: a typed note is read, or refused with the reason. Self-test: F1 in an empty field is saved as yours; "F" alone gives a reason and stays in the field; a note typed before choosing another sample goes to the right one; Clear, Reset and Undo. Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** That this is the exact fault the owner saw: it was not reproduced with "F1". Anything on a Mac.

**Owner retest.**
1. Select an FX sample with no root note, type F1 in Root note and press Return. F1 stays.
2. Type only F. A line under the field asks for the octave.
3. If F1 is still not saved, tell us the file name and what the field showed.

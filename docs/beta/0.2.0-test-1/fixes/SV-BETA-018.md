# SV-BETA-018: a root note could not be set when the field was empty

**Symptom.** Changing C3 to F1 worked; setting a root note on an FX sample with an empty field did not.

**Cause.** Found by reading the code; the test results below say what was reproduced.
1. `Inspector.cpp` `commit()` refused a note without an octave ("F") in silence: it emptied the field and said nothing. An empty field often shows a hint such as "F, octave not known", which invites typing just "F".
2. `setSample()` kept the text of a field that still had the focus when another sample was selected, and a later commit saved it to the new sample.

"F1" typed in an empty field was accepted by the old code as far as it can be read. If the owner typed "F1" exactly, this correction may not be the whole answer: please say so in the retest.

**Change.** `NoteEntry.h` reads the note or returns the reason. The reason is shown under the field and the text stays. Notes outside the MIDI range are refused instead of being moved to the nearest one. Text typed before choosing another sample is saved for the sample it was typed for. Escape puts the stored value back. Clear and Reset are in the field's menu, as before.

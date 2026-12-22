# SV-BETA-008: conflicting root notes

**Symptom.** Samples whose name says F showed C3, the sampler note stored in the file.

**Cause.** By design (SV-R41, E-84) the sampler note in the file comes before the measured pitch. The inspector showed only the winner and, on a conflict, a sentence. There was nothing to accept.

**Change.** The Info tab lists each piece of evidence on its own row: **In the file** (the key a sampler maps it to; not a measured pitch), **File name**, **Folder**, **Measured** (Hz and MIDI number) and **Suggested** (the method's name). **Accept** makes a row's value yours, in one undo step. **Reject** on a suggestion records your answer and changes no value. Tempo and key suggestions have the same buttons. Nothing is applied until you accept it. The order of evidence and the pitch methods are unchanged.

**Inspector text.** Format, Location, the Analysis tab's values and the suggestions take the lines they need instead of being cut.

**Limit.** Suggested rows appear only for files the suggestion pass has measured (Library › Measure Suggestions, D-11). The Measured row comes from the normal analysis.

**Screenshots that change.** Baselines that show the Info or Analysis tab. None re-captured.

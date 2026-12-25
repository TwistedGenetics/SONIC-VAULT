# SV-BETA-008: conflicting root notes

**Symptom.** Samples whose name says F showed C3, the sampler note stored in the file.

**Cause.** By design (SV-R41, E-84) the sampler note in the file comes before the measured pitch. The inspector showed only the winner and, on a conflict, a sentence. There was nothing to accept.

**Change.** The Info tab lists each piece of evidence on its own row: **In the file** (the key a sampler maps it to; not a measured pitch), **File name**, **Folder**, **Measured** (Hz and MIDI number) and **Suggested** (the method's name). **Accept** makes a row's value yours, in one undo step. **Reject** on a suggestion records your answer and changes no value. Tempo and key suggestions have the same buttons. Nothing is applied until you accept it. The order of evidence and the pitch methods are unchanged.

**Inspector text.** Format, Location, the Analysis tab's values and the suggestions take the lines they need instead of being cut.

**Limit.** Suggested rows appear only for files the suggestion pass has measured (Library › Measure Suggestions, D-11). The Measured row comes from the normal analysis.

**Screenshots that change.** Baselines that show the Info or Analysis tab. None re-captured.

**Commits.** be55da35, 64fb9a62, c8e6dd1d, 12b4bcb7.

**Tests.** `test_owner_findings.cpp`: evidence kept apart and answers changing no value; values you set surviving reclassification, a full rescan, changed audio and new suggestions. Self-test: Accept makes the measured pitch yours, Undo takes it back. Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** Anything on a Mac. The owner's own C3/F1 files.

**Owner retest.**
1. Select a sample whose name and root note disagree, and open the Info tab. You see what the file says, what the name says and what was measured, each on its own row.
2. Press Accept beside the right one. It becomes your value; Undo takes it back.
3. Rescan the folder. Your value is still there.

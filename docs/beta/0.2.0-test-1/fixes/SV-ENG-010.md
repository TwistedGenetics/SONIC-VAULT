# SV-ENG-010: the note behind a root note stayed after Reset

**Found by** workstream D, with a library made by the owner's build.

**Symptom.** Set a root note, let the names be read again (a rescan, or the one-time update), then press Reset: the old note could stay in the list and in the note filter.

**Cause.** `resolveSample` (`modules/sv_library/src/Resolve.cpp`) also keeps a note without an octave, `pitch_class`. It took a root note the person had set as evidence for it and copied its source. The row then counted as the person's and was never worked out again. In the test library the one-time update of the earlier code did this to 2 files.

**Change.**
- The derived note comes from the file's own evidence only (its name, its sampler data, the measured pitch). The person's root note is shown itself whenever there is one.
- A row left by an earlier build is removed and worked out again by the one-time update. It stays when it is locked or when the person set the pitch class itself. The library's guard for the person's values is unchanged.
- No other value is derived from another in this way: tempo, key, one-shot and variation each use evidence of their own.

**An error on the way.** The first correction (4463bcd2) changed such a row in place. The guard refuses that, and the one-time update would have stopped. Its own test found it before any candidate was made; 138c4aa8 corrects it.

**Results** (implementation-reported, development workspace, Linux).
- All 70 root notes set or cleared by the person in the test library are unchanged by the update.
- An update with 201 such rows among 3,000 files, killed twice and started again, ends as an uninterrupted one.
- The tests of Reset and of the rows left by an earlier build fail without their corrections.
- `sv_tests` at c90fa0e6: 216 passed, 2 skipped, 0 failed of 218.

**Commits.** b3f70437, 4463bcd2, 89b4b6fd, 138c4aa8.

**Not verified.** Anything on a Mac.

**Owner retest.**
1. Select a sample, set its root note to F1, then rescan its folder.
2. Press Reset. The list and the Info tab show the automatic note again, or none.

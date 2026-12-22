# SV-BETA-010: duplicate results easy to find, a library-wide review, and odd similarity scores

State: RESULT-010. Branch `integration-work/fix-E`. Implementation-reported. Also builds owner item 3 = b (D-58).

**Symptom (owner).** Exact duplicates were found correctly but hard to locate in the Similar tab; there was no practical library-wide review;
short samples scored as very similar to much longer, unrelated recordings.

**Causes.**
1. The tab put "Compare by", a paragraph and the experimental switch before the duplicates (`app/gui/SimilarPanel.cpp:88` to `:153` at
   `69787c12`), and never said in words whether there were any.
2. The rail and Library Health list identical files only, as a flat list; nothing showed groups, or files with the same audio, library-wide.
3. The similarity score has no length in it and reads only about the first 10 seconds. Full account and measurements:
   [LENGTH-MISMATCH-SUBMISSION.md](../../../research/similarity/LENGTH-MISMATCH-SUBMISSION.md).

**Change.**
- The Similar tab starts with the answer ("1 identical file, 1 more with the same audio" or "No duplicates of this file"), then each copy with
  its library, folder, drive state, Listen, Show in Browser and Reveal, and "Review all duplicates".
- Library > Review Duplicates: groups of identical files and, apart from them, of same audio; search; Listen, Show in Browser, Open in Editor,
  Reveal in Finder; "Keep this one", a note to yourself. No button deletes, moves or replaces a file. Near duplicates are never listed there.
- Item 3 b: near duplicates, repitched copies and other notes are off by default behind one switch; the tab says what is hidden and why. With it
  off they are not looked for either. A choice already saved is kept, on or off.
- The six classes each have their own place in the tab. The text under "Compare by" now says that length is not compared.
- **Not changed:** the exact duplicate queries, every score and every threshold. The length correction is a submission to the reviewer.

**Where the note is kept.** In the library database's existing `app_meta` table (no schema change), so a database backup has it.

**Commits.** COMMITS-010

**Tests.** COUNTS-010

**Not verified.** macOS. The owner's own short and long pairs. Speed on a library of hundreds of thousands of files. Library Health counts
identical files in disabled libraries too; the review does not, so the two numbers can differ.

**Owner retest.**
1. Select a sample you know has a copy and open the Similar tab: the first box says so, and the copies are listed under it.
2. Choose Library > Review Duplicates, pick a group, press Keep this one, close and reopen it: the note is still there.
3. In the Similar tab, "Experimental suggestions" is off and says what it hides (unless you had set the switch yourself).

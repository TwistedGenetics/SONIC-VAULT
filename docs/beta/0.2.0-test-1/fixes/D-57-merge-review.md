# D-57: findings of the review of the merged tree (22 December 2026)

Found by reading 750bb397. Corrected on `integration-work/fix-C2`.

| | Cause | Change |
|---|---|---|
| 1. "Add to" left out virtual samples and said nothing | `Browser::selectionMenu` (`app/gui/Panels.cpp`) passed the ids of original samples only | Originals and virtual samples go in, in the order they were chosen; it also works with virtual samples alone. If something selected cannot go, the menu says "Add to (3 of 4)" |
| 2. Analyse Selected Samples was slow to start | `AppModel::measureSamples` searched the whole list for each id | A set |
| 3. Right-click on a large selection was slow | `AppModel::tagsOf` ran one query for each sample | One query for the selection |
| 4. A drag asked the disk about every file, on the message thread | `Browser::filesToDrag` | See below |
| 5. Accept could say "could not be saved" after the value had changed, with no Undo step | `AppModel::acceptReview` wrote the value and the answer in two transactions | One transaction round both |

**The rule for a drag.** The library is asked, not the disk. Files it knows to be offline or missing are left out, and so are virtual samples, which have no file yet. The status line then says, for example, "Dragging 2 of 5: 1 is offline or missing; 2 are virtual samples with no file yet (export makes one)".

**Limit.** A file deleted or moved since the last scan is still offered; the program it is dropped on has to report it. Before, such a file was left out without a word.

@@RESULTS@@

**Commits.** 80612e67 (checks and timings), fbc950b0 (corrections), f2266d1d (check 5 corrected).

**Not verified.** Anything on a Mac, including a real drag to Finder or a DAW. The self-test asks for the list of files; it does not perform a drag. Times on the owner's computer.

**Owner retest.**
1. In a collection, select samples and slices together, right-click, and choose Add to › New Collection. All of them are in it.
2. Select everything and drag it to a Finder window. If something is left out, the line at the bottom says what and why.

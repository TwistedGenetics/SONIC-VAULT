# Review 10: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`d8ef0f72`), accepted by the owner in D-70. The review's own text wins. Reviews 08 and 09 stay in force except where Review 10 changes them.

| # | Requirement | State |
|---|---|---|
| **Mac build** | | |
| R10-M1 | One macOS-only run of `e8ccb518`, no second workflow, no automatic retry | run 286, started 30 December 09:42 UTC |
| R10-M2 | B, 1.1, filter and shaper absent; database 14, recipe 1.0 | checked on the commit before the start |
| R10-M3 | Mac self-tests pass **before** delivery: golden hashes, Undo and Quit, several editors, question focus, covered field, exchange. A failed candidate is not handed over as ready | open |
| R10-M4 | A mismatch of the Akai hashes blocks delivery until reviewed | open |
| R10-M5 | Checklist corrected (steps 4, 6, 8, 9 to 16), comments, build, device and sample rate | done |
| **Akai** | | |
| R10-A1 | L1, L3, A4, A6 stay FAIL. L1 is a documented character; L3 a scoped exception for this diagnostic only | kept |
| R10-A2 | The exact near-tie sounds in the evidence that compares platforms | the build is fixed at `e8ccb518` and does not hold them; in work for the next one |
| R10-A3 | Before a release: a fixed rule for ties, the same on every platform. If it changes `/1`, a new method version | in work |
| R10-A4 | Later polish: tooltip for Length ratio and Cycle units | in work |
| **Slices (B), isolated** | | |
| R10-B1 | Every connection that can write is guarded; real readability is checked, not only the version; damaged state fails closed | in work |
| R10-B2 | `EditorHost::saveNow` saves break and markers in one transaction | in work |
| R10-B3 | Save as New Sample finished in the app; app tests, sanitizer, platforms, before 1.1 is ever switched on | in work |
| R10-B4 | `tg.slicefit/2`, with new held-out sounds registered first; the old generator stays as a stress set; a second set without the cut-off kick; gap and repeat judged apart; B5 `/1` stays FAIL | in work |
| **Filter, shaper** | | |
| R10-D1 | T9's source condition in the addendum, from now on; the 48 of 672 failure stays recorded; no zeroing of source values | in work |
| R10-D2 | Merge into the **next** joint candidate, hidden and with creation blocked; no dropped stages, no new recipe versions | in work |
| R10-D3 | Real older apps by window: saves, packs, exports; interface regression; sanitizers | in work |
| R10-D4 | Before controls are visible: approved design, real-time behaviour, headroom guidance, reliable clip display | open |

No further paid run without the owner's approval. SV-ENG-045, 049, 050 open; 040, 041 watched; 046, 047 until the Mac.

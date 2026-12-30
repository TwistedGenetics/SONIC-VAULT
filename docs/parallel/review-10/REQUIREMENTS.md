# Review 10: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`d8ef0f72`), accepted by the owner in D-70. The review's own text wins. Reviews 08 and 09 stay in force except where Review 10 changes them.

| # | Requirement | State |
|---|---|---|
| **Mac build** | | |
| R10-M1 | One macOS-only run of `e8ccb518`, no second workflow, no automatic retry | done once: [run 286](../../beta/0.2.0-test-1/RUN-286.md) |
| R10-M2 | B, 1.1, filter and shaper absent; database 14, recipe 1.0 | checked on the commit before the start |
| R10-M3 | Mac self-tests pass **before** delivery: golden hashes, Undo and Quit, several editors, question focus, covered field, exchange. A failed candidate is not handed over as ready | **FAILED: 19 checks in 3 self-tests. On hold, DMG not delivered.** Golden hashes, Undo and Quit, covered field and exchange passed |
| R10-M4 | A mismatch of the Akai hashes blocks delivery until reviewed | 39 of 39 identical |
| R10-M5 | Checklist corrected (steps 4, 6, 8, 9 to 16), comments, build, device and sample rate | done |
| **Akai** | | |
| R10-A1 | L1, L3, A4, A6 stay FAIL. L1 is a documented character; L3 a scoped exception for this diagnostic only | kept |
| R10-A2 | The exact near-tie sounds in the evidence that compares platforms | in the next candidate `integration-work/d70-mac`; the test fails if a platform differs |
| R10-A3 | Before a release: a fixed rule for ties, the same on every platform. If it changes `/1`, a new method version | ties explained; prototype `/2` in the test tree only; decision asked in [package 11](../review-11/README.md) |
| R10-A4 | Later polish: tooltip for Length ratio and Cycle units | done in `d70-mac` |
| **Slices (B), isolated** | | |
| R10-B1 | Every connection that can write is guarded; real readability is checked, not only the version; damaged state fails closed | done, Linux (`94d074d9`) |
| R10-B2 | `EditorHost::saveNow` saves break and markers in one transaction | done, Linux |
| R10-B3 | Save as New Sample finished in the app; app tests, sanitizer, platforms, before 1.1 is ever switched on | works in a test build on Linux; sanitizer and platforms open |
| R10-B4 | `tg.slicefit/2`, with new held-out sounds registered first; the old generator stays as a stress set; a second set without the cut-off kick; gap and repeat judged apart; B5 `/1` stays FAIL | done: natural set PASS 8 of 8, stress set **FAIL** 6 of 8 |
| **Filter, shaper** | | |
| R10-D1 | T9's source condition in the addendum, from now on; the 48 of 672 failure stays recorded; no zeroing of source values | done |
| R10-D2 | Merge into the **next** joint candidate, hidden and with creation blocked; no dropped stages, no new recipe versions | done, `integration-work/d70-next` `0474e3e3` |
| R10-D3 | Real older apps by window: saves, packs, exports; interface regression; sanitizers | done, [D70-D.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-next/docs/research/editor/D70-D.md); offline time check **FAIL** once |
| R10-D4 | Before controls are visible: approved design, real-time behaviour, headroom guidance, reliable clip display | open |

No further paid run without the owner's approval. SV-ENG-045, 049, 050 open; 040, 041 watched; 046, 047 until the Mac.

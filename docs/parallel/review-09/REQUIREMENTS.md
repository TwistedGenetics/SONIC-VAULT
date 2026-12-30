# Review 09: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`7cf92e5c`), accepted by the owner in D-69. The review's own text wins. Review 08 stays in force except where Review 09 changes it for the future.

**Verdict: conditional GO to ask Jamie for one diagnostic Mac build, after the preflight. Not a release. Package B stays out, recipe 1.1 stays off.**

| # | Requirement | State |
|---|---|---|
| **Akai** | | |
| R9-A1 | Original A4/V2 and A6/V4 results stay FAIL and visible (78 of 126, worst 86 cents; 2.56 dB) | kept; run again with the same numbers |
| R9-A2 | Versioned addendum published **before** new measurements, Classic Akai modes only; transparent criteria unchanged | done |
| R9-A3 | Pitch inside the cycles within 1 cent; estimator checked on known detunes; phase-aware fit over several interiors for short cycles; coverage and unmeasurable cases reported | done; pitch inside the cycles passes, 0 ERROR; 232 of 900 short samples not measurable |
| R9-A4 | Whole-output pitch, sidebands and worst cases per mode, rate, ratio, cycle, against the original; new sounds, short samples | done |
| R9-A5 | Level: 1 dB from the second cycle on (Classic, Revised), Hard reported; first pair measured apart against the original, not worse than it | first pair equals the original. **L1 (level) and L3 (end) FAIL**, for the reviewer |
| R9-A6 | Tail gaps above ×1 documented, output unchanged; loop boundaries confirmed | done |
| R9-A7 | Owner sees and approves the added controls; owner listens before any acceptance | **open: the owner** |
| **Slices (B), isolated** | | |
| R9-B1 | No marker may point to a sample whose current recipe is 1.1: enforced in the transaction on every path (write, link, restore, import, copy, version, Undo/Redo, delete/restore, races) | done |
| R9-B2 | Save as New Sample is unlinked and changes nothing else; unreadable recipes and invalid links fail closed | done in the library; the editor's offer is not built |
| R9-B3 | Full gate again with the real apps `3e40c8d6` and `44b401ff`, bypass attempts, meaning compared and not only rows; also Akai recipe 1.0 with an older renderer | **passes on Linux**, for the reviewer |
| R9-B4 | B disconnected, `writeSchema11` off, nothing in a real library, until reviewed | kept |
| R9-B5 | B5 stays FAIL. New versioned onset instrument, one-to-one matching, qualified on unprocessed dense breaks (0.95 recall, one extra per seven hits), then new held-out sets, once | instrument qualified; **B5 FAILS** at ×1.1 and ×1.25 on dense breaks |
| **Filter and shaper** | | |
| R9-D1 | `tg.svf/1`: F1 to F15 stand; F8 only for its tested case, headroom sweep; F7 decay bound from the worst corner; no hidden limiter | built, passes on Linux; exact silence is slow, for the reviewer |
| R9-D2 | `tg.transient/1`: T1 to T15 frozen before code; separate independent sounds; windows, floor, settling, end padding written down; honest text about quiet material near a loud hit | built, passes on Linux; one added check fails as written, for the reviewer |
| R9-D3 | Both on their own branch, not in the Mac build, own evidence and acceptance | kept |
| R9-D4 | Exchange: equal power stays for pitch and A/B, equal gain for crop; +3.01 dB documented; correlated full-scale case tested; stretch place is nominal, documented; cropped-away place, rapid changes, loops, ended voices confirmed | done on Linux |
| **Undo, Quit** | | |
| R9-U1 | A test for a changed source: bytes, refusal, conflicts, no other writes | done |
| R9-U2 | SV-ENG-046 and 047 open until a Mac has run them | open |
| **Preflight for the Mac build** | | |
| R9-P1 | SV-ENG-049 examined on the candidate and, where practical, on the accepted build, same conditions: window, focus, question, target, library before and after. No cure by waiting | **done, cause proven on Linux** |
| R9-P2 | Focused checks with several editors, windows known to be ready, database assertions. Any wrong recipe, link, loss, close or write after Cancel: HOLD | done, no wrong state |
| R9-P3 | B absent, 1.1 off, Akai recipes safe in the older app, changed source, smoke tests; exact commit, difference since the tested tree, affected checks again | done: `e8ccb518` |
| R9-P4 | Time section picture and limits to the owner; then ask for **one** build | picture and limits prepared; **the owner is asked** |

Still open and watched: SV-ENG-045, 040, 041; Windows; ThreadSanitizer on the whole app. SV-ENG-049 holds a normal delivery.

# Review 11: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`4631c56b`), accepted by the owner in D-71. The review's own text wins. Earlier reviews stay in force except where this one changes them.

| # | Requirement | State |
|---|---|---|
| **Mac build** | | |
| R11-M1 | One macOS-only run of exactly `480edb50`; no second run | done once: [run 287](../../beta/0.2.0-test-1/RUN-287.md) |
| R11-M2 | Required self-tests pass; 39 Akai hashes and 12 near-tie comparisons equal to Linux | met: 0 failed, 39 of 39, 12 of 12 |
| R11-M3 | "THE DISPLAY DID NOT ANSWER" anywhere, or no proof that a target could be reached: hold, even with green checks | marker: 0 timeouts. One target outside the Mac's display (note under Width): NOT RUN, narrow exception accepted (D-72), manual step 8b |
| R11-M4 | Logs, run, DMG hash, totals kept; if 045 comes back: who got the press, row, chosen sample, question, sound | kept; 045 did not happen |
| R11-M5 | 045 exception: only its two known checks fail, nothing else is wrong, logs clear. DMG then marked DIAGNOSTIC / KNOWN ISSUE SV-ENG-045 | owner accepted, D-71; not needed this time |
| R11-M6 | 045 stays open even if the run passes. Step 8a in the checklist | checklist done |
| **Akai** | | |
| R11-A1 | Criteria version 2 for the prototype only; `/2` not in the product before the owner's listening; `/1` failures stay | kept |
| R11-A2 | Check the real build flags (no fused multiply-add), with the pitch stage in front, not only made-up sounds | done on Linux, `c4f25e98`: K1, K2, K4, K5 PASS; **K3 (the app's link order) FAIL on arm64**, SV-ENG-053. **Decision for the reviewer:** same flag for every user of r8brain, and what happens to existing renders. Real breaks not run |
| **Slices (B), isolated, 1.1 off** | | |
| R11-B1 | Close or guard statements outside a transaction; tests for damaged state and partial failure | done, Linux, `66b2f1bd` |
| R11-B2 | Gap: recipe and render stage on the held branch, hidden, checked on real breaks. Repeat: research only | recipe and renderer done, off; **real breaks NOT RUN** |
| R11-B3 | B6 step limit accepted: largest step in the turn <= largest step of the slice + 4A/X, and an exact zero at the end; edge cases listed in the review | PASS; the fade before a gap in very short slices is outside the rule, question in [package 12](../review-12/README.md) |
| R11-B4 | Results per break, all original scores kept; a supplementary baseline-aware gate registered first; B5 verdicts unchanged | done: natural PASS, stress **FAIL**, in both gates |
| R11-B5 | Real older builds again, with the real recipe and renderer, before activation | open |
| **Filter, shaper, hidden** | | |
| R11-D1 | Tiny-result rule only for newly made values; zero sign, processor modes and ARM documented | done on Linux x86, `3c90c461`; ARM and Windows not run. For the reviewer: border at 32-bit float precision, new tiny results become +0; the filter's own older rule (below 2^-100 becomes 0, also from a tiny source) beside "never source subnormals" |
| R11-D2 | One-way off: a clear warning first, a tooltip with the reason, Undo and history keep everything; unknown stage fails closed | done, Linux. One old check changed because this was asked for: "one click" is now "one click and a yes". For the reviewer: Redo switches off again without asking; the lists stay silent for an unknown stage with a reason, but do not name the original |
| R11-D3 | Offline time repeated in pairs, wall and processor time, frozen rule; the 1.58 stays FAIL | done: rule committed first, one run, 432 medians, largest 1.096 (limit 1.5): PASS. 139 of 6,480 single ratios above 1.5, cause unknown |
| R11-D4 | Before controls: peak and clip display before playing, neutral defaults, no hidden limiter | open, proposal written ([D71-D-CONTROLS](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-next/docs/research/editor/D71-D-CONTROLS.md)); the owner decides on a mock-up first. Measurement without interface built |

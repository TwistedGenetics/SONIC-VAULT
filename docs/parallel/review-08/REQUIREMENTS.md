# Review 08: requirements and where they are met

[The review](INDEPENDENT-REVIEW.md) is binding; this is the working list. A line is closed only with evidence in the package that goes back to ChatGPT.

| # | Requirement | Who | State |
|---|---|---|---|
| A-1 | CLASSIC, REVISED, HARD from Paula's Revenge with provenance; no AKAIZER; "Classic Akai style", no emulation claim | A | done |
| A-2 | A1 to A9 and V1 to V6 unchanged; A2 against an independent Python reference, 1e-9 | A | A1, A2, A3, A5, A8 pass; **A4 and A6 (V2, V4 level) FAIL**, for the reviewer; A7 on Linux only; A9 later |
| A-3 | A3 at 1 LSB on comparable quantised references, every outlier listed with its cause | A | done: 0 of 52 million samples beyond 1 LSB |
| A-4 | A4: a fit that does not converge is ERROR | A | done; 0 ERROR over the whole output, 4 rows ERROR inside the cycles |
| A-5 | Ratios, rates, short inputs, extreme ratios, boundaries, joins, stereo | A | done |
| A-6 | Same output on Linux **and macOS** | A, Mac build | Linux done; **Mac not run** |
| A-7 | Recipe 1.0 and originals unchanged | A | done |
| B-1 | Everything section 4 asks to be defined, in a specification before the code | B | done, before the code |
| B-2 | B1 to B9; bit identity at the slice stage itself; held-out breaks run once | B | B1 to B4, B6, B8 pass; **B5 FAILS on dense breaks**; B7 on Linux only; B9 later |
| B-3 | Leave a Gap is the default; Repeat the Tail behind its own gates | B | done |
| B-4 | Points in the recipe; coordinates defined; unverified combinations refused | B | done |
| B-5 | Recipe 1.0 bytes and hashes unchanged; everything that shapes the sound is hashed | B | done |
| B-6 | **Gate:** `3e40c8d6` and `44b401ff` refuse 1.1 safely on isolated copies (start, open, save, export, undo, reopen, restore) | B | **FAILED on one path in both builds.** B held on its branch, 1.1 off. Safe design proposed, for the reviewer |
| B-7 | No new database version; ADRs for A and B | A, B | done (ADR-0040, ADR-0041) |
| D-1 | Filter: specification, **then independent acceptance, then code** | D | specification written, **waits for independent acceptance**; no code |
| D-2 | Transient shaper: the same | D | specification written, **waits for independent acceptance**; no code |
| D-3 | SV-ENG-018: 1,000 exchanges, 0 repeated blocks, for pitch, crop, A/B; rapid changes, loops, timeline, realtime safety, no new discontinuity | D | done on Linux: 0 of 1,000 for each kind |
| U-1 | Undo and Quit: the suggested words and three actions; other words for closing an editor | Lead | done |
| U-2 | Real Undo told apart from other edits; nothing newer overwritten; several editors, offset steps, conflicts, changed source | Lead | done, read from the undo journal. Changed source: the restore reads no audio; no test of its own |
| U-3 | The editor not open; the remaining limit of Redo documented | Lead | done |
| U-4 | Restart as automatic checks; clean Quit and Close ask nothing | Lead | done |
| U-5 | Mac verification, also delayed. **SV-ENG-047 stays open until then** | Mac build | **open** |
| F-1 | SV-ENG-046: also keys pressed before the 100 ms timer; Mac verification | Lead, Mac build | done on Linux; **Mac open** |
| F-2 | SV-ENG-045 stays unresolved; 040 and 041 watched | Lead | open |
| C-1 | C after A and B; no automatic short-loop tempo | later | waits |
| E-1 | One preregistered run, T1 to T10 unchanged; stop if it fails; no supplier contact | later | not started |
| G-1 | One evidence package for ChatGPT before a Mac build is asked for; all failed, skipped and unverified checks named | Lead | [package 09](../review-09/README.md) |

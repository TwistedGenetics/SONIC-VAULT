# Review 14: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`d46a76c4`), accepted by the owner in D-77. The review's own text wins. No new full review round before the Mac build.

| # | Requirement | State |
|---|---|---|
| **Preflight for the Mac candidate** | | |
| R14-1 | Original float files played from Browse and Similar are asked about when too loud; peak found in the background, cancel, stale choice, changed source; ordinary files unaffected | done on Linux, in the joint candidate |
| R14-2 | Details and Clear within reach of the mouse on the smallest display, by layout | done on Linux by layout; larger sizes unchanged pixel for pixel; owner sees the picture with the build request |
| R14-3 | Shaper: new versioned criterion on the real render path; controls shown only if all checks pass; otherwise hidden without delaying the build. 48 of 672 stays FAIL as history | done: criterion 2 PASS (0 faults in 1,806 runs, committed before the run), controls on and checked in the app; 48 of 672 stays FAIL; nobody has listened yet |
| R14-4 | Break Out: number order, MIDI 36, refusal of stretched, repitched and reversed input; 0.83 over all frequencies stays FAIL, cause looked for | done; 0.83 stays FAIL, cause: fluidsynth's own low-pass at 19.8 kHz, nothing in our files; Normalise is now refused, other effects are announced before writing |
| R14-5 | Sanitizers on the joint app's changed paths (audition, export, shaper); Save & Add 50 ms repeated with measured load | done: 0 reports, 0 races in library and app; Save & Add 194 of 197 in the slow builds (50 ms limits), load recorded: [checks](../mac-d78/LINUX-CHECKS.md) |
| R14-6 | Mac job: native arm64 proved, 72 answers, 39 hashes, 12 near ties, no fused instruction; scan latency test back in the Mac thread job, no run for it alone | run 288: native arm64 proved, 39 hashes, 12 near ties, 0 fused: PASS; **72 answers: FAIL, 18 of 72 equal to Linux**, cause explained: [RUN-288](../../beta/0.2.0-test-1/RUN-288.md) |
| R14-7 | One checklist with what is left of `480edb50`; clear numbering; test files prepared | done: [the one list](ACCEPTANCE-NEXT-MAC.md), test sounds delivered |
| R14-8 | Two pictures: side by side, owner asked once | approved by the owner, D-79, replaced in `f7340583` |
| R14-9 | Exact commit, then the owner's yes to one macOS-only run | done: run 288, delivered as diagnostic: [RUN-288](../../beta/0.2.0-test-1/RUN-288.md) |
| **In parallel** | | |
| R14-10 | `/3`: its own G2, source events frozen and mapped one to one, clean stress counterpart, low rates; no renderer | done, for review: new G2 **NOT MET** (clause e: gaps under 5 ms, 6 of 702 at x1.1); clean and fresh sounds pass; the stress set still FAILS the old gates, 2 of its 89 extra onsets are made by the method; low rates explained. [Record](https://github.com/TwistedGenetics/SONIC-VAULT/blob/be8afff6/docs/research/editor/D77-slices.md) |
| R14-11 | Faster tempos: own gate for the step at a join, fixed before a held-out run | done, for review: the step limit **FAILS** for every real candidate on dense breaks (best 81 %); the source's own step is already over the limit in 19 to 28 % of joins. New "handover 3/5" keeps 99 % of the hits and adds no step of its own. [Record](https://github.com/TwistedGenetics/SONIC-VAULT/blob/be8afff6/docs/research/editor/D77-slices.md). No threshold changed |
| R14-12 | Real breaks: limits accepted; nine clips are examples; second person marks four by ear | waits for the owner |
| R14-13 | Phase 1 closure evidence; plan of the remaining roadmap | written: [closure paper](../phase-1-closure/PHASE-1-CLOSURE.md) (50 rows: 23 met, 22 met with a limit, 3 not met, 2 not run), [plan](../ROADMAP-PLAN.md); decisions open |

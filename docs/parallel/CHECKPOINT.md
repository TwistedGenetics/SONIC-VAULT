# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 23 December 2026, 04:58 UTC. **State: RUNNING.**

**Newest facts (they replace older lines below):** run 280 (id 51250512302) of `3e40c8d6` runs since 04:50 UTC; both explanations below are proven
(the scan tests pass on macOS in their own process). Before it: run 279 (id 51239648426, `b8bbeeae` on `integration/2026-12-14`) made a DMG and passed the
packaged-app check, but it is not delivered: on macOS three SV-ENG-012 tests and one check of SV-BETA-013 failed beyond the four intended ones. Both
are believed faults of the tests (a forked child that decodes audio is ended by macOS; a window on a 1024-point display). Corrected on
`integration-work/lead-next` (worktree `sv-wt/m`, built in `sv-wt/int3`), 0 failed here. The Mac ThreadSanitizer job of run 279 runs those scan tests
in their own process and decides whether the first explanation holds. Then one more push and run. Windows and Linux GUI: only the intended failures
and the two screens that wait for the owner. Tested product code: `b38a2244` (all checks on Linux). All workers have finished.

## Objective (D-57)

Correct the owner's 22 acceptance-test defects and deliver **one** consolidated macOS corrective build of 0.2.0 Integrated Beta Test 1. Register,
causes, ownership and rules: `docs/beta/0.2.0-test-1/DEFECT-REGISTER.md`. The owner tested `36039673` (run 27) on a real library.

## Active workers (4; justified by D-57 §8: separate files, 22 entries; falls as each finishes)

| Work | Agent id | Branch (base `69787c12`) | Worktree | Order |
|---|---|---|---|---|
| A selection, collections, pack builder | `a032969479c99a351` | `integration-work/fix-A` | `sv-wt/int-A` | 022, 014, 001, 011 |
| B sample editor | `a4fe2ea96f8cbeb6b` | `integration-work/fix-B` | `sv-wt/int-C` | 019/021, 006, 020/003, 004, 002, 012, 016 |
| C search, taxonomy, metadata | `ad80b60a42e472843` | `integration-work/fix-C` | `sv-wt/int-B` | 013, 009, 018, 017, 008 |
| D MIDI, tempo, DSP-Lab evidence | `a823e6527c0ebd85f` | `integration-work/fix-D` | `sv-wt/int-D` | 005, 007, DSP-Lab, 015 |

Second wave: `afd7632dc62239add` (`sv-wt/int-E`, `integration-work/fix-E`) has item 3 and 010, writing while the others build; items 43 and 32 are
written by B, analyse-selected by C. A also uses the worktree `sv-wt/int-A-edit`. The export worker `ac3b4d4e73e99aa48` is active since 19:46 for SV-ENG-001
(loop points lost in rendered WAVs; `sv-wt/int-F`, `integration-work/fix-F`). All first-wave
corrections are written and pushed; the work now is building and testing, one build at a time.

**State:** E, D and C merged into the integration worktree
(`93724747`, builds on Linux; copy without CI on `integration-work/lead-d57-merge`). A is merged too and now works on batch edit time (`fix-A2`); B has one
small build left; F (SV-ENG-001) waits for its first build. Scores: DEFECT-REGISTER.md, progress table.

**All of A, B, C, D, E and SV-ENG-001 are merged** on `integration-work/lead-d57-merge` (made in `sv-wt/m`, to be fast-forwarded into `sv-wt/int3` when its
build ends). SV-ENG-002, 003 and A's `fix-A2` are merged too, and `develop`: `750bb397` was reviewed; the review and the
sanitizer runs found SV-ENG-003 to 008 (register). `fix-A3` is merged; `fix-B2`, `fix-C2`, `fix-E2`, `fix-D2` are to follow. Running: complete local run (`/tmp/int3-final.log`), B's sanitizer runs (`fix-B2`), D's migration
evidence (`fix-D2`), the export worker's read-only review of the merged tree. When all are clean: push `integration/2026-12-14` once, one CI run.

**Combined app checks** at `93724747` (Linux, 20:48 UTC, `/home/claude/int3-run1`): editor 61, integration 121, selection 50, MIDI 7, similarity 48,
export 47 checks, 0 failed; evidence exit 0. Screenshots: 5 of 7 within the limit; `main-grid-search` and `main-grid-analysis` differ (search mode
control, removable filters, selection rule, root note evidence, wrapped text). Before and after sent to the owner; baselines NOT re-captured, so the
comparison step fails in CI on these two until the owner approves.

## Commits

`integration/2026-12-14` remote `36039673`; local `sv-wt/int3` `69787c12` (test-only, also on `integration-work/lead-run27-fix`). `main` and
`beta/0.1.0-phase1` untouched.

## Waiting on others (stops nothing above)

Owner: nothing (the eight decisions are answered, D-58). Reviewer: Review 04.

## Exact next actions

1. As each worker reports: read its diff for weakened checks and for the owner-confirmed behaviours, update the register, merge into `int3`.
2. When 022 is pushed, start the second wave. A schema request comes to the lead: the next migration is 15 and must start from a populated schema 14.
3. When all entries are FIXED, BLOCKED or explained: full local suite and self-tests, one CI run, then the D-57 §10 delivery: register, root causes,
   commits, results, DSP-Lab report, migration evidence, DMG with SHA-256, focused retest checklist, unresolved list.
4. If a worker stopped without reporting, message its id: "resume from your checkpoint; check git status and the queue".

## One instruction to resume after any stop

Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.

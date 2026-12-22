# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 22 December 2026, 11:39 UTC. **State: RUNNING.**

## Objective

SONIC-VAULT 0.2.0 Integrated Beta Test 1: one integration checkpoint with the essential corrections, one full CI matrix,
a macOS Apple Silicon DMG (an engineering test build until the owner approves a beta).

## Active workers (3; D-55 justifies the third; one or two is the norm, D-56)

| Worker | Agent id | Branch and worktree | Doing now | Stops when |
|---|---|---|---|---|
| Stream 1 (former A) | `a032969479c99a351` | `integration-work/A-d52`, `sv-wt/int-A` | Full local suite on the final head; final ThreadSanitizer pass on the loader; record sections 5 and 6 | It reports; then it is suspended unless the CI run finds something in its modules |
| Stream 2 (former C, short documentation task) | `a4fe2ea96f8cbeb6b` | `integration-work/S2-review04` from `D-d52` | Review 04 subsections for Q23, Q24, Q36, Q13; then the former E worker adds Q53 and Q56 | It reports; then Stream 2 is suspended |
| Export worker (former F, temporary) | `ac3b4d4e73e99aa48` | `integration-work/F-d52`, `sv-wt/int-F` | Export transaction and recovery (finding 1), then dither (finding 2), then the item 43 text-size comparison | It reports; then suspended |

Suspended with checkpoints: former B (`ad80b60a42e472843`, `B-d52` `318527b1`), former C (`a4fe2ea96f8cbeb6b`, `C-d52`
`43e789ee`), former E (`afd7632dc62239add`, `E-d52` `9f444e98`). Resume any agent with a message to its id; never re-create.

## Latest commits

| Ref | Commit | What |
|---|---|---|
| `integration/2026-12-14` | `e392b525` | Last fully tested head: run 26 (50972931882), four intended failures on every job |
| `develop` | this commit | Records |
| `integration-work/A-d52` | `43138370` or later | Loader tests, migration safety, sv_db changes (ADR-0034), parked P1 items |
| `integration-work/E-d52` | `9f444e98` | Contains `C-d52`: reviewer evidence, isolation audit, near-duplicate switch |
| `integration-work/D-d52` | `53868953` | Contains `E-d52` and `C-d52`; key section K.1 to K.7 written (the former D worker has finished and is suspended) |
| `integration-work/F-d52` | `59ece0e3` or later | Export safety, labels, beta documents, transaction work |

## Completed since run 26 (on branches, not yet integrated or run on macOS/Windows)

Loader deterministic tests (1,000/1,000; TSan 500/500 before one later change); migration failure tests (59/59, one skipped
as root); verified pre-migration backup; row drag by identity; undo/redo property test; drive-removal tests; H1, mono and
vintage reviewer submissions; isolation audit (22/22 refused); near-duplicate switch, root cause and validation
specification; export failure safety (44 cases), three export defects fixed, labels, beta documents, GUI consistency pass.

## Outstanding before the integration checkpoint

1. Stream 1's final suite, TSan pass and report.
2. Export transaction integrity with fault injection (P0); dither policy, fix and evidence (P1).
3. Review 04: the key section is written (`D-d52` `53868953`); per-decision subsections for Q23, Q24, Q36, Q13 (in progress) and Q53, Q56 (next).
4. Lead: merge `A-d52`, `D-d52` (which carries C and E), `F-d52` into the integration branch; add the Linux dependency
   cache to the workflows; one local gui suite and the app self-tests on the merged tree; push; **one** CI run.
5. Lead: assemble Review 04 on `develop` from the three stream files and notify the owner that it is ready.
6. Lead: the eight essential owner decisions as one file, with the text-size comparison.

## Pending builds and tests

Stream 1's gui suite and TSan build (queue); the key matrix script; the export worker's builds. No CI run is in progress.

## Approval dependencies (none stops the work above)

- Owner: the eight essential decisions (items 3, 42, 43, 45, 46, 32, 1, 2); release approval at the gate.
- Reviewer: Review 04 (SQLite 3.55.0, loader, migrations, mono, H1, vintage, key, near duplicates, export, dither).
- Until answered: defaults stay as built (near duplicates on, vintage tooltip, mono off, stretch off).

## Exact next actions

1. If a worker has reported: review its branch diff for weakened checks, record it, assign nothing new unless its report
   shows a defect. If a worker stopped without reporting (restart or limit): message its id with "resume from your
   checkpoint; check git status and the queue".
2. When all three have reported: do items 4 to 6 above, then report the CI results in full and deliver the DMG with commit
   and SHA-256, marked as an engineering test build.
3. If CI shows a failure beyond the four intended: fetch only the failing part of the log, send it to the owning worker,
   batch the fix, one more run.

## One instruction to resume after any stop

Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.

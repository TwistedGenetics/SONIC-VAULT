# Development checkpoint (the one live recovery file)

Rewritten by the lead at every meaningful checkpoint (D-56 §9). After any interruption, read this first, then act on
"Exact next actions". History is in `SESSION-2026-12-14.md`; the model is in `ADAPTIVE-MODEL.md`.

**Updated:** 22 December 2026, 12:35 UTC. **State: RUNNING** (CI run 27; no worker active).

## Objective

SONIC-VAULT 0.2.0 Integrated Beta Test 1: one integration checkpoint with the essential corrections, one full CI matrix,
a macOS Apple Silicon DMG (an engineering test build until the owner approves a beta).

## Now

- **CI run 27** (`51058822483`, "Build and test") on `integration/2026-12-14` `36039673`: in progress, started 12:35 UTC. Do not push to
  that branch while it runs (a push cancels it).
- `36039673` holds every stream's work: `S2-review04` `3234080e`, `A-d52` `457bc3a0`, `F-d52` `4633eb37`, the Linux dependency cache.
  Locally: gui suite 754 tests, only the four intended failures; editor, evidence and integration self-tests exit 0. The export and
  similarity self-tests were not run on the merged tree locally; CI runs them.
- **Review 04 is complete** and given to the owner as one file for ChatGPT. Awaiting the verdict; nothing is accepted.
- **Owner:** eight decisions in `owner-package-2026-12-22/ESSENTIAL-8.md`, awaiting answers.

## Active workers (0)

All suspended with pushed work; resume by message, never re-create: Stream 1 `a032969479c99a351` (`A-d52`); former C
`a4fe2ea96f8cbeb6b`, D `a823e6527c0ebd85f`, E `afd7632dc62239add` (`S2-review04`); former B `ad80b60a42e472843` (`B-d52`);
export worker `ac3b4d4e73e99aa48` (`F-d52`).

## Last fully tested head

`e392b525`, run 26 (50972931882), four intended failures on every job. Becomes `36039673` only if run 27 is clean.

## Exact next actions

1. When run 27 completes, read every job's whole failure list (including "Subprocess aborted"), sanitizer reports, app self-tests and
   the DMG's SHA-256. First macOS and Windows evidence for the loader, migration and export transaction tests.
2. Clean (four intended only): record it in INTEGRATION-TESTS.md, the beta record, STATUS, Review 04 §1 and KI-74 (one clean macOS
   run does not close it); give the owner the DMG's name, commit and checksum as an **engineering test build**.
3. Not clean: fetch only the failing part of the log, send it to the owning worker, batch the fixes, one more run.
4. As answers arrive: items 3 (constant `experimentalNearDuplicatesDefault`, and the pitch section under the switch), 42 (badge), 43
   (interface scale setting), 32 (two texts; 7 baselines for approval). Then the beta gate package (D-52 §8).

## One instruction to resume after any stop

Send this to the session: **"Continue from docs/parallel/CHECKPOINT.md"**.

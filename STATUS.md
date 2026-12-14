# SONIC-VAULT status

**Checkpoint:** session handover of 13 December 2026: [docs/parallel/HANDOVER-2026-12-13.md](docs/parallel/HANDOVER-2026-12-13.md). Resume from it.

**Current session:** [docs/parallel/SESSION-2026-12-14.md](docs/parallel/SESSION-2026-12-14.md) (resumed 13 Dec 23:52; task in `TASK.md`).

## Now
- Development resumed 13 December 23:52 UTC: all six streams recovered from the handover branches into new worktrees; six new stream agents running (briefs and build environment in the session log). Each stream records progress in its Review 03 package.
- Until then no development had run since 3 December (spend limit). The `handover/2026-12-13/{A..F,rehearsal}` branches stay as backup and are never merged as they are.
- Next major milestone: integrated, stable macOS beta with Phases 2 to 6 for owner testing (D-49, D-50).

## Implemented, awaiting review (nothing here is accepted)
- Streams A to F increments after Review 02; Review 03 packages present for A, D, E, F; missing for B, C (C drafted in its handover branch).
- Contracts C1 `pcm-access/1.2`, C2 `embedding/1.2` on `develop`.

## Outstanding
- Re-run every killed build and test; push; finish Review 03 packages; consolidated evidence package (D-49).
- Integration rehearsal report (merges done; tests, migration chain 0008 to 0012 and render-key conformance not run).
- Organisation GUI (B) and editor variant A window (C) with side-by-side comparisons; baselines unchanged.
- One run of the untouched fresh9 set (D); verify it is untouched first; findings F-D12, F-D24, F-D25, F-D22, F-D8, F-D27.
- macOS similarity benchmarks; recall 0.95 at 1M not met; both budget sets reported (D-47).
- F: two CI test defects (Windows, macOS). A: macOS SV-R26 1,092.92 ms wait, cause unknown, 250 ms limit unchanged.
- Failing by intent, not to be reclassified: C's S-5; D's gating key case and port report.

## Waiting on (owner)
- Text of the 13 December independent review. Export screens and eight questions. SV-R44 and SV-R38 Mac tests. MPC `.xpm` files and device procedures. Later: D-14 plan, D-16 proposal, tempo range, relative-key display, budget choice.

## Decided (latest; all in docs/registers/decision-register.md)
- D-34 to D-42 GUI approvals, editor variant A. D-43 to D-47 similarity. D-48 checkpoint. D-49 direction. D-50 handover.

## Standing restrictions (full list: CLAUDE.md, AGENTS.md, handover §8)
- No merge into `main`, no replacing `beta/0.1.0-phase1`, without the owner. No weakened tests or criteria. Source audio read-only.
- Nothing runs on the owner's computers without permission (Music Production Protection); respect the CI build budget.
- Paula's Revenge, DSP-Lab and TG-Development are not modified. No library data leaves the owner's Mac.

## Next
1. Recreate worktrees from the handover branches. 2. Re-run and push per stream. 3. Rehearsal report. 4. Integration branch from validated heads.

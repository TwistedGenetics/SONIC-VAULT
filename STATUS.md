# SONIC-VAULT status

**Checkpoint:** session handover of 13 December 2026: [docs/parallel/HANDOVER-2026-12-13.md](docs/parallel/HANDOVER-2026-12-13.md). Resume from it.

**Current session:** [docs/parallel/SESSION-2026-12-14.md](docs/parallel/SESSION-2026-12-14.md) (resumed 13 Dec 23:52; task in `TASK.md`).

## Now (14 December, about 09:30 UTC)
- Development resumed 13 December 23:52 UTC: all six streams were recovered from the handover branches; six stream agents are working (session log). The `handover/2026-12-13/*` branches stay as backup and are never merged as they are.
- **Integration branch `integration/2026-12-14`** (draft PR #15, CI only, not merged): `develop` plus all six streams plus migrations 0009–0012. **CI run 49241676959 is green apart from the 3 intended gating failures** on Linux (ASan/UBSan), Windows, macOS and macOS TSan; the GUI and screenshot job passes. Every released schema, 2 to 7, migrates to 12. Render-key conformance (F's check over C's renderer) passes locally (`fb9f153`, not pushed yet). Record: [INTEGRATION-TESTS.md](docs/parallel/INTEGRATION-TESTS.md).
- Next major milestone: the integrated, stable macOS beta with Phases 2 to 6 for owner testing (D-49, D-50). Nothing merges into `develop`, a beta or `main` without the owner.

## Implemented this session (evidence in each stream's Review 03 package; nothing here is accepted)
- A: SV-R44 tests print in CI; D-42 `sv_db` fix (`7c22b24`, lead-approved); KI-71 upstream proposal; whole-chain migration test; ownership reviews of B and C.
- B: organisation screens 01–09, Any-folder and sidebar counts off the interface thread (Any folder open 2.7–3.3 s → 0.7 ms at 214k rows), two libFuzzer findings fixed, migration-9 undo fixes.
- C: Windows render race fixed; the editor opens in the app (⌘E), saves to the library and plays through the engine; `--editor-selftest` 10/10; S-5 candidates measured, none passes (S-5 stays failing); DSP-Lab first validation run.
- D: fresh9 declared used; fresh10 run once on frozen set 0.6.0 (508/595 gating; F-D22 4-bar, F-D8, F-D25, F-D27 fixed; F-D24 not fixed; F-D12 partly fixed); new F-D28, F-D29; C++ ports with parity 1,249/1,249.
- E: HNSW insert 5x faster at 100k (F16C); 1M: HNSW recall@10 0.913 at ef 512 (below 0.95), IVF-PQ re-rank 0.962 (generated data; gates open); defective generator data found and invalidated.
- F: the Windows and macOS test defects fixed (CI green); schema test works with 0012 built in.
- Lead: ADR-0028 (export renders cached as `preview_render`); ADR-0029 (SQLite 3.55.0, PR #14, CI green, **awaiting owner or reviewer acceptance**); CI hardening; migrations 0009–0012 assigned.

## Outstanding (in progress)
- C: the four medium findings from A's review (hashing and waveform scans on the message thread, detached threads, unsaved editor changes lost on quit); then the next integration CI run.
- A: Phase 1 Review badge count (about 190 ms) and sidebar rebuild (about 400 ms) off the interface thread.
- B: restore of a large organisation off the interface thread; the inspector tab (component 9); screen 07 rows.
- D: fresh11 committed, then the next revision (F-D24, F-D12 chords, F-D22 2-bar, F-D28, F-D29); fresh11 run once.
- E: data set recorded in result files; HNSW memory. The search gates stay open; "Similar sound" waits on D-13.
- Intended failures, not to be reclassified: C's S-5; D's gating key case and port report.

## Waiting on (owner)
- **Decisions:** ADR-0029 SQLite 3.55.0 pin (PR #14; fixes the WAL-reset corruption bug KI-73 and KI-71). Export screens and eight questions (F). D-14 reference-set plan, tempo range (F-D17), relative-pair key display and search (D). D-16 acceptance criteria and its three questions: true-peak under-read, the 16-bit dither default, the T11 listening tests (C). S-5: approve a commercial or LGPL stretcher for evaluation (C, A-8). How the editor opens (C, A-7). Screen 05 All/Any placement and the Any wording; screen 06 saved searches from the magnifier; screen 08 restore choices (B). The D-47 budget set and "Keep my earlier decisions" for a pure hash change (E). D-13 model choice ("Similar sound").
- **Hardware and files:** SV-R44 runtime test (testing guide §20, ready) and SV-R38 notes (§19) on the Mac. Permission to run the similarity benchmark on the Mac. MPC Live 3 `.xpm` reference files and device procedures.
- The text of the 13 December independent review.

## Decided (latest; all in docs/registers/decision-register.md)
- D-34 to D-42 GUI approvals, editor variant A. D-43 to D-47 similarity. D-48 checkpoint. D-49 direction. D-50 handover.

## Standing restrictions (full list: CLAUDE.md, AGENTS.md, handover §8)
- No merge into `main`, no replacing `beta/0.1.0-phase1`, without the owner. No weakened tests or criteria. Source audio read-only.
- Nothing runs on the owner's computers without permission (Music Production Protection); respect the CI build budget.
- Paula's Revenge, DSP-Lab and TG-Development are not modified. No library data leaves the owner's Mac.

## Next
1. Recreate worktrees from the handover branches. 2. Re-run and push per stream. 3. Rehearsal report. 4. Integration branch from validated heads.

# SONIC-VAULT status

**Checkpoint:** session handover of 13 December 2026: [docs/parallel/HANDOVER-2026-12-13.md](docs/parallel/HANDOVER-2026-12-13.md). Resume from it.

**Current session:** [docs/parallel/SESSION-2026-12-14.md](docs/parallel/SESSION-2026-12-14.md) (resumed 13 Dec 23:52; task in `TASK.md`).

## Now (15 December, 02:38 UTC)
- **Read [docs/parallel/CHECKPOINT.md](docs/parallel/CHECKPOINT.md) first (D-56): it is the one live recovery file** with the state word, active workers, commits, outstanding tasks and exact next actions. The proposed beta scope is [docs/beta/0.2.0-test-1/PROPOSED-SCOPE.md](docs/beta/0.2.0-test-1/PROPOSED-SCOPE.md).
- **22 December 13:50 UTC.** Latest tested integration head `36039673` (run 27, 51058822483): only the four intended failures on macOS, macOS TSan and Windows; on Linux one further test hit its time limit under the sanitizers (`69787c12` divides it). Engineering test build DMG SHA-256 `a432095e75f142eba3618e68f757b5a28938ce6447018d6dfd303a5203842a77`. Review 04 is complete and with the owner for ChatGPT; eight owner decisions are open.
- **22 December 09:01 UTC: adaptive model in force (D-53; D-52 recorded the same morning).** Three streams and a lead:
  [docs/parallel/ADAPTIVE-MODEL.md](docs/parallel/ADAPTIVE-MODEL.md) has the streams, the preserved checkpoints of all six former streams, the
  P0 to P3 classification and the cost rules. Active: Stream 1 (former A agent, `A-d52`), Stream 2 (former C agent first, `C-d52`), Stream 3
  (former F agent, `F-d52`). Former B, D, E: stopped with checkpoints on `B-d52`, `D-d52`, `E-d52`. **The ClipLoader regression (KI-74) is not
  resolved** (owner and reviewer, D-52). The 76 questions are consolidated in
  [docs/parallel/owner-package-2026-12-22/](docs/parallel/owner-package-2026-12-22/README.md) (41 owner items; none assumed approved); the
  reviewer package is [docs/parallel/review-04/](docs/parallel/review-04/README.md) (stream sections pending).
- **22 December 05:19 UTC. Latest fully tested integration head: `e392b525`, run 26 (50972931882): only the four intended gating failures on
  every job**; DMG SHA-256 `5fdb51042ef1a3ba1a4ebaebf4b8d0ce2d299dc03d25010dea4908138ea81a43`. It holds every stream's work to this hour. Run 25's
  macOS failure was A's regression test assuming a sleep; fixed in the test (KI-74 stays open for more macOS runs). All six agents are now idle:
  the remaining work waits on owner answers (Q1 to Q76; Q5 creates the beta branch) or the independent reviewer (tg.channels/1,
  near-duplicate/0.2, the S-5 fit and stereo instrument). The bullets below are superseded where they differ.
- **22 December 04:10 UTC.** Runs 24 and 25 carried three more rounds from all streams. Run 25 (`9b458182`) is NOT clean: Windows had one test
  defect left (fixed in F-gui5, not yet run) and **macOS failed A's new ClipLoader regression test once (2 callbacks where 1 is expected;
  intermittent; cause not yet known, Stream A)**. Found and fixed on the way: an export defect (names the destination file system refuses)
  and a restore defect (references to Recently-deleted virtual samples). The tree has **four** intended gating failures since `e063d97a`
  (C's S-5 harness finding H1 added). Latest fully clean head is still `1a58ba3b` (run 23). B, C, E, F have no authorised work left that is
  not waiting on owner (Q1 to Q76) or reviewer answers. Detail: [integration log](docs/parallel/INTEGRATION-TESTS.md), session log.
- **22 December 01:31 UTC.** Latest fully tested integration head: **`1a58ba3b`, run 23 (50938172830), only the 3 intended gating failures on
  every job**; DMG SHA-256 `60bfdcc8a1ec132ed5698f05634d12ca8da7f10de3204a4d0445ceba6cf94078`. It holds all five resumed streams' branches. The INV-01 macOS abort is
  explained (a test defect, KI-74) and fixed in the tests. Held: tg.channels/1 (mono export unavailable) and near-duplicate/0.2, both for the
  independent reviewer. All five agents are on their next tasks (session log). The figures in the next bullet are superseded by this one.
- **21 December 23:40 UTC, resumed.** Agents A, B, C, E and F were stopped by the account spend limit from 15 December 06:45 until
  21 December 23:37, when they were resumed from their checkpoints (D had finished). Latest fully tested integration head: **`0d4aeed0`,
  run 22 (49478790101), schema 14, only the 3 intended gating failures on every job**; DMG SHA-256
  `98ea2ac497ee16eb652556085a73f56ac09ad6a615b4fe115bbfec1e5217f265`. Not proposed as a beta candidate until the run 20 macOS INV-01 abort is
  understood (not seen in runs 21 and 22). Detail: [beta record](docs/parallel/BETA-0.2.0-TEST-1.md), [session log](docs/parallel/SESSION-2026-12-14.md).
- **Integration branch `integration/2026-12-14`** (draft PR #15, CI only, not merged): `develop` plus the final heads of all six streams,
  migrations 0009–0012 and the D-48 integration tests, plus A's library disk checks and C's P-11 keyboard playback. **Run 7 (49342101090,
  `a68194ec`): only the 3 intended gating failures on every job**; every macOS app step passes (screenshots, evidence and editor self-tests,
  SV-R26 scripted use, DMG, opening existing libraries); macOS TSan and Linux ASan/UBSan clean in our code. Locally: 563/566; editor self-test
  29/29, integration 24/24. Record: [INTEGRATION-TESTS.md](docs/parallel/INTEGRATION-TESTS.md); evidence:
  [EVIDENCE-2026-12-14.md](docs/parallel/EVIDENCE-2026-12-14.md).
- **D-40 breakbeat slices integrated** (`a727640b`; **run 9, 49368937753: only the 3 intended failures on every job**, macOS app steps pass, test-build DMG): beat-grid, equal and transient slicing; markers stored per sample
  (migration 13, ADR-0031); "Slices → N virtual samples…" makes independent virtual samples (undoable, ADR-0032); moving a linked marker saves
  new slice versions. **Polyphonic keyboard with velocity integrated** (`357b47c6`, run 10 clean apart from the intended failures; 16 notes, 5 ms fades, velocity (v/127)² provisional). C's slice and keyboard follow-ups merged (`40f51982`, run 11 clean apart from the intended failures). Export from sources at any rate 8–192 kHz integrated (`f7f66b83`, run 12 under way). What Works text and owner test guide integrated (`a28d83f0`, run 13 clean apart from the intended failures). **In progress:** A, virtual samples usable in collections (browser rows, audition, ⌘E, tile drag); the Spectrogram tab (S-6) merged (`04dfa964`, run 14 clean apart from the intended failures), its view design SG-1 to SG-8 awaiting the owner; C, editable fades, gain, EQ and width. D's method work stays paused for
  the reviewer (key/0.6.0 coverage cost); E and F idle (blocked on owner decisions).
- **Beta delivery record (draft):** [docs/parallel/BETA-0.2.0-TEST-1.md](docs/parallel/BETA-0.2.0-TEST-1.md): candidate, DMG and SHA-256, feature completion matrix, known limitations, outstanding failures, review evidence.
- **Owner direction D-51 (15 December 00:39):** next milestone **SONIC-VAULT 0.2.0 Integrated Beta Test 1**; all six streams active (see the [dashboard](docs/parallel/DASHBOARD.md)); hardware testing and commercial release deferred. Nothing merges into `develop`, a beta or `main` without the owner.

## Implemented this session (evidence in each stream's Review 03 package; nothing here is accepted)
- A: SV-R44 tests print in CI; D-42 `sv_db` fix (`7c22b24`, lead-approved); KI-71 upstream proposal; whole-chain migration test; ownership reviews of B and C.
- B: organisation screens 01–09, Any-folder and sidebar counts off the interface thread (Any folder open 2.7–3.3 s → 0.7 ms at 214k rows), two libFuzzer findings fixed, migration-9 undo fixes.
- C: Windows render race fixed; the editor opens in the app (⌘E), saves to the library and plays through the engine; `--editor-selftest` 10/10; S-5 candidates measured, none passes (S-5 stays failing); DSP-Lab first validation run.
- D: fresh9 declared used; fresh10 run once on frozen set 0.6.0 (508/595 gating; F-D22 4-bar, F-D8, F-D25, F-D27 fixed; F-D24 not fixed; F-D12 partly fixed); new F-D28, F-D29; C++ ports with parity 1,249/1,249.
- E: HNSW insert 5x faster at 100k (F16C); 1M: HNSW recall@10 0.913 at ef 512 (below 0.95), IVF-PQ re-rank 0.962 (generated data; gates open); defective generator data found and invalidated.
- F: the Windows and macOS test defects fixed (CI green); schema test works with 0012 built in.
- Lead: ADR-0028 (export renders cached as `preview_render`); ADR-0029 (SQLite 3.55.0, PR #14, CI green, **awaiting owner or reviewer acceptance**); CI hardening; migrations 0009–0012 assigned.

## Outstanding
- Open defects, medium: the D-42 macOS SV-R26 wait cause (a second occurrence of 740.8 ms on a hosted runner, recorded); KI-73 (fixed by ADR-0029 once accepted); F-D22 (2-bar loops), F-D28 (partly fixed), F-D30 (low); search gates unmet (generated data only; real embeddings need D-13).
- Export from sources not at 44.1, 48 or 96 kHz fixed by C (`f7f66b83`; measured on 33 new rate pairs). Slice follow-ups fixed by C (`40f51982`, run 11). Still limited: an editor with its own unsaved marker edits overwrites markers changed underneath it in the library at its next Save.
- Intended failures, not to be reclassified: C's S-5; D's key/0.3.0 F-D12 case and port report.

## Waiting on (owner)
- **All open owner questions are now in one numbered package (D-51): [docs/parallel/owner-package-2026-12-15/README.md](docs/parallel/owner-package-2026-12-15/README.md)** (Q1–Q72, each with a recommended answer; one line answers it). The items below are kept for the record and are all in the package.
- **Repository visibility:** `TwistedGenetics/SONIC-VAULT` is **public** (checked about 15:45 UTC). The recorded instruction (30 November) is private and closed-source. Only the owner can change it. Note: on a public repository Actions minutes are free; once it is private, macOS minutes are billed at a premium (this session ran 38 "Build and test" runs).
- **Decisions:** ADR-0031 slice storage and ADR-0032 undo records version 2 (proposed; implemented on the integration branch). Slices, provisional: default names "<name> S01…", a moved linked marker becomes `user`, at most 4,096 markers per sample (B); GUI-DEVIATIONS V-1 to V-5 (C). Keyboard, provisional: velocity curve (v/127)², 16 notes, 5 ms fades (A). ADR-0029 SQLite 3.55.0 pin (PR #14; WAL-reset corruption fix KI-73, and KI-71). ADR-0028 and ADR-0030 (proposed; implemented). Export screens and eight questions (F; no export GUI without them). D-14 reference-set plan, tempo range (F-D17), relative-pair key display and search (D). D-16 criteria with its three questions (C). S-5: a commercial or LGPL stretcher for evaluation (C, A-8). How the editor opens (C, A-7; ⌘E now). B: screen 05 All/Any placement and the Any wording, screen 06 saved searches from the magnifier, screen 08 restore choices, the inspector tab row, restore wording for one too large to undo. E: the D-47 budget set and keep-decisions for a pure hash change. D-13 model ("Similar sound"). **Reviewer:** the key/0.6.0 coverage cost (removes 210 wrong keys, refuses 216 right ones); four and five equal hits (E-116).
- **Product questions (new):** where edited versions and slices appear outside collections (under their source, a sidebar entry, or in the library list and search); the beta's name and version (About still says "0.1.0 (Phase 1 test build)"); approving new texts for the two baseline screens that still say "arrive in Phase 3"; the Spectrogram view's design (GUI-DEVIATIONS §5b, SG-1 to SG-8; the mockup draws only its tab).
- **Hardware and files:** SV-R44 runtime test (testing guide §20, ready) and SV-R38 notes (§19) on the Mac. Permission for the similarity benchmark on the Mac. MPC Live 3 `.xpm` files and device procedures.
- The text of the 13 December independent review (not in the repository; D-48 is followed as the latest on record).

## Decided (latest; all in docs/registers/decision-register.md)
- D-34 to D-42 GUI approvals, editor variant A. D-43 to D-47 similarity. D-48 checkpoint. D-49 direction. D-50 handover.

## Standing restrictions (full list: CLAUDE.md, AGENTS.md, handover §8)
- No merge into `main`, no replacing `beta/0.1.0-phase1`, without the owner. No weakened tests or criteria. Source audio read-only.
- Nothing runs on the owner's computers without permission (Music Production Protection); respect the CI build budget.
- Paula's Revenge, DSP-Lab and TG-Development are not modified. No library data leaves the owner's Mac.

## Next
1. Recreate worktrees from the handover branches. 2. Re-run and push per stream. 3. Rehearsal report. 4. Integration branch from validated heads.

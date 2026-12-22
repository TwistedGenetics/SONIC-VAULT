# Adaptive parallel development (D-53)

In force from 22 December 2026, 08:55 UTC. Owner direction, verbatim:
[owner-instructions/2026-12-22-adaptive-parallel-development.md](owner-instructions/2026-12-22-adaptive-parallel-development.md).
This page is the lead's operating record for it: who is active, what is preserved, what blocks the beta. It replaces the
six-stream tables in `PLAN.md` and `DASHBOARD.md` wherever they differ; module ownership stays in
`docs/registers/module-ownership.md` with the mapping below.

## 1. Streams

| Stream | Responsibilities | Former streams | Modules (ownership register rows) | Work branch now |
|---|---|---|---|---|
| **1. Core, Organisation and Stability** | Core app and library, SQLite, migrations, backup and recovery, folders and collections, ClipLoader, thread safety, search and interface responsiveness, external storage, data protection | A, B | A's and B's | `integration-work/A-d52` |
| **2. DSP, Sample Editor and Intelligence** | Editor and non-destructive processing, DSP and DSP-Lab validation, channels, stretch research, vintage processing, tempo/root/key, analysis, duplicates and similarity, accuracy and memory | C, D, E | C's, D's and E's | `integration-work/C-d52`, then `E-d52`, then `D-d52` |
| **3. Product, Export and Beta Integration** | GUI and workflow consistency, approved designs, export and packs, format and file-system compatibility, cross-stream integration testing, macOS packaging, owner testing instructions, limitations | F and product-facing work | F's; app-wide wording and layout by agreement with the owning stream | `integration-work/F-d52` |
| **Lead** | Roadmap, dependencies, integration checkpoints, owner decision register, engineering review register, CI budget, release readiness, handover; single schema and migration owner (rule 10) | Lead | `develop` records, `integration/2026-12-14`, `sv_db` migrations | |

**Stream 2 runs one worker at a time.** Its three former streams each hold deep context in a saved agent; resuming the one
whose context fits the task costs less than one agent re-reading the other two's modules, and running them one after
another keeps the workspace's two cores and the build queue free for Streams 1 and 3. Order: editor and DSP reviewer
evidence (former C), then near duplicates (former E), then key and analysis (former D).

## 2. Concurrency log (D-53 §4: record every increase and the return)

| When (UTC) | Active | Why |
|---|---|---|
| 22 Dec 08:55 | 6 | D-52 (all six streams wherever work exists), started minutes before D-53 arrived |
| 22 Dec 08:57 | 3 | D-53: Streams 1, 2 (one worker), 3. Former B, D and E agents told to checkpoint and stop |
| 22 Dec 09:01 | 3 | Former B, D and E agents have stopped with pushed checkpoints, clean worktrees and no queued jobs |
| 22 Dec 09:27 | 3 | Stream 2's first worker (former C) finished and stopped (`C-d52` `43e789ee`); its second (former E) started on near duplicates |
| 22 Dec 09:57 | 3 | Stream 3 finished its P1 list (`F-d52` `5c4ba886`) and has one short follow-up; it stops after it until the checkpoint |
| 22 Dec 09:59 | 2 to 3 | Stream 2's second worker (former E) finished (`E-d52` `9f444e98`); its third (former D) started on key and the port report. Stream 3 on a short follow-up; Stream 1 running |
| 22 Dec 10:26 | 2 | Stream 3 suspended (D-54 §5: no meaningful authorised work left before the checkpoint; `F-d52` `fc93d7bc`; P2.6 and P3 outstanding). Streams 1 and 2 running |
| 22 Dec 10:42 | 3 | D-55: the former export worker is reactivated temporarily for two reviewer findings (export transaction integrity; dither behaviour) and the item 43 text-size comparison. Justification: named by the owner, independent files (`sv_export`, export sheets), defined deliverables, needed before the checkpoint. It is suspended again when they are pushed |
| 22 Dec 11:39 | 3 | Stream 2's third worker (former D) finished (`D-d52` `53868953`); the former C worker has a short documentation task for Review 04, then former E. Stream 1 and the export worker running |
| 22 Dec 11:44 | 2 | Stream 2 suspended: its Review 04 part is complete (`S2-review04` `3234080e`). Stream 1 and the temporary export worker running |
| 22 Dec 12:02 | 1 | Stream 1 suspended: P0-1, P0-2 and its P1 items are pushed (`A-d52` `457bc3a0`). Only the temporary export worker is running |
| 22 Dec 12:35 | 0 | Export worker finished and suspended (`F-d52` `4633eb37`). All work merged at `36039673`; run 27 in progress |

## 3. Preserved checkpoints (nothing is deleted, reset or restarted; rule 11)

| Former stream | Latest work branches (remote) | Phase branch | Handover branch | Worktrees | Checkpoint note |
|---|---|---|---|---|---|
| A | `A-beta7` `be7fde00` (merged), `A-d52` (active, Stream 1) | `phase-1/final-closeout` `14de3eed` | `handover/2026-12-13/A` `5ffe994a` | `sv-wt/A`, `sv-wt/int-A` | `docs/streams/A-core-stability.md` |
| B | `B-d51d` `fcc909c9` (merged), `B-d52` `318527b1` (checkpoint only; none of the four D-52 items started) | `phase-2/library-organisation` `12618f55` | `handover/2026-12-13/B` `848d1046` | `sv-wt/B`, `sv-wt/int-B` | `docs/streams/B-checkpoint-2026-12-22.md` on `B-d52` |
| C | `C-d51d` `8a57e853` (merged), `C-d52` (active, Stream 2) | `phase-3/sample-editor` `59b394f9` | `handover/2026-12-13/C` `d6ae5228` | `sv-wt/C`, `sv-wt/int-C` | stream doc and `docs/research/editor/` |
| D | `D-app` `0fb33142` (merged), `D-d52` `07964368` (checkpoint; two key accuracy/coverage scripts, written, never run) | `phase-4/ai-dsp` `f2141cab` | `handover/2026-12-13/D` `00001334` | `sv-wt/D`, `sv-wt/int-D` | `docs/streams/D-checkpoint-2026-12-22.md` on `D-d52` |
| E | `E-app3` `d31c8201` (merged), `E-d52` `435d0290` (checkpoint; D-52 seeds committed before any method code; root-cause script written, never run) | `phase-5/similarity` `02bd9516` | `handover/2026-12-13/E` `d378bfc8` | `sv-wt/E`, `sv-wt/int-E` | `docs/streams/E-checkpoint-2026-12-22.md` on `E-d52` |
| F | `F-gui5` `21b79e00` (merged), `F-d52` (active, Stream 3) | `phase-6/export` `3c235eb6` | `handover/2026-12-13/F` `72978470` | `sv-wt/F`, `sv-wt/int-F` | `docs/streams/F-export.md` |

Integration: `integration/2026-12-14` at `e392b525` (draft PR #15, run 26). `main` and `beta/0.1.0-phase1` at `719f527b`
and `5676219f`, untouched. Saved agents are resumed by message, never re-created; their ids are in the session log.

**Validation data (from D's checkpoint, to be verified from git history when Stream 2 reaches it):** no untouched key or tempo
set exists now. fresh9 was declared used on 14 December; fresh10 and fresh11 have each had their single run. A new set
(fresh12) must be committed before the next method revision (rule 13). Similarity seeds: development 701 and 20261215;
untouched and reserved 801, 811, 812, 813; spent and never reusable as fresh 202, 302, 501, 502, 601, 602.

## 4. Remaining work by beta priority (D-53 §6)

Classification is the lead's proposal. **Deferring any approved functionality from the beta is the owner's decision**
(§5); nothing is removed from the roadmap.

### P0: beta blockers (crash, corruption, data loss, severe regression, incorrect core behaviour)

| # | Item | Stream | State |
|---|---|---|---|
| P0-1 | Intermittent macOS ClipLoader failures (KI-74): application or harness, shown with deterministic tests, accepted by the reviewer | 1 | Deterministic tests written (5 cases, 11 paths, no sleeps; Linux: 1,000/1,000, ThreadSanitizer 600/600, no reports). **Not resolved:** nothing has run on macOS; awaiting the CI run and the reviewer |
| P0-2 | Migration 7 → 14 cannot damage an existing library: kill during migration, backup failure, disk full, read-only volume | 1 | Nine test cases written and passing on Linux (59/59, one skipped as root); a 0-byte failed backup was found and fixed; the backup is now verified before migrating (ADR-0034). Not yet run on macOS, Windows or SQLite 3.55.0; the kill tests cannot run on Windows |
| P0-3 | SQLite 3.55.0 (KI-73 WAL-reset fix) independently accepted | 1, reviewer | Evidence package exists; reviewer has not answered |
| P0-4 | **Export transaction integrity (D-55 finding 1):** an interrupted export can leave a completed-looking pack without its beside-manifest (the two-rename window Stream 3 reported as untested) | 3 | Being fixed with fault injection at every stage |

### P1: required for the integrated beta

| # | Item | Stream | State |
|---|---|---|---|
| P1-1 | Row drag by identity, not by index (a rebuilt list could move another row) | 1 | Done (`d7318e38`) |
| P1-2 | Undo/redo property test over every organisation command | 1 | Done (`ade0c891`): 11,225 commands, no defect found; not yet shown to catch a seeded fault |
| P1-3 | Library volume disappearing mid-scan, mid-audition, mid-migration | 1 | Done for scan and audition (`fc2e5a6e`; a defect fixed: a clip read short of its header was cached as whole); mid-migration by the device-error sweep only; real drives not simulated |
| P1-4 | Reviewer evidence: H1 (S-5 fit), tg.channels/1 target (Ca), vintage targets changed after measurement | 2 | Written (`C-d52` `43e789ee`, `review-04/stream-2.md`); awaiting the reviewer |
| P1-5 | Isolation audit: every unvalidated editor/DSP function refused or labelled by default, proven by test | 2 | Done for the editor: 22 of 22 unvalidated functions refused by default; one gap, the vintage styles (tooltip added; owner item 42) |
| P1-6 | Near duplicates: off by default behind an experimental switch (owner item 3), or the owner's other choice | 2 | Switch built on `E-d52` `9f444e98`, default still on in one constant until the owner answers. Root cause established on development seed 701 (the score counts only cells masked in both sounds; two notes of one patch share about 37 % and those agree); a second cause (near-unison sounds below the fingerprint's 21.5 Hz resolution) is a hypothesis. Validation specification written for the reviewer; evaluation seeds untouched |
| P1-7 | Export failure never leaves a pack that looks complete; sources unchanged; "unverified" labels and no mono claim enforced by test | 3 | Done on `F-d52` `5c4ba886` (44 failure cases; three defects fixed: an all-failed export wrote a manifest-only pack and reported completed with errors; a failed export's report said "0 problems"; the service accepted a mono request). Two small gaps being closed |
| P1-8 | Owner testing checklist, migration and recovery instructions, known limitations | 3 | Written (`docs/beta/0.2.0-test-1/` on `F-d52`); the lead checks them against Stream 1's migration evidence before the gate |
| P1-9 | GUI and workflow consistency pass across streams' screens | 3 | Done: four fixed in the export sheets, nine listed by owner (plain defects being fixed; two wait on owner item 32) |
| P1-11 | **Dither (D-55 finding 2):** the planner requests TPDF on every integer render or conversion, the screen says "When reducing"; policy, verification and truthful GUI, planner, renderer and manifest | 3, with the renderer (former C's file) | Being investigated; the policy goes to the reviewer |
| P1-10 | Beta gate package (D-52 §8) and the candidate DMG from one full CI run | Lead | After P0 and P1 |

### P2: desirable, recommended to follow the beta

Message-thread blocking proof on slow volumes and the Mac latency procedure (1); virtual-sample backup 1.1 (1; Q74);
similarity memory at one million sounds (2; budget is the owner's); key accuracy-versus-coverage write-up and the
jungle / drum & bass tempo cases (2); real-world reference dataset procedure (2); FAT32/exFAT matrix and remaining Windows
Unicode cases (3); CI workflow de-duplication proposal (3); pack details, naming and variations screens (3; Q73).

### P3: future development

Time-stretch and pitch-shift keeping length (S-5 gating; no candidate passes); compressor, filters and character effects;
S950 and Amiga vintage styles; embeddings and model evaluation (D-13); personal learning; library-wide near-duplicate list;
hardware acceptance on MPC Live 3, Polyend Tracker, Push 3 and M8 (deferred by D-51); commercial release preparation.

## 5. Proposed beta scope changes awaiting the owner

Each is a numbered item in Part 1 of [the owner approval package](owner-package-2026-12-22/B-owner-approval.md) (D-54 §4):
items 3, 42, 45, 46, 37 and 43.

1. Near-duplicate suggestions off by default (owner approval item 3).
2. Mono export unavailable in Beta Test 1 (tg.channels/1 held for the reviewer).
3. Time stretch and pitch shift keeping length unavailable (no candidate passes S-5).
4. Pack details, naming-template and variations screens not in Beta Test 1 unless Q73 is approved in time.

## 6. Cost rules in force (D-53 §5)

- One compiler cache for every worktree (`/home/claude/.ccache`, `CCACHE_NOHASHDIR=1`); one build queue; `gui` builds only,
  sanitizer builds only where threading changed and deleted afterwards.
- Targeted tests while developing; one full local suite per stream before it reports; the lead does not rebuild a tree a
  stream has already tested unless the merge changed code.
- One full CI matrix per integration checkpoint, on the integration branch's pull request only (`integration-work/*` has
  no CI; records pushes carry `[skip ci]`). Corrections are batched before a run.
- No agent reviews unchanged code. An approach that fails twice is escalated to the lead, not tried a third way.
- Coverage, criteria and visibility of failures are never reduced to save cost.
- CI (Stream 3's review, 22 December): the two Linux jobs and the stream-checks Linux job download dependencies on every run
  (no `actions/cache`, unlike macOS, TSan and Windows): the lead adds the cache at the next checkpoint. The integration pull
  request already runs once per push (its branch is not in the push list). A concurrency key that would cancel a duplicate
  push/pull-request pair on `develop`, `main` or `beta/**` is proposed and waits for a check of run history.

## 7. Usage so far (for comparison after the change)

| Period | Agents active | Full CI runs | Note |
|---|---|---|---|
| 21 Dec 23:37 to 22 Dec 05:19 | 5, then tapering | 4 (runs 23 to 26) | Runs 24 and 25 each exposed a platform failure that needed another run |
| from 22 Dec 08:57 | 3 | 0 so far | Next run planned only when P0 and P1 items are merged |

**22 December 2026, 19:11 and 19:46 UTC.** Above the normal three streams, with reasons: E restarted for SV-BETA-010 because it wrote that code and works while
others build; the export worker restarted for SV-ENG-001, a defect in its own module, so that D, who found it, can verify it independently.
The build slot stays single; neither adds CI jobs.

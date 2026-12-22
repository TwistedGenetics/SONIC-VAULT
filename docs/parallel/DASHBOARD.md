# Master development dashboard

Updated by the lead. Figures are what was actually run; "not run" means not run. Everything here is implementation evidence, not independent verification (D-29, [plan](PLAN.md)).

**Last update:** 15 December 2026, 00:46 UTC. Owner direction **D-51** (00:39): complete Stage 1 and Stage 2 together; all six streams active;
next milestone **SONIC-VAULT 0.2.0 Integrated Beta Test 1**; hardware testing and commercial release deferred (kept in the roadmap).

**22 December 09:01 UTC: the six-stream tables below are history.** The adaptive model (D-53) is recorded in
[ADAPTIVE-MODEL.md](ADAPTIVE-MODEL.md): three active streams, preserved checkpoints, P0 to P3, concurrency log. Latest tested head `e392b525`
(run 26; four intended failures on every job; confirmed independently by the reviewer). KI-74 (ClipLoader) is open and not resolved.

**21 December 23:40 UTC:** A, B, C, E, F resumed after the spend-limit stop of 15 December 06:45 (six days idle; work preserved). In flight: A the INV-01
abort then `A-beta4`; B `B-d51b`; C `C-d51b` (channels validation, vintage golden, PGHI research); E `E-app2`; F `F-gui2`. D complete. Integration run 22
(`0d4aeed0`) clean apart from the 3 intended failures.

### Agent status, 15 December 00:46

| Stream | Agent | Branch (from the integration head) | Working on | Owner questions |
|---|---|---|---|---|
| A Core | running | `integration-work/A-beta` (98750919) | 0.2.0 "Integrated Beta Test 1" naming; SQLite 3.55.0 acceptance evidence (ADR-0029, KI-73); KI-72 and D-42 stability | `owner-questions/A.md`: virtual samples outside collections, AV-1–AV-7, baseline texts |
| B Organisation | running | `integration-work/B-d51` (04dfa964, merging the head) | authorised organisation functionality not yet in the app; metadata of virtual samples in the inspector (AV-7); lows | `owner-questions/B.md` |
| C Editor | running | `integration-work/C-d51` (9468a184) | owner questions first; vintage sampler processing (F-10, measured before offered); time-stretch research (S-5 stays gating) | `owner-questions/C.md`: SG, PB, V, D-16, S-5/A-8 |
| D AI/DSP | running (new agent) | `integration-work/D-app` (04dfa964) | tempo, root, octave and key as suggestions in the app (rule 4); questions | `owner-questions/D.md`: §11 decisions, key/0.6.0 coverage cost |
| E Similarity | running (new agent) | `integration-work/E-app` (04dfa964) | duplicates and Find Similar in the app with an honestly labelled provider; index on workers | `owner-questions/E.md` |
| F Export | running (new agent) | `integration-work/F-gui` (04dfa964) | export GUI and packs in the app (screens built to the proposal, previews for approval); SFZ, Decent Sampler, XPM marked "hardware unverified"; pack QA | `owner-questions/F.md`: the eight questions, screens, .xpm files |

**Integration branch `integration/2026-12-14`** (PR #15, CI only): runs 7 to 14 all clean apart from the 3 intended gating failures (key/0.3.0,
editor S-5, ai_dsp_port_validation_report). Run 15 (`f9a61070`, virtual samples in collections) under way; local head `0a440101` adds C's
parameter bodies, the SQLite 3.55.0 pin and the DMG SHA-256 step. Record: [INTEGRATION-TESTS.md](INTEGRATION-TESTS.md),
[SESSION-2026-12-14.md](SESSION-2026-12-14.md), [STATUS.md](../../STATUS.md).

Previous update: 13 December 2026, 23:55. (At that time: read HANDOVER-2026-12-13.md first.)

At 13 December 23:55: all six stream agents were stopped. They were resumed on 3 December at 11:45 and stopped about twenty minutes later when the account's spend limit was reached. No development has run since. All work is preserved on GitHub: the stream branches as last pushed, and `handover/2026-12-13/{A,B,C,D,E,F,rehearsal}` holding every unpushed commit and uncommitted file (untested, backup only). Current commits, test results, blockers and next steps are in the handover. Decision D-50 recorded. Everything below this line is history from 2 and 3 December.

Previous update: 3 December 2026, 11:50.

**Interruption, reported explicitly:** the server process behind the development session stopped at about 14:25 on 2 December and ended all six stream agents mid-run, together with five running build and test commands (no results from those). Nothing ran for about 21 hours. Nothing was lost: every worktree and every commit is intact (unpushed local commits: A the develop merge, C 15 including the D-16 proposal, D 3 including the D-14 plan, key/0.5.0-proto and tempo/0.5.0-proto, E 6; uncommitted files kept in place). At 11:45 on 3 December all six agents were resumed from their saved state with instructions to re-run the killed builds and tests before pushing. The status below is from 2 December, 12:35, and is being refreshed as the agents report.

**Resumption confirmed at 11:47 (3 December):** all six agents are working again (builds, test suites and validation runs observed running in every active worktree; F had already committed `900a898`). **Engineering direction D-49** recorded: priorities and the consolidated evidence package for the next review.

Previous update: 2 December 2026, 12:35 (actual status, checked from the worktrees and processes).

**Development had not stalled.** All six stream agents were running and committing (latest commits 12:13 to 12:28; A was running its ASan suite, B, C and E were editing files minutes earlier). What made it look stalled from GitHub: **stream agents commit locally and the lead pushes**, and between 11:13 and 12:27 the lead had pushed only Stream F. No usage limit, session timeout, server restart or resource limit interrupted this period. At 12:30 the lead pushed every stream's committed work (uncommitted files stay with the agent working on them; nothing was lost) and opened draft PR #12 for Stream A so its work gets the full CI matrix. **From now on the lead pushes each stream as soon as its agent commits a tested increment.**

Decisions in force: D-34 (GUI approved as reference), D-35 and E-115 (Review 02), **D-36 to D-41** (variant A; restore as a new group; All/Any rules; collapse outside undo; slices as independent virtual samples; "SP-1200 style" names without emulation claims), **D-42** (both GUIs authorised; macOS SV-R26 investigation). Screenshot baselines unchanged; nothing merged into `main`; the stable beta (`beta/0.1.0-phase1`, `5676219`) unchanged.

### Agent status, 12:35

| Stream | Agent | Branch head (pushed 12:30) | PR | Since Review 02 (10:50) | Working on now | Blockers |
|---|---|---|---|---|---|---|
| A Core | running | `phase-1/final-closeout` `4ab83e0` | #12 (draft, new) | KI-69: alias targets re-validated at use, regression tests for move, rename, move into a subfolder and replacement while mounted; SV-R26 now records what the slowest write waited for (limit unchanged); investigation note for the 1,092.92 ms macOS wait (cause **not yet established**); KI-71 analysis of the SQLite report; SV-R38 cause kept open | full ASan suite; CI reproduction of the macOS wait | owner's SV-R44 Mac test |
| B Organisation | running | `phase-2/library-organisation` `eb701e2` | #4 | D-37 restore as a new group and byte-bounded undo; D-39; **D-38 All/Any rules**; canonical PNG re-encoding used for import, backup and collections; duplicate sibling names with identity, qualifier and path; imported ratings and notes listed, never applied silently; libpng 1.6.37 review | **organisation GUI in `app/`** (uncommitted: AppModel, Panels, a showcase data set); libFuzzer harnesses | none |
| C Editor | running | `phase-3/sample-editor` `afa1d10` | #5 | Review 02 defaults (ping-pong refusal, −0.3 dBFS, bit-perfect dither check); DSP specifications; **true peak against an independent high-accuracy reference, the 0.29 dB libebur128 case explained**; S-5 preregistered criteria, the four failures listed; shared editor GUI components with a gallery and side-by-side comparisons; P-2 colours proposed | **editor window, variant A** (`EditorWindowA`, uncommitted) | none |
| D AI/DSP | running | `phase-4/ai-dsp` `7a9cb1b` (pushed by D) | #6 | **Review 02 increment complete (13:00):** single-note key rows gating again (report 319/320, the FAIL is F-D12, intended); 15 of 16 frozen records reproduced identically (the 16th differs in role only); bound references kept; key/0.4.0, tempo/0.4.1, root-note/0.4.0, written-compare/0.2.0 (Python); fresh7 run once: 577/302 → 772/107; 84 relative-key errors → 0 (now reported as relative pairs) | C++ ports of the 0.4.0 set; fresh8 matrix before any further change | none |
| E Similarity | running | `phase-5/similarity` `8f1e5df` | #7 | licences first for HNSW (own implementation); exact, IVF-Flat, IVF-PQ and HNSW compared at 100k (sandbox, generated vectors, one run); conservative carry-over of pair decisions (version 2); separate relationships; reference-Mac benchmark package part A | benchmarks | none |
| F Export | running | `phase-6/export` `72471bd` | #8 | profiles 0.2; Review 02 defaults guarded; mixed-rate rule; render-key conformance; cancellation, real disk-full and program-path tests; **kits for MPC Live 3, Polyend Tracker, M8, Push 3, P-6 and MC-101/707** (Review 02 order complete); kit builder and previews engines | export GUI mockups for owner approval | owner's device runs; real renderer (C) for conformance |

Test results: each agent's sandbox runs are in its Review 03 file. CI: PR #8 at `045f53d` every job green; at `54d2900` and later, running. PRs #4 to #8 and #12 run the full matrix on the 12:30 heads (results to follow here). Lead PR #11 (Linux tmpfs for the disk-full test): every job green, **merged** (`afe8f13`). Lead PR #13 (C1 `pcm-access/1.2` decoder provenance, C2 `embedding/1.2` decoder and region identity, E-116): local contract tests 25/25 cases passed; full matrix running. Export mockups (F) sent to the owner as a ZIP with an approval document (13:00). Integration rehearsal of all six streams in a scratch worktree (F, not pushed): running.

### First full-matrix runs of the stream PRs (2 December 2026, about 03:00; lead-checked from the logs)

The PR jobs check out the **branch head**, not GitHub's merge commit, so the app and the DMG name a commit that exists on the branch. A stream's PR therefore tests integration with `develop` only after the stream merges `develop`. B, D and F had not yet merged it at these heads; C and E had.

| PR | Linux (ASan, UBSan) | Linux GUI | Windows | macOS app and tests | macOS TSan |
|---|---|---|---|---|---|
| #4 B `1826686` | pass | screenshots FAIL: the branch still has the pre-approval baselines. The rendering is pixel-identical to `develop`'s baseline | **build FAIL**: `__VERSION__` is GCC-only (in the bench) | 188/188 tests and packaged-app check pass; screenshots FAIL (stale baselines, as on Linux) | pass |
| #5 C `3de7216` | pass | pass | **3 tests did not run**: "§" in their names is mangled by ctest's filter | **canonical number text differs** for subnormal doubles: 67 of 7,100, for example `5e-324` → `4.9406564584124654e-324` | the same canonical-text failure |
| #6 D `5f1d295` | pass | screenshots FAIL (stale baselines) | pass | screenshots FAIL (stale baselines); tests pass | pass |
| #7 E `483330c` | pass | pass | **3 tests FAIL**: a temporary vector file is in use when removed (shared fixed temp names, or an open reader) | pass | pass |
| #8 F `307beef` | pass | screenshots FAIL (stale baselines) | **4 test cases FAIL**: path spelling (8.3 short name against long name), start-up cleanup removed nothing, Python command lines | **1 FAIL**: path spelling (`/private/var` against `/var`) | the same path-spelling failure |

- **Stream C's golden renders.** The golden test passed on macOS (app and TSan builds) and on Windows. The 6 deterministic renders are byte-identical to the Linux recording on all three systems. Whether the 2 repitch renders differ is not printed when the test passes; the new `print-on-pass` CI hook (`94944cd`) will show it.
- **Every real failure was sent to its stream** to fix in its current increment.
- **The stale-baseline screenshot failures** clear when B, D and F merge `develop`.

## Independent Review 01: deliverables

| # | Deliverable | Status |
|---|---|---|
| 1 | SV-R44 and schema 8 evidence | **Done.** Final run 46790990271 at `0daa8c4` passed every job: the packaged-app check (schemas 2 to 7 upgraded to 8 with a backup; newer libraries refused), screenshots 7/7 on both platforms, and the self-tests. The lead also read the logs of run 46788238474 (`67f5412`): macOS 150/150, Windows 136/136, Linux 142/142. Test build `SONIC-VAULT-0.1.0-0daa8c41-macOS.dmg` (SHA-256 `6766685b…f900`) is in the owner's Downloads for testing guide §20. Package: [stream-A](review-01/stream-A.md) |
| 2 | Organisation GUI package | B's approval package (`docs/streams/B-mockup-approval-package.md` on B's branch): nine screens, five proposals, twelve questions. **Waiting for the owner.** Package: [stream-B](review-01/stream-B.md) |
| 3 | Three editor mockups | Delivered on the "Choose the editor design" page; C's checklist marks which engine capabilities each variant needs. **Waiting for the owner's choice.** |
| 4 | Editor DSP validation | `DSP-SPECIFICATIONS.md` (every Review 01 definition); renderer 0.3.0 with true peak; golden renders per platform. Package: [stream-C](review-01/stream-C.md) |
| 5 | AI/DSP findings report | `FINDINGS-REPORT.md` on D's branch: F-D1 to F-D6 one by one, and F-D7 to F-D17 recorded as FAIL. The lead checked the run totals against the records. Package: [stream-D](review-01/stream-D.md) |
| 6 | Similarity progress | Four duplicate kinds kept apart in code and schema; the trade-off study; C++ module with parity tests; provisional measurements. Package: [stream-E](review-01/stream-E.md) |
| 7 | Export and MPC progress | Format preservation, an independent validator, and the MPC Live 3 kit (procedure, 46-file test pack, results template). No device fact is verified yet. Package: [stream-F](review-01/stream-F.md) |
| 8 | Contract updates | **Done:** PR #3 (`sv::Result`, C1–C7, `PcmReader`, registers) and C3 1.1 |
| 9 | Dashboard | This page |
| 10 | Stream review packages | **Done:** [review-01/](review-01/README.md) and draft PRs #4 to #8 |

## Test expectations changed after a measurement (disclosed, for the independent reviewer)

None of these is a product acceptance threshold. Each is recorded in the stream's commit and documents.
- **C, S-5 harness:**
  - The log-spectral sanity guard was a 3.0 dB guess written before any measurement. It became 4.0 dB after the WSOLA evaluation baseline measured 3.40 dB at ×0.5.
  - In the fourth increment, the product's spectrum code changed (`tg.spectrum/2`). The harness measured with that code, so the baseline then read 5.16 dB, and the guard was raised to 6.0 dB.
  - **Lead decision E-103:** the harness gets its own instrument, independent of the product, and the guard returns to 4.0 dB. If the baseline then fails, the failure stays and goes to the reviewer.
- **C, true-peak tests:**
  - the interpolator went from 49 to 97 taps after a first failure against libebur128;
  - the tone tests use tapered starts, because an abrupt start overshoots in both meters;
  - an explicit abrupt-start test is kept.
- **D, two C++ unit-test bounds:**
  - resampled DC: from exact to within −80 dB (SciPy itself shows −90 dB ripple);
  - passband: from ±0.01 to ±0.02 dB (SciPy and the port both measure +0.012 dB).
- **D, pad "no tempo" check:** moved to characterisation, then **restored as gating**. The outcome is finding F-D8.
- **D, C++ single-note key rows (fourth increment):** made characterisation instead of gating after one failed. Their finding (F-D12) is only partly fixed, and the same note fails in Python too, so the failure belongs to the method, not the port. The Catch2 test of that rule now uses a different note. Disclosed in the commit and in `PORT-VALIDATION.md`. **The lead has asked D to clear any future move out of gating with the lead first.**
- **C, S-5 after E-103:** with the independent instrument `tg.eval.lsd/1`, the WSOLA baseline reads 8.50, 5.95, 5.14 and 7.28 dB at ×0.5, ×0.8, ×1.25 and ×2, against the 4.0 dB guard. The guard was not raised. **The test stays failing as a known failure for the reviewer.**

## Findings from tests that did their job

- **KI-72:** SV-R44's macOS disk-image remount test failed once on the hosted Mac (PR #5 run): `hdiutil detach -force` exited 16 (resource busy). Stream A is finding out which process held the volume. A retry is allowed only if a system process held it; if Sonic Vault did, it is a defect.

- **STAT4 query plans (Stream A's test, push run 46804020205).**
  - On SQLite 3.50.4 with STAT4 (macOS, Windows, Linux), 17 of 18 statements plan identically bound and written as literals.
  - The exception is a count for a common status (18,031 of 20,000 rows): the bound form plans an index search, the literal form a full scan.
  - **Settled (push run 46808193327, all three platforms):** the executed statement does run the worse plan. SQLite rewrites a one-value `IN (?)` so STAT4 never sees the value, and the statement is not re-planned after binding. Writing it as `= ?` re-plans and runs the literal's plan. Lead decision E-109; Stream A is implementing it, and the strict test stays as it is.

## Next increments (instructed)

- **A:**
  - `Search.cpp` parameter binding;
  - the `Readers.cpp:594` UBSan report.
  
  Each with a regression test that fails first.
- **B:**
  - adopt `sv::Result` and the contracts;
  - rewrite proposal 9 onto 0008 and test 7→9 and 8→9.
- **C:**
  - adopt the contracts with rendered bytes unchanged (golden test before and after);
  - measure the r8brain passband and THD+N against an independent reference;
  - fix the low-frequency spectrum bands and restore the 60 Hz case.
- **D:**
  - adopt C2 1.1;
  - F-D15 first, then F-D11 and F-D12, as `0.3.0-proto`;
  - bring `VALIDATION.md` up to date.
- **E:**
  - adopt C2 1.1 with the golden values unchanged;
  - correct the Chromaprint line in its brief;
  - a sorted id map;
  - IVF-PQ persistence.
- **F:**
  - adopt `sv::Result`, C3, C4 1.1 and the C6 contract;
  - write ADRs 0024–0026;
  - its own `smpl` writer for a root-only test file.

## Cross-stream requests and lead decisions

Done: E-96 to E-102 in the decision register.
- The contract version rule.
- PCM-hash embedding identity (D and E agree).
- E's index keyed by PCM hash.
- ADR numbers.
- C3 1.1, with `resources/icons/builtin/` assigned to B.
- C1 on Windows: a file held by a reader cannot be written by anyone else.
- Draft PRs with review packages.

Open:
- A scanner hook so E's fingerprints need no second decode. It touches `sv_library`, so it is Stream A's, after the current fixes.
- The dither seed for conversion-only renders (C).
- Whether C's previews need their own C6 pin owner (C, F).
- F's `export_render` cache kind (to join migration 12).
- C5 label identity by taxonomy slug (D to confirm).
- `sv_fuzz_organisation` in the stream checks (B's proposal; lead).
- JUCE 8.0.15's bundled libpng 1.6.37 on Linux and Windows builds (B's finding; lead and A).
- A decoder change orphaning E's pair decisions (E to propose a carry-over).

## CI coverage

- **macOS ThreadSanitizer (KI-21):** in CI since `469a9fa`. 138/138 at its first run.
  - It also ran green on PR #3 and on `0daa8c4`.
  - Excluded by exact name: three timing assertions that run several times slower under TSan. They run in every other job.
- **Stream D's C++/Python port parity:** runs in the stream checks from the next `develop` merge. A missing CLI is an error.
- **Still owed:**
  - DSP numerical validation against DSP-Lab profiles (Phase 3a);
  - a search-performance threshold in CI (the 100k benchmark is checked on the reference Mac);
  - macOS and Windows golden renders for C (arriving with PR #5's run).

## Decisions waiting (2 December 2026, 10:55, after Review 02)

Review 02 settled most engineering questions (E-115). What remains is in two short lists; engineering is kept apart from appearance and workflow.

### For the owner: appearance and workflow

All six answered on 2 December 2026, 11:28 (D-36 to D-41).

**Export package (sent 13:00):** six screens, six proposals, eight questions (Q1 delete or Trash; Q3 pack-QA limits; others with defaults). **Next package (from D, E-116):** the tempo range (F-D17); how a relative-pair key answer is shown and whether it matches a search for either key.

### For the owner: tests and wording

| # | Item | Stream |
|---|---|---|
| 1 | SV-R44 runtime test on your Mac (testing guide §20) | A |
| 2 | SV-R38: the Volumes and Folder walks tables from the 21:06:48 report (guide §19) | A |
| 3 | MPC Live 3: the export procedure and representative `.xpm` files; no MPC claim before that. Polyend Tracker kit also ready (`POLYEND-TRACKER-VERIFICATION.md`, F `93731ba`) | F |
| 4 | ~~Similarity wording~~ **answered 13:41 (D-43 to D-47: wording approved; repitched copies separate; "Same sound, other note" shown; confirmed bulk keep; budgets provisional, both sets reported):** "Identical file", "Same audio", "Near duplicate", "Similar sound"; "Repitched copy" and "Same sound, other note" separate (technically appropriate per Review 02) | E |

Settled by Review 02 and no longer waiting on the owner: KI-71 handling (investigate upstream, no blanket exception), editor DSP defaults, analysis policies, device verification order, stereo-to-mono, manifests, mixed sample rates, kept renders, E-96 and E-97. Licence decisions with a cost will come to the owner only after the licence reviews.

### For the independent reviewer

- **Review 01 packages:** `docs/parallel/review-01/`.
- **Stream C's DSP choices:** DC removal; mid/side scaling; loudness under 400 ms; `tg.truepeak/1`; `tg.channels/1`; `tg.loudness/1`.
- **Every check or bound changed after a measurement,** in the section above: C's S-5 and width (E-111); D's two unit-test bounds and its characterisation rows.
- **The S-5 known failure.**


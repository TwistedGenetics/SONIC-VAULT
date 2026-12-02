# Master development dashboard

Updated by the lead. Figures are what was actually run; "not run" means not run. Everything here is implementation evidence, not independent verification (D-29, [plan](PLAN.md)).

**Last update:** 2 December 2026, 03:50. Since the Review 01 increments:
- every stream adopted the shared contracts and merged `develop`, except C, which is still in its increment;
- the first cross-platform PR runs found real platform bugs, now fixed and waiting for re-runs;
- two lead PRs are open: #9 (Phase 1 fixes and CI sanitizer checks) and #10 (C4 `render/1.2`).

**Running now (07:40):** no agent. All six streams have finished the work that needs no decision, and wait for the decisions below. The only thing running is PR #8's CI run for F's pre-flight.

**Earlier:** C, D and E agents. They were resumed automatically after a server restart at about 03:41, and once earlier after the usage limit. A, B and F have finished their increments.

| Stream | Branch | Head | PR | Latest PR or push run | State |
|---|---|---|---|---|---|
| A Core | `phase-1/final-closeout` | `c1707bd` | via #9 | **every job green** (46815359731) | E-109 search form (`= ?` for one value): the strict STAT4 test now passes on all three platforms; KI-72 holder-listing detach for every macOS disk-image test. `phase-1/core-library` (PR #2) is at `c1707bd` |
| B Organisation | `phase-2/library-organisation` | `dca1c75` | #4 | **every job green** (46828736599), Windows included | Windows PNG fixed (block header read one field at a time; MSVC root cause not identified); develop merged; waits for the owner's mockup decision |
| C Editor | `phase-3/sample-editor` | `7f5de4c` | #5 | run 46828740808: **17 of 17 golden renders, render keys and before-render keys identical on Linux, macOS and Windows**; the only failures are the S-5 known failure (intended) and KI-66 on Windows | export conversion, loudness (proposed), eq and stereo width; remaining stages wait for decisions (`REFUSED-STAGES.md`) |
| D AI/DSP | `phase-4/ai-dsp` | `29bf7e3` | #6 | **every job green** (46833841651), sanitizer step clean after the lead merged develop | tempo 0.4.0 (sparse loops), fresh6 72/8 → 78/2, C++ parity 514/514 |
| E Similarity | `phase-5/similarity` | `82cfd0d` | #7 | **every job green** (46828747243) | B-13 in C++: pitch-invariant candidates and the pitch-variant check (r8brain); related recall |
| F Export | `phase-6/export` | `e9515ab` | #8 | `e1aefa8` every job green (46828751578); `e9515ab` (pre-flight) run pending | E-114: destination case pre-flight (`name_collision` per item, `case_probe_failed` never a pass) and absolute path limits for Windows |
| Lead | `lead/ubsan-halt` | `e543de3` | #9, **merged** (`724b30c`) | every job green (46817371456) | A's fixes; sanitizer step (no reports in our code; KI-71 listed); Catch2 tags as labels; STAT4 executed plans equal on all platforms; KI-72 lister ran as root with 0 holders |
| Lead | `lead/contracts-2` | — | #10, **merged** (`6bb7e15`) | every job green (46804579837) | C4 `render/1.2`: render keys before rendering (E-107) |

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

## Decisions waiting (2 December 2026, 07:00)

Almost everything still open in the streams waits on one of the decisions below. Each stream's own documents give the detail and its current default.

### For the owner

| # | Decision | Stream | Where the detail is |
|---|---|---|---|
| 1 | **Test SV-R44 on your Mac:** the build in your Downloads folder, testing guide §20 | A | `docs/phase-1/TESTING-ON-YOUR-MAC.md` §20 |
| 2 | SV-R38: the 21:06:48 report's Volumes and Folder walks tables | A | testing guide §19 |
| 3 | **Editor design:** variant A, B or C, and proposals P-1 to P-12 | C | "Choose the editor design" page |
| 4 | **Organisation mockups:** nine screens, five proposals and twelve questions; also: is collapsing undoable, the undo-journal size cap, the PNG decoder recommendation | B | `docs/streams/B-mockup-approval-package.md` and `B-png-decoder-evaluation.md` |
| 5 | **KI-71:** SQLite's UBSan report. Keep it listed, update SQLite if a release fixes it, or build SQLite without UBSan with a recorded reason | lead | known issues |
| 6 | Editor defaults: normalise target (−0.3 dBFS proposed); TPDF dither for 16-bit export; ping-pong loops with a crossfade (refuse, or define a ping-pong crossfade) | C | `DSP-SPECIFICATIONS.md`, `REFUSED-STAGES.md` |
| 7 | Editor licences and character: AKAIZER terms; stretch candidates (Signalsmith, Bungee, Rubber Band or élastique); the saturation curves; the vintage-sampler characteristics | C | `REFUSED-STAGES.md`, S-5 plan |
| 8 | Analysis policy: the tempo range (F-D17); whether pads get a tempo (F-D8); whether three even hits get a tempo (F-D21); whether a loop starting on vi is minor (F-D19); whether the key rule may also move minor to major (F-D18); the root octave of weak fundamentals (F-D4); audio genre for one-shots; KI-64 | D | `docs/research/ai-dsp/VALIDATION.md` |
| 9 | Similarity labels (decision 7): "Identical file", "Same audio", "Near duplicate", "Similar sound", plus "Repitched copy" and the "Same sound, other note" hint. Recall against memory at 1M (decision 8). Part A of the reference-Mac benchmark (generated vectors only). Later: running the embedding exporter on your library | E | `docs/research/similarity/ARCHITECTURE.md` §13 |
| 10 | Export: run the MPC Live 3 procedure and send its results and reference files; the order of the next device kits; stereo-to-mono default; the manifest inside the pack; content-check thresholds; mixed sample rates as a warning; ownership of kept renders; ADRs 0024–0027 | F | `docs/research/export/` |
| 11 | Lead decisions for your review: E-96 (contract versions), E-97 (embedding identity by PCM hash) | lead | decision register |

### For the independent reviewer

- **Review 01 packages:** `docs/parallel/review-01/`.
- **Stream C's DSP choices:** DC removal; mid/side scaling; loudness under 400 ms; `tg.truepeak/1`; `tg.channels/1`; `tg.loudness/1`.
- **Every check or bound changed after a measurement,** in the section above: C's S-5 and width (E-111); D's two unit-test bounds and its characterisation rows.
- **The S-5 known failure.**


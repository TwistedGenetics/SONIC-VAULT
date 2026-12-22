# Independent engineering review package 04 (for ChatGPT)

Prepared by the lead under D-52 §5 and D-53 §7. Completed 22 December 2026 (cross-platform results added 13:50), first issued 12:23 UTC; cross-platform results are added when the
checkpoint's CI run finishes. **Everything in this package is implementation-reported** (measured and
written by the people who built it) **unless the "Independently accepted" column says otherwise.** As of this version
the only independently confirmed facts are the reviewer's own check of GitHub Actions run 50972931882.

## 1. References

| Item | Value |
|---|---|
| Repository | `TwistedGenetics/SONIC-VAULT` |
| Integration branch | `integration/2026-12-14`, head `e392b525` (draft pull request #15 into `develop`) |
| Records branch | `develop` (this package, registers, session log) |
| Stable Phase 1 | `beta/0.1.0-phase1` `5676219f`; `main` `719f527b` (both untouched) |
| CI run | 50972931882: macOS 710/714, Windows 693/697, Linux ASan/UBSan 705/709, macOS TSan 707/711, Linux GUI and screenshots passed |
| DMG of that run | `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-e392b525-macOS.dmg`, SHA-256 `5fdb51042ef1a3ba1a4ebaebf4b8d0ce2d299dc03d25010dea4908138ea81a43` (CI test build, ad-hoc signed) |
| Full run history | `docs/parallel/INTEGRATION-TESTS.md` (runs 1 to 26, every failure list) |
| Stream sections | `stream-1.md` (loader, migrations, SQLite, ADR-0031 to 0033): **complete**. `stream-2.md` (stretch measurement, mono, vintage, isolation audit, near duplicates, key; Q13, Q23, Q24, Q36, Q40, Q48, Q49, Q53, Q56): **complete**. `stream-3.md` (export integrity, export transactions, dither policy; Q2 part, Q25, Q61): **complete** |

### Cross-platform results of this package's code (run 27, 51058822483, `36039673`)

| Job | Tests | Failed | Notes |
|---|---|---|---|
| macOS arm64, app and tests | 759 | 4 intended | loader 5 of 5; migration safety 9 of 9, kill and folder-permission cases included; app self-tests pass |
| macOS arm64, ThreadSanitizer | 756 | 4 intended | no ThreadSanitizer warning; loader 5 of 5 |
| Windows x64 | 739 | 4 intended | loader 5 of 5; the kill, disk-too-full-for-backup and folder-permission migration cases do not exist there; three drive-removal tests skipped |
| Linux x64, ASan and UBSan | 754 | 4 intended and 1 time limit | no sanitizer report. The fifth is the H1 proposal evaluation at 600 s; it passes on the other three jobs; divided in `69787c12`, which passes under ASan in the cloud workspace, not yet in CI |
| Linux GUI and screenshots | | passed | |

Statements in the stream files that a test "has not run on macOS or Windows" were true when written and are superseded by this table.
KI-74: this is **one** clean macOS run of the new loader tests (two jobs). The abort itself was never reproduced on macOS.

## 2. The four failing gating tests (all intended, all visible, none to be weakened)

| Test | What it says | Status |
|---|---|---|
| `key/0.3.0: the opening bass gives natural-minor loops their key…` (F-D12 case) | key/0.3.0 gives a wrong key on this case | Fails by design until a method that passes is accepted (see §8) |
| `editor: S-5 harness: length, pitch, transients and spectrum measured for a stretcher` | No time-stretch candidate meets the S-5 criteria | Fails; no candidate passes |
| `editor: S-5 harness FINDING (H1)…` | The criterion's four-parameter pitch fit mis-converges when started at the nominal frequency | Made gating by the lead on 22 December (`e063d97a`); instrument unchanged pending review (§6) |
| `ai_dsp_port_validation_report` | 463 PASS, 2 FAIL, 0 ERROR of 465 gating rows: key/0.3.0 and key/0.4.0 both name F major for one sustained detuned note that has no key. The method is wrong, not the port (the Python reference does the same) | Fails; ends only by a reviewer decision (Q40), because frozen versions are never edited. **Correction:** an earlier version of this page said it fails for missing evidence; that is a separate gap (no analytic rows for the newer ports: ERROR). `stream-2.md` K.1 |

## 3. Outstanding defects and risks, ranked

| Rank | Item | Severity | State | Where |
|---|---|---|---|---|
| 1 | Intermittent macOS failures around `ClipLoader` callbacks (KI-74): run 20 abort (`mutex lock failed: Invalid argument`), run 25 regression test `2 == 1` | Possible lifetime defect in audition loading; beta blocker until disproved | Reported as two test defects. Deterministic tests of 11 lifetime paths pass on Linux (§5). **Not resolved:** none has run on macOS and the abort was never reproduced there | §5; `stream-1.md` 1 |
| 2 | Migration 7 → 14 on an existing library when interrupted, or when the backup or disk fails | Data loss if wrong | Failure-path tests pass on Linux; a real defect found and fixed (a failed backup left a 0-byte file with a backup's name); the backup is now verified first (ADR-0034). Not yet run on macOS, Windows or SQLite 3.55.0 | §4; `stream-1.md` 2 |
| 3 | Near-duplicate suggestions: precision 0.071 on 10,000 generated tonal one-shots (0.238 at 1,000) | Misleading results; no destructive action exists | Lead recommends off by default in the beta; root cause and validation specification written (§9) | §9 |
| 4 | Acceptance criteria changed after measurement (three cases) | Integrity of the acceptance record | Disclosed; original and changed values kept | §7 |
| 5 | S-5 fit defect H1: 7 of 56 recorded T2 verdicts used the fit outside its reliable range (none would change by zero crossings) | Integrity of an acceptance instrument | Gating; correction proposal evaluated, for the reviewer (§6) | §6 |
| 6 | Similarity memory at one million sounds: 1,120 to 1,453 MiB added against 1 GB | Budget miss at a size not yet real | Recorded as a miss; options to be measured | §9 |
| 6a | Export interrupted during its commit could leave a pack without its manifest | A pack that looks complete and is not | Fixed for a process that ends; ordered flushes for removed storage; real media and power loss untested | §13; `stream-3.md` A.6 |
| 7 | Export to a destination that refuses the planned names (Windows; exFAT/FAT32 by reasoning) | Failed export, no data loss | Fixed with a destination probe (`8d8ce959`); Windows confirmed in run 26; real exFAT/FAT32 volume not tested | INTEGRATION-TESTS runs 24 to 26 |
| 8 | Export dither: noise was added to samples that were already exact (same or longer word) | Audible only as low-level noise; the screen said otherwise | Fixed by policy, proposed and not accepted | §14; `stream-3.md` B.3 |
| 9 | The screenshot comparison tolerance passes a two-text change (Stream A's finding) | A changed screen could pass CI | Open; checked by eye meanwhile | KI register |

## 4. SQLite 3.55.0 and database protection

Evidence: `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md` on the integration branch; ADR-0029. Reported: the pin moves from
3.50.4 to 3.55.0 for SQLite's WAL-reset fix (KI-73); no test reproduces KI-73 itself; the guard test passes on macOS,
Windows and Linux in run 24 (each job printed "SQLite 3.55.0"); downgrade check on Linux with ASan/UBSan: a schema-7 fixture
migrated 7 → 14 by the 3.55.0 build and its `library-v7-…` backup both open with 3.50.4's shell with `integrity_check` ok,
3.50.4 writes, 3.55.0 reopens ok; 39 of 39 database, upgrade and backup tests. **Not covered:** the downgrade check on macOS
and Windows; the Phase 1 app itself opening the backup; the SQLite version inside the packaged DMG is not printed by any
step.

Migration failure and recovery (`stream-1.md` 2.2, Linux only): nine cases, among them the process killed inside each of
migrations 8 to 14, disk full and device error at each of 197 writes (131 left schema 7 unchanged, 66 fully upgraded), and
the backup failing. 59 of 59 migration, upgrade, backup and schema tests, one skipped because the workspace runs as root.
On Windows the kill, disk-too-full-for-backup and folder-permission tests are compiled out. **Not simulated anywhere:** a
kill during the commit itself, and power loss.

Question for the reviewer: is this sufficient to accept ADR-0029, and what further evidence is required before a real
library is migrated?

## 5. ClipLoader lifetime and thread safety

History, all implementation-reported: (a) run 20, macOS only, test INV-01 aborted once; Stream A attributes it to the test
destroying a mutex and condition variable before the `ClipLoader` whose callbacks use them, reproduced under ThreadSanitizer
on the old test at 1 in 168 repeats (Linux), fixed by declaration order in `7a837899`. (b) Runs 21 and 22 passed **with the
old test** (the fix was not yet merged; an earlier statement that it was is corrected in the record). (c) Run 25, macOS only,
the new regression test failed `REQUIRE( calls == 1 )` with 2; attributed to the test sleeping 60 ms while the loader's early
hand-over calls back after about 0.1 s; reproduced by lengthening the sleep; fixed in `2e024686` with a test-only counter
`ClipLoader::loadsBegunForTests`. (d) Run 26 passed. Stream A states no double callback is possible from the code
(`publish` sets `handedOver`; `run()` calls back at the end only when it is false) and that `AppModel` captures only a shared
`alive` flag.

Deterministic tests (`stream-1.md` 1.5, 1.6): five cases, 11 lifetime and cancellation paths, gates instead of sleeps,
including a request not begun at destruction. Linux: 1,000 of 1,000 repeats under load at `51e8cd76`; ThreadSanitizer 600 of
600 with no report at the final code `5afa225d`. **Unverified:** nothing here has run on macOS, where both failures happened;
the abort was never reproduced there; the unknown-length decode path is not covered.

Questions for the reviewer: does this settle "test harness, not application"; and how many clean macOS runs are wanted before
KI-74 closes?

## 6. S-5 harness and finding H1

Records: `docs/research/editor/S5-EVALUATION-PLAN.md` (§9 to §11), `S5-CORRECTION-2026-12-22.md`, `S5-FIT-DRIFT-2026-12-22.txt`,
`S5-PGHI-run1.txt`, `S5-STEREO-run1.txt`, `S5-STEREO-run2.txt`; instrument `SineFit.h` (`pitchFitCents`); test
`tests/streams/editor/test_stretch_harness_checks.cpp`. Reported: the zero-crossing instrument is within 2.01e-05 cents on
168 analytic sines; the four-parameter fit, started at the nominal frequency, is wrong once the start drifts 0.76 to 0.78
cycles over the fitted span (3,328 fixtures); 7 of 56 recorded T2 verdicts are affected and none changes by zero crossings.
PGHI (`tg.eval.pghi/1`), preregistered and run once: 16 of 16 conditions fail at least one criterion. T9 was measured with
`tg.eval.stereo/1`, **an instrument the reviewer has not seen**: WSOLA 8 of 8 time ratios, Signalsmith Stretch 8 of 16,
Bungee 0 of 16, PGHI 1 of 16. T11 (listening test) is not measured: ERROR.

Questions for the reviewer: the fit's starting point, or which instrument T2 should use; the definition of
`tg.eval.stereo/1`; whether a resampler's scaling of an inter-channel delay counts against T9; and why the gating S-5 test guards
pitch at 5 cents by zero crossings when the criterion says ±1 cent by the fit. The proposed correction (start the fit from
the zero-crossing estimate) was evaluated on a separate copy: right on every pure sine, but **not robust to broadband noise
at −20 dB or more**, where the zero crossings themselves are 525 to 3,111 cents out (`stream-2.md` item 1).

## 7. Acceptance criteria changed after measurement (complete list known to the lead)

| Criterion | As first written | Measured against it | Changed to | Who changed it | State |
|---|---|---|---|---|---|
| Vintage (Ve) stimulus | 30,000 Hz | S1000 style missed by 0.246 dB | 30,050 Hz (the **target** changed) | Stream C, disclosed | For the reviewer; both results kept. The two-path explanation was not tested independently |
| Vintage (Vg) peak | output peak within full scale | MPC60 style 1.076046, S1000 style 1.015548: missed | target unchanged; the **processing** changed: a hard clip to [−1, 1] was added | Stream C, disclosed | For the reviewer. The clip's own distortion was not measured. **Correction:** this page earlier said no limit was stated |
| tg.channels/1 (Ca) | "M + S = L and M − S = R exactly" | fails at 19 of 8,820 frames of one float source, at most 0.49 ulp | "exact wherever L ± R is exact in double, otherwise within 1 ulp" | Proposed by Stream C; **not accepted by the lead**; the test checks the proposed form and prints the 19 frames | Feature held off (`channelsByDefault = false`) |
| Stereo width bound | within 2 ulp | 2.20 ulp | within 6 ulp | Stream C, 2 December, disclosed in spec §11 | For the reviewer; not re-derived for this package |
| EQ, 0 dB bands | bands at 0 dB are the identity | see spec §10 | 0 dB bands are skipped | Stream C, 2 December, disclosed in spec §10 | For the reviewer; not re-derived for this package |
| S-5 finding H1 test | `[!mayfail]` as written by Stream C | | gating | Lead, `e063d97a` (stricter) | In force |
| Export self-test render count | `renders >= 1` at export | | render asserted at the preview step, `renders == 0` at export | Stream F (stricter) | In force |

The per-style vintage tables (target, source of target, measured) are in `stream-2.md` item 3; every editor criterion as
first written, with its state, is in Q23 there.

## 8. Key detection

Reported on fresh11 (synthetic, run once): key/0.3.0 214 right, 243 wrong, 75 refused; key/0.6.0 134 right, 0 wrong, 398
refused. The app suggests from 0.3.0 and stores suggestions as evidence, never as values. Six frozen
versions over the nine used key sets (3,070 records each), wrong kept apart from refused, are in `stream-2.md` K.2:
key/0.6.0 gives no wrong key on any record, but eight of the nine sets were its development material, so fresh11 is its only
out-of-sample evidence. Recommendation: suggest from key/0.6.0 (Q40); its cost is 120 of the 214 keys 0.3.0 gets right on
fresh11. No real-world figure and no untouched set exist.

## 9. Near duplicates and similarity

Records: `prototypes/similarity/RESULTS.md` (§7 near-duplicate/0.2, §8 scale), `NEAR-DUPLICATE-0.2-PROTOCOL.md`,
`SCALE-VALIDATION-PROTOCOL.md`. Reported, generated data only: near-duplicate/0.1 in the app; on fresh set F1 (seed 601)
recall 0.9627, 242 false positives (1.19 %, above the 1 % its threshold was chosen for); 0.2-proto (a duration gate frozen
before the fresh run) 103 false positives at recall 0.9618; on tonal one-shots precision 0.247 (0.1) and 0.396 (0.2) at
1,000 sounds, and 0.071 (0.1) at 10,000. Cause established on development seed 701: the
score counts only cells masked in both sounds, and two notes of one patch share about 37 % of them, the coinciding harmonics.
A second cause (near-unison sounds below the fingerprint's 21.5 Hz resolution) is a hypothesis. Exact
search at one million sounds meets its time criteria (cloud workspace, seeded data); memory does not. Score distributions, the
class taxonomy and the proposed validation specification are in `stream-2.md` N.1 to N.7. No acceptance threshold is changed
before the reviewer answers.

## 10. Mono conversion (tg.channels/1)

Reported: targets (Ca) to (Ch) committed before measurement; (Cb) to (Ch) met (levels within 1.6e-08 dB; NumPy 15 of 15 bit
for bit; SciPy within 3.4e-06 dB); (Ca) fails as written (see §7). Held off. Later targets (Ci) to (Cn) met on Linux.
**Undefined:** a NaN or infinite source sample is rendered, not refused. Full submission: `stream-2.md` item 2.

## 11. Remaining DSP-Lab validation

DSP-Lab is not modified from this project. **Correction (22 December, 18:28):** this page said DSP-Lab has no code yet; that is
out of date, its M1 core (v0.2.0) is on its `main`. No Sonic Vault stage has been run through it so far, so **no stage has been
validated through DSP-Lab**; every reference is this repository's own independent one. D-57 §6 asks for that work. The status of each stage is in `stream-2.md` Q23 and item 4
(isolation audit: 22 of 22 unvalidated functions refused by default). Analytic port rows for key/0.5.0 and 0.6.0, tempo/0.4.2
to 0.7.0 and root-note/0.5.0 and 0.6.0 do not exist: ERROR.

## 12. Engineering questions from the owner package

`docs/parallel/owner-package-2026-12-22/A-engineering.md`: 13 items with the lead's recommendations.

## 13. Export transaction integrity (D-55 finding 1)

Design `export-transaction/1`, full fault table and tests: `stream-3.md` A.6. The pack is the completion marker and the last
thing put in place, by one rename: `sealed` written, previous export moved aside, flush, beside-manifest, flush, **pack
(commit point)**, flush, `committed`, staging removed. The next start rolls back anything interrupted before the commit point
(previous export restored; our manifest removed only if its hash matches) and tidies anything after it. An interrupted job is
always recorded as failed. The flushes between steps were added in the lead's review: without them, storage pulled mid-commit
could have kept the pack and lost its manifest, which is the reviewer's finding in another form.

Tested on Linux with injected faults and a process ended just before and just after each rename: 8 test cases, 7,879
assertions. **Not tested:** a real exFAT or FAT32 card, a card pulled out, power loss, macOS, Windows. On Windows the folder
flush does nothing; on macOS it is `fsync`, not `F_FULLFSYNC`. Where a volume has no exclusive rename, a check-then-rename
window remains.

Questions for the reviewer: should an interrupted export whose pack is complete stay `failed`, or be verified and recorded
`completed`; is `completed_with_errors` right when the final flush fails; should macOS use `F_FULLFSYNC`?

## 14. Dither behaviour (D-55 finding 2)

Measurements and the proposed policy, one test per row: `stream-3.md` B.3. **Proposed, not accepted.** The renderer applies
exactly the dither it is asked for, once. The defect was in the export planner, which asked for TPDF on every integer render,
so 16-bit audio written again at 16 bits, or widened to 24, had noise added to samples that were already exact. It now asks for
dither only after a real reduction, a rate or channel change, a recipe, or a float, lossy or 32-bit-integer source; never for a
copy or float output; once, in the last step. Error variance in LSB² for float32 to 16-bit: 0.0840 undithered (1/12 expected),
0.2493 with one TPDF stage (1/4), 0.4997 with two (1/2). A two-step export measures 0.2519: dithered once.

Questions for the reviewer: dither when a recipe only trims or reverses (the samples are exact, but the planner does not
inspect recipes, so it dithers); dither when resampling to a longer word; the expected-variance reference (Lipshitz, Wannamaker
and Vanderkooy, JAES 1992) was **cited from memory and needs confirming**. Not measured: FLAC and AIFF decoders, stereo, other rates.

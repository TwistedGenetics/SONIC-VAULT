# Independent engineering review package 04 (for ChatGPT)

Prepared by the lead under D-52 §5 and D-53 §7. Started 22 December 2026; sections marked **pending** are being written by
the streams and are added here as they arrive. **Everything in this package is implementation-reported** (measured and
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
| Stream sections | `stream-1.md` (core, organisation, stability): **pending**, on `integration-work/A-d52`. `stream-2.md` (DSP, editor, intelligence): editor, mono, vintage, stretch measurement and near duplicates written, key **pending**, on `integration-work/E-d52` then `D-d52`. `stream-3.md` (export integrity; Q2 part, Q61, Q25 export side) and its appendix: written, on `integration-work/F-d52` `fc93d7bc`. All are merged to the integration branch at the checkpoint |

## 2. The four failing gating tests (all intended, all visible, none to be weakened)

| Test | What it says | Status |
|---|---|---|
| `key/0.3.0: the opening bass gives natural-minor loops their key…` (F-D12 case) | key/0.3.0 gives a wrong key on this case | Fails by design until a method that passes is accepted (see §8) |
| `editor: S-5 harness: length, pitch, transients and spectrum measured for a stretcher` | No time-stretch candidate meets the S-5 criteria | Fails; no candidate passes |
| `editor: S-5 harness FINDING (H1)…` | The criterion's four-parameter pitch fit mis-converges when started at the nominal frequency | Made gating by the lead on 22 December (`e063d97a`); instrument unchanged pending review (§6) |
| `ai_dsp_port_validation_report` | The Python-to-C++ port validation report has missing evidence, which is ERROR, never PASS | Fails; **pending** Stream 2's account of exactly what is missing |

## 3. Outstanding defects and risks, ranked

| Rank | Item | Severity | State | Where |
|---|---|---|---|---|
| 1 | Intermittent macOS failures around `ClipLoader` callbacks (KI-74): run 20 abort (`mutex lock failed: Invalid argument`), run 25 regression test `2 == 1` | Possible lifetime defect in audition loading; beta blocker until disproved | Reported as two test defects (declaration order; a sleep-based assumption). **Not resolved.** macOS abort itself never reproduced locally. Deterministic tests pending | §5; `tests/unit/test_engine.cpp`, `tests/unit/test_library.cpp`, `modules/sv_engine/src/ClipLoader.cpp` |
| 2 | Migration 7 → 14 on an existing library: interrupted migration, backup failure, disk full, read-only volume | Data loss if wrong | Backup-first and integrity checks exist; failure-path tests pending | §4 |
| 3 | Near-duplicate suggestions: precision 0.071 on 10,000 generated tonal one-shots (0.238 at 1,000) | Misleading results; no destructive action exists | Lead recommends off by default in the beta; root cause and validation specification pending | §9 |
| 4 | Acceptance criteria changed after measurement (three cases) | Integrity of the acceptance record | Disclosed; original and changed values kept | §7 |
| 5 | S-5 fit defect H1: 7 of 56 recorded T2 verdicts used the fit outside its reliable range (none would change by zero crossings) | Integrity of an acceptance instrument | Gating; correction proposal pending | §6 |
| 6 | Similarity memory at one million sounds: 1,120 to 1,453 MiB added against 1 GB | Budget miss at a size not yet real | Recorded as a miss; options to be measured | §9 |
| 7 | Export to a destination that refuses the planned names (Windows; exFAT/FAT32 by reasoning) | Failed export, no data loss | Fixed with a destination probe (`8d8ce959`); Windows confirmed in run 26; real exFAT/FAT32 volume not tested | INTEGRATION-TESTS runs 24 to 26 |
| 8 | Export dither: the planner asks for TPDF on every integer render or conversion (`Planner.cpp:36`), while the screen and `Planner.h:119` say only when the word length is reduced | Label and behaviour disagree; audible only as dither noise where none was expected | Found by Stream 3 while writing the package; whether the renderer dithers in those cases is not yet checked | `stream-3.md` Q25 |
| 9 | The screenshot comparison tolerance passes a two-text change (Stream A's finding) | A changed screen could pass CI | Open; checked by eye meanwhile | KI register |

## 4. SQLite 3.55.0 and database protection

Evidence: `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md` on the integration branch; ADR-0029. Reported: the pin moves from
3.50.4 to 3.55.0 for SQLite's WAL-reset fix (KI-73); no test reproduces KI-73 itself; the guard test passes on macOS,
Windows and Linux in run 24 (each job printed "SQLite 3.55.0"); downgrade check on Linux with ASan/UBSan: a schema-7 fixture
migrated 7 → 14 by the 3.55.0 build and its `library-v7-…` backup both open with 3.50.4's shell with `integrity_check` ok,
3.50.4 writes, 3.55.0 reopens ok; 39 of 39 database, upgrade and backup tests. **Not covered:** the downgrade check on macOS
and Windows; the Phase 1 app itself opening the backup; the SQLite version inside the packaged DMG is not printed by any
step. Migration failure-path tests: **pending** (stream 1).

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
`alive` flag. **Unverified:** the macOS abort was never reproduced on macOS; one request state ("not begun at destruction")
has no deterministic test. Deterministic lifetime, cancellation and thread-safety tests and the reproduce commands:
**pending** (stream 1).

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
`tg.eval.stereo/1`; whether a resampler's scaling of an inter-channel delay counts against T9. The full submission with
the proposed correction evaluated on a separate copy: **pending** (stream 2).

## 7. Acceptance criteria changed after measurement (complete list known to the lead)

| Criterion | As first written | Measured against it | Changed to | Who changed it | State |
|---|---|---|---|---|---|
| Vintage (Ve) stimulus | 30,000 Hz | (in DSP-SPECIFICATIONS §12) | 30,050 Hz | Stream C, disclosed | For the reviewer; both results kept |
| Vintage (Vg) output | no limit stated | (in §12) | output limited to full scale | Stream C, disclosed | For the reviewer; the cross-platform golden render depends on it |
| tg.channels/1 (Ca) | "M + S = L and M − S = R exactly" | fails at 19 of 8,820 frames of one float source, at most 0.49 ulp | "exact wherever L ± R is exact in double, otherwise within 1 ulp" | Proposed by Stream C; **not accepted by the lead**; the test checks the proposed form and prints the 19 frames | Feature held off (`channelsByDefault = false`) |
| S-5 finding H1 test | `[!mayfail]` as written by Stream C | | gating | Lead, `e063d97a` (stricter) | In force |
| Export self-test render count | `renders >= 1` at export | | render asserted at the preview step, `renders == 0` at export | Stream F (stricter) | In force |

The per-style vintage tables (target, source of target, measured): **pending** (stream 2).

## 8. Key detection

Reported on fresh11 (synthetic, run once): key/0.3.0 214 right, 243 wrong, 75 refused; key/0.6.0 134 right, 0 wrong, 398
refused. The app suggests from 0.3.0 and stores suggestions as evidence, never as values. Accuracy versus coverage across
methods, wrong kept apart from refused: **pending** (stream 2, after the near-duplicate work). No real-world figure exists.

## 9. Near duplicates and similarity

Records: `prototypes/similarity/RESULTS.md` (§7 near-duplicate/0.2, §8 scale), `NEAR-DUPLICATE-0.2-PROTOCOL.md`,
`SCALE-VALIDATION-PROTOCOL.md`. Reported, generated data only: near-duplicate/0.1 in the app; on fresh set F1 (seed 601)
recall 0.9627, 242 false positives (1.19 %, above the 1 % its threshold was chosen for); 0.2-proto (a duration gate frozen
before the fresh run) 103 false positives at recall 0.9618; on tonal one-shots precision 0.247 (0.1) and 0.396 (0.2) at
1,000 sounds, and 0.071 (0.1) at 10,000. The cause as understood so far: neighbouring notes of one timbre match. Exact
search at one million sounds meets its time criteria (cloud workspace, seeded data); memory does not. Root cause with score
distributions, the class taxonomy and the validation specification: **pending** (stream 2). No acceptance threshold is
changed before the reviewer answers.

## 10. Mono conversion (tg.channels/1)

Reported: targets (Ca) to (Ch) committed before measurement; (Cb) to (Ch) met (levels within 1.6e-08 dB; NumPy 15 of 15 bit
for bit; SciPy within 3.4e-06 dB); (Ca) fails as written (see §7). Held off. Full submission: **pending** (stream 2).

## 11. Remaining DSP-Lab validation

`ai_dsp_port_validation_report` fails for missing evidence; DSP-Lab itself is not modified from this project. The list of
what DSP-Lab validation each processing stage still needs: **pending** (stream 2's isolation audit).

## 12. Engineering questions from the owner package

`docs/parallel/owner-package-2026-12-22/A-engineering.md`: 13 items with the lead's recommendations.

## 13. Export transaction integrity (D-55 finding 1)

The reviewer's concern, and Stream 3's own disclosed gap: a process ended between the two renames (pack moved into place,
beside-manifest not yet) is untested, so a completed-looking device pack could exist without its separate manifest. The
transaction and recovery design, the stage × fault table and its deterministic tests: **pending** (`stream-3.md`).
Already reported (implementation-reported, Linux): 44 failure cases and an abort helper that ends the process at every
file an export creates leave nothing that looks finished; an all-failed export now fails with `nothing_written`.

## 14. Dither behaviour (D-55 finding 2)

Reported fact: `Planner.cpp:36` requests TPDF on every integer render or conversion; the export screen and `Planner.h:119`
say "When reducing (TPDF)". Whether the renderer dithers in the extra cases, and how many times dither is applied across
stages, has not been measured. The measurements per case (bit-perfect copy, reduction, expansion, rate conversion,
processed audio to integer, float exports, multiple stages), the proposed policy table and its numerical tests:
**pending** (`stream-3.md`, "Dither policy (proposed, for ChatGPT)"). Nothing about dither is accepted.


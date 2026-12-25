# Inter-stream integration tests (plan)

Lead document for the independent engineering checkpoint of 2 December 2026. Stream tests prove each
stream against contract mocks; these tests prove the streams against each other. They live on an
integration branch (`integration/*`, built from `develop` plus the stream heads under test) until the
streams themselves are accepted into `develop`, then move to `tests/integration/` on `develop`.
Nothing here merges an unaccepted stream into `develop` or `main`.

| Area | What is proven | Streams | Inputs | Pass condition |
|---|---|---|---|---|
| Contracts | Every provider meets its contract's guarantees, not just the mock: C1 (`PcmReader`), C2 (D's provider), C3 (B's store), C4 (C's renderer), C6 (F's cache), C7 (B's backup) | all | the contract test suite run against real providers | every guarantee test passes against each real provider |
| Migrations | 0008 → 0009 (B) → 0010 (D) → 0011 (E) → 0012 (F) apply in order on a fresh database and on a schema-8 database made by `develop`; no shared table or index names; backups before migrating; rollback tests | lead, B, D, E, F | fresh and schema-8 fixtures | integrity ok, 0 foreign-key violations, each migration's own tests pass, user data unchanged |
| Rendering | C's real renderer produces renders whose keys equal the keys predicted before rendering (C4 1.2), across C's 17 golden renders, on all three platforms | C, F | C's golden set | F's `checkRenderKeys` reports no mismatch; golden renders byte-identical to the recordings |
| Similarity | D's embedding provider feeds E's index: C2 1.2 identity (`inputHash`, decoder, region) round-trips through storage; pair decisions survive a decoder change only under D-46's rule | D, E | synthetic fixtures | `sameInput` identity preserved; carry-over cases as specified |
| Export | A pack project from B's collections, rendered by C's renderer through F's cache and written by F's exporter, passes F's validator; nothing is written inside a library | B, C, F | synthetic library | validator OK; source hashes unchanged before and after |
| Organisation and editor GUI | The integrated app opens the organisation screens and the variant A editor on synthetic data; screenshots compared with the mockups (not baselines) | B, C | showcase data | comparison images produced; baselines untouched |

**Status:** plan. Rehearsal 1 (2–3 December) produced no result; its runs were killed (HANDOVER-2026-12-13 §4).

## Rehearsal 2 (14 December 2026, lead; local branches, not pushed)

Environment: cloud workspace, Linux x86-64, 2 vCPU, GCC 13.3, RelWithDebInfo, system SQLite 3.45.1
(SESSION-2026-12-14.md, "Build environment"). CI on Windows and macOS is still to come; it is the authority.

**Step 1: merge.** `develop` `9910459`, then the pushed stream heads in order: A `106eff2`, B `18abd0f`, C `f6f52b4`,
D `ec9d13d`, E `567fd3f`, F `b01f1cd`. **All six merge without a conflict** (`78785a2`). The tree builds (479 s). C's
`sv_recipe` and F's test-only recipe stand-in link side by side without a clash.

**Step 2: full suite as merged (no new migrations wired): 519 of 522 pass.** The 3 failures are exactly the intended
gating ones: key/0.3.0 F-D12 (D), `ai_dsp_port_validation_report` (D), S-5 (C). 2 are skipped (F's real read-only and
disk-full volume tests need a non-root user; they run in CI).

**Step 3: migrations 0009 to 0012 wired** from the proposals, byte for byte (`e6da783`: `0009_organisation` B,
`0010_ml_registry_and_provenance` D, `0011_near_duplicates` E, `0012_render_cache` F). The app's own `migrate()` takes
a library **from every released schema, 2 to 7 (the owner's library is at 7), to 12** without an error. The
upgrade test's `currentSchema() == 8` expands to `12 == 8`. Fresh libraries open at 12 throughout the suite.
**476 of 522 pass; 46 fail:** the 3 intended failures, plus 43 test-harness assumptions that 8 is the newest schema or
that a proposal is applied on top of the database. These are A's 0008 tests (2), B's organisation helpers `applyProposed` and `applyAsMigration9`
with `baseVersions()` (about 40) and F's proposed-schema test (1). No product failure was found. Streams A, B and F are making
those tests independent of later built-in migrations, with checks unchanged. D's order test documents that 11 needs 10 (lead
decision, 14 Dec).

## Integration branch `integration/2026-12-14` (14 December 2026; PR #15, draft, CI only, not merged)

Built from `develop` `c9e6276` and the pushed stream heads after the streams made their tests robust to later migrations:
A `d239a72`, B `ab75328`, C `5848828` + `f1f7dd1`, D `ec9d13d`, E `7d41d92`, F `b92d891`, then migrations 0009–0012
(`f49a59b`); head `bf3d4f9`.
- **Merge:** two conflicts, both between B and C in the app (`app/CMakeLists.txt`; `design/tokens/modular-dark.json`),
  resolved by union (`40ecef5`). Stream A reviewed the resolution: correct, with B's 5 and C's 11 tokens and nothing dropped (`d002974`).
- **Local (Linux, 2 vCPU):** 531 of 535 pass; failures are the 3 intended ones plus `gui_theme_has_no_literal_colours`, which
  C fixed in `f1f7dd1` (merged as `bf3d4f9`). The GUI build compiles both streams' app code (962 s).
- **CI, run 49241676959 at `bf3d4f9`:** every test job fails only the 3 intended gating tests (S-5; key/0.3.0 F-D12;
  `ai_dsp_port_validation_report`).

| Job | Result |
|---|---|
| Linux x64, ASan + UBSan | 532 of 535; "No sanitizer reports in Sonic Vault code"; KI-71 third-party warning (SQLite 3.50.4; ADR-0029 pending) |
| Linux GUI and screenshot regression | pass (Phase 1 baselines unchanged) |
| Windows x64 | 521 of 524 |
| macOS arm64 (app + tests) | 537 of 540 |
| macOS arm64 ThreadSanitizer | 534 of 537, no ThreadSanitizer report |

- **Migrations:** every released schema, 2 to 7 (the owner's library is at 7), migrates to 12 through the app
  (A's whole-chain test; B's 7→9 and 8→9; F's byte-identity check of 0012).
- **Not yet covered:** the render-key conformance run (C's renderer through F's check) and the editor self-test in CI (step
  added to `build.yml` on develop for the next run). Running the integrated app on macOS (owner's Mac) needs the owner.

**Run 2 (`80fe1d9`, run 49258482304):** the newest heads (B's screens 02–09 and SV-R26; C's fixes of A's review; D's set
0.6.0 ports; E's mapped rows), a second round of B+C conflicts resolved by union (`eaad412`), 0010 refreshed from D's proposal
(comments only), and the render-key conformance test. Only the 3 intended failures: Windows 526/529, macOS 542/545,
Linux ASan/UBSan 537/540 with no sanitizer report in our code. The TSan job was cancelled by the next push.

**Run 3 (`bacfcae`, run 49264623351): the first run with the macOS app-level steps** (CI fix `accb15f`; before it, they
were skipped on every branch with intended failures). Test steps: only the 3 intended failures (Windows 526/529, macOS
542/545, macOS TSan 539/542 with no ThreadSanitizer report, Linux 537/540 with no sanitizer report). Render-key
conformance passes on all three systems. macOS app steps pass: the deployment target check, GUI screenshots and baselines, the
evidence self-test, SV-R26 scripted use, DMG packaging, and the packaged app opening existing libraries at schemas 2–7 and current.
**One real defect found: the editor self-test aborts on exit on macOS.** Every check prints "ok", then the app
terminates with `std::system_error: mutex lock failed: Invalid argument` (a mutex used after destruction during shutdown).
Linux does not show it. Stream C is reproducing it on the integrated tree (ASan/TSan GUI builds) and fixing it.

**Runs 4 and 5 (`2f4302c`, then `a7928ec`):** everything merged by 14:37 UTC (commit `2f4302c`): A's merge of A, B and C app code (`b9e808e`), C's abort fix
and integration self-test, E's similarity test, F's export and contracts tests. Run 4 (49311108691) did not compile on clang or MSVC
(F's test narrowed a double to int64 in braces); fixed in `a7928ec`, with all integration files checked under clang. **Run 5
(49314025403):** Windows 539/543 and macOS 555/559. The failures are the 3 intended ones plus the known export-rate defect (test
"a virtual sample of a 48 kHz source in a pack converted to 44.1 kHz", ADR-0030, being fixed by F). **macOS app steps all pass,
including the editor self-test: the exit abort is fixed on macOS.** Screenshots and baselines, the evidence self-test, SV-R26 scripted
use, DMG packaging and the packaged app opening existing libraries all pass. Render-key conformance, similarity (2/2) and the
contracts against real providers pass on Windows and macOS.

| INTEGRATION-TESTS row | State at run 5 |
|---|---|
| Migrations | done (every released schema to 12) |
| Rendering | done, three systems |
| Contracts against real providers | done (C1, C2, C3, C4, C6, C7; the guarantees that can't run against a real provider are listed in EXPORT-CONTRACTS) |
| Export end to end | passes except the 48 kHz→44.1 kHz case (ADR-0030) |
| Similarity (D→E) | done |
| Organisation and editor GUI | done (integration self-test 24/24; comparisons; ASan, UBSan and TSan record with 0 reports) |

**Run 6 (`90ca30d`, run 49322740843): the integrated Phases 2–6 build is clean apart from the 3 intended gating failures.** It contains
the final heads of this session: A `3c643b9` with A's integration merge of A, B and C app code (`1867bcf`); B `184a0e2`; C `a1af39a` with
the abort fix; D `f2141ca` (set 0.7.0 ports); E's integration test; F `3c235eb` (ADR-0030 two-stage export, cache mirror, DatabaseCatalogue).
Results: Linux ASan/UBSan 558/561 with no sanitizer report in our code; Windows 547/550; macOS 563/566. **Every macOS app step passes:**
screenshots and baselines, the evidence and editor self-tests, SV-R26 scripted use, DMG packaging, and the packaged app opening libraries at schemas 2–7 and
current. macOS TSan (completed by 16:23 UTC): 560/563, only the intended failures, no ThreadSanitizer warning. Locally (16:04): 558/561, with the 48 kHz→44.1 kHz export passing; editor self-test
17/17 and integration self-test 24/24 (normal build). **Test build:** artifact `SONIC-VAULT-macOS-test-build` (ad-hoc signed DMG, 7 MiB) of run
49322740843, kept until 2027-03-14. It is a CI test build, not an approved beta; installing it on the owner's Mac is the owner's decision (rule 12).

**Run 7 (`a68194ec`, run 49342101090): clean apart from the 3 intended gating failures.** It adds to run 6 A's library disk checks off the
interface thread (`integration-work/A` `39dc49f`) and C's P-11 keyboard playback in the editor (`integration-work/C-p11` `601ee009`: on-screen keys,
computer keyboard and MIDI play the processed render at the note's rate through the app's engine; monophonic, velocity not applied, GUI-DEVIATIONS
K-1 to K-7). Results: Linux ASan/UBSan 563/566, no sanitizer report in Sonic Vault code (the KI-71 UBSan lines inside SQLite's own source are
listed, as before; ADR-0029 removes them); Windows 552/555; macOS 568/571 with **every macOS app step passing**; macOS TSan 565/568, no
ThreadSanitizer warning; Linux GUI job passed. Locally at `a68194ec` (by 17:23 UTC): 563/566; editor self-test 29/29, integration self-test 24/24,
evidence self-test and organisation screenshots exit 0, 0 sanitizer reports. C's docs followed as `fccd879` (`[skip ci]`).

**Migration 13 (`e8620efb`, local, about 17:15 UTC):** `0013_slice_markers.sql` wired, byte-identical to C's proposal (ADR-0031, proposed). Pushed
together with B's slice-marker writes and C's editor wiring (D-40), so that one CI run covers them.

**Run 8 (`25813622`, run 49361011209): migration 13 and B's slice interface.** Linux ASan/UBSan 574/577 (no report in our code), Windows
563/566, macOS 579/582 with every app step passing, Linux GUI passed; only the 3 intended failures. Its macOS TSan job was cancelled by run 9
(same branch, superseding head). E's similarity integration test had assumed schema 12; fixed in `26515986` before this run.

**Run 9 (`a727640b`, run 49368937753): D-40 breakbeat slices in the integrated app, clean apart from the 3 intended gating failures.** Linux
ASan/UBSan 579/582, no sanitizer report in Sonic Vault code; Windows 568/571; macOS 584/587 with every app step passing (the editor self-test on
macOS 43 checks, 0 failed); macOS TSan 581/584, no ThreadSanitizer warning; Linux GUI job passed. Locally (C, at the same tree): gui 579/582,
`--editor-selftest` 43/43 and `--integration-selftest` 35/35, both clean under gui-asan. Test build: `SONIC-VAULT-macOS-test-build` of run
49368937753 (7 MiB, kept until 2027-03-14); a CI test build, not an approved beta.

**Run 10 (`357b47c6`, run 49380060874): polyphonic keyboard voices with velocity (A), clean apart from the 3 intended gating failures.**
Linux ASan/UBSan 587/590, no sanitizer report in Sonic Vault code; Windows 576/579; macOS 592/595 with every app step passing; macOS TSan
589/592, no ThreadSanitizer warning (the engine's new note voices included); Linux GUI job passed.

**Run 11 (`40f51982`, run 49389626253): clean apart from the 3 intended gating failures** (Linux ASan/UBSan 587/590, no report in our code;
Windows 576/579; macOS 592/595 with every app step passing; macOS TSan 589/592, no warning; Linux GUI passed; completed by 21:34 UTC). C's follow-ups (marker reload after a library undo, markers outside the region kept or
removed only on request, slice versions when any bounding marker changes, every held key lit, note clips remade on a device rate change).
Locally (C, same tree): gui 587/590, `--editor-selftest` 53/53, `--integration-selftest` 47/47, both clean under gui-asan.

**Run 12 (`f7f66b83`, run 49400906840): export from any source rate (C), clean apart from the 3 intended gating failures.** Linux ASan/UBSan
589/592, no report in our code; Windows 578/581; macOS 594/597 with every app step passing; macOS TSan 591/594, no warning; Linux GUI passed.

**Run 13 (`a28d83f0`, run 49409370350): clean apart from the 3 intended gating failures** (Linux ASan/UBSan 589/592, no report in our code;
Windows 578/581; macOS 594/597 with every app step passing; macOS TSan 591/594, no warning; Linux GUI passed; completed by 23:25 UTC). A's What Works text for the integrated build and the owner's test guide draft
(`docs/parallel/TESTING-THE-INTEGRATED-BUILD.md`). Locally (A): libs 585 passed, 2 skipped, 3 intended failures of 590; editor 53/53,
integration 47/47, evidence exit 0, 0 sanitizer reports.

**Run 14 (`04dfa964`, run 49419322945): clean apart from the 3 intended gating failures** (Linux ASan/UBSan 595/598, no report in our code;
Windows 584/587; macOS 600/603 with every app step passing; macOS TSan 597/600, no warning; Linux GUI passed; completed by 00:11 UTC on 15 December). C's Spectrogram tab (S-6) merged with A's status work (Main.cpp auto-merged).
Locally on the merged tree: gui suite 595/598, only the 3 intended failures; `--editor-selftest` 54/54, `--integration-selftest` 47/47, evidence
self-test exit 0, 0 sanitizer reports (23:45 UTC).

**Run 15 (`f9a61070`, run 49431706128): virtual samples in folders and collections (A), clean apart from the 3 intended gating failures.**
Linux ASan/UBSan 595/598, no report in our code; Windows 584/587; macOS 600/603 with every app step passing; macOS TSan 597/600, no warning;
Linux GUI passed (completed 01:32 UTC).

**Run 16 (`39b97955`, run 49439516778): clean apart from the 3 intended gating failures** (Linux ASan/UBSan 602/605, no sanitizer report in
our code and, with SQLite 3.55.0, no third-party UBSan report either (KI-71); Windows 591/594; macOS 607/610 with every app step passing; macOS TSan
604/607, no warning; Linux GUI passed; completed 02:25 UTC). C's editable parameters (fades, gain, EQ bands, width; refusals shown), the SQLite
3.55.0 pin (ADR-0029, KI-73 fix) and the DMG SHA-256 step. Locally on the merged A + C tree (00:56–01:00): gui suite 602/605 (the 3 intended),
`--editor-selftest` 58/58, `--integration-selftest` 66/66, evidence exit 0, 0 sanitizer reports. (The first push of this head, `0a440101`, ran no
workflow: PR #15 had a conflict with `develop` in the known-issues register, and GitHub runs no pull-request workflow on a conflicted PR. Fixed
by merging `develop` in, `39b97955`.)

**Run 17 (`e1db3339`, run 49446656675): clean apart from the 3 intended gating failures** (Linux ASan/UBSan 604/607, no sanitizer report;
Windows 592/595; macOS 609/612 with every app step passing; macOS TSan 606/609, no warning; Linux GUI passed; completed 03:13 UTC). First DMG with
the beta's name: `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-e1db3339-macOS.dmg`, SHA-256
`1473a5af4f9293971643840d5dd7dd0825c31bbbf7e5a33065fe424632862744` (a CI test build, not the approved beta). A's 0.2.0 "Integrated Beta Test 1" naming (project version, About, DMG name and
read-me), the KI-73 guard test, the SQLite acceptance package, the KI-72 `hdiutil` serialisation, the D-42 table and A-Q3's candidate images.
Locally (A, at the 38a54b92 code): `--editor-selftest` 58/58, `--integration-selftest` 66/66, evidence exit 0.

**Run 18 (`7018bfcd`, run 49454823709): one failure beyond the 3 intended**: `gui_theme_has_no_literal_colours` (two `#33B9A9` literals in
B's new integration self-test code in Main.cpp) on every platform. Otherwise Linux ASan/UBSan 609/613 with no sanitizer report, Windows 597/601,
macOS 614/618 with every app step passing, macOS TSan 611/615 with no warning. Fixed by A in `329568b9` (colour from the organisation palette;
the check unchanged). B's D-51 work (virtual sample Info tab AV-7, row commands in a saved order,
the D-09 copier, batch undo, collection export and import, Play in order) merged on top of run 17 and the records; five app files auto-merged.
Local gui suite and self-tests on the merged tree queued.

**Run 19 (`bcc68069`, run 49462112372): all six streams' D-51 work; superseded by run 20 before its sanitizer jobs finished.** New failures
beyond the 3 intended, each sent to its stream and fixed for run 20: C's vintage peak above full scale (test_vintage.cpp:343, 1.076 and 1.016;
fixed in the processing, target unchanged, `cdaacc5e`); F's export service test (4 assertions: root name, ZIP name, destination-exists
refusal) and export self-test (2 of 10 checks); B's Recently deleted test did not run on Windows (the section sign in its name; renamed,
`97a02e67`); the macOS integration self-test, run in CI for the first time, failed 3 focus checks (the app is not activated when started
from a shell; A's self-test now activates it as a click would, `f8fbfd0d`). Windows 625/631 (incl. the skipped-name case), macOS 643/648. D's suggestions, E's Similar tab, F's export GUI,
C's vintage sampler, B's Recently deleted and organisation items, A's 0.2.0 naming, menu-ID fix (with a self-test that every menu ID is
unique) and the theme-literal fix; CI now also runs the integration, similarity and export self-tests. Lead merge notes: app files
union-resolved (Main.cpp What Works, Inspector, EditorHost.h, MainComponent.h, app/CMakeLists.txt); one merge error of the lead's (a lost
`return; }` in the self-test dispatch) was caught by the local build and fixed in `36a1fd96`; one merge defect (B's and F's File-menu IDs
14 and 15 collided) was caught by A's review and fixed in `e573a443`. Local build of `e268da00` (A to F without A's last fixes) compiled.

**Run 20 (`1be11acd`, run 49467193172; its macOS TSan was superseded by run 21):** the only failures beyond the 3 intended were F's
(the export service ZIP test, and the export self-test given a relative folder on CI), both fixed in `5c421d0c`. Linux ASan/UBSan 640/644 with no
sanitizer report; Windows 628/632 (B's Recently deleted test now runs there and passes); macOS 644/649. **Correction (05:46):** the macOS job also
had **test 37 "Scanning a library … (INV-01)" abort** (`libc++abi: … std::system_error: mutex lock failed: Invalid argument`, after
test_library.cpp:190; job 152278893955). The lead's summary filter did not match "(Subprocess aborted)" and missed it; Stream A found it. It
passed in run 19 and on the other platforms; Stream A is investigating (a mutex used after destruction in the scan path is suspected). The macOS integration self-test passes
with A's activation step ("app not active, window not focused" at the start; focused after one 100 ms tick). run 19's head plus A's D-11 option b (provisional) and focus fix, C's vintage
peak fix, E's latest similarity work and the Windows test-name fix. F's export fixes are still to come.

**Run 21 (`966fb2c5`, run 49471963021): every stream's D-51 work, clean apart from the 3 intended gating failures on every job.** Linux
ASan/UBSan 643/646, no sanitizer report; Windows 631/634; macOS 648/651 with every app step passing (screenshots, evidence, editor, integration,
similarity and export self-tests, SV-R26, DMG, opening existing libraries); macOS TSan 645/648, no warning; Linux GUI passed (completed 06:22).
DMG `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-966fb2c5-macOS.dmg`, SHA-256
`ae97eb07a383c245e1aaed06d2545711ec536fb44744f7e8791c7bfe9f6e2261`. run 20 plus F's export fixes, A's audio-hash successions with **migration 14**
(`0014_audio_hash_successions`, byte-identical to A's proposal; ADR-0033, proposed) and C's records. **Locally at `0f3a3656` (same code; 05:33):
gui suite 643/646, only the 3 intended failures**; `--editor-selftest` 60/60, `--integration-selftest` 88/88, evidence exit 0, 0 sanitizer reports.

**Run 22 (`0d4aeed0`, run 49478790101, 15 Dec 06:23 to 07:10; read 21 Dec 23:40): clean apart from the 3 intended gating failures on every job.**
run 21 plus D's cheaper suggestion pass and records. Linux ASan/UBSan 649/652, no sanitizer report; Windows 637/640; macOS 654/657 (no
"Subprocess aborted"; the INV-01 scan did not abort; export self-test 31/31; the other app steps pass); macOS TSan 651/654, no warning; Linux GUI passed.
DMG `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-0d4aeed0-macOS.dmg`, SHA-256
`98ea2ac497ee16eb652556085a73f56ac09ad6a615b4fe115bbfec1e5217f265`. The INV-01 abort of run 20 has now not recurred in two runs; that is not a
fix (rule 5) and Stream A's investigation continues.

**Run 23 (`1a58ba3b`, run 50938172830, 22 Dec 00:45 to 01:31): clean apart from the 3 intended gating failures on every job.** Run 22 plus
F-gui2 `fce586ac`, E-app2 `2c885e5b`, C-d51b `e68045ec`, B-d51b `159d695d` and A-beta4 `11d0d10a` (the INV-01 test fix, KI-74). Linux
ASan/UBSan 662/665, no sanitizer report; Windows 650/653; macOS 667/670, no "Subprocess aborted", export self-test 40/40 and the other app
steps pass; macOS TSan 664/667, no warning; Linux GUI passed. C's vintage golden case is therefore identical on the three platforms in
integration CI as well. One step failed outside our code: the macOS job's second `upload-artifact` (the `macos-results` artifact) timed out
at GitHub (`Failed to CreateArtifact ... Request timeout`), so that artifact is missing for this run; the DMG artifact uploaded. DMG
`SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-1a58ba3b-macOS.dmg`, SHA-256 `60bfdcc8a1ec132ed5698f05634d12ca8da7f10de3204a4d0445ceba6cf94078`. Locally at `8285673e`
(the same tree without A's test fix and records): gui suite 661/664, only the 3 intended; editor, evidence and integration self-tests exit 0,
0 sanitizer reports.

**Run 24 (`b04b31bd`, run 50951330923, 22 Dec 02:06 to about 03:00): one platform has failures beyond the intended ones.** Run 23 plus
F-gui3, B-d51c, C-d51c, A-beta5 and the lead's `e063d97a` (C's harness finding H1 gating: **four intended failures from this run on**:
key/0.3.0, the S-5 harness, H1, `ai_dsp_port_validation_report`). macOS 697/701, Linux ASan/UBSan 692/696 with no sanitizer report, macOS
TSan 694/698 with no warning, Linux GUI passed: only the four intended. **Windows 676/684: four more failures**, F's new profile read-back
tests for generic-folder, sfz, decent-sampler and ableton-push-3 (`test_export_service.cpp(597)`: the export job did not complete, 0 files
read back). Cause as inferred by F (the log held no error text; not verified on Windows): these four profiles plan names with APFS rules
and the test's names carry `?`, `*` and a trailing dot, which Windows refuses; nothing checked a plan's names against the destination's
file system, so such an export started and then failed. A defect in the export since `0548a374` (1 December), on Windows and by the same
reasoning on macOS writing to an exFAT or FAT32 card (not tested). Fix `8d8ce959` (F-gui4): the pre-flight probes the destination and
refuses with `name_not_accepted` before anything is written. macOS DMG of this run: SHA-256
`eb01f66fe25168d351e31bc81fa8765465e8cc47dd104d43c39ed8bb839415b2`; every job linked SQLite 3.55.0 where printed (A's record).
**Locally at `f4b48ef9`** (run 24's tree plus B-d51d, E-app3, A-beta6, F-gui4; 03:24): gui suite 702/706, only the four intended; editor,
evidence and integration self-tests exit 0, 0 sanitizer reports.

**Run 25 (`9b458182`, run 50962910116, 22 Dec 03:25 to about 04:10; read 04:10): two failures beyond the four intended.** Run 24 plus
B-d51d, E-app3 `93b90e39`, A-beta6, F-gui4 and C-d51d. Linux ASan/UBSan 703/707 with no sanitizer report, macOS TSan 705/709 with no
warning, Linux GUI passed: only the four intended. **Windows 690/695:** F's cause is confirmed by the log (the probe refused the names with
`*`; the tests planned again with NTFS rules) and generic-folder, sfz and decent-sampler pass; ableton-push-3 still failed at
`test_export_service.cpp(830)`, a test defect (a narrow string joined to a path is read in the ANSI code page on Windows; the pack name has
an "ä"; every read-back rule passed), fixed in F-gui5 `6329a85a`; F found no such join in the export product code (the rest of `app/` not
searched). **macOS 707/712: test 78, A's new regression test "ClipLoader: a request still loading when the loader is destroyed calls back
inside the destructor, never after it", failed** (`test_engine.cpp:1173`, `REQUIRE( calls == 1 )`, 2 == 1); it passed on macOS in runs 23
and 24 and elsewhere in this run, so it is intermittent; whether the loader or the test is wrong is not yet known (Stream A; KI-74 stays
open). Every other macOS app step passed (export self-test 40/40). DMG SHA-256 of this run
`897c7f79bb157ce9b680ab7ac4d67d7866d6f4483bd4de82fb2d0734bd3204b4`. **No head after run 23 is fully tested; run 23's `1a58ba3b` remains the
latest clean one** (and it ran before H1 was gating and without the later fixes).

**Run 26 (`e392b525`, run 50972931882, 22 Dec 04:35 to 05:19; read 05:19): clean apart from the four intended gating failures on every job.**
Run 25 plus F-gui5 `21b79e00`, E-app3 `d31c8201` and A-beta7 `be7fde00`. Windows 693/697 (all nine profile read-back tests pass); macOS
710/714, no abort, every app step passing, export self-test 40/40; Linux ASan/UBSan 705/709, no sanitizer report; macOS TSan 707/711, no
warning; Linux GUI passed. DMG `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-e392b525-macOS.dmg`, SHA-256
`5fdb51042ef1a3ba1a4ebaebf4b8d0ce2d299dc03d25010dea4908138ea81a43`. Run 25's macOS failure was the regression test's own assumption (a 60 ms
sleep against the loader's early hand-over after about 0.1 s; A reproduced the identical message by lengthening the sleep; no double callback
is possible from the code); the test no longer sleeps and counts callbacks per request. One macOS pass does not prove it: the old test also
passed in runs 23 and 24. Locally at `79a28d41` (same code): gui suite 705/709, only the four intended; editor, evidence and integration
self-tests exit 0, 0 sanitizer reports.

**Run 27 (`36039673`, run 51058822483, 22 Dec 12:35 to about 13:40; read 13:50): macOS, macOS ThreadSanitizer, Windows and Linux GUI have only the
four intended failures; the Linux sanitizer job has one more, a time limit.** Every stream's D-52 to D-55 work: `S2-review04` `3234080e`, `A-d52`
`457bc3a0`, `F-d52` `4633eb37`, and the Linux dependency cache. macOS 759 tests, 4 failed; macOS TSan 756, 4 failed, no warning; Windows 739, 4
failed; Linux ASan/UBSan 754, 5 failed, no sanitizer report; no abort anywhere; export self-test 47/47. The fifth on Linux is test 378, "H1
proposal evaluation ... on the H1, L1 and L2 fixtures": **timed out at 600 s** under the sanitizers. It passed on macOS (114 s), macOS TSan
(241 s) and Windows (247 s). It is evidence for the reviewer in the test tree, not app code. Fixed in `69787c12` by dividing it, and its 454 s
neighbour, into smaller cases with the same fixtures and checks; the limit is unchanged. All nine cases pass under ASan in the cloud workspace; not yet run in CI.
**First macOS and Windows evidence:** the five loader lifetime cases pass on macOS, macOS TSan and Windows. All nine migration-safety cases pass on
macOS, including the kill inside each migration and the folder-permission case that is skipped here; the ones that can run on Windows pass there. The
17 tests whose names mention the export transaction or dither pass on macOS, Windows and Linux. The three drive-removal tests are skipped on Windows. DMG `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-36039673-macOS.dmg`, SHA-256
`a432095e75f142eba3618e68f757b5a28938ce6447018d6dfd303a5203842a77`.

**GitHub runs 281 to 284 (24 Dec 2026, D-61):** see [DELIVERY-D61.md](../beta/0.2.0-test-1/DELIVERY-D61.md), section 1. All five jobs on `b576c818`, then the Mac alone; only the four intended test failures.

**Step 4 (next):** re-run step 3 with the streams' robust tests; then the integration branch is pushed and run once on
the full CI matrix (`workflow_dispatch`, including macOS); then the GUI and render-key conformance checks
(rows "Rendering" and "Organisation and editor GUI" above), and the migration register updated.

## Note on earlier local sanitizer records (22 December 2026, workstream B)

`tools/integration/classify_sanitizer_reports.py` sorted a report as third-party when its frames had paths relative to the build
folder (`../../app/Main.cpp`), which is how the local builds name them. Shown with a deliberate data race in a small program: the
script as it was gave "0 with our frames, 1 third-party", the corrected script "1 with our frames". Corrected in `0ecb200b`
on `integration-work/fix-B2`; the relative form is now read as a path in the tree.

What this means for the earlier records: a line "0 with our frames" is proof only where the third-party count is 0 too. Checked:
the 43 `classified.txt` files still on the machine (the lead's `int-selftest*`, and the `intA`, `intB`, `int3` and `fixC` runs under
`/tmp`). Every line in them says 0 and 0, so no report was missed there. Runs whose files are gone cannot be checked again. The CI step
sorts by its own rule (`/_deps/`) and is not affected.

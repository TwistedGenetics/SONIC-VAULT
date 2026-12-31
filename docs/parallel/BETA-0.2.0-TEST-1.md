# SONIC-VAULT 0.2.0 Integrated Beta Test 1: delivery record (draft)

**Status: draft, kept up to date by the lead as streams land (D-51).** This is not the beta. The beta exists only once the owner approves a
candidate (owner package Q5). Every figure here was run. "Not run" means it was not run.

## 1. Candidate

| Item | Value |
|---|---|
| Branch | `integration/2026-12-14` (PR #15, draft, CI only, not merged) |
| Latest tested head | `36039673`: integration run 27 (51058822483), all work to 22 December 12:35. Only the four intended failures on macOS, macOS TSan and Windows; Linux sanitizers one more, a test time limit (fixed in `69787c12`, tests only, not yet run in CI). An engineering test build, not an approved beta |
| DMG (CI test build) | `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-36039673-macOS.dmg`, artifact `SONIC-VAULT-macOS-test-build` of run 51058822483 |
| SHA-256 | `a432095e75f142eba3618e68f757b5a28938ce6447018d6dfd303a5203842a77` (printed by CI, beside the DMG as `.dmg.sha256`) |
| Requirements | macOS 13 Ventura or later, Apple Silicon (as Phase 1) |
| Database | migrates schema 7 → 14 on first start, after a backup (`backups/library-v7-<UTC time>.sqlite`); the Phase 1 build then refuses the library and changes nothing |
| Protected | `beta/0.1.0-phase1` and the Phase 1 build are unchanged; source audio is read-only (rule 1) |

The final candidate will be a later head that includes the streams' D-51 work. Its commit and SHA-256 will replace the rows above.

## 2. Feature completion matrix

Legend:
- **Works**: in the integrated app, with tests named in the stream records and integration CI clean.
- **Building**: a stream is on it now (D-51).
- **Paused**: waits for the owner question named.
- **Deferred**: D-51 Stage 3 or 4, kept in the roadmap.
- **Not started.**

| Area | Function | State | Evidence or reason |
|---|---|---|---|
| Library (Phase 1) | Libraries, scanning, measurements, browser, search, audition, inspector, health, backup, settings | Works | Phase 1 evidence (parts accepted by the owner, not the phase as a whole: [closure paper](phase-1-closure/PHASE-1-CLOSURE.md)); integration runs 6–17 |
| Library | Database integrity: SQLite 3.55.0 (KI-73 WAL-reset fix) | Works; acceptance pending | ADR-0029; `SQLITE-3.55.0-ACCEPTANCE.md`; run 16 onwards (Q3) |
| Library | Migrations 9–14, each byte-identical to its proposal, tested from every released schema | Works | Migration register; A-12 whole-chain test |
| Library | Audio-hash successions recorded by the scanner (for D-46) | Works (no UI; Q55) | ADR-0033; A-beta3 tests |
| Organisation | Groups, folders, collections, projects, smart folders (All/Any), saved searches, colours, icons, undo, backup and restore | Works | B's records; screens 01–09; integration self-test |
| Organisation | Virtual samples in folders and collections: listed, auditioned (rendered on demand), opened in the editor, added by tile drag or "Put them in" | Works | A-virtual; integration self-test 66 checks |
| Organisation | Virtual sample metadata in the inspector (AV-7); row commands; D-09 copies; collection export/import; Play in order | Works | B-d51; integration self-test (D-51 checks) |
| Organisation | Virtual samples outside collections | Paused | Q6 |
| Organisation | Recently deleted (Put Back, Delete Now) | Works, provisional on Q15's recommended answer | B-d51 tests (undo/redo exact, INV-01) |
| Editor | Open (⌘E), crop, reverse, transpose by speed, normalise, versions, save as variation, A/B play | Works | C's records; editor self-test 58 checks |
| Editor | Fades, gain, EQ bands, stereo width with values; refusals shown | Works; design approval pending | C-params; Q31 |
| Editor | Spectrogram tab | Works; design approval pending | Q30 |
| Editor | Breakbeat slicing (transients, beat grid, equal), markers stored, slices as virtual samples | Works | D-40; ADR-0031/0032; runs 8–17 |
| Editor | Keyboard: 16-note polyphony with velocity, computer keys, MIDI | Works | A-voices; rule-3 hooks; TSan |
| Editor | Sample-rate conversion from any source rate 8–192 kHz to 44.1/48/96 kHz | Works | C-rates; 33 measured pairs |
| Editor | Mono conversion and channel changes (`tg.channels/1`) | Building (C): validation first | — |
| Editor | Vintage sampler (SP-1200, MPC60, S1000 styles; S950 and Amiga refused) | Works; two measurement targets changed after measuring, disclosed for the independent reviewer (not accepted) | C-d51; DSP-SPECIFICATIONS §12; Q38 |
| Editor | Time stretch, pitch shift keeping length | Paused (S-5 gating, failing as intended) | Q27 |
| Editor | Compressor, DC removal, filter and character effects | Paused | Q35–Q37 |
| Analysis | Tempo, root, octave and key suggestions in the Analysis tab (evidence only, never values; synthetic accuracy only) | Works; new and changed files automatically, the library on request (Q72, provisional) | D-app tests; rule-4 tests; evidence self-test |
| Analysis | Genre from audio; personal learning; model evaluation (D-13) | Paused | Q44, Q46, Q47 |
| Analysis | Real-world accuracy (reference set D-14) | Paused | Q45 |
| Similarity | Identical file, Same audio, Near duplicate and Find Similar in the Similar tab, with pair decisions | Works, experimental (near-duplicate precision 0.238 on generated tonal one-shots) | E-app tests; similarity self-test; Q50 |
| Similarity | Real embeddings; real-world precision; budget gates | Paused | Q46, Q53, Q54 |
| Export | Export (selection, folders, collections, projects), profiles, folder or ZIP, manifest, pack QA, kit builder, Pack builder tab, read-back verification | Works; screens not yet approved (Q67) | F-gui tests; export self-test 31/31 |
| Export | SFZ, Decent Sampler, MPC XPM programs | Works; every device profile "UNTESTED ON THE DEVICE", XPM "hardware compatibility unverified" | Q68, Q69 |
| Hardware | Physical MPC Live 3, Polyend Tracker, M8, Push 3, Roland compatibility | Deferred (D-51) | — |
| Release | Commercial installer, signing, distribution, illustrated manual | Deferred (D-51) | — |

## 3. Known limitations (current integrated build)

The authoritative list is Help › What Works in This Build (`buildStatusText`) at the candidate commit. At `e1db3339`, besides the paused rows
above:
- Collections and Pack Builder tabs show only a message.
- The editor's tile drags into the sidebar only, not out to a DAW.
- The main window's module rack and keyboard show the original only.
- The keyboard's root comes from the sample (or C3); its zone is fixed at an octave each way.
- No saved layouts, density settings or column reordering.
- Unsigned (ad-hoc) build: macOS asks for confirmation the first time it opens.
- Added 22 December: **mono export is unavailable** (channel processing tg.channels/1 is held for the independent reviewer); so the
  Polyend Tracker profile writes a stereo source in stereo although its unverified device notes list mono only (Pack QA warns).
- An organisation backup does not carry virtual samples, their recipes, versions and slice markers, Recently Deleted or the undo history; the
  backup dialogue now says so (Q74).
- Near duplicates (experimental): on 10,000 generated tonal one-shots only 7 in 100 suggested pairs were real variants (precision 0.071;
  0.238 at 1,000). Generated material, not real-world accuracy; neighbouring notes of one sound are the cause (Q50).
- Similarity at one million sounds (cloud workspace, seeded data): searches meet their time criteria, memory does not (1,120 to 1,453 MiB
  added against a 1 GB limit). The budget is an owner decision (E-Q4). Nothing was measured on a Mac.
- The pack details, naming-template and variations screens are not built (Q73).

## 4. Outstanding engineering failures and open issues

| Item | State |
|---|---|
| key/0.3.0 F-D12 case | Intended gating failure (one of four from run 24); not reclassified (D's method work; Q40) |
| Editor S-5 harness | Intended gating failure: no stretcher passes yet (Q27) |
| ai_dsp_port_validation_report | Intended gating failure (D) |
| KI-66 | SV-R03 timing on hosted Windows CI: occasional, recorded, limit unchanged |
| KI-72 | SV-R44 disk-image test on hosted macOS: `hdiutil` serialised and retried only for transient errors (A-beta); watching |
| D-42 | macOS SV-R26 interface wait: eight-run table recorded (A); cause not yet found |
| Similarity gates | Recall and budget gates met on generated data only; real-world figures need Q54 |
| Screenshot check | CI's tolerance would pass a small wording change (A's finding); texts are checked by eye |
| INV-01 scan abort (macOS, once), KI-74 | Run 20's macOS job: the library scan test aborted with "mutex lock failed: Invalid argument". **Cause found (22 Dec): a defect in the test** (callback state destroyed before the loader that calls back), reproduced under ThreadSanitizer on the old test (1 in 168 repeats), not in the scanner or the app. Fixed in the tests with a regression test, in integration from `1a58ba3b`. Runs 21 and 22 ran the old test and passed by chance. The macOS abort itself was not reproduced; open until macOS CI has run the fixed test over several runs |
| S-5 harness finding H1 | **Fourth intended gating failure (lead, 22 Dec).** The criterion's four-parameter pitch fit mis-converges when its start drifts 0.76 to 0.78 cycles or more; 7 of 56 recorded T2 verdicts used it unreliably, none would change by the zero crossings (dated correction note, `S5-CORRECTION-2026-12-22.md`). The instrument is not changed before the reviewer |
| tg.channels/1 target (Ca) | Failed as written at 19 of 8,820 frames (floating-point rounding, at most 0.49 ulp); every other target met. Held (`channelsByDefault = false`); the amended wording is for the reviewer |
| Export names the destination refuses | Run 24, Windows: four profile read-back tests failed. An export planned with APFS name rules could start and then fail on a destination that refuses `" * : < > ? \ |` or trailing dots and spaces (Windows; by reasoning also exFAT/FAT32 cards on macOS, not tested); since 1 December. Fixed in `8d8ce959` with a destination probe; cause confirmed by run 25's Windows log, all nine read-back tests pass on Windows in run 26 |
| Stretch candidates, T9 | Measured with an instrument the reviewer has not seen: WSOLA 8 of 8 time ratios, Signalsmith 8 of 16, Bungee 0 of 16, PGHI 1 of 16. T11 (owner listening test) not measured: ERROR (Q26) |
| Vintage targets changed after measurement | (Ve) stimulus 30 kHz → 30,050 Hz; (Vg) output limited to full scale. Both results recorded (DSP-SPECIFICATIONS §12); for the independent reviewer |

## 5. Independent review evidence

- Review 03 packages per stream: `docs/parallel/review-03/`.
- The consolidated evidence of 14 December: `docs/parallel/EVIDENCE-2026-12-14.md`.
- Integration runs 1–17: `docs/parallel/INTEGRATION-TESTS.md`.
- The SQLite acceptance package: `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md` (on the integration branch).
- Pending: the 13 December review's text (Q4). The final independent review of the candidate is not yet done.

## 6. Owner testing guide

`docs/parallel/TESTING-THE-INTEGRATED-BUILD.md` (on the integration branch). It is being updated for the D-51 functionality as each stream
lands, and will focus on what is new since Phase 1.

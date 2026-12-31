# Closing Phase 1 (Library): the evidence

31 December 2026, D-77. Written by the implementer for ChatGPT and for the owner. **Phase 1 is not accepted by this paper.** It shows what is proved, what is not, and what has to be decided.

**States.** **MET**: shown by evidence that was opened for this paper. **MET WITH LIMIT**: shown, but only within the limit named. **NOT MET**: tried or required, and not reached. **NOT RUN**: nobody has done it; that is not a pass.

**The four versions that matter**

| Name here | Commit | What it is |
|---|---|---|
| Owner's build | `862e9c3d` | the owner's final Phase 1 checks, 1 December 2026, database 7 |
| End of Phase 1 | `67f54120` | with the Finder alias correction, database 8; [run 119](https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/46788238474), 2 December |
| Last Mac build | `480edb50` | [run 287](https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/52802616870), 30 December, database 14 |
| Today's candidate | `0986cfb9` | database 14, Linux only: [raw results](../review-14/raw/joint-checks.txt) |

**Where the evidence comes from**
- "#36" is a test number on `0986cfb9`: [list with results](PHASE-1-TESTS-0986cfb9.md). Many of these tests are newer than Phase 1.
- "AR A-05" is a row of the [acceptance register](../../registers/phase-1-acceptance.md).
- The owner's figures of 1 December are quoted from that register and the [issue register](../../registers/engineering-issues.md). His report files, and his words of that day, are not in the repository.
- His later results are in his own words: [D-57](../owner-instructions/2026-12-22-owner-acceptance-testing-and-corrective-directive.md) of 22 December, on `36039673`. The summary of D-59 is in the [beta register](../../beta/0.2.0-test-1/ACCEPTANCE-REGISTER.md).
- "Reference Mac" is the owner's M2 Max. "Hosted Mac" is GitHub's virtual Mac.

## 1. Exit criteria of [doc 12](../../phase-0/12-development-roadmap.md)

| # | Criterion | Evidence | Owner accepted | State |
|---|---|---|---|---|
| X1 | 100k-sample synthetic and real test library scanned with the interface responsive (no message-thread stall over 50 ms, measured) | Real library of 10,258 files, `c7b7b5f7`: 4,688 intervals while scanning, longest 79.9 ms, 0 over 83 ms (83 ms means a stall of 50 ms). `862e9c3d`: 0 over 83 ms. AR A-02 | yes, 1 December (closeout). The reviewer accepted the figures for that one session | **MET WITH LIMIT:** the 100,000 synthetic samples were database rows for the search test; no scan of 100,000 files is recorded. Not measured on the reference Mac since 1 December |
| X2 | Search p95 below 100 ms at 100k on the reference Mac | `aa4cf52`: all seven queries with the right number of results; worst p95 68.3 ms during a scan, 36.1 ms after it. AR A-01 | results recorded, round 5 | **MET WITH LIMIT:** measured at database 4, not repeated on the reference Mac at 14. Hosted Mac, `480edb50`: worst 74.6 ms, all correct |
| X3 | Audition, selection to sound, p95 measured and recorded | `862e9c3d`: 41 auditions, p95 18.9 ms, 0 underruns. AR A-05 | yes, 1 December (closeout) | **MET** |
| X4 | Zero source files modified (hash check) | #36 (INV-01: content, times, extended attributes). Passed on the hosted Mac in runs 119 and 287 | "originals protected in the tested workflows", D-59 | **MET WITH LIMIT:** made-up files only. D-57 section 7 lists "complete source-file integrity verification" as not done |
| X5 | All tests green on CI | Run 119: all four jobs green; macOS 150 of 150, Windows 136 of 136, Linux with sanitizers 142 of 142 | does not apply | **MET WITH LIMIT:** true for the end of Phase 1. Later runs are red, among other things for four intended failures of Phases 3 and 4 and two pictures. No CI run exists for `0986cfb9` |
| X6 | GUI matches approved design tokens (screenshot baselines established) | Run 119: 7 of 7 pictures equal on macOS and Linux. #1124: no colour outside the theme | yes: design D-03; waveforms D-28 and the pictures, 1 December | **MET WITH LIMIT:** today 5 of 7 pass. Causes found, no fault: [PICTURES](../review-14/PICTURES.md). New references wait for the owner |

## 2. Scope of doc 12

| # | Requirement | Evidence | Owner accepted | State |
|---|---|---|---|---|
| S1 | Repository skeleton and CI: macOS arm64 app and tests, Windows x64 libraries | run 119, four jobs | D-01, D-08 (choice of tools) | **MET** |
| S2 | `sv_core` | #1 to #8 | does not apply | **MET** |
| S3 | `sv_db`: first schema, migrations, backup, integrity | #9 to #17, #156 to #174. Run 287: the packaged app upgrades 2 to 7 with a backup, opens 14, refuses a newer one | he used the migrated library: D-57. Backup and restore: **not tested** (D-57, section 7) | **MET WITH LIMIT:** #171 (folder without write permission) is skipped; no restore command in the app (KI-49) |
| S4 | `sv_audio_io`: decoders, overview peaks | #18 to #24, #39, #111 to #113 | WAV and MP3, D-57 | **MET WITH LIMIT:** AAC, ALAC, M4A and CAF on macOS only (KI-09). Decoding runs inside the app (KI-10) |
| S5 | `sv_library`: register, three-stage scan | #36, #38, #40, #41, #200; AR A-15 | yes, 1 December (`c7b7b5f7`) | **MET** |
| S6 | New files noticed by themselves (FSEvents) | "FSEvents reports new files in a watched library folder": passed in runs 119 and 287 | yes, D-57: "automatic discovery of newly added audio files" | **MET WITH LIMIT:** changes inside the target of an alias or link need a rescan (KI-69) |
| S7 | Offline volumes | #37, #43, #44, #146 | yes, D-57: reconnection without duplicates or a restart | **MET** |
| S8 | Health report | run 287 wrote one; AR A-11 | used by him; no separate word | **MET** |
| S9 | Filename and folder parser | #33 to #35, #116 to #118, #223 | categories and root notes, 9 of 9, D-59 | **MET** |
| S10 | Basic DSP: levels, loudness, duration, silence, DC, clipping, basic pitch | #25 to #32, #114, #175 to #178, #1125 | pitch on named test sounds, D-57 | **MET WITH LIMIT:** see A-10 and R2 below |
| S11 | Full-text and filter search | #45 to #50, #179 to #181, #214 to #222 | yes, D-59, 8 of 8 | **MET** |
| S12 | Browser: list and waveform list | run 119: `main-list`, `main-waveforms` | yes, D-57, all five views | **MET** |
| S13 | Inspector: read and edit metadata | #204 to #213 | yes, `c7b7b5f7` and D-57 | **MET** |
| S14 | Favourites and ratings | #206, #212 | yes, D-57, also after a restart | **MET** |
| S15 | Audition: click, space, arrows, loop, one-shot, declick | #51 to #53, #57, #58; interaction and selection self-tests on `0986cfb9`, 0 failed ([raw](../review-14/raw/joint-checks.txt)) | playback in all views, D-57. Loop in the lists and one-shot: not named | **MET WITH LIMIT:** SV-ENG-045 is open (section 5) |
| S16 | `svault` command line: scan and query | run 287: scan of the example library, 5,000-file scan | does not apply | **MET WITH LIMIT:** no automatic test of `svault query` was found |

## 3. Rows of the acceptance register

A-01, A-02, A-05, A-06, A-07 and A-08 are X2, X1, X3, X4, X5 and X6. The others:

| # | Requirement | Evidence | Owner accepted | State |
|---|---|---|---|---|
| A-03 | Search while scanning | p95 3.6 ms on the real library; 68.3 ms at 100,000 | results recorded, rounds 4 and 5 | **MET** |
| A-04 | Scan throughput, reported correctly | 8,409 files in 149.1 s, 56.4 files a second; #196 | results recorded | **MET** |
| A-09 | Unreadable and unsupported files diagnosed | #111, #112, #195 | yes, 1 December: all six files also fail in other programs | **MET** |
| A-10 | Clipping and DC measurements | #114, #175 to #177, #1125 | his counts recorded; not a validation | **MET WITH LIMIT:** thresholds provisional, not validated on real material (KI-35) |
| A-11 | Library Health, library management, no false "0.00 s" | #115; self-tests | used by him, 1 December | **MET WITH LIMIT:** pause works for all libraries only (KI-30) |
| A-12 | Analysis migration and versioning | #156 to #165; packaged app in run 287 | re-test of round 5; his library was upgraded by later builds (D-57) | **MET** |
| A-13 | Music is not shown as instruments | #106 to #110, #208 | yes, `c7b7b5f7` | **MET** |
| A-14 | Set, clear, reset, undo and redo by hand; warnings acknowledged | #204 to #211 | yes, `c7b7b5f7` | **MET WITH LIMIT:** no word of his on the visible "•••" button (guide, section 16). Survival of a new analysis: tests only |
| A-15 | Every scan has a reason and an outcome | #200 | yes, `c7b7b5f7` | **MET** |
| A-16 | Runs on macOS 13 | build check "minos 13.0" in run 119 | postponed by him: D-22 | **NOT RUN** |
| A-17 | Waveforms off the interface thread, without failures, bounded memory | `862e9c3d`: 180 made, 0 failures, 0 disk reads on the interface thread; #122 to #135 | yes, D-28 | **MET** |
| A-18 | Every audio file found, or the reason shown | #136 to #140, #143 | yes, 1 December, closed | **MET** |
| A-19 | Search across all libraries, scope visible | #47 | yes, D-57: "all-library and selected-library search scopes" | **MET** |

## 4. Other findings of Phase 1

| # | Requirement | Evidence | Owner accepted | State |
|---|---|---|---|---|
| R1 | Broken files cannot damage a scan or the library (SV-R02) | #39 to #41 | does not apply | **MET WITH LIMIT:** a decoder crash still ends the app; the separate process belongs to Phase 2 |
| R2 | Pitch checked on realistic sounds (SV-R04) | #30 to #32; [phase-1 README, section 8](../../phase-1/README.md) | named test sounds, D-57 | **MET WITH LIMIT:** a chord can be given one note with high confidence (KI-19); no acceptance threshold agreed |
| R3 | Resampler checked (SV-R05) | #63, #1125; seven ratios | does not apply | **MET WITH LIMIT:** real drums not measured |
| R4 | The audio thread never waits, allocates or frees (SV-R06) | #60, #61, #62; ThreadSanitizer on `0986cfb9`: [0 data races](../review-14/raw/sanitizers.txt) | does not apply | **MET WITH LIMIT:** waiting calls are detected on Linux only (KI-21) |
| R5 | Originals dragged to a DAW and Finder (SV-R09) | the owner's test only | yes, D-57: Ableton and Finder | **MET WITH LIMIT:** Bitwig and Logic not tried; copy or reference not recorded |
| R6 | Loudness convention stated; short sounds "unavailable" (SV-R12) | #26, #27 | D-23 | **MET** |
| R7 | Measuring in parallel gives the same loudness (SV-R31) | #178 | does not apply | **MET** |
| R8 | Pitch class, octave and key kept apart (SV-R33, 34, 41) | #116 to #120 | his general word of 1 December; D-59 for root notes | **MET** |
| R9 | Each audition is counted for the right drive (SV-R38) | #121, #141, #142 | drive detection: yes, 1 December | **MET WITH LIMIT:** why all 41 auditions were counted as internal that day was never settled |
| R10 | Waveforms exact, a damaged cache survived (SV-R39, 40) | #130 to #135 | D-28 (look) | **MET WITH LIMIT:** the reviewer was asked whether the titles were read as meant (KI-59); no answer found |
| R11 | Files behind a Finder alias play, draw, drag and reveal (SV-R44, D-30) | #144 to #153; run 287: both tests with an ejected and moved disk image pass | ordered by him, D-30 | **MET WITH LIMIT:** see R12 |
| R12 | The owner's own alias check ([guide, section 20](../../phase-1/TESTING-ON-YOUR-MAC.md)); asked for in [Review 02](../review-02/REVIEWER.md) | no result found; asked again as Q71 | no | **NOT RUN** |
| R13 | The cause of long pauses outside a scan is known (SV-R35) | none since the 111.3 ms pause of 1 December | no | **NOT MET:** cause not known; watched |
| R14 | Independent engineering acceptance of Phase 1 | [Review 02](../review-02/REVIEWER.md): SV-R44 "in principle" only; [queue](../REVIEW-QUEUE.md) | does not apply | **NOT MET** |
| R15 | The owner accepts Phase 1 as a whole | none; the parts are in the columns above | no | **NOT MET** |

**Count: 50 rows. MET 23, MET WITH LIMIT 22, NOT MET 3 (R13, R14, R15), NOT RUN 2 (A-16, R12).**

## 5. What changed since the owner's checks, and what covers it

| Area | Change | Tests on `0986cfb9` |
|---|---|---|
| Scan | alias targets found again while the drive is mounted | #149 to #152, pass |
| Scan | the disk is asked before a write starts; SQL is compiled once, not for every file (`e503bcb8`, D-74) | #42, #252, #254, pass |
| Scan | several folders at once; a chosen selection analysed | #232, #241 to #250, pass |
| Scan | one bad file, or a full disk, no longer ends the scan or the app (SV-ENG-010 to 012) | #235 to #240, pass |
| Scan | a drive that goes away in the middle | #43, #44, #90, pass |
| Database | versions 8 to 14; backup read back before an upgrade | #161 to #169, #172 to #174 pass; **#171 skipped** |
| Database | SQLite 3.50.4 replaced by 3.55.0, because of a rare fault that can damage a database (KI-73) | **#12 skipped:** the local build uses the system's SQLite. Passed on the hosted Mac in run 287 |
| Database | removed numbers are not used again; edits of many samples in one step | #186, #212, #213, pass |
| Search | words, exact names, tags, saved searches | #48, #214 to #222, pass |
| Waiting | an edit during a scan waits less: longest 23 ms before, 5 ms now (Linux, idle, 10 runs) | #251, #253, pass; [table](../review-14/README.md) |

Not covered by any of this: `0986cfb9` on a Mac or on Windows, and any speed on the owner's Mac. The hosted Macs show no slower search: the worst p95 at 100,000 in the app was 131.6 ms in run 119 and 74.6 ms in run 287. Those machines vary, so this is a sign and not a measurement of the product. In run 287's report, 14 of 26 intervals during its small scan were over 83 ms; the app was in the background there. It says nothing for or against X1.

## 6. Open defects, waivers and limits

**Open defects that touch Phase 1**
- **SV-ENG-045**: in runs 285 and 286 a click in the list gave no sound. It did not happen in run 287, nor for the owner. Cause not known.
- **SV-R35**: see R13. **KI-66**: one time limit fails now and then on hosted Windows.
- **Long wait on a hosted Mac (D-42)**: 1,093 ms once, limit 250 ms. The D-74 fix removes one cause of waiting. That it was this cause is not shown.
- **KI-74**: a scan test stopped once on a hosted Mac. The fault was traced to the test. No answer of the reviewer was found.
- **KI-75**: a link that leads into another library lists files twice.

**Waivers in force:** macOS 13 (D-22); the app is not signed by Apple (D-06), so macOS asks once at the first start.

**Known limits:** audition plays the first 10 minutes (KI-26); searches run on the interface thread (KI-24); no "Recently added", "Recently played" or "Unclassified" entry (KI-12); source packs are not recognised (KI-15). All: [known issues](../../registers/known-issues.md).

**The records disagreed in these places.** Corrected on `develop` on 31 December 2026 (D-77); listed so that the change can be checked:
1. KI-73 and the [dependency register](../../registers/dependency-register.md) on `develop` name SQLite 3.50.4. The candidate has 3.55.0. [ADR-0029](https://github.com/TwistedGenetics/SONIC-VAULT/blob/0986cfb93ffd4fd3614b64af71fa0d41d89fe2de/docs/adr/ADR-0029-sqlite-3.55.0.md) is still "Proposed".
2. The acceptance register calls A-19 "owner check outstanding". D-57 records it as passed.
3. The issue register still asks for owner checks of guide sections 16 to 18. The [phase-1 README](../../phase-1/README.md) says he completed his final checks.
4. The [migration register](../../registers/migration-register.md) has the owner's library at 7, and 9 to 14 as not final. He has used builds with database 14.
5. The [traceability matrix](../../registers/requirements-traceability.md) has SV-R10 as "not measured". It was measured.
6. [BETA-0.2.0-TEST-1](../BETA-0.2.0-TEST-1.md) gives "Phase 1 acceptance" as evidence. There is none as a whole.

## 7. Decisions needed

**From the reviewer (yes or no)**
1. Is Phase 1 accepted on the engineering side, with the limits above, on `67f54120` plus the tests on `0986cfb9`?
2. Is SQLite 3.55.0 (ADR-0029) accepted, and with it the backup that is read back before an upgrade (ADR-0034)?
3. For X1: is the owner's real library of 10,258 files enough, without a scan of 100,000 files?
4. May SV-R35 and SV-ENG-045 stay open as watched defects without holding Phase 1?
5. Were SV-R39, SV-R40 and SV-R41 read as you meant them, and is KI-74 closed as a fault of the test?

**From the owner (yes or no)**
1. After the reviewer's yes: do you accept Phase 1 (Library) with the limits above?
2. Will you do the Finder alias check with the next Mac build (about 10 minutes)?
3. Will you run the two speed checks in the Help menu with that build and send the report?
4. May the two new pictures (Analysis, search) replace the old references?
5. Does macOS 13 stay postponed to the release phase?

# Independent engineering review, round 5: package for the reviewer

This package is for ChatGPT, as independent reviewer of SONIC-VAULT.

It covers the owner's round 5 instructions of 1 December 2026, after his re-test of build `aa4cf52` (schema 4; M2 Max, 96 GB, macOS 26.5.2). It answers findings SV-R13, SV-R14, SV-R16, SV-R18, SV-R21 and SV-R22 (updates) and SV-R24 to SV-R30 (new).

The round 5 and round 6 corrections are delivered as **one corrective release**; the [round 6 package](review-6-package.md) names its commit, schema, CI run and DMG. The work is on branch `phase-1/core-library` (pull request #2), commits `aa4cf52..HEAD`.

**Evidence, three kinds kept apart.**
- **Owner testing:** the owner's measurements and checks on his Mac. They come from the app's own instrumentation, so they are implementation-generated, not independent.
- **Implementation evidence:** my tests, CI runs, sandbox reproductions and renderings.
- **Independent verification:** none yet; that is the reviewer's.

Phase 1 is **not** accepted. Round 5's package was referred to in the registers before it was written; the reviewer found the link returned 404. That was my error, corrected here.

## 1. Owner results recorded

| Item | Owner's result (`aa4cf52`) | Recorded as |
|---|---|---|
| SV-R13 | 6 tracks "Automatic: Track"; DJ Nut Nut's "Top" was his own category | Verified for the reported examples; search exclusion a separate item (A-13) |
| SV-R14 | 10,255 indexed, 10,249 analysed, 0 pending/outdated/missing; 2 unreadable (empty 1, decode error 1); 4 unsupported (not audio 4); 20 Core Audio fallbacks | Results; the six files are not assumed corrupt |
| SV-R16 | 834 suspected, 1,960 full-scale, 2,457 true-peak overs, 39 float overs, 450 inconclusive, 1,015 warnings; listening agrees with many | Counts; listening is perception, not validation of the mechanism |
| SV-R21 | All seven queries correct; worst p95 68.3 ms during a scan, 36.1 ms after | Met on the reference Mac, subject to independent review |
| SV-R22 | First start migrated the library; 0 pending, 0 outdated | Owner re-test completed |
| SV-R26 | Max interval 612.1 ms; 9 over 83 ms | Blocker |

## 2. Response to each new finding

Full eight-part entries are in the [engineering issue register](../registers/engineering-issues.md) (SV-R24 to SV-R30, and "Round 5" parts of the earlier entries).

| ID | Root cause (source level) | Correction | Tests |
|---|---|---|---|
| SV-R18 outlier (575.5 ms, long MP3) | `Mp3Reader` gave no length, so `ClipLoader` decoded the whole file first; also `std::vector::resize` zero-filled the whole buffer before the first block | `AudioReader::framesUpperBound`, `mpegFramesUpperBound`; progressive load from the bound; `ClipSamples` with `DefaultInitAllocator` | `[mp3]` tests; sandbox 2.1-2.3 ms to playable (was about 1.9 s) |
| SV-R24 reset/clear | Only "set" existed; clearing left no marker | Three states with provenance (`Edits.cpp`, migration 0005 marker); Reset links; session undo and redo | `[edits]` tests |
| SV-R25 repeated scans | `AppModel::poll` re-armed its finished branch (records repeated every 1.5 s); failed files re-decoded each scan; unfiltered notifications | One record per scan; known failures skipped; `Changes.cpp` filters and verifies; scan reasons | `[watch]`, known-failure tests; self-test checks one record |
| SV-R26 stalls | Review count on every tick; selection re-found by paging; Library Health and the report on the message thread (found by attribution) | `StallMonitor`; asynchronous Health and report; `indexOf`; bounded utility-QoS workers with adaptive limit | `[ui]` tests (attribution, `indexOf`); interaction self-test |
| SV-R27 statistics | Stage timer restarted per library; rates for zero-file scans; process-wide figures unlabelled | Summed timers; end-to-end and stage throughput; "none" for zero files; "whole app" labels | `[scan]` timing test |
| SV-R28 music display | Browser showed "Unclassified" without looking at the type; Review badge used a different query | Track, DJ mix, Long recording labels; badge counts the list | SV-R28 test |
| SV-R29 acknowledgements | No state for accepted warnings | `warning_acknowledgements`; Library Health filter and batch with confirmation | SV-R29 test (history added in round 6, D-27) |
| SV-R30 pitch warning | Built from the detector alone; fixed two-line box | `PitchWarning.h`; wrapped height | SV-R30 test |

## 3. Decisions

E-39 to E-53 and the owner's round 5 rulings are in the [decision register](../registers/decision-register.md). D-27 (proposed in round 5) was decided by the reviewer in round 6.

## 4. What round 5 left open

- **SV-R26 blocker.** Round 6 found and corrected a further cause (database lock starvation); see the round 6 package.
- **SV-R14.** Independent check of the six files.
- **A-13.** Search exclusion on the owner's library.
- **Visual review** of the new renderings.

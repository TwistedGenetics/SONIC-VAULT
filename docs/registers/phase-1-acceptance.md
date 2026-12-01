# Phase 1 acceptance register

This register lists the Phase 1 exit criteria (Phase 0 doc 12) and the owner's additional requirements, with the evidence for each and its source.

**Phase 1 is not complete and is not signed off.** The owner reports that all outstanding Phase 1 owner acceptance tests are complete for build `c7b7b5f7` (1 December 2026); their figures are recorded below as they are supplied. Engineering corrections SV-R31 to SV-R38 and metadata menu discoverability follow from that session. Independent engineering acceptance of the corrective release is outstanding, and Phase 2 is on hold until it is given.

- Measurements from the reference Mac are the owner's, produced by the app's own instrumentation. They are implementation-generated, not independent DSP or performance verification.
- "Subject to independent review" means the owner has recorded the result and the reviewer has not yet examined it.

Reference Mac: Apple M2 Max, 96 GB, macOS 26.5.2, Core Audio at 44.1 kHz, 512-sample buffer.

- Round 4 figures: build `d57332e`.
- Round 5 figures: build `aa4cf52` (schema 4), owner re-test of 1 December 2026.
- Round 5 and 6 corrective build (one release): commit, schema, CI run and DMG in the [round 6 review package](../reviews/review-6-package.md) and the PR description. The [round 5 package](../reviews/review-5-package.md) covers the round 5 response.

| ID | Criterion | Status | Evidence and source | Remaining |
|---|---|---|---|---|
| A-01 | Search p95 below 100 ms at 100,000 samples on the reference Mac, with correct results | **Met on the reference Mac, subject to independent review** | Owner's run of `aa4cf52`: all seven queries returned their expected counts. Worst p95 68.3 ms during a scan, 36.1 ms after it. The round 4 run (58.0 ms) was timed on three wrong result sets (SV-R21). | Independent review. No facet optimisation needed. |
| A-02 | Interface responsive while scanning (no message-thread stall over 50 ms, so no 30 Hz interval over 83 ms). Threshold unchanged (round 6) | **Not met: Phase 1 blocker** | Owner's run of `aa4cf52`: max 612.1 ms; 9 intervals over 83 ms. Round 5: three message-thread causes corrected. Round 6: interface writes starved by the scanner (reproduced, 229-334 ms; Windows CI 892 ms), corrected with fair locking; no I/O inside transactions; combined stress script. Sandbox stress: p50 33.1, p95 43.8, p99 68.5, max 99.6 ms, **1 interval over 83 ms**. Hosted Mac: intervals of about 180 ms even when idle, mostly not covered by any app operation (environment; App Nap not confirmed) | One scan with the app in use on the reference Mac (testing guide); the report attributes each long interval |
| A-03 | Search while scanning | **Measured on the reference Mac** | Round 4: p95 3.6 ms on the real library during a scan. Round 5: the 100,000-sample benchmark during a scan, worst p95 68.3 ms (A-01). | None |
| A-04 | Completed scan throughput (real library, external SSD), reported correctly | **Outstanding: figures not reliable** | The `aa4cf52` report has completed scans, but its analysis-stage timer covered only the last library, and zero-file scans showed a rate (SV-R27). Corrected: end-to-end and stage throughput are reported separately, summed over all libraries. | The same scan as A-02 |
| A-05 | Audition selection-to-sound measured and recorded | **Measured; provisionally improved (SV-R18)** | Round 4: median 23.8 ms, p95 29.9 ms over eight auditions. Round 5: long-MP3 outlier (575.5 ms) root-caused and corrected; sandbox 2.1-2.3 ms to playable. Round 6: boundary test with poisoned buffers, slow storage with underruns, cancellation, 8-192 kHz sources, shutdown mid-load; ThreadSanitizer clean in SONIC-VAULT code | One long-MP3 audition and an external SSD on the reference Mac |
| A-06 | Zero source files modified | **Met in automated tests** | INV-01 on macOS, Windows and Linux: hashes, times and extended attributes through scanning, rescans, edits, resets, acknowledgements, audition and library removal. No metadata change writes to audio | Not measured on the owner's library. The app never opens sources for writing |
| A-07 | All tests green on CI | **See the round 6 package for the run**; the screenshot comparison fails by design | 101 test cases and 64 DSP rows locally; CI runs on macOS, Windows and Linux (ASan and UBSan). The approved visual changes (D-24 to D-26) and later field provenance and wrapped warnings differ from the approved baselines, which are unchanged | Owner's visual review, then baseline replacement with approval |
| A-08 | GUI matches approved design; baselines established | **New renderings awaiting visual review** | Renderings by the compiled macOS app on CI (1× and 2×), including field provenance with Reset and the field menu, Library Health with acknowledgements, narrow inspector and wrapped warnings; saved preferences checked by the self-test | Visual review |
| A-09 | Unreadable and unsupported files diagnosed (SV-R14) | **Passed for owner acceptance (1 December 2026)** | Owner's run of `aa4cf52`: 2 unreadable (empty 1, decode error 1), 4 unsupported (not audio 4), 20 Core Audio fallbacks; each failure lists the decoders tried. Owner's external verification of build `c7b7b5f7`: all six also show problems in other applications. No SONIC-VAULT decoding defect is currently demonstrated | None for the owner. Diagnostics and Retry are kept; the files are not deleted, modified or repaired. Independent review |
| A-10 | Clipping and DC measurements (SV-R16) | **Measured; mechanism validation outstanding; thresholds provisional** | Owner's counts (round 5). Round 6 corpus: 64 DSP rows PASS, including kicks, 808s, Reese, saturated and clipped breaks, squares; one expectation checked independently (scipy). Acknowledgements keep history (D-27) | Validation against reference material with known answers |
| A-11 | Library Health, library management, zero-duration display (SV-R15, SV-R19, SV-R20) | **Implemented; owner use** | [Engineering issue register](engineering-issues.md) | Owner review |
| A-12 | Analysis migration and versioning (SV-R22) | **Owner re-test completed (round 5); every released schema tested (round 6)**, subject to independent review | Fixtures for schemas 2, 3 and 4 written by each build's own code, with collections, favourites and virtual samples; failed upgrade rolls back; backup restores; newer refused unchanged; packaged app upgrades all three | Independent review; the owner's first start of this build (4 to 5, one classification pass, no decoding) |
| A-13 | Complete music classified as music, not instruments (SV-R13, SV-R28) | **Verified by the owner for the reported tracks**; search exclusion **outstanding** | Round 6: reference purpose as evidence; acapellas and stems as source material; 22-case mixed collection; scanned search test; unidentified reference content not shown as a track | Owner: ordinary sample searches return no complete music; music shows as Track, DJ mix or Long recording |
| A-14 | Manual metadata: set, clear, reset, undo, redo (SV-R24); acknowledgements (SV-R29, D-27); pitch warning (SV-R30) | **Implemented; owner check outstanding** | Round 6: field menu with the four actions; "none" persists through restart, rescans, re-analysis, reclassification, backup and restore; batches compose; acknowledgement history and review state | Owner checks (testing guide) |
| A-15 | Every scan has a reason, lifecycle and outcome; no repeated or unexplained scans (SV-R25, SV-R27) | **Corrected; owner check outstanding** | Round 6: reason and outcome stored per job (completed, cancelled, failed, offline, interrupted); lifecycle test including a drive away and back | The A-02 report shows each scan once, with its reason |
| A-16 | macOS 13 runtime | **Deferred to Phase 7 (D-22)** | Static checks in CI (`minos 13.0`, availability errors) | Phase 7 |

## Decisions recorded with this register

- D-21: repository made private; the owner's action.
- D-22: macOS 13 runtime evidence deferred to Phase 7.
- D-23: loudness rows in the Analysis inspector.
- D-24: refinements V-1 to V-4, configurable scroll bars, V-5 investigation.
- D-25: large rack waveform by default.
- D-26: editable content type in Phase 1.
- Round 5: owner results recorded. Round 6: D-27 decided by the reviewer (acknowledgement history, method version and source fingerprint).

All are in the [decision register](decision-register.md).

# Phase 1 acceptance register

This register lists the Phase 1 exit criteria (Phase 0 doc 12) and the owner's additional requirements, with the evidence for each and its source.

**Phase 1 is not complete and is not signed off.** One blocker is open (A-02, interface responsiveness).

- Measurements from the reference Mac are the owner's, produced by the app's own instrumentation. They are implementation-generated, not independent DSP or performance verification.
- "Subject to independent review" means the owner has recorded the result and the reviewer has not yet examined it.

Reference Mac: Apple M2 Max, 96 GB, macOS 26.5.2, Core Audio at 44.1 kHz, 512-sample buffer.

- Round 4 figures: build `d57332e`.
- Round 5 figures: build `aa4cf52` (schema 4), owner re-test of 1 December 2026.
- Round 5 corrective build: commit and schema in the [review package](../reviews/review-5-package.md).

| ID | Criterion | Status | Evidence and source | Remaining |
|---|---|---|---|---|
| A-01 | Search p95 below 100 ms at 100,000 samples on the reference Mac, with correct results | **Met on the reference Mac, subject to independent review** | Owner's run of `aa4cf52`: all seven queries returned their expected counts. Worst p95 68.3 ms during a scan, 36.1 ms after it. The round 4 run (58.0 ms) was timed on three wrong result sets (SV-R21). | Independent review. No facet optimisation needed. |
| A-02 | Interface responsive while scanning (no message-thread stall over 50 ms, so no 30 Hz interval over 83 ms) | **Not met: Phase 1 blocker** | Owner's run of `aa4cf52`: max interval 612.1 ms; 9 intervals over 83 ms. The round 4 figure (68.5 ms max) came from a session without heavy use during the scan. Round 5: three message-thread causes found by attribution and corrected (SV-R26). The sandbox still has 3 intervals over 83 ms (software painting and uncovered scheduling on 2 vCPUs). Hosted-Mac figures are in the review package. | One scan with the app open on the reference Mac (testing guide §15). The report attributes any long interval. |
| A-03 | Search while scanning | **Measured on the reference Mac** | Round 4: p95 3.6 ms on the real library during a scan. Round 5: the 100,000-sample benchmark during a scan, worst p95 68.3 ms (A-01). | None |
| A-04 | Completed scan throughput (real library, external SSD), reported correctly | **Outstanding: figures not reliable** | The `aa4cf52` report has completed scans, but its analysis-stage timer covered only the last library, and zero-file scans showed a rate (SV-R27). Corrected: end-to-end and stage throughput are reported separately, summed over all libraries. | The same scan as A-02 |
| A-05 | Audition selection-to-sound measured and recorded | **Measured; provisionally improved (SV-R18)** | Round 4: median 23.8 ms, p95 29.9 ms, max 30.4 ms over eight auditions. Round 5: one long-MP3 outlier, 575.5 ms decoding until playable; root-caused and corrected (MP3 length bound; no zero-filled buffers). Sandbox, 13-minute MP3: 2.1-2.3 ms to playable. | One long-MP3 audition on the reference Mac (testing guide §15) |
| A-06 | Zero source files modified | **Met in automated tests** | INV-01 on macOS, Windows and Linux: hashes, times and extended attributes, through scanning, rescans, edits, resets, acknowledgements, audition and library removal. | Not measured on the owner's library. The app never opens sources for writing. |
| A-07 | All tests green on CI | **Unit, integration, DSP and self-tests green; screenshot comparison fails by design** | The round 5 CI run is in the review package. The approved visual changes (D-24 to D-26), and round 5's field provenance and wrapped warnings, differ from the approved baselines, which are unchanged. | Owner's visual review, then baseline replacement with approval |
| A-08 | GUI matches approved design; baselines established | **New renderings awaiting visual review** | `docs/phase-1/visual-comparison.md`; renderings from CI and the round 5 review renderings | Visual review |
| A-09 | Unreadable and unsupported files diagnosed (SV-R14) | **Diagnosed by this build; independent verification outstanding** | Owner's run of `aa4cf52`: 10,255 indexed, 10,249 analysed, 0 pending, 0 outdated, 0 missing; 2 unreadable (empty 1, decode error 1); 4 unsupported (not audio 4); 20 decoded by the Core Audio fallback | Check of the six files with other software (testing guide §15). Not assumed corrupt. |
| A-10 | Clipping and DC measurements (SV-R16) | **Measured; mechanism validation outstanding; thresholds provisional** | Owner's run: 834 suspected, 1,960 full-scale, 2,457 true-peak overs, 39 float overs, 450 inconclusive, 1,015 warnings. Listening agreement is perception, not validation. Acknowledgements added (SV-R29). | Validation against reference signals (Q1, Q2) |
| A-11 | Library Health, library management, zero-duration display (SV-R15, SV-R19, SV-R20) | **Implemented; owner use** | [Engineering issue register](engineering-issues.md) | Owner review |
| A-12 | Analysis migration and versioning (SV-R22) | **Owner re-test completed, subject to independent review** | First start of `aa4cf52` migrated the library: 0 pending, 0 outdated. Migration 0005 (round 5) only adds a table and a marker. It is tested from the first build's database (schema 2), and the app taken out of the final DMG opens schema 2 and current databases. | Independent review |
| A-13 | Complete music classified as music, not instruments (SV-R13, SV-R28) | **Verified by the owner for the reported tracks**; search exclusion is a **separate item, outstanding** | Six tracks "Automatic: Track"; DJ Nut Nut's Top was the owner's own assignment | Owner: ordinary sample searches ("bass", "piano", "drum", "top") return no complete music; music shows as Track, not Unclassified (testing guide §15) |
| A-14 | Manual metadata: set, clear, reset, undo (SV-R24); acknowledgements (SV-R29); pitch warning (SV-R30) | **Implemented; owner check outstanding** | Tests in `test_edits.cpp`; the evidence self-test checks the interface model | Owner checks (testing guide §15) |
| A-15 | No repeated or unexplained scans (SV-R25) | **Corrected; owner check outstanding** | Reproduced and corrected; every scan now records its reason | The A-02 report shows each scan once, with its reason |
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

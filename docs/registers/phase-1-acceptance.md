# Phase 1 acceptance register

This register lists the Phase 1 exit criteria (Phase 0 doc 12) and the owner's additional requirements, with the evidence for each and its source.

**Phase 1 is not complete and is not signed off.**

- **Owner acceptance testing.** Completed on 1 December 2026 for build `c7b7b5f7824d`. Reports were generated at 12:11:11 and 12:15:04 UTC; their figures are cumulative from one session, not two runs. The reviewer accepts the measured scanning responsiveness for that session.
- **Final corrective cycle (rounds 7 and 8).** SV-R31 to SV-R38 and the metadata menu are corrected in this build. SV-R31's race was reachable in production; it is corrected, removing that blocker (subject to independent review). SV-R35 is open pending data.
- **The owner's remaining part** is the targeted checks in the testing guide §16, and decision D-28 (waveform style).
- **Before Phase 1 can close:** independent engineering acceptance.
- **Phase 2** is on hold until independent acceptance and owner authorisation.

- Measurements from the reference Mac are the owner's, produced by the app's own instrumentation. They are implementation-generated, not independent DSP or performance verification.
- "Subject to independent review" means the owner has recorded the result and the reviewer has not yet examined it.

Reference Mac: Apple M2 Max, 96 GB, macOS 26.5.2, Core Audio at 44.1 kHz, 512-sample buffer.

- Round 4 figures: build `d57332e`.
- Round 5 figures: build `aa4cf52` (schema 4), owner re-test of 1 December 2026.
- Round 5 and 6 corrective build `c7b7b5f7824d` (schema 5): [round 6 review package](../reviews/review-6-package.md); the [round 5 package](../reviews/review-5-package.md) covers the round 5 response.
- Owner acceptance figures of 1 December 2026: build `c7b7b5f7824d`; library of 10,258 files (103.61 GB, 681.3 hours of analysed audio).

| ID | Criterion | Status | Evidence and source | Remaining |
|---|---|---|---|---|
| A-01 | Search p95 below 100 ms at 100,000 samples on the reference Mac, with correct results | **Met on the reference Mac, subject to independent review** | Owner's run of `aa4cf52`: all seven queries returned their expected counts. Worst p95 68.3 ms during a scan, 36.1 ms after it. The round 4 run (58.0 ms) was timed on three wrong result sets (SV-R21). | Independent review. No facet optimisation needed. |
| A-02 | Interface responsive while scanning (no message-thread stall over 50 ms, so no 30 Hz interval over 83 ms) | **Met on the reference Mac for the owner's session (`c7b7b5f7`); accepted by the reviewer for that session** | Owner, 1 December 2026: 4,688 timer intervals while scanning; p95 38.0 ms, p99 38.3 ms, max 79.9 ms; **0 over 83 ms**; longest metadata edit 4.0 ms. Round 5 (`aa4cf52`) had max 612.1 ms with 9 over 83 ms; rounds 5 and 6 corrected the causes found (SV-R26). Two foreground intervals over 83 ms **outside** scanning are a separate finding (SV-R35) | Independent review of the evidence |
| A-03 | Search while scanning | **Measured on the reference Mac** | Round 4: p95 3.6 ms on the real library during a scan. Round 5: the 100,000-sample benchmark during a scan, worst p95 68.3 ms (A-01). | None |
| A-04 | Completed scan throughput (real library, external SSD), reported correctly | **Measured on the reference Mac** | Owner, `c7b7b5f7`: largest scan 8,409 successful analyses in 149.1 s; 56.4 files/s and 146.7 MB/s; statistics corrected in round 5 (SV-R27) | Independent review |
| A-05 | Audition selection-to-sound measured and recorded | **Measured on the reference Mac; reporting corrected (SV-R36, SV-R38)** | Owner, `c7b7b5f7`: 45 auditions, 0 underruns; internal and external SSD audition confirmed by the owner. The two summaries in that report had different start points (SV-R36). The authoritative span, **selection to first audio block**, was p50 7.7, p95 14.7, max 26.3 ms. The earlier "p95 13.1 ms" started at the audition request. Every audition had been labelled internal; storage now comes from what macOS reports (SV-R38) | The owner's next report shows internal and external correctly, or unknown with its reason (testing guide §16). Independent review |
| A-06 | Zero source files modified | **Met in automated tests** | INV-01 on macOS, Windows and Linux: hashes, times and extended attributes through scanning, rescans, edits, resets, acknowledgements, audition and library removal. No metadata change writes to audio | Not measured on the owner's library. The app never opens sources for writing |
| A-07 | All tests green on CI | **Green except the screenshot comparison, which fails by design** | Final corrective build `8a1adc45b0ef`, run 46658668169: macOS 119, Linux with ASan and UBSan 116, Windows 115 tests pass. The packaged-app check passes, including upgrades of schemas 2 to 5. The interaction self-test reports 0 waveform disk reads or decodes on the interface thread. (Earlier: run 46635696549 for `c7b7b5f7`.) | Baseline replacement after the owner's approval |
| A-08 | GUI matches approved design; baselines established | **Concept 2 Modular Dark approved by the owner**; the waveform correction (SV-R32) changes the tile style and awaits decision D-28; the metadata menu control is added | Owner, 1 December 2026. Before-and-after waveform renderings by the released build and this build: [review package](../reviews/review-7-8-package.md). Renderings by the compiled macOS app on CI. Screenshot baselines are replaced only after the owner approves the corrected renderings | Owner decision D-28, then baseline replacement |
| A-09 | Unreadable and unsupported files diagnosed (SV-R14) | **Passed for owner acceptance (1 December 2026)** | Owner's run of `aa4cf52`: 2 unreadable (empty 1, decode error 1), 4 unsupported (not audio 4), 20 Core Audio fallbacks; each failure lists the decoders tried. Owner's external verification of build `c7b7b5f7`: all six also show problems in other applications. No SONIC-VAULT decoding defect is currently demonstrated | None for the owner. Diagnostics and Retry are kept; the files are not deleted, modified or repaired. Independent review |
| A-10 | Clipping and DC measurements (SV-R16) | **Measured; mechanism validation outstanding; thresholds provisional** | Owner's counts (round 5). Round 6 corpus: 64 DSP rows PASS, including kicks, 808s, Reese, saturated and clipped breaks, squares; one expectation checked independently (scipy). Acknowledgements keep history (D-27) | Validation against reference material with known answers |
| A-11 | Library Health, library management, zero-duration display (SV-R15, SV-R19, SV-R20) | **Implemented; used by the owner in acceptance testing** | [Engineering issue register](engineering-issues.md) | Independent review |
| A-12 | Analysis migration and versioning (SV-R22) | **Owner re-test completed (round 5); owner's library upgraded to schema 5 with `c7b7b5f7`; every released schema (2 to 5) tested to schema 6**, subject to independent review | Fixtures for schemas 2, 3, 4 and 5 written by each build's own code. They hold collections, favourites and virtual samples. Schema 5 adds cleared fields, acknowledgement history and a type set by you. Tests check that each upgrades with all of it kept, that a failed upgrade rolls back, that the backup restores and that a newer library is refused unchanged. Schema 5 to 6 needs no re-analysis, only one classification pass | Independent review; the owner's upgrade to schema 6 (testing guide §16) |
| A-13 | Complete music classified as music, not instruments (SV-R13, SV-R28) | **Passed for owner acceptance** | Owner, `c7b7b5f7`: complete music is excluded from ordinary sample searches; earlier, the reported tracks were verified (round 5). Tests: 22-case mixed collection, scanned search test | Independent review |
| A-14 | Manual metadata: set, clear, reset, undo, redo (SV-R24); acknowledgements (SV-R29, D-27); pitch warning and manual key (SV-R30) | **Passed for owner acceptance** | Owner, `c7b7b5f7`: Clear, Reset and Undo work; clipping acknowledgements work; manual key assignment is correct. Final cycle: a visible ••• control beside each classification field opens the same menu; right-click kept | Owner check of the control (§16); independent review |
| A-15 | Every scan has a reason, lifecycle and outcome; no repeated or unexplained scans (SV-R25, SV-R27) | **Passed for owner acceptance** | Owner, `c7b7b5f7`: 10,258 indexed, 10,252 analysed, 0 pending, 0 missing, with the scan records in the report; lifecycle tests (round 6) | Independent review |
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

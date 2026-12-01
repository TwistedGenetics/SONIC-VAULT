# Phase 1 acceptance register

The Phase 1 exit criteria (Phase 0 doc 12) and the owner's additional requirements, with the evidence for each and its source. **Phase 1 is not complete.** Measurements from the reference Mac are the owner's, produced by the app's own instrumentation: implementation-generated, not independent DSP or performance verification.

Reference Mac: Apple M2 Max, 96 GB, macOS 26.5.2, Core Audio at 44.1 kHz, 512-sample buffer. Build 0.1.0, commit `d57332e1adb0`. Reports of 30 November 2026, 23:43:38 and 23:46:37 UTC.

| Criterion | Status | Evidence and source | Remaining |
|---|---|---|---|
| Search p95 below 100 ms at 100,000 samples on the reference Mac | **Numerically met on the reference Mac; correctness not established for that run** | Owner's run: worst p95 58.0 ms, all seven queries under 100 ms. SV-R21 then found that three of the seven queries give wrong results with that build: "jungle bass & breaks around 170" returns 0 (your report), and, reproduced here on the same generated rows with that build's parser, "drum loops 165-180" returns 15,772 instead of 5,237 and "amen" 14,267 instead of 7,150. Their timings were measured on wrong result sets. The other four are correct. | One run of Help › Run 100,000-Sample Search Benchmark with the round 4 build (it checks every count; Help › About This Build shows the commit). Sandbox (2 vCPU) with correct results: worst p95 88.2 ms (the corrected jungle query; the others 8.8 to 49.1 ms) |
| Interface responsive while scanning a real library (no message-thread stall over 50 ms) | **Met on the reference Mac** | Owner's run: largest timer interval 68.5 ms against 33.3 ms expected, so the longest stall was about 35 ms; zero intervals above 83 ms (a 50 ms stall) | None for Phase 1 |
| Search while scanning | **Measured on the reference Mac** | Owner's run: p95 3.6 ms during a real-library scan | None |
| Completed scan throughput (real library, external SSD) | **Outstanding** | Neither report contains a scan that completed while the app was open | A scan that completes in one session (the round 4 build starts one automatically to re-measure the library) |
| Audition selection-to-sound measured and recorded | **Measured, preliminary** | Owner's run: selection to first audio block median 23.8 ms, p95 29.9 ms, max 30.4 ms; estimated at the output median 50.8 ms, p95 56.9 ms. Only eight auditions | Wider coverage by format, length and drive (SV-R18), which the report now groups automatically |
| Zero source files modified | **Met in automated tests** | INV-01 on macOS, Windows and Linux (hashes, times, extended attributes; scanning, rescans, edits, audition, library removal) | Not measured on the owner's library (the app never opens sources for writing) |
| All tests green on CI | **Unit, integration and DSP tests green; screenshot comparison fails by design until the new baselines are reviewed** | Round 4 run (see the review package). The approved visual changes (D-24 to D-26) differ from the approved baselines, which are unchanged | Owner's visual review of the new renderings, then baseline replacement |
| GUI matches approved design; baselines established | **Refinements approved (D-24, D-25, D-26); new renderings awaiting visual review** | `docs/phase-1/visual-comparison.md`; renderings from CI | Visual review |
| Library health, decode failures, clipping, content type, library management (SV-R13 to SV-R22) | **Corrected in round 4; owner re-test outstanding** | [Engineering issue register](engineering-issues.md) | Re-test steps in the testing guide §14 |
| macOS 13 runtime | **Deferred to Phase 7 (D-22)** | Static checks in CI (`minos 13.0`, availability errors) | Phase 7 |

## Decisions recorded with this register

D-21 (repository private; owner's action), D-22 (macOS 13 runtime in Phase 7), D-23 (loudness rows), D-24 (refinements V-1 to V-4, configurable scroll bars, V-5 investigation), D-25 (rack waveform by default), D-26 (editable content type in Phase 1): [decision register](decision-register.md).

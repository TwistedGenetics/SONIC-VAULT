# ADR-0006 — Out-of-process analysis worker

Status: **Accepted** 2026-11-30 (owner authorised Phase 1 on the Phase 0 architecture).

## Context
Libraries contain corrupt and malformed files; third-party decoders and ML runtimes can crash or use large amounts of memory. The application must keep playing audio and stay responsive during scans (spec §2.8, §4).

## Decision
Decoding for scanning, feature extraction and ML inference run in one or more `sv-analysis-worker` helper processes. The main process sends jobs (file reference + required stages) and receives results (features, peaks, embeddings, errors) over a length-prefixed message channel. A worker crash marks the job failed with the reason and the worker is restarted with back-off; repeated crashes on one file quarantine it and add it to the library health report. Audition decoding stays in-process (fuzzed decoders, and the file is usually already analysed).

## Consequences
+ Robustness, memory isolation, simple CPU throttling (process priority / QoS). − IPC code and a second executable to sign and notarise.

# D-57 section 5: Analyse Selected Samples

**Request.** Analyse chosen samples without analysing the whole library, with clear progress and Cancel.

**What it does.** `AppModel::measureSamples` runs the existing suggestion pass (tempo, key, root note, octave check; the same frozen methods as Library › Measure Suggestions) for the chosen samples only. It walks no folder, classifies no name and changes no value: results are stored as suggestions, which the Info tab offers with Accept and Reject (SV-BETA-008). Samples already measured by the current methods are counted, not measured again.

**Progress and Cancel.** A panel at the bottom right shows how far the measurement is, for this command and for Library › Measure Suggestions. Cancel stops after the samples in progress and keeps what was measured. At the end the panel says how many were measured and names each sample left out with the reason: offline, missing, unreadable, not scanned yet, or changed since the last scan.

**Limits.**
- It cannot start while a scan runs; the status line says so.
- Files longer than 60 seconds get no suggestion, as before.
- It does not repeat Phase 1's own measurements (loudness, pitch, clipping); a rescan does.

**Commits.** 433b90da, cf3b19d8, 9de1bcfb.

**Tests.** `test_owner_findings.cpp`: only the chosen files are measured, those left out are named, your values are kept, and the files are only read. Self-test: one of four measured, the panel closes, and with 12 selected the menu offers "Analyse 12 Selected Samples". Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** Anything on a Mac. How long it takes on the owner's files.

**Owner retest.**
1. Select a few samples, right-click and choose Analyse Selected Samples. A panel shows the progress and has Cancel.
2. When it ends, open the Info tab of one of them. Suggestions have Accept and Reject; no value changed by itself.

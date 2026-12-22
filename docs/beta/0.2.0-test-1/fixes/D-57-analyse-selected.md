# D-57 section 5: Analyse Selected Samples

**Request.** Analyse chosen samples without analysing the whole library, with clear progress and Cancel.

**What it does.** `AppModel::measureSamples` runs the existing suggestion pass (tempo, key, root note, octave check; the same frozen methods as Library › Measure Suggestions) for the chosen samples only. It walks no folder, classifies no name and changes no value: results are stored as suggestions, which the Info tab offers with Accept and Reject (SV-BETA-008). Samples already measured by the current methods are counted, not measured again.

**Progress and Cancel.** A panel at the bottom right shows how far the measurement is, for this command and for Library › Measure Suggestions. Cancel stops after the samples in progress and keeps what was measured. At the end the panel says how many were measured and names each sample left out with the reason: offline, missing, unreadable, not scanned yet, or changed since the last scan.

**Limits.**
- It cannot start while a scan runs; the status line says so.
- Files longer than 60 seconds get no suggestion, as before.
- It does not repeat Phase 1's own measurements (loudness, pitch, clipping); a rescan does.

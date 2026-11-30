# Known issues and open questions

| ID | Issue | Status |
|---|---|---|
| KI-01 | ADR-0001 rendering performance not yet measured on Apple Silicon (spike S-1). | Open |
| KI-02 | Model sizes/latencies in doc 07 are approximate until spike S-3 and the Phase 4 evaluation. | Open |
| KI-03 | PANNs and Beat This! weight licences not confirmed for commercial use. | Open |
| KI-04 | Drag-out behaviour per DAW (copy vs reference, file promises) unknown until spike S-4. | Open |
| KI-05 | `check_schemas.py` timings come from a Linux sandbox with synthetic uniform data; not product performance. | Noted |
| KI-06 | Recipe canonical JSON: the C++ implementation must reproduce Python's canonical form byte-for-byte; cross-check test planned in Phase 3. | Open |
| KI-07 | Mockups use web fonts and browser rendering; final metrics come from the formal design specification. | Noted |
| KI-08 | Phase 1 exit measurements on the reference Mac (UI gaps while scanning, search p95 at 100k, selection-to-sound latency, real-library scan) need the owner's Mac; CI macOS VM figures are recorded instead. | Open (owner) |
| KI-09 | AAC, ALAC, M4A and CAF decode only on macOS (Core Audio). Windows needs Media Foundation; Linux is not a product target. | Open (Windows phase) |
| KI-10 | Analysis runs in-process on a worker pool; the helper process (ADR-0006) arrives with Phase 4 inference. A decoder crash on a malformed file would take the app down. | Open (Phase 4) |
| KI-11 | Panels have fixed token sizes; user-resizable and collapsible panels and saved workspace layouts are not built yet (§11). | Open |
| KI-12 | Sidebar items "Recently added", "Recently played", "Unclassified" (§11) are not built; Favourites, Duplicates, Missing and Review are. | Open |
| KI-13 | Drag-out offers the original file URL; DAW behaviour untested (spike S-4). | Open |
| KI-14 | The scanner keeps the list of files to analyse in memory (≈200 bytes each): fine at 100k, to be streamed before the 1M benchmark (Phase 5). | Open |
| KI-15 | Source packs (`packs` table) are not detected yet, so the "pack" search field is empty. | Open |
| KI-16 | The YIN pitch can lock an octave high on detuned sawtooth Reese sounds; filename notes and the octave choice reduce the effect; pYIN arrives in Phase 4. | Open |
| KI-17 | Local development uses the system SQLite (3.45.1) through `SV_USE_SYSTEM_SQLITE`; CI and releases use the pinned 3.50.4 amalgamation. | Noted |
| KI-18 | First-scan throughput on the GitHub macOS VM is 78 files/s (2 threads, short WAVs). YIN runs seven windows per file and true peak oversamples ×4; profile on the reference Mac before optimising. | Open |

# Known issues and open questions (Phase 0)

| ID | Issue | Status |
|---|---|---|
| KI-01 | ADR-0001 rendering performance not yet measured on Apple Silicon (spike S-1). | Open |
| KI-02 | Model sizes/latencies in doc 07 are approximate until spike S-3 and the Phase 4 evaluation. | Open |
| KI-03 | PANNs and Beat This! weight licences not confirmed for commercial use. | Open |
| KI-04 | Drag-out behaviour per DAW (copy vs reference, file promises) unknown until spike S-4. | Open |
| KI-05 | `check_schemas.py` timings come from a Linux sandbox with synthetic uniform data; not product performance. | Noted |
| KI-06 | Recipe canonical JSON: the C++ implementation must reproduce Python's canonical form byte-for-byte; cross-check test planned in Phase 3. | Open |
| KI-07 | Mockups use web fonts and browser rendering; final metrics come from the formal design specification. | Noted |

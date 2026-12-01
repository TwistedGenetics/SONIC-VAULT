# Stream E — Similarity and large-scale indexing

**Branch:** `phase-5/similarity` (from `develop`; PR into `develop`). **Owns:** `modules/sv_similarity/`, `prototypes/similarity/`, `docs/research/similarity/`, `schema/proposed/E-*`, `tests/streams/similarity*`, this file. **Started as:** architecture and isolated prototypes.

## Scope (the owner's list)
Audio fingerprints; embedding-based similarity; similar-sounding sample discovery; near-duplicate detection; vector indexing; large-library scalability; one-million-sample catalogue performance; a future interactive similarity map.

## Rules specific to this stream
Production integration waits for Stream D's embeddings (contract C2). Until then: synthetic vectors with planted neighbours, and fingerprints of generated audio. Near duplicates stay clearly separate from exact duplicates (F-32, R-21). Licences first (for example Chromaprint is LGPL: record and assess before any use).

## Acceptance criteria (draft, for review)
Architecture document; prototypes with recall@k against brute force, query latency and memory at 100k and 1M synthetic vectors (measured, with the machine stated); near-duplicate precision and recall on generated variants (gain, trim, resample, re-encode).

## Integration dependencies
C2 from D; C1 PCM. Provides near-duplicate groups and similarity queries to B (smart folders) and the GUI later.

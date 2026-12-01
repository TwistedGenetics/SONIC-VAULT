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

## Status

**First increment, 1 December 2026: architecture and isolated prototypes.** Branch `phase-5/similarity`, not integrated; the lead pushes.

**Done:**
- **Architecture.** [docs/research/similarity/ARCHITECTURE.md](../research/similarity/ARCHITECTURE.md), with:
  - the licence survey ([LICENCES.md](../research/similarity/LICENCES.md));
  - the mock C2 provider ([MOCK-EMBEDDING-PROVIDER.md](../research/similarity/MOCK-EMBEDDING-PROVIDER.md));
  - two ADR drafts ([adr-drafts/](../research/similarity/adr-drafts/)).
- **Near-duplicate prototype** (`prototypes/similarity/`): generated audio, an own fine-structure fingerprint and a band-difference baseline, and an evaluation with DEV and TEST splits. On TEST at the DEV-chosen 1 % FPR operating point:
  - recall 0.958 at FPR 1.10 % for the fine-structure fingerprint;
  - recall 0.818 for the baseline.
- **Vector-index prototype.** Brute force, IVF-Flat and IVF-PQ with exact re-ranking, on 512-d synthetic vectors with planted neighbours, at 100k (clustered and uniform) and 1M. At 1M:
  - IVF-Flat: recall@10 0.956 at 33.8 ms p50 per core;
  - IVF-PQ64 with re-rank 500: 0.821 at 4.2 ms, with 67 MiB resident;
  - peak RSS 1,474 MiB.
- **Mock C2 provider reference** (Python), with golden values for a C++ port.
- **Schema proposal** `schema/proposed/E-near-duplicates.sql`, with a test applying it on schema 1 + 0002..0007.

All figures are sandbox measurements: a shared 2-core x86-64 VM, one core, other builds running. Details are in [RESULTS.md](../research/similarity/RESULTS.md); none is a reference-Mac figure.

**Not done in this increment:**
- no C++ (`modules/sv_similarity/`, `tests/streams/similarity*`);
- no HNSW or USearch measurement;
- no real embeddings;
- no reference-Mac figures;
- no B-13 pitch-variant verification;
- no similarity-map prototype;
- no owner-judged sets.

**Open findings:**
- **L1.** Same-note tonal synth sounds are suggested as near duplicates.
- **L2.** Short hats under AAC and trims are missed at the strict operating point.
- **L4.** Precision on real libraries is unknown: verification runs on nearest-neighbour candidates, which are enriched in hard negatives.
- **Recall at 1M.** On the flat synthetic space, approximate recall@10 at 1M stays below 0.95 without deep re-ranking.

**Waiting on:**
- Stream D: the C2 header and a model;
- the lead: the scanner hook for fingerprints, the migration number, and register rows;
- the owner: the decisions in ARCHITECTURE.md §13.

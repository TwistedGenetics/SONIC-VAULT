# Stream E — Similarity and large-scale indexing

**Branch:** `phase-5/similarity` (from `develop`; PR into `develop`). **Owns:** `modules/sv_similarity/`, `prototypes/similarity/`, `docs/research/similarity/`, `schema/proposed/E-*`, `tests/streams/similarity*`, this file. **Started as:** architecture and isolated prototypes.

## Scope (the owner's list)
Audio fingerprints; embedding-based similarity; similar-sounding sample discovery; near-duplicate detection; vector indexing; large-library scalability; one-million-sample catalogue performance; a future interactive similarity map.

## Rules specific to this stream
Production integration waits for Stream D's embeddings (contract C2). Until then: synthetic vectors with planted neighbours, and fingerprints of generated audio. Near duplicates stay clearly separate from exact duplicates (F-32, R-21). Licences first: record and assess every library before any use. For example, Chromaprint is **not** simply LGPL: its own code is MIT in 1.5.1, and its bundled resampler (`src/avresample`) is LGPL-2.1+. That comes from the Debian 1.5.1 copyright file, read offline; upstream's current terms are to verify. A built binary's licence also depends on its FFT backend ([LICENCES.md](../research/similarity/LICENCES.md) §2).

## Acceptance criteria (draft, for review)
Architecture document; prototypes with recall@k against brute force, query latency and memory at 100k and 1M synthetic vectors (measured, with the machine stated); near-duplicate precision and recall on generated variants (gain, trim, resample, re-encode).

## Integration dependencies
C2 from D; C1 PCM. Provides near-duplicate groups and similarity queries to B (smart folders) and the GUI later.

## Status

Branch `phase-5/similarity`, not integrated; the lead pushes. All figures are **provisional** sandbox measurements: a shared 2-core x86-64 VM, one core, generated data. The 1M figures come from one run each. Details: [RESULTS.md](../research/similarity/RESULTS.md).

**First increment** (1 December 2026, `22c20bb`): architecture, licence survey, mock C2 spec, ADR drafts E1 and E2, and the Python prototypes.
- **Near duplicates on generated audio,** TEST split, at the DEV 1 % FPR point: recall 0.958, against 0.818 for the baseline.
- **Index benchmark** at 100k and 1M.
- **Schema proposal,** since allocated migration 11.

**Second increment** (2 December 2026):
- **`sv_similarity` in C++** (`modules/sv_similarity/`, `tests/streams/similarity*`):
  - the C2 adapter `C2.h`, mirroring the contract's shape;
  - a float16 store with vectorised kernels;
  - brute force; IVF-PQ with exact re-rank, delta list and tombstones;
  - the fingerprint port with a streaming builder;
  - star grouping, where your decisions win;
  - the mock C2 provider;
  - the four kinds (`Kinds.h`).
- **Parity with Python.** The mock and float16 bytes are bit-exact. Brute-force neighbours are identical. IVF-PQ recall@10 is within 0.002. Fingerprint bits are identical.
- **Tests.** 31/31, also under ASan + UBSan.
- **C++ measurements:**
  - 100k: IVF-PQ64 re-rank 500, nprobe 32: 1.31 ms p50, recall@10 0.956. Brute force float16: 29.0 ms.
  - 1M: 1.74 ms p50 at 0.815, and 4.56 ms at 0.873, with 118 MiB resident.
  - Incremental updates: add 0.6 µs, merge about 50 µs per item.
  - Fingerprint: extraction 1.79 ms per audio second.
- **Independent Review 01 items:**
  - four distinct definitions (exact file, audio-identical, near duplicate, musically similar) in code, schema proposal and documents;
  - the invariant "nothing is deleted or merged automatically", stated and tested;
  - the 1M results marked provisional;
  - the trade-off study ([TRADEOFFS.md](../research/similarity/TRADEOFFS.md));
  - the reference-Mac benchmark plan ([REFERENCE-MAC-BENCHMARK-PLAN.md](../research/similarity/REFERENCE-MAC-BENCHMARK-PLAN.md));
  - the similarity-map architecture ([SIMILARITY-MAP.md](../research/similarity/SIMILARITY-MAP.md)).

**Not done:**
- HNSW or USearch;
- real embeddings;
- any reference-Mac figure;
- B-13 pitch variants;
- a map prototype;
- owner-judged sets;
- persistence of the IVF-PQ index;
- C++ IVF-Flat;
- adoption of C2 `embedding/1.1`, which waits for `develop`.

**Open findings:**
- **L1.** Same-note tonal sounds are suggested as near duplicates.
- **L2.** Short hats under AAC are missed at the strict point.
- **L4.** Precision on real libraries is unknown.
- **Recall.** IVF-PQ recall@10 at 1M is 0.82 to 0.88 on the flat generated space, below the draft 0.95.
- **Labels.** F-32's "similar" label collides with musically similar samples (owner decision).
- **Decoder changes.** A decoder change orphans pair decisions keyed by audio hash; a carry-over step is needed.

**Waiting on:**
- Stream D: a model;
- the lead: C2 1.1 on `develop`, the scanner hook, register rows;
- the owner: the decisions in ARCHITECTURE.md §13.

# ADR draft E2: vector search behind one interface: exact brute force, then an approximate index with exact re-ranking

Status: **Draft** by Stream E, 1 December 2026. The lead assigns the number; the owner approves. The choice of approximate back end is **deferred** until a reference-Mac benchmark on real embeddings.

## Context
"Find Similar Sounds" must work at one million samples (R-10, the Phase 5 exit) on an Apple Silicon Mac, local only.
- **Data.** Embeddings are float16 BLOBs and the source of truth; indexes are rebuildable caches (ADR-0002). Vectors of different models are never compared (C2).
- **Sandbox evidence** at 1M × 512-d, synthetic (RESULTS.md §2):
  - IVF-Flat: recall@10 0.956 at 34 ms per core, but 982 MiB of vectors in memory.
  - IVF-PQ with 64 bytes per vector and an exact re-rank of 500: 67 MiB resident; recall@10 0.82 to 0.89 at 4 to 25 ms.
  - Planted near neighbours were always found.
  - Brute force through NumPy's float16 path took 1.1 s, which says nothing about a SIMD kernel.
  - HNSW was not measured.
- **Second increment, C++, also provisional** (RESULTS.md §3, TRADEOFFS.md):
  - **1M, IVF-PQ64 with re-rank 500 read from the vector file:** 1.74 ms p50 at recall@10 0.815, and 4.56 ms at 0.873; 118 MiB resident.
  - **100k:** float16 brute force 29.0 ms p50.
  - **Incremental updates:** add 0.6 µs; merge about 50 µs per item; recall after a merge equals the full build's.
  - **Budgets.** No option meets every draft budget on the flat generated space.

## Decision (proposed)
- **Vector files.** A float16 vector file per (model, mode), memory-mapped and rebuilt from the database, serves every exact score.
- **One interface.** `sv::similarity::VectorIndex`.
  - **Back ends.** Exact brute force (SIMD) for libraries up to a breakpoint, provisionally about 200k items per model; an approximate index above it.
  - **Exact scores.** Every displayed score is an exact cosine after re-ranking.
- **The approximate back end** is either the own IVF-PQ (no dependency; now in C++) or USearch HNSW (Apache-2.0, already proposed in Phase 0). Choose after the reference-Mac benchmark with Stream D's model (REFERENCE-MAC-BENCHMARK-PLAN.md):
  - 100k and 1M;
  - p50 and p95 latency;
  - recall@10 against exact;
  - resident memory;
  - build time and incremental insert.
- **IVF-Flat in C++** (fourth increment), with exact scores and the same delta, tombstone and file rules. At 100k on the flat generated space (one run, provisional): recall@10 0.963 at 2.3 ms p50 (nprobe 16) against IVF-PQ's 0.942 at 1.0 ms. It costs about 1 KB of float16 per item in memory: 106 MB at 100k (measured), about 1 GB at 1M (computed).
- **Index files** (third increment). They are versioned (`SVIP` 1) and checksummed. They hold the digest of the vector file the index was built from, and loading refuses a damaged file, another version or other vectors. They are rebuildable caches with an `ann_indexes` row.
- **One row per distinct audio** (the lead's decision): item ids are `embeddings.id`, and results are expanded to the samples sharing the audio.
- **Incremental updates.** A delta list, searched exactly, plus tombstones; a background rebuild with an atomic file swap; an `ann_indexes` row as the state record.

## Consequences
- **No new dependency** until the benchmark decides.
- **Score meaning.** Displayed scores mean the same with any back end.
- **Draft budgets** for approval: ≤ 256 MiB resident at 1M, p95 ≤ 50 ms for the ANN query (ARCHITECTURE.md §6.1).

## Alternatives
- **FAISS:** large, BLAS and OpenMP; licence to verify.
- **hnswlib:** float32 only.
- **sqlite-vec:** pre-1.0; brute force or IVF.
- **Annoy:** immutable after build.
- **Brute force only:** acceptable only if the reference-Mac SIMD measurement meets the budget at 1M.

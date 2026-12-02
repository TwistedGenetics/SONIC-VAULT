# Reference-Mac benchmark plan for the production index (Stream E)

**Purpose.** Choose the production vector index: the brute-force breakpoint, and IVF-PQ or USearch HNSW above it (ADR draft E2, [TRADEOFFS.md](TRADEOFFS.md)). The choice rests on measurements on the **reference Mac** with **real embeddings**.

**Who runs it.** The owner runs it later. Until then, only generated vectors are used, and no sandbox figure decides anything.

**Status.** Plan only. Part A can be run now. Part B needs Stream D's model, and an exporter that is not written yet (§4). The C++ bench has been built and run only on Linux; that it builds on macOS is expected (POSIX `pread`, no Linux-only calls apart from optional `/proc` reads) but unverified.

## 1. What it must answer

1. **Breakpoint.** Up to how many items does exact brute force (C++, NEON, float16) stay within p95 ≤ 50 ms per query?
2. **Above the breakpoint.**
   - Which option reaches recall@10 ≥ 0.95 against exact search, on **real** embeddings, within p95 ≤ 50 ms and ≤ 256 MiB resident at 1M?
   - What do the build and the incremental updates cost?
   - These are the draft budgets of ARCHITECTURE.md §6.1, subject to the owner's approval.
3. **Cold-cache behaviour** after a restart: the first queries, before the vector file is in the page cache.
4. **Real versus synthetic.** How far real embeddings differ from the synthetic space in the gap between the 10th and 100th neighbours. This tells whether the sandbox recall figures were pessimistic or optimistic.

The Phase 5 exit criterion is separate: similarity recall@10 on **owner-judged** pairs (doc 12). This plan measures the index against exact search, not musical quality.

## 2. Rules

- **Read-only.** No library file is read or written by part A. Part B reads embeddings from a **copy** of the database, never the live one, and never touches audio.
- **Isolated outputs.** Outputs go to a results folder outside every library.
- **Record everything:** commit, machine, macOS version, power source, other load, and the exact commands. Missing data is ERROR.
- **Repeat.** Each configuration runs 3 times. Report the median and the spread, cold and warm.

## 3. Part A: now, generated vectors only

**Build and verify:**
1. `cmake --preset macos-arm64`
2. `cmake --build --preset macos-arm64 --target sv_tests_similarity sv_similarity_bench`
3. `ctest --preset macos-arm64 -R similarity`. Every test must pass, including the parity tests: the golden float32 values, NumPy's float16 bytes and the fingerprint bits are expected to be identical on arm64.

**Vectors:**
1. `python3 -m venv /tmp/sv-e && /tmp/sv-e/bin/pip install -r prototypes/similarity/requirements.txt`
2. `/tmp/sv-e/bin/python prototypes/similarity/export_vectors.py --n 100000 --queries 1000 --out /tmp/sv-e/vec-100k`
3. The same with `--n 1000000 --queries 500` into `vec-1m`. That needs about 1 GB of disk.

**Runs.** `/usr/bin/time -l` records the maximum resident set size; the bench's own RSS fields read Linux `/proc`, so they are `null` on macOS.
- `sv_similarity_bench index --dir /tmp/sv-e/vec-100k --n 100000 --dim 512 --nlist 256 --m 64 --train 100000 --nprobe 16 32 64 --rerank 100 500 1000 2000 --bf-queries 1000 --out …`
- The incremental updates, as a separate run: `--delta` builds on N − D items, so its grid figures are not those of a full build. `sv_similarity_bench index … --nprobe 32 --rerank 500 --delta 10000 --out …`
- `sv_similarity_bench index --dir /tmp/sv-e/vec-1m --n 1000000 --dim 512 --nlist 1024 --m 64 --train 100000 --nprobe 16 32 64 128 --rerank 500 1000 2000 --external --bf-queries 200 --out …`
  - This one is run twice: first after `sudo purge` (cold page cache), then again warm.
  - Brute force at 1M holds 977 MiB of float16 in memory; that is acceptable on the reference Mac.
- `sv_similarity_bench fingerprint --out …`

**Expected value.** A first measurement of the C++ kernels on Apple Silicon: the brute-force latency against N, which gives the breakpoint, and IVF-PQ latency. The recall figures still describe the synthetic space only.

## 4. Part B: real embeddings (after Stream D's model, C2 `embedding/1.1`)

**Preconditions:**
- Stream D's model is installed (licence register row, checksum).
- Embeddings have been computed for the owner's library by the analysis worker and stored in `embeddings` (one model and preprocessing version).
- **To be written by Stream E:** `export_embeddings.py`. It opens a copy of the database read-only, and writes `vectors.f16`, `query_ids.i64`, `query_vectors.f32` and the exact float32 `truth_top10.i64` in the same format as `export_vectors.py`.
  - **One row per distinct `pcmHash`.** Audio-identical files share an embedding (C2 1.1); counting them twice would fill the top 10 with copies.
  - **Queries.** 1,000 random library items. Each query excludes itself and every item with the same `pcmHash`.

**Runs:**
1. **At the library's own size, N_real.** The full grid of §3: brute force, IVF-PQ (m 64 and 128; re-rank 500 to 2,000; nprobe 16 to 128) and IVF-Flat (C++, once implemented). USearch HNSW is added only after its dependency and register steps are approved (M 16 and 32; ef 64 to 512; float16 and int8).
2. **At 1M, if N_real is smaller.**
   - **Scale runs.** Pad with generated vectors to 1M, for **latency, memory and build only**.
   - **Recall stays on the real queries.** It is reported against exact search over the padded set, and labelled as mixed data.
   - **No noisy copies.** Real vectors are **not** duplicated with noise to reach 1M: that would plant artificial near neighbours and inflate recall.
3. **Neighbour structure.** Record the mean exact cosine at ranks 1, 10 and 100, as on the sandbox, to compare real and synthetic flatness.

## 5. How the choice is made

The choice is a proposal for the owner, recorded in ADR E2.

1. **If brute force meets the latency budget at the owner's library size**, and at the projected size the owner names: brute force. It is exact, has nothing to build, and has no dependency.
2. **Otherwise, the simplest approximate option** that meets recall@10 ≥ 0.95 against exact on real embeddings, p95 ≤ 50 ms and ≤ 256 MiB resident at 1M:
   - IVF-PQ first, because it adds no dependency;
   - then USearch HNSW.
3. **If none meets all three:** report the frontier (recall against memory at the latency budget) and ask the owner which budget moves.

## 6. Not covered by this plan

- **Owner-judged recall@10 and NL-search precision@10** (the Phase 5 exit): separate owner-judged sets.
- **Near-duplicate precision on real libraries:** an owner-judged near-duplicate set (L4 in ARCHITECTURE.md §4.4).
- **Quantiser drift as a library grows:** a run trained on part of the library, with the rest added later.

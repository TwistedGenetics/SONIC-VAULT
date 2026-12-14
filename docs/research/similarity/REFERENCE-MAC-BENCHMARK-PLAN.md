# Reference-Mac benchmark plan for the production index (Stream E)

**Purpose.** Choose the production vector index: the brute-force breakpoint, and IVF-PQ or USearch HNSW above it (ADR draft E2, [TRADEOFFS.md](TRADEOFFS.md)). The choice rests on measurements on the **reference Mac** with **real embeddings**.

**Who runs it.** The owner runs it later. Until then, only generated vectors are used, and no sandbox figure decides anything.

**Status.** Plan only. Part A can be run now. Part B needs Stream D's model; its exporter, `export_embeddings.py`, exists and is tested on generated databases only (§4). The C++ bench has been built and run only on Linux; that it builds on macOS is expected (POSIX `pread`, no Linux-only calls apart from optional `/proc` reads) but unverified.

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

**Packaged in the tenth increment** (Review 02 item 5), for the lead to hand over when the time comes: `prototypes/similarity/reference-mac/Run Similarity Benchmark.command`, one double-click, with a README listing exactly what it records.
- **No Python.** The vectors come from `sv_similarity_bench generate` (`sv-e-cpp-space/2`, the model of `vectors.py` ported to C++).
- **What it runs.** `compare` at 100,000 and, with at least 12 GB of memory, 1,000,000 vectors: exact search, IVF-Flat, IVF-PQ and HNSW, with repeated runs, persistence, rebuilds and incremental updates.
- **No administrator rights.** It never asks for them, so cold-cache figures are not measured on macOS.

The manual steps below remain the reference for an engineer.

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

### 3.1 A 5,000,000-vector stage (D-47), on the reference Mac only

**Why here and not in the cloud workspace.** The reviewer's targets (D-47) ask for 5M. At 512 dimensions the float16 vectors alone are 4.9 GiB (computed), and an HNSW graph over them adds about 0.6 GiB. The Linux cloud workspace has 7 GB of memory shared by six streams, so **5M is not run there**, and no 5M figure will come from it ([BUDGETS-SIDE-BY-SIDE.md](BUDGETS-SIDE-BY-SIDE.md) §3).

**Conditions.** It is not in the package yet. It is added only after the 1M stage has run on the reference Mac once, so that its duration is estimated from a measurement rather than guessed. It runs only with at least 32 GB of memory and 40 GB of free disk:
- vectors 4.9 GiB;
- IVF-PQ codes about 0.35 GiB;
- HNSW graph about 0.6 GiB;
- working files and the exact ground truth (every query scored against all 5M rows, in blocks).

**What it records** (IVF-PQ64 and HNSW, the independent checkpoint's focus, D-48):
- recall@10 against an exact float32 truth;
- warm p95 (and cold p95 only where the page cache can be dropped without administrator rights, which macOS does not allow: otherwise ERROR, as for 1M);
- peak resident memory and index bytes;
- build time and per-insert cost;
- file sizes.

The owner's permission is needed before anything runs on his Mac (D-48 to D-50, rule 12).

## 4. Part B: real embeddings (after Stream D's model, C2 `embedding/1.1`)

**Preconditions:**
- Stream D's model is installed (licence register row, checksum).
- Embeddings have been computed for the owner's library by the analysis worker and stored in `embeddings` (one model and preprocessing version).
- **The owner's permission** to run the exporter on his library, on his Mac. Until then it has run on generated databases only.

**The exporter, `prototypes/similarity/export_embeddings.py`** (fifth increment, `export-embeddings/0.1-proto`):
- **Command.** `python3 prototypes/similarity/export_embeddings.py --db DATABASE --model NAME --model-version V --out DIR [--preprocessing P] [--queries 1000] [--seed 7]`, with Sonic Vault closed. `--out` must be outside the database's folder.
- **What it writes.** The files `sv_similarity_bench index --dir DIR` reads, in the format of `export_vectors.py`: `vectors.f16`, `query_ids.i64`, `query_vectors.f32`, the exact float32 `truth_top10.i64`, plus `ids.i64` (row number to `embeddings.id`) and `meta.json` (tool, schema, model and weights digest, preprocessing, sizes, seed, and the source's SHA-256 keyed by role; no path or file name).
- **Read-only, on a copy.** SQLite never opens the source. The database and its `-wal` are copied into a private temporary folder, and only the copy is opened; the copy is removed afterwards. The source files are hashed before and after; if they changed, it stops (exit 3). It needs free disk space for one copy of the database.
- **Local only.** It imports no network module (tested), and reads only the `embeddings`, `ml_models` and `schema_migrations` tables: no file names, paths or tags.
- **Refusals (exit 2).** A schema other than 11; a file that is not a Sonic Vault database, or that SQLite cannot read; a failed `PRAGMA integrity_check`; a model that is unknown or not `verified`; several preprocessing versions without `--preprocessing`; `i8` vectors, mixed dimensions or non-unit vectors; an output inside the database's folder.
- **One row per distinct `pcmHash`.** Schema 11 stores embeddings per distinct audio, so audio-identical files already share one row (C2 1.1); counting them twice would fill the top 10 with copies. Only whole-file embeddings (`segment = -1`) are exported.
- **Queries.** 1,000 random rows (seeded). Each query excludes only itself, since no other row has the same `pcmHash`.
- **Memory.** It never holds the whole vector matrix: rows are written as they are read, and the truth is computed in chunks of 10,000 rows from the written file. Its peak at 1M was not measured.
- **Tests** (`test_export_embeddings.py`, generated databases): the output equals the expected float16 rows and an independent full-sort ground truth; the source folder has the same files and bytes afterwards, also with WAL and a live writer; refusals for schema 8, schema 12, a foreign SQLite file, a file that is not SQLite, a damaged database (failed integrity check), an unverified or unknown model, `i8` vectors, mixed dimensions, non-unit vectors, several preprocessing versions without `--preprocessing`, and an output inside the source's folder; the source folder is unchanged after the refusals tested for it; `meta.json` holds no path or file name; no network import.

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

# Future interactive similarity map: architecture (no GUI)

**Status.** An architecture proposal (second increment), continuing ARCHITECTURE.md §10, for review.
- **Not built yet:** nothing here is prototyped or measured. Every size below is **computed**.
- **GUI later:** GUI work comes after mockups in Concept 2 and the owner's approval (rule 8). This document fixes only the engine side.

## 1. What the map is

A 2-D view of a library in which nearby points are **musically similar** samples: kind 4 in ARCHITECTURE.md §3.
- **Points.** Each sample (one point per distinct `pcmHash`) is a point.
- **What a position means.** Positions come from a projection of comparable C2 embeddings: one model and one preprocessing version per map.
- **Duplicates are overlays.** Duplicate relations (kinds 1 to 3) are never inferred from positions. They are drawn as separate overlays, from their own evidence.

**What it is for:**
- exploring a library by sound;
- finding neighbourhoods ("all the reese basses");
- seeing clusters of near duplicates;
- auditioning by hovering;
- making collections by lasso.

**What it never does:** it changes, moves, deletes or merges no file and no sample record. A lasso selection becomes a **virtual collection** through Stream B's contract C3, and nothing else.

## 2. Pipeline

```mermaid
flowchart LR
  E[("embeddings<br/>one model + preprocessing")] --> L["Landmarks<br/>stratified sample, L items"]
  L --> P["Layout of the landmarks<br/>PCA first; non-linear later"]
  E --> K["Every other item:<br/>k nearest landmarks (ANN)"]
  P --> K
  K --> C[("Map coordinates (cache)<br/>keyed by model, preprocessing,<br/>projection version, landmark-set hash")]
  C --> T["Level-of-detail tiles<br/>density at low zoom, points at high zoom"]
  T --> Q["Viewport queries<br/>(engine API, no GUI)"]
```

### 2.1 Projection method `map-projection/pca-0.1`, the first

- **Method.** The top two principal components of the embeddings, fitted on the landmarks.
  - **Arithmetic.** Own code (512 × 512 covariance plus a symmetric eigensolver) or Accelerate's LAPACK. No new dependency.
  - **Determinism.** The landmarks come from a fixed seed, the eigensolver has a sign convention (the largest component positive), and the arithmetic order is fixed.
- **Placing items.** An item's position is a dot product with two fixed vectors.
  - **New samples are placed at once** and never move existing points.
  - **Cost.** About 2 × 512 multiply-adds per item (C), so 1M items in well under a second of arithmetic.
- **Known weakness.** A linear projection of 512 dimensions to 2 merges distant families. This is acceptable for a first map, and its quality is to be measured (§6).

### 2.2 Landmark layout `map-projection/landmark-…`, later

- **Landmarks.** L of them (for example 20,000, stratified by category label when labels exist).
- **Layout.** A neighbour-preserving method (UMAP- or t-SNE-like) lays out the landmarks once, in the background.
- **Every other item.** Its position is the weighted mean of its k nearest landmarks' positions (k ≈ 10, weights from cosine). The nearest landmarks come from the vector index (`VectorIndex::search`, over a landmark-only index).
- **Cost.** One kNN query per item. Bounded and incremental: a new item never moves the landmarks.
- **Re-layout.** Only on an explicit "Rebuild map", on a model change, or when the library has grown past a threshold (for example doubled since the layout). The old map stays visible until the new one is ready, then is swapped atomically.
- **Licences.** Implementing the layout in-app needs a C++ UMAP (umappp, BSD-2-Clause: to verify) or an own implementation. Python tools (umap-learn, openTSNE: to verify; scikit-learn's t-SNE: BSD-3-Clause, verified offline) are development-time only. No GPL or AGPL code ([LICENCES.md](LICENCES.md) §5).

## 3. Storage (a rebuildable cache)

| Data | Size at 1M items (C) | Notes |
|---|---|---|
| Coordinates (float16 x, y) + id map | 4 MB + 8 MB | One file per (model, preprocessing, projection version, landmark-set hash). The header is checked like a vector store (magic, version, checksum) |
| Density tiles: a quadtree, 256 × 256 cells per tile, counts in uint16 | ≈ 0.13 MB per tile; ≈ 11 MB for zoom levels 0 to 3 (1 + 4 + 16 + 64 = 85 tiles) | Built from the coordinates; later levels on demand |
| Point tiles at high zoom: ids by tile | ≈ 8 MB (each id once, at its finest level) | Points appear at the zoom where a tile holds at most about 5,000 of them |
| Overlays: near-duplicate groups, exact and audio groups, labels | from their own tables at draw time | Never stored in the map |

**Proposed state record.** A row like `ann_indexes`: model, mode = `map`, rel_path, item_count, params_json with the projection version, state, built_at. This is a schema proposal for later, not in migration 11.

## 4. Engine interface (no GUI)

A sketch for `sv_similarity`, to be implemented after the GUI mockups are approved:
- `MapSnapshot::open (file)`: an immutable snapshot; a rebuild produces a new one that is swapped in.
- `viewport (rect, zoom, filters)`: density cells, or points with ids, for a rectangle.
  - It reads tiles that are already in memory only. On the interface thread there are no disk or database waits (SV-R26): missing tiles are requested from a worker, and the view shows the coarser level until they arrive.
- `pick (x, y, radius)`: the nearest point's id, which the GUI auditions through the existing audition path.
- `lasso (polygon)`: a list of ids, which the GUI turns into a C3 collection with the user's confirmation.
- `locate (id)`: the position of one sample ("show this sample on the map").
- **Filters** are computed from the database by a worker into a bitmap over map positions. Viewport queries only test bits.

**Draft budgets** (goals, not claims; to measure on the reference Mac):

| Operation | Budget |
|---|---|
| Viewport query | ≤ 2 ms (well inside a frame) |
| Picking | ≤ 1 ms |
| Map build at 1M, background, PCA | ≤ 2 min |
| Map build at 1M, background, landmark layout | ≤ 15 min |
| Resident memory | ≤ 64 MiB |

## 5. Rules carried over

- **Four kinds stay apart** (ARCHITECTURE.md §3).
  - Proximity on the map means "musically similar" at most.
  - Duplicate groups are drawn from their own tables, with their own labels.
  - The map never creates, merges or dismisses a duplicate group.
- **Model versions.** A map belongs to one model and preprocessing; changing the model invalidates the map (state `stale`) and never mixes coordinates.
- **Nothing is conveyed by colour alone** (doc 05); keyboard access to picking and lasso.
- **Local only.** No telemetry, no network.

## 6. Measurement plan (before any claim)

- **Neighbourhood preservation.** Trustworthiness and continuity at k = 10, and recall@10 of 2-D neighbours against embedding neighbours, for PCA and the landmark layout:
  - on generated vectors first (sandbox; the space of [RESULTS.md](RESULTS.md) §2);
  - then on real embeddings (owner, reference Mac).
- **Cost.** Build time, viewport and pick latency, resident memory at 100k and 1M.
- **Stability.** How far existing points move when 10 % new items arrive: zero by design for both methods, to be verified.
- **Owner judgement.** Do neighbourhoods on the map match the owner's sense of "similar"? Shown with owner-judged pairs.

# Stream E architecture: similarity, near duplicates and large-scale indexing

**Status.** Proposal for ChatGPT's architecture review and the owner's decisions (§13).
- **Increments.**
  - **First,** 1 December 2026.
  - **Second,** 2 December 2026: the C++ module, Independent Review 01's four kinds, the trade-off study, the reference-Mac plan and the map architecture.
  - **Third,** 2 December 2026: C2 `embedding/1.1` adopted; embeddings per distinct audio (the lead's decision); a sorted id index; IVF-PQ index files; the decoder-change carry-over proposal.
  - **Fourth,** 2 December 2026: IVF-Flat in C++; migration 11 after D's review (E-106); the Windows file rule.
  - **Fifth,** 2 December 2026: one shared id and delta-list component for both indexes; the read-only embedding exporter for the reference-Mac benchmark.
  - **Sixth,** 2 December 2026: the pitch-variant prototype (B-13), reported as its own kind.
  - **Seventh,** 2 December 2026: a pitch-invariant candidate source (A-11), and a proposal for showing other notes of the same instrument (L6, §4.8).
  - **Eighth,** 2 December 2026: the pitch-invariant vector in C++, from C1 PCM, through the existing index path.
  - **Ninth,** 2 December 2026: the pitch-variant check in C++, from C1 PCM, with r8brain restoration; "related" recall.
  - **Tenth,** 2 December 2026 (Review 02):
    - the two pitch relationships in C++;
    - HNSW (own) and the four-index comparison;
    - the reference-Mac package, part A;
    - the conservative decision carry-over.
- **Integrated (15 December 2026, D-51, branch `integration-work/E-app`).** The app links `sv_similarity_service` (new; `modules/sv_similarity_service/`), which indexes on its own thread and serves the inspector's Similar tab: duplicates (D-43's wording), near duplicates verified with the fingerprint, Find Similar Sounds over two DSP vectors stored in `feature_vectors`, and your pair decisions. Real embeddings still wait for Stream D's model (D-13): `embeddings` stays empty. Details: [docs/streams/E-similarity.md](../../streams/E-similarity.md), session of 15 December; measurements: [RESULTS.md](RESULTS.md) §6. `sv_similarity` itself stays free of database access and file writes (its source scan in `test_kinds.cpp`).
- **Figures.** Every figure is one of three kinds:
  - **measured** on the sandbox: the shared 2-core x86-64 VM, one core, not the reference Mac. Source: [RESULTS.md](RESULTS.md);
  - **computed** from array sizes or arithmetic, and labelled so;
  - **extrapolated**, and labelled so.

**Authorities.** This document sits under:
- [SHARED-ARCHITECTURE.md](../../architecture/SHARED-ARCHITECTURE.md) and the Phase 0 documents;
- doc 05 (layers, processes);
- doc 07 (models);
- doc 08 and `schema/sonic_vault.sql` (the `embeddings`, `feature_vectors`, `ann_indexes`, `duplicate_groups` and `duplicate_members` tables);
- [ADR-0002](../../adr/ADR-0002-database.md): embeddings are float16 BLOBs and the source of truth; the ANN index is a rebuildable cache;
- [ADR-0006](../../adr/ADR-0006-analysis-worker-process.md): decoding and inference run in the worker process.

Where this document and those disagree, those win.

## 1. Requirements in scope

| Source | Requirement |
|---|---|
| R-10, spec §10 | "Find Similar Sounds": nearest neighbours over audio embeddings plus mode-specific feature vectors, with filters and an adjustable threshold; external reference audio later |
| F-32, R-21 | Exact, audio-identical and near duplicates kept clearly separate. Near duplicates are labelled "similar" with their score (F-32's wording; see §3 and owner decision 7 in §13). No delete action is ever offered for sources |
| Independent Review 01 | Four distinct, documented definitions: exact file duplicates, audio-identical duplicates, near duplicates, musically similar samples, never blurred in code, schema or reports. Near duplicates are never deleted or merged automatically. The 1M results are provisional. A trade-off study and a reference-Mac plan; the map architecture continued |
| Doc 02, B-13 | Pitched or resampled variants: embedding candidates, a duration ratio consistent with a pitch ratio, verification after resampling by the implied ratio |
| Doc 12, Phase 5 exit | Similarity recall@10 measured on owner-judged sets; 1M-record benchmark (search, ANN query, memory) recorded |
| Roadmap, Phase 5 | ANN index at 1M; near duplicates separate from exact duplicates; streaming scan queue and 1M benchmark (SV-R10, KI-14) |
| CLAUDE.md | Sources read-only; user data wins; local only; licences first; no invented claims |

## 2. Overview

```mermaid
flowchart LR
  subgraph W["Analysis worker (ADR-0006)"]
    DEC["Decode (C1 PCM)"] --> FP["Fingerprint<br/>fingerprint/x"]
    DEC --> SV["Summary vector<br/>66-d, always available"]
    DEC --> EMB["Embedding (Stream D, C2)"]
  end
  FP --> FPC[("Fingerprint cache<br/>keyed by audio_hash + method")]
  SV --> VF[("Vector files (float16, mmap)<br/>per model and mode")]
  EMB --> DB[("embeddings table<br/>float16 BLOBs, source of truth")]
  DB --> VF
  VF --> IDX["ANN index (cache)<br/>ann_indexes row + file"]
  IDX --> FS["Find Similar<br/>candidates, exact re-rank, filters"]
  VF --> CAND["Near-duplicate candidates<br/>kNN by embedding or summary vector"]
  CAND --> VER["Verification<br/>fingerprint score, relations"]
  FPC --> VER
  VER --> DG[("duplicate_groups kind = near<br/>+ user pair decisions")]
  HASH["content_hash, audio_hash (Phase 1)"] --> DX[("duplicate_groups<br/>kind = exact / audio")]
```

**Module.** All of this lives in `sv_similarity`: a domain library with no GUI, owned by Stream E.

**At integration it depends on:**
- `sv_core`;
- `sv_db`, for reading embeddings and writing groups through the single DB writer;
- `sv_audio_io` (C1), for recomputing fingerprints;
- the C2 interface (`sv_contracts`), for embeddings.

**Today (second increment) it links `sv_core` only.** C2 comes from the adapter `C2.h`, which mirrors the contract's shape. Its headers:

| Header | What it holds |
|---|---|
| `Kinds.h` | the four kinds, §3 |
| `VectorStore.h` | exact float16 conversion; dot kernels with a fixed summation order, vectorised by the compiler; checksummed store files; a file row source |
| `VectorIndex.h` | brute force; IVF-PQ with exact re-ranking, a delta list and tombstones |
| `IvfFlat.h` | IVF-Flat: list-ordered float16 vectors, exact scores |
| `RowIds.h` | shared by both indexes: row ids, tombstones, the sorted live-id index and the exact delta list |
| `PitchInvariant.h` | `pitch-invariant-summary/0.1-proto` from C1 PCM (`pitchInvariantSummary`), using the module's own FFT (`src/Fft.h`, internal) |
| `Hnsw.h` | HNSW, own implementation (`ann-index/hnsw-f16-0.1-proto`), for the index trade-off study; files `SVHN` v1 |
| `PitchVariant.h` | `pitch-variant/0.1-proto` from C1 PCM (`preparePitchVariantItem`, `verifyPitchVariant`, `pitchVariantSuggestion`: kind `pitch_variant`, no automatic action); restoration by r8brain (default) or the SciPy-equivalent polyphase resampler (parity) |
| `Fingerprint.h` | `fingerprint/0.1-proto`, with a streaming builder |
| `NearDuplicates.h` | star grouping |
| `MockEmbedding.h` | the mock C2 provider |
| `SpectralSummary.h` | `fp-summary/0.1-proto` from mono PCM (`spectralSummaryMono`): the C++ port of `fingerprint.summary_vector`, with a Python parity fixture (15 December) |
| `SimilarityFeatures.h` | one read of a C1 source gives the fingerprint, the spectral summary and the pitch-invariant summary, each exactly as its own function; the fingerprint cache format SVFP 1 (15 December) |

**`sv_similarity_service`** (15 December, `modules/sv_similarity_service/`, links `sv_db`, `sv_audio_io` and `sv_library`): `LibrarySimilarity` (the indexing thread, the exact indexes, near-duplicate verification and grouping, `findSimilar`, `duplicatesOf`, `decide`, `withdraw`). Its own source scan (`test_service_invariants.cpp`) checks that it deletes nothing but the derived near groups and only ends decisions.

Parity with the Python prototypes is tested ([RESULTS.md](RESULTS.md) §3.1).

**Separation from the audio engine.** `sv_engine`, `sv_dsp` and `sv_render` never include it (shared rule 1).

## 3. Four kinds, never blurred (F-32, R-21, R-10; Independent Review 01)

Exactly four relations between two samples are recognised. Each has one definition, its own evidence and its own storage, and none is inferred from another's evidence. In code, `sv::similarity::SameSoundKind` and `classifyPair()` (`Kinds.h`) give a pair **at most one** kind: the most specific one its evidence supports, in the order of the table. A pair of identical files is therefore never also listed as audio-identical, near-duplicate or similar.

| # | Kind | Definition | Evidence | Stored in | Owner, status | Proposed label |
|---|---|---|---|---|---|---|
| 1 | **Exact file duplicate** | the same bytes | equal `sample_files.content_hash` (xxh3-128 of the file) | `duplicate_groups.kind = 'exact'` | Phase 1 (Library Health, `duplicatesOnly` search); exists | "Identical file" |
| 2 | **Audio-identical duplicate** | different bytes (container, tags), the same decoded audio | equal `sample_files.audio_hash` (canonical PCM `sv-pcm-f32le/1`, including the sample rate and channel count; C1's `pcmHash`) | `duplicate_groups.kind = 'audio'` | Phase 2 grouping (F-32); the hash exists | "Same audio" |
| 3 | **Near duplicate** | different decoded audio, the same source after a transformation: gain, trim, sample-rate conversion, lossy re-encoding, moderate noise, mild EQ (B-13 pitch variants are reported as their own kind for now, §4.7) | a **verified fingerprint score** at or above the near-duplicate threshold (§4). Embeddings only propose candidates; they never make a pair a near duplicate | `duplicate_groups.kind = 'near'`, with method version, threshold and representative (schema proposal, migration 11) | Stream E; prototype and C++ | "Near duplicate", with a score and the likely relation |
| 4 | **Musically similar** | **not a duplicate**: sounds alike (the same kind of kick, a similar pad) | the cosine of **comparable** C2 embeddings (same model and preprocessing) at or above a threshold, or nearest-neighbour rank | **never** in `duplicate_groups` (its `kind` CHECK rejects any other value); computed per query by "Find Similar Sounds", and later shown on the map | Stream E; waits for D's model | "Similar sound" |

**Rules for keeping them apart:**
1. **One kind per pair, most specific first.** Near groups are computed after hash groups, with each exact or audio group collapsed to one sample first. Similarity results flag a result that is also a duplicate, with that duplicate's own label.
2. **Different rates are near, not audio.** `audio_hash` includes the sample rate and channel count, so the same material at 44.1 and 48 kHz is a near duplicate (relation `resample`), never audio-identical.
3. **No chaining, no cross-kind merging.** Near groups are star groups (§4.6). They are never merged into exact or audio groups, and never chained.
4. **Labels never shared.** F-32's text labels near duplicates "similar", which would collide with kind 4. The proposal is "Near duplicate" for kind 3 and "Similar sound" for kind 4. This is an **owner decision** (§13, decision 7), because F-32 is an approved requirement and is not changed silently.
5. **Pitch variants are not one of the four kinds yet.** A repitched copy (B-13, §4.7) is reported as its own kind, "pitch variant", until decision 7 says whether kind 3 includes it. It is a pair suggestion only, never grouped automatically.

**Invariant: nothing is deleted or merged automatically.** No kind leads to an automatic deletion, move or merge of a sample, a file or a group.
- **Results are suggestions.** Every result is a suggestion for you to review, and no duplicate kind offers a delete action on sources (F-32 acceptance).
- **Physical file operations** belong to `sv_files`, and happen only for a command you confirm.
- **Groups** are derived data. Recomputing them never touches samples, and your pair decisions win (§4.6).
- **Tests:**
  - `test_kinds.cpp`: grouping leaves its inputs unchanged; no group holds two samples with the same audio; a scan of `sv_similarity`'s sources finds no deletion, renaming or database write, since it links `sv_core` only.
  - `test_schema_proposal.py`: groups and decisions never delete or change sample rows; "similar" is not a duplicate kind.

## 4. Audio fingerprints and near duplicates

### 4.1 What the fingerprint must survive

| Must match | Need not match (other mechanisms) |
|---|---|
| gain, normalisation | varispeed or pitch shift (B-13) |
| trims and fades at either end | time-stretch |
| sample-rate conversion | reversal |
| lossy re-encoding (MP3, AAC at ≥ 96 kb/s) | heavy processing (distortion, reverb) |
| moderate added noise | |
| mild EQ | |
| one-shots of 50 ms and up | |

### 4.2 Proposed method `fingerprint/0.1-proto` (spectral fine-structure signs)

This is an own implementation (`prototypes/similarity/fingerprint.py`), with no third-party code. The steps:
1. **Analysis signal.** Mono mix-down, then polyphase resampling to 11,025 Hz.
2. **Spectrum.** Hann window of 512 samples (46 ms), hop 64 (5.8 ms), centred frames (so a 50 ms hat still has frames), linear bins from 43 Hz to 5 kHz (231 bins).
3. **Level.** dB relative to the file's loudest cell (so gain cancels), clamped at −50 dB.
4. **Fine structure.** The level minus its ±3-bin moving average across frequency: the harmonic pattern and the "speckle" of noise.
5. **Bits.** One sign bit per cell, plus a mask bit marking cells within 35 dB of the loudest cell.
6. **Score.** The bit agreement over the cells unmasked in both items, maximised over every time offset (to cover trims) by FFT cross-correlation.
7. **Coverage rule.** An offset counts only if the jointly unmasked cells cover at least 50 % of the smaller item and 25 % of the larger one. This stops a pure tone from being "contained" in a pad that has the same partial. Unrelated material scores about 0.5.

**Why not the classic band-difference scheme.** The Haitsma–Kalker method (also implemented, as `fingerprint-philips/0.1-proto`) takes signs of band-energy differences across time and frequency. It is gain- and EQ-invariant. But on stationary synthetic sounds the time differences are tiny, so noise or lossy coding in empty bands randomises the bits. Measured on TEST at a 1 % FPR operating point:
- noise recall: 0.493 for the band-difference scheme, against 0.965 for fine structure;
- overall recall: 0.818 against 0.958.

**Why not Chromaprint.** It is built for identifying music from chroma features over seconds, not for one-shots. Its licence also differs from the brief's assumption: own code MIT, bundled resampler LGPL-2.1+ ([LICENCES.md](LICENCES.md) §2).

### 4.3 Measured on generated audio (sandbox; [RESULTS.md](RESULTS.md) §1)

Thresholds were chosen on a DEV split (seed 201). The figures below are on a separate TEST split (seed 202): 144 originals, 1,152 main positives and 20,332 negatives, including hard same-family negatives and noise twins.

| Operating point (from DEV) | TEST recall | TEST FPR | Notes |
|---|---|---|---|
| FPR ≤ 1 % (score ≥ 0.875) | **0.958** | 1.10 % | Recall by relation: gain 1.00, trim 0.94, conversion 1.00, MP3 0.93, AAC 0.92, noise 0.97, EQ 1.00, combination 0.92 |
| FPR ≤ 0.1 % (score ≥ 0.973) | 0.813 | 0.197 % | Trims, AAC and combinations drop first |

**Cost** (NumPy, one core): extraction 1.8 ms per second of audio; comparison 2.6 ms per pair over all offsets.

### 4.4 Known limitations (open findings)

- **L1: the same note on similar tonal sounds.** Two sine tones, two FM tones or two plucks on the same MIDI note score 0.99–1.0. So do two low sine tones less than one analysis bin (21.5 Hz) apart (73 and 82 Hz in the TEST set). These dominate the false positives at the strict operating point. "Near duplicate" here therefore means *the same or practically indistinguishable spectral content*, not proven common origin. Mitigations, not yet evaluated:
  - a gate on the measured pitch, duration and decay;
  - a waveform cross-correlation check at the matched offset when both files are decoded;
  - agreement with the C2 embedding distance.
- **L2: short hats under AAC, trims and combinations** score 0.71–0.79: misses at the strict point. The 5 kHz analysis limit discards most of a hat's energy, so a 22,050 Hz analysis rate for short, bright sounds is a candidate change.
- **L3: varispeed is not matched** (stress recall 0.15). This is by design: it belongs to B-13, now prototyped as its own kind (§4.7).
- **L4: precision in a real library is unknown.** Verification runs on nearest-neighbour candidates, which are enriched in exactly the hard negatives of L1. So the FPR per candidate pair will be higher than the FPR per random pair measured here. Operating points for the product need an owner-judged set.
- **L5: tuned on synthetic material.** Real recordings (room noise, analogue chains) were not tested.
- **L6: pitch variants of the same patch.** Notes of the same synthetic patch, or of a multisampled instrument, match as pitch variants of each other after the shift. On generated audio this gives the pitch-variant check no operating point below about 1 % FPR (§4.7; [RESULTS.md](RESULTS.md) §4). The durations separate a sampler repitch from another note; a proposal for showing other notes without grouping is in §4.8.

### 4.5 Storage and where fingerprints live

**Measured size.** Fine structure: 9,977 bytes per fingerprinted second, packed. Storing only the signs of unmasked cells would bring it to 5,775 bytes (computed from the measured mask density; that format is not implemented). The band-difference baseline: 706 bytes per second. Only the first 10 s of a file are fingerprinted.

**Estimating the owner's total.** The total depends on the owner's catalogue, which I have not seen. It can be computed **without touching audio** from the Phase 1 database:

```sql
SELECT sum(min(duration_ms, 10000)) / 1000.0 AS fingerprinted_seconds
FROM sample_files WHERE status NOT IN ('missing', 'trashed') AND duration_ms IS NOT NULL;
-- bytes ≈ fingerprinted_seconds × 9977 (packed), × 5775 (sparse), × 706 (band-difference)
```

**Illustration only.** If the mean fingerprinted duration were 1.5 s, an **assumed** figure, a million samples would need about 15 GB packed or 8.7 GB sparse. That is too much to keep for every file.

**Proposal:**
- **When.** Compute fingerprints in the scan's decode stage, so there is no extra decode. This needs a hook in the Phase 1 scanner; see §12.
- **Where.** Keep them in a sidecar cache database (the same pattern as the existing peaks cache), keyed by `(audio_hash, method_version)`.
  - Exact audio duplicates share one entry.
  - A new method version invalidates by key.
- **Budget.** Bound the cache by a byte budget, set by the owner, with least-recently-used eviction.
- **Recompute on demand.** When a fingerprint needed for verification was evicted, recompute it from PCM through C1, in the worker.
- **Always kept.** The 66-d summary vector used for candidate generation is kept for every file: 132 bytes as float16, so 132 MB at 1M (computed).

### 4.6 Pipeline at a million items

1. **Candidates.** For each new or changed sample, take its nearest neighbours: k = 20 by the C2 embedding when a model is installed, and always by the summary vector.
   - Measured candidate recall of the summary vector in a 1,908-item pool: 0.960 at k = 20 and 0.979 at k = 50.
   - Recall at 1M (many more distractors) is not measured and is expected to be lower.
   - Pairs already in an exact or audio group are dropped.
2. **Verification.** Fingerprint score ≥ the operating threshold (method `near-duplicate/x`). The likely relation is derived from metadata and the match:
   - `resample` when the sample rates differ;
   - `encoding` when one is lossy;
   - `trim` when the offset is non-zero or the durations differ;
   - `gain` when the levels differ;
   - otherwise `processed`.
   These are the schema's `duplicate_members.relation` values.
3. **Grouping without chaining** (star groups):
   - **Representative.** Each group has one: lossless before lossy, then higher resolution, then the earliest `first_seen_at`.
   - **Joining.** A sample joins a group only through a verified pair with that representative. Pairs are never chained: A~B and B~C do not put A with C.
   - **Membership.** A sample is in at most one near group per method version. `duplicate_members.score` is the score against the representative.
4. **User decisions win** (CLAUDE.md rule 4).
   - **Storage.** "Not a duplicate" and "Confirmed" are stored per pair of `audio_hash` values, in the proposed table below.
   - **Persistence.** A recomputation under any method version honours them.
   - **When they lapse.** A decision stops applying only when either file's audio changes, the same idea as D-27's source fingerprint.
   - **Groups.** The existing group-level `reviewed` and `dismissed` flags stay. But groups are derived data, so the per-pair decisions are what survives a rebuild.
   - **Proposal:** `schema/proposed/E-near-duplicates.sql`.
5. **Incremental work.**
   - **New files.** A new file is checked against the existing summary-vector or embedding index: one kNN query plus about 20 verifications.
   - **Missing or offline files** keep their rows and group memberships, as Phase 1 never deletes sample rows, and are shown as offline.
   - **New method version.** A full recomputation runs as a low-priority background job.

### 4.7 Pitch variants (B-13): Python prototype `pitch-variant/0.1-proto`

**Kind.** A pitch variant is the same recording at another pitch, either repitched like a sampler (pitch and duration change together) or pitch-shifted with its duration kept. Until the owner decides whether these pairs belong to "near duplicate" (§13, decision 7), they are **their own kind, "pitch variant"**:
- they are pair suggestions with a score, the estimated shift and the likely mode;
- they are never grouped automatically and never stored in `duplicate_groups`;
- the schema's existing `duplicate_members.relation = 'pitch'` value stays unused by automatic grouping until that decision.

**Method** (`prototypes/similarity/pitch_variants.py`; own code, NumPy and SciPy only):
1. **Shift candidates.**
   - The whole-file log spectra (1/96 octave, 40 Hz to 10 kHz) are cross-correlated over ±12.5 semitones. The three highest peaks, refined by a parabola, become candidates.
   - The duration ratio is a further candidate (the varispeed case).
   - Shifts under 0.5 semitone are not pitch variants; they are left to the near-duplicate fingerprint.
2. **Timbre gate.** A candidate is kept only if the two log spectra still correlate by at least 0.9 at that shift. Repitching moves the whole spectrum, so a copy keeps its spectral envelope. Without this gate, any two harmonic sounds a few semitones apart line up their harmonics after the shift and match.
3. **Restoration.** The candidate file is read as if its sample rate were r times lower, then resampled to the fingerprint's rate. In the product this is C1 PCM resampled by r8brain in the worker; the prototype uses SciPy's polyphase resampler.
4. **Verification** with the unchanged `fingerprint/0.1-proto`, under two hypotheses:
   - as it is (varispeed);
   - with its frames rescaled in time by 1/r (duration kept).
5. **The shift must beat no shift.** The score counts only if it is higher than the pair's unshifted fingerprint score. Otherwise the pair is a copy, not a repitch, and belongs to the near-duplicate fingerprint. Without this rule, a pitch-swept kick matches its own copy at a small "shift".
6. **Likely mode, from the durations:** varispeed, duration kept, or unknown (for example a trimmed copy).

**Measured on generated audio** ([RESULTS.md](RESULTS.md) §4; DEV seed 301 chooses the threshold, TEST seed 302 is reported; sandbox, one run). At the DEV 1 % point:
- **TEST recall 0.817 at FPR 1.16 %.** Varispeed 0.92 to 0.98; duration kept 0.90 (±1), 0.73 (±2) and 0.38 (±12). The phase-vocoder octave shift is the weak case.
- **Shift estimate:** median error 0.03 cents.
- **No 0.1 % point.** Same-patch tonal sounds at different notes score 1.0, the L1 limitation in another form. In a real library this means multisampled instruments: notes of the same patch would be suggested as pitch variants of each other.

**C++ port** (ninth increment): `PitchVariant.h` in `sv_similarity`. It prepares each item from C1 PCM (the first 11 s) and verifies pairs.
- **Restoration.** The restoration by the implied ratio uses **r8brain-free-src** (`CDSPResampler24`, MIT). It is already in the tree for `sv_engine` and is now a private dependency of `sv_similarity`; the register's "where" column needs `sv_similarity` added. A `polyphase` restorer, equivalent to SciPy, gives exact parity with Python.
- **Results on split 501** ([RESULTS.md](RESULTS.md) §4.3):
  - with `polyphase`, the verdicts equal Python's but one exact tie, and the scores are equal to 4e-16;
  - with `r8brain`, recall is 0.808 against Python's 0.812, with FPR, other-note acceptances and modes unchanged.
- **Cost.** 2.3 ms per verified pair.
- **Found by the port: exact ties.** "The shift must beat no shift" is decided by rounding when both scores are 1.0 (pure tones). The next version should require a margin.

**Open for the product:**
- **Candidate generation (A-11), prototyped in the seventh increment.** The 66-d summary vector finds ±1 semitone variants (recall@10 about 0.8), ±2 about half the time, and ±12 almost never.
  - **The new source.** `pitch-invariant-summary/0.1-proto` (`pitch_invariant.py`) has 160 values:
    - the magnitudes of the Fourier coefficients of the whole-file log spectrum, which a transposition only translates;
    - a level envelope on a normalised time axis, so a varispeed duration change cancels.
  - **Result.** On fresh generated splits ([RESULTS.md](RESULTS.md) §4.1), strict recall@10 rises from 0.41 to 0.46 up to 0.83 to 0.85 overall. At ±12 it rises from 0.02 to 0.05 up to 0.83 (varispeed) and 0.41 to 0.51 (duration kept). The top 10 holds 1.7 false candidates instead of 6.
  - **Storage.** If adopted, it is stored as `feature_vectors` mode `pitch_invariant` (migration 11 section 5, per distinct audio), 160 float16 values, and searched like the embeddings.
  - **C++ port** (eighth increment): `pitchInvariantSummary()` in `sv_similarity` reads the first 11 s of a C1 source in blocks, so it can run in the analysis worker.
    - Its vectors are bit-identical to Python's on all 1,648 items of split 501.
    - Through `BruteForceIndex` (float16 rows), recall@10 is 0.8455, equal to a Python float16 replica and 0.0017 below the published float32 figure ([RESULTS.md](RESULTS.md) §4.2).
    - It costs about 4 ms per second of audio read, measured on the sandbox.
  - **Still open.**
    - A real embedding may also serve. It is not expected to be pitch-invariant, so this vector is the proposal for B-13 candidates.
    - Pools larger than 1,648 items are not measured.
- **Kinds.** The near-duplicate fingerprint alone accepts 16 % of pitch variants as near duplicates. That falls to 2.5 % if the pitch check runs on near-duplicate candidates and a pair the shift explains better goes to the pitch-variant kind. This is proposed, not yet in `classifyPair()`.
- **Cost.** 32 to 38 ms per verified pair in NumPy. Only about 3.5 % of unrelated pairs get past the timbre gate.
- **Not yet done:** fine-tune shifts under 50 cents, and real material. The C++ port was done in the ninth increment.

### 4.8 Other notes of the same instrument (L6): a proposal for showing them without grouping

**The problem.** Notes of one multisampled instrument, or of one synthetic patch, look like pitch variants of each other. Measured on generated patches (RESULTS.md §4.1):
- the pitch-variant check accepted 87 of 112 and 79 of 112 separately rendered other notes;
- the new candidate source brings them in: it finds a note's sibling at recall@10 about 0.7.

For a noise-free patch, another note is practically a pitch shift that keeps the duration, so the audio cannot tell them apart. In real instruments the body resonances and formants stay put while the note moves, which may separate them; that is not measured.

**Evidence that does separate them: the durations.**
- **A sampler-style repitch** changes the duration with the pitch: the "varispeed" mode, where the duration ratio implies the shift within 0.3 semitone.
- **Another note** keeps its own duration. All 166 accepted other notes had the likely mode "duration kept", and none "varispeed".
- **The overlap.** A true pitch shift that keeps the duration is the one case that overlaps with another note.

**Proposal.** One verified result, two presentations, never a group:
1. **"Repitched copy"** (the pitch-variant kind):
   - **When:** the pair passes the pitch-variant check and the mode is "varispeed", so the durations scale with the shift. That is evidence of one recording played at another speed.
   - **Shown:** a pair suggestion with a score, the shift and the mode, beside the duplicates in the inspector.
   - **Never grouped**, pending decision 7.
2. **"Same sound, other note"** (a hint, not a duplicate kind):
   - **When:** the pair passes the check but the durations do not scale: the mode is "duration kept" or "unknown". It may be a duration-kept pitch shift of the same recording, or another note of the same instrument. The label claims only what the evidence shows.
   - **Shown:** a collapsed row in the selected sample's inspector, "Other notes of this sound (n)", kept apart from both duplicates and "Similar sounds". Each entry gives the interval (for example "+2 st"), the detected note when Stream D's pitch analysis is confident, and a preview button, ordered by interval.
   - **Not in search results:** there is no badge in result lists, so that a multisampled folder does not light up.
3. **Never a group, never chained.** Both are computed for the selected sample only, as a star from it: its own candidates, verified against it. They are never stored in `duplicate_groups` and never chained into note ranges.
4. **Your decisions persist.** "Not the same sound" on either kind of pair is kept, like near-duplicate pair decisions (migration 11 section 2), with its own kind value if adopted. Recomputation honours it.
5. **Making a set is your action.** To treat an instrument's notes as a set, a command such as "Make a folder from these notes" creates an ordinary virtual folder (Stream B). It is never created automatically.
6. **What it costs.** The same candidates and the same check serve both presentations; only the durations decide which one applies. No extra index is needed.

**Not decided here.** Whether this hint is wanted at all, and its wording, are the owner's call (with decision 7). This is a proposal only: no code, schema or interface change has been made for it.

## 5. Embedding similarity

- **Vectors (C2 `embedding/1.1`).** L2-normalised, so cosine = inner product. They are float16 BLOBs and the source of truth (ADR-0002).
- **One vector per distinct audio** (the lead's decision, 2 December 2026).
  - **Storage.** Embeddings are stored per decoded audio (`audio_hash`, C1's `pcmHash`), model and preprocessing version, **not per sample**: `embeddings (id, audio_hash, model_id, preprocessing_version, segment, …)` in migration 11.
  - **Index.** The vector index holds one row per distinct audio, and an embedding's `id` is the index's item id.
  - **Expansion.** Results are expanded to every sample with that audio when shown (view `embedding_samples`), so audio-identical copies (kind 2) never fill "Find Similar" results.
  - **Consequence.** A tag edit changes nothing here, while a decoder change makes a new audio hash. Embeddings are then recomputed, and your pair decisions need the carry-over in [DECODER-CHANGE-CARRY-OVER.md](DECODER-CHANGE-CARRY-OVER.md).
- **Versioning.** Vectors are compared only when `ModelId` and the preprocessing in `inputHash` are equal. Each (model, mode, segment kind) has its own vector file and index. A new model gets a new index; the old one serves queries until the new one is ready, and results never mix models (tested with the mock, [MOCK-EMBEDDING-PROVIDER.md](MOCK-EMBEDDING-PROVIDER.md)).
- **Specialised modes.** Spectral, transient, tonal, rhythmic, envelope, timbre and pitch-invariant vectors live in `feature_vectors` (doc 08). Each `(mode, algo_version)` gets its own index. They are small-dimensional, so exact brute force is expected to suffice; to measure.
- **Exact final scores.** Every result's displayed score is the exact cosine from the float16 vectors, never an approximate index score. That makes thresholds mean the same thing whatever index is used.
- **Find Similar (one sample):**
  1. Read the sample's vector.
  2. Get candidates: ANN top-k′ (k′ = k × 4 by default, more with filters).
  3. Exact re-rank from the float16 vector file.
  4. Apply filters and the threshold.
  5. Return results with scores, each flagged if it is in a duplicate group.
- **Filters.**
  - When the SQL filter is selective (an estimated count below about 50k), scan exactly over the filtered ids from the memory-mapped vector file: 50k × 1 KiB, computed.
  - Otherwise use the ANN with over-fetch, widening the search (nprobe, ef) until k results pass.
  - The crossover is to be measured.
- **External reference audio** (§10, F-31, later). The same pipeline with a provider `embed()` call and no library record.

## 6. Vector indexes for 1M items (512-d, the CLAP candidates' size)

### 6.1 Draft budgets on the reference Mac (goals for the owner's approval, not claims)

| Budget | Draft |
|---|---|
| Resident memory of all similarity structures per model at 1M | ≤ 256 MiB. Memory-mapped vector files may additionally occupy reclaimable page cache |
| Find Similar, ANN plus exact re-rank, one query, 1M | p95 ≤ 50 ms |
| End to end, including SQL filters and result rows | p95 ≤ 150 ms, off the interface thread (SV-R26) |
| recall@10 of the ANN against exact search, on real embeddings | ≥ 0.95. The quality goal itself (recall@10 on owner-judged pairs) is set in Phase 5 |
| Full index build at 1M, background, low priority | ≤ 15 min |
| Incremental insert | ≤ 1 ms amortised per item |

### 6.2 Options, with evidence

**Memory** is computed from array sizes at 1M × 512 unless marked measured.

| Option | Memory at 1M | Sandbox evidence (one x86 core, synthetic vectors) | Fit |
|---|---|---|---|
| Brute force, float32 | 1,953 MiB | 100k: 15.5 ms p50, exact (measured). 1M: ≈ 155 ms, **extrapolated** linearly; not measured (over the sandbox budget) | Exact, no index; too much memory |
| Brute force, float16 (memory-mapped) | 977 MiB, mostly page cache | 1M: 1,141 ms p50 (measured), dominated by NumPy's float16→float32 conversion, so not representative of a SIMD kernel | Exact. **Must be measured in C++ with NEON float16 on the reference Mac** |
| Brute force, int8 scalar-quantised | 488 MiB | not measured | Approximate scores, then exact re-rank |
| IVF-Flat, float16 (nlist 1,024) | 982 MiB (measured arrays) | 1M: recall@10 0.956 at 33.8 ms p50 (nprobe 32); 0.991 at 67.5 ms (nprobe 64) | Accurate. The memory equals brute force |
| **IVF-PQ, 64 bytes per vector + exact re-rank of 500** from memory-mapped float16 | **67 MiB resident** (measured arrays) + re-rank reads (500 × 1 KiB per query, computed) | 1M: recall@10 0.821 at 4.2 ms p50 (nprobe 16); 0.887 at 25 ms (nprobe 64); planted near neighbours always found. PQ without re-rank: 0.26 | Meets the memory budget. Recall on this deliberately flat synthetic space is below 0.95, needing deeper re-rank or more lists; real embeddings may differ either way |
| HNSW (own implementation in the tenth increment; USearch, Apache-2.0, a candidate in the register) | float16 vectors 977 MiB + graph ≈ 130 MiB at M = 16 (computed: 2 × M = 32 neighbour ids of 4 B per item on level 0, plus about 4 MiB for the upper levels); int8 ≈ 620 MiB | 100k (own, M 16, efConstruction 200; loaded sandbox): recall@10 0.969 at 3.8 ms p50 (ef 128), 0.983 at 7.6 ms (ef 256); 119 MiB; build about 10 min; 6.3 ms per insert ([RESULTS.md](RESULTS.md) §3.8). 1M not measured | Over the resident budget unless int8 or memory-mapped; the build and per-insert costs miss the draft budgets in this implementation |

**Second increment.** The C++ port is measured at 100k and 1M ([RESULTS.md](RESULTS.md) §3), and the options are compared on every axis in [TRADEOFFS.md](TRADEOFFS.md): accuracy, latency, index size, memory, build, incremental updates.
- **C++ at 1M, provisional:** IVF-PQ64 with re-rank 500 from the vector file takes 1.74 ms p50 at recall@10 0.815, and 4.56 ms at 0.873, with 118 MiB resident.
- **C++ at 100k:** float16 brute force takes 29.0 ms p50.
- **The gap.** On this flat generated space no option meets every draft budget. Real embeddings, on the reference Mac, decide ([REFERENCE-MAC-BENCHMARK-PLAN.md](REFERENCE-MAC-BENCHMARK-PLAN.md)).
- **The 95 % target stays, and is not met.** The draft 95 % recall@10 target stays (Review 02). The provisional one-million-vector results do not meet it (IVF-PQ 0.815 to 0.882). The production index is not chosen from synthetic-vector results.
- **Tenth increment.** Exact, IVF-Flat, IVF-PQ and an own HNSW were compared at 100k with repeated runs, warm and cold loads, persistence, rebuilds and incremental updates ([RESULTS.md](RESULTS.md) §3.8, [TRADEOFFS.md](TRADEOFFS.md)).

### 6.3 Recommendation (a proposal for ADR-E2; decided after measurement)

1. **Vector files.** Per (model, mode), one contiguous float16 file plus an id map, in the cache directory. They are memory-mapped read-only and rebuilt from the `embeddings` table. Every exact score and re-rank reads them, and the brute-force path scans them.
2. **One interface, two back ends.** `sv::similarity::VectorIndex`:
   - **Exact brute force** for small libraries. A provisional breakpoint is about 200k items per model, to be set by the reference-Mac measurement.
   - **An approximate index** above that, always followed by exact re-ranking.
3. **Deciding the approximate back end.** The candidates are the own IVF-PQ (no dependency; this prototype) and USearch HNSW (Apache-2.0; already the Phase 0 proposal). The choice waits for **a reference-Mac benchmark on real embeddings** from Stream D. FAISS is not recommended (size, BLAS and OpenMP; licence to verify).
4. **The 1M benchmark for the Phase 5 exit.** Run on the reference Mac, with Stream D's model, at 100k and 1M:
   - search;
   - ANN query p50/p95;
   - recall@10 against exact;
   - resident memory;
   - build time;
   - incremental insert.

## 7. Incremental updates

- **Source of truth.** The `embeddings` table. Indexes and vector files are caches, each with an `ann_indexes` row:
  - `model_id` and `mode`;
  - `rel_path` in the cache;
  - `item_count`;
  - `params_json`, including the method version `ann-index/…` and the build parameters;
  - `state` (`building`, `ready`, `stale`);
  - `built_at`.
- **Adds.** New embeddings go to a delta list, searched exactly and merged with the index's results. A background job folds them in: IVF assigns each to its nearest list and appends its code; HNSW inserts.
- **Removals.** Missing or trashed samples, and changed audio, go on a tombstone set filtered at query time. A rebuild compacts them away. Offline samples stay searchable, flagged offline.
- **Rebuilds.** A rebuild is triggered by any of:
  - a model or method change (state `stale`);
  - item count doubling since the build;
  - IVF quantiser drift (mean residual norm up a set percentage on new items; the threshold is to be set);
  - the tombstone share above 20 % (provisional).
- **Replacing a file.** Vector and index files are immutable once written.
  - **The swap.** A rebuild writes a new file under a **new name** and syncs it. It then switches the `ann_indexes` row (`rel_path`) in a short transaction with no I/O inside (SV-R26), and only then deletes the old file.
  - **Old readers.** A reader that still holds the old file keeps reading it until it is closed. The deletion is not refused:
    - on POSIX the name goes and the open file lives on;
    - on Windows `VectorFile` opens with `FILE_SHARE_READ | FILE_SHARE_DELETE`, without share-write.
  - **No reuse.** A path is never reused for other contents while a reader may hold it.
  - **Tested** on every platform (`test_vector_store.cpp`; the rule is in `VectorStore.h`).
  - **Why.** CI run 46794824855 on Windows refused to delete files that readers held, before this rule.
- **Opening.** The file's header (magic, format version, model id, item count, id-map checksum) is verified. On any mismatch the index is marked `stale` and rebuilt. Searches fall back to brute force meanwhile.

## 8. Persistence summary

| Data | Where | Kind |
|---|---|---|
| Embeddings | `embeddings`, one row per distinct audio, model and preprocessing (migration 11 replaces schema 1's per-sample table, which no build has written). Ids are `AUTOINCREMENT`, never reused (E-106 c). The rows are written only for a model in state `verified`, which a trigger enforces in either migration order (E-106 d). The view `embedding_samples` gives each embedding's `inputHash` in C1 hash text (E-106 b) | Source of truth |
| Feature vectors | `feature_vectors`, migration 11 section 5 (E-106). Per distinct audio for spectral, transient, tonal, envelope, timbre and pitch_invariant, which are computed from the audio alone. Per sample for rhythmic, which depends on a loop's confirmed tempo. AUTOINCREMENT ids, a guard against dropping data, and the view `feature_vector_samples` | Source of truth |
| Vector files | Cache directory: raw float16 rows of the embeddings, one file per (model, preprocessing, mode) | Rebuildable |
| IVF-Flat index files | Cache directory, format `SVIF` version 1 (implemented): parameters, centroids, lists, ids, tombstones, the index's own rows, and the digest of the vector file. The vectors are read back from that file on load, after the digest check. The same refusals as IVF-PQ | Rebuildable |
| IVF-PQ index files | Cache directory, format `SVIP` version 1 (implemented): parameters, centroids, codebooks, lists, codes, ids, tombstones, the digest of the vector file it was built from, and a checksum. Loading refuses a damaged file, another version, or other vectors. One row in `ann_indexes` (with `preprocessing_version`, migration 11) | Rebuildable |
| Fingerprints | Sidecar cache database `similarity-cache.sqlite` beside the peaks cache, keyed by audio hash and the features version, format SVFP 1; also each item's outcome and the verified pairs at or above the threshold (15 December) | Rebuildable from PCM |
| Summary vectors (66-d float16) | `feature_vectors`, mode `spectral`, `fp-summary/0.1-proto` (15 December; the pitch-invariant vector as mode `pitch_invariant`) | Rebuildable from PCM |
| Near-duplicate groups | `duplicate_groups` (`kind = 'near'`), `duplicate_members` (existing). Proposed: `method_version`, `threshold` and `representative_id` columns | Derived, recomputable |
| User pair decisions | Proposed `near_duplicate_decisions` (history kept; withdraw, never delete) | **User data**, never overwritten |
| 2-D map coordinates (future) | Cache keyed by (model, projection method version) | Rebuildable |

The proposed SQL and its test are in `schema/proposed/E-near-duplicates.sql` and `prototypes/similarity/test_schema_proposal.py`. The lead allocates any migration number.

## 9. Threads and processes

- **Worker.** Fingerprints, summary vectors and embeddings are computed in the analysis worker (ADR-0006), from the PCM it already decodes. They are written by the main process's single DB writer, batched.
- **Builds** run on a background thread at low priority, and pause while the audio engine reports sustained load (doc 05).
- **Queries** run on a worker thread. The interface thread only posts the request and receives the result: no disk or DB waits there (SV-R26). The audio thread is never involved.
- **Memory-mapped files** are opened read-only. A rebuild never modifies a mapped file in place.

## 10. Future interactive similarity map

The architecture is continued in [SIMILARITY-MAP.md](SIMILARITY-MAP.md), with no GUI. In outline:
- **What it shows.** Kind 4 only: proximity means "musically similar". Duplicates (kinds 1 to 3) are overlays from their own tables.
- **Projection.**
  - PCA first: deterministic, no dependency, and new items are placed without moving existing points.
  - A landmark layout later (UMAP- or t-SNE-like on about 20,000 landmarks; other items by their nearest landmarks).
- **Storage.** A rebuildable cache keyed by model, preprocessing and projection version, with level-of-detail tiles.
- **Engine interface:** viewport, pick, lasso (to a C3 collection) and locate.
- **Rules.** Nothing on the map changes a file, a sample or a group. Mockups come before GUI work.
- **Not built or measured yet.**

## 11. Method versions (proposed rows for the method-version register)

| Method | Version | Produces |
|---|---|---|
| Fingerprint, fine structure | `fingerprint/0.1-proto` | Fingerprint cache entries |
| Fingerprint, band difference | `fingerprint-philips/0.1-proto` | Baseline only; never stored in the product |
| Summary vector | `fp-summary/0.1-proto` | 66-d candidate vectors |
| Near-duplicate decision rule | `near-duplicate/0.1-proto` | Near groups, scores, relations (threshold in `duplicate_groups.threshold`) |
| Pitch-variant verification | `pitch-variant/0.1-proto` | Pair suggestions with a score, shift and likely mode; never groups; Python and C++ (`PitchVariant.h`, r8brain or polyphase restoration) |
| Pitch-invariant summary | `pitch-invariant-summary/0.1-proto` | 160-d candidate vectors for pitch variants (`feature_vectors` mode `pitch_invariant`, if adopted); Python and C++ (`PitchInvariant.h`), bit-identical on the tested items |
| ANN index | `ann-index/ivfpq-0.1-proto` (or `ann-index/usearch-…`) | Index files (cache) |
| Exact index | `ann-index/bruteforce-f16-0.1-proto` | Nothing stored beyond the vector file |
| Map projection (future) | `map-projection/pca-0.1`, later `map-projection/landmark-…` | Map coordinates (cache) |

`0.1-proto` versions were not meant to reach a beta, the first integrated version being `1.0` of each. D-51 asks for the functionality in Beta Test 1, before any validation on real material is possible: the app shows them labelled experimental, and owner question E-Q1 (`docs/parallel/owner-questions/E.md`) asks whether that is acceptable. A `1.0` version needs owner-judged material (E-Q5) and rule 13's untouched data.

## 12. Integration needs (for the lead and other streams)

1. **Scanner hook (Stream A or the lead).**
   - A `FingerprintBuilder` (`add(block)`, `finish()`) called from the scanner's decode loop, next to `analyser.add`, plus the fingerprint cache database.
   - This avoids decoding a million files a second time.
   - The alternative, a separate pass through C1, costs a full re-decode: not measured.
   - The C++ `FingerprintBuilder` exists (`Fingerprint.h`: `add (interleaved, frames)`, `finish()`); the hook itself is Phase 1 code and is not changed by Stream E.
2. **Stream D (C2).**
   - The embedding header and a real model.
   - The mock in [MOCK-EMBEDDING-PROVIDER.md](MOCK-EMBEDDING-PROVIDER.md) implements D's interface once it exists.
3. **C2 `embedding/1.1`: adopted** (third increment, after `develop` gained `sv_contracts`).
   - **Aliases.** `C2.h` is aliases of `sv_contracts` and `sv::Result`. `inputHash` is `<pcmHash>/<preprocessing>`, split at the first `/`.
   - **The mock.** It is keyed by the PCM hash and accepts C1 hash text. Its golden values are unchanged (tested).
   - **Embeddings per distinct audio:** see §5 and migration 11.
   - **A decoder change no longer silently orphans your decisions,** if the carry-over is adopted. A design proposal is in [DECODER-CHANGE-CARRY-OVER.md](DECODER-CHANGE-CARRY-OVER.md): the scanner records audio-hash successions for unchanged bytes (Stream A), and E carries active decisions over, never deleting history, marking ambiguous cases for review. It asks the lead to add `carried_from` and two `end_reason` values to migration 11 before it ships.
4. **The lead.**
   - Migration 11 is allocated to `schema/proposed/E-near-duplicates.sql`; the lead moves it at integration. It now also holds the per-audio `embeddings` table (§5), the `embedding_samples` view and `ann_indexes.preprocessing_version`. Stream D, which writes embeddings, should review it.
   - The register rows in the stream report.
   - Later, `cmake/SvDependencies.cmake` if USearch is chosen.
5. **Stream B.** Smart folders read near groups (`kind = 'near'`) and similarity results; it needs no other interface from E in this increment.

## 13. Owner decisions requested

1. **Meaning of "near duplicate".** Accept it as "the same or practically indistinguishable audio content, after gain, trim, conversion, re-encoding, noise or mild EQ" (kind 3 of §3), shown with a score. Same-note tonal synth sounds may be suggested (L1); they are never acted on automatically.
2. **Fingerprint direction.** Accept the own fine-structure fingerprint for one-shots, rather than Chromaprint, and the corrected Chromaprint licence note.
3. **Budgets.** Approve or change the draft memory and latency budgets (§6.1).
4. **Fingerprint cache budget**, after running the SQL in §4.5 on your catalogue.
5. **Index technology.** Agree that the choice between own IVF-PQ and USearch is made after the reference-Mac benchmark on real embeddings ([REFERENCE-MAC-BENCHMARK-PLAN.md](REFERENCE-MAC-BENCHMARK-PLAN.md)). Part A (generated vectors, C++) can be run now; it reads and writes no library file.
6. **Owner-judged sets.** When to build them: similarity pairs and near-duplicate pairs for the Phase 5 exit (doc 12).
7. **Labels for the four kinds.** F-32's approved text labels near duplicates "similar", which collides with musically similar samples (kind 4). The proposal:
   - "Identical file" for kind 1;
   - "Same audio" for kind 2;
   - "Near duplicate" for kind 3;
   - "Similar sound" for kind 4.
   Changing F-32's wording needs your approval.
   - **Also: are pitch variants near duplicates?** B-13 lists pitched or resampled versions under near duplicates. The proposal keeps them a separate kind, "pitch variant", with its own label (for example "Repitched copy"), score and threshold. Its errors differ: same-patch notes of a multisampled instrument match (§4.7). Until you decide, they are reported separately and never grouped.
8. **Recall against memory.** If real embeddings cannot reach recall@10 ≥ 0.95 within 256 MiB resident at 1M ([TRADEOFFS.md](TRADEOFFS.md) §4), decide which budget moves.

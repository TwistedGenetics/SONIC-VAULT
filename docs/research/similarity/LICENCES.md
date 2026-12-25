# Stream E licence survey (similarity, fingerprints, vector indexes, projections)

**Rule.** Licences come first (CLAUDE.md rule 6). Nothing in this file is added to the product: dependencies are only *proposed*, with their licence, for the [dependency register](../../registers/dependency-register.md) and the [licence register](../../registers/licence-register.md). The lead merges register rows.

**How each licence was checked.** The sandbox has no internet. Each licence below is therefore marked in one of two ways:
- **Verified offline.** Read on 1 December 2026 from a licence file or package metadata installed on this machine. The file is named. This is the packaged version's licence, so it should be re-confirmed upstream before the dependency is added.
- **To verify.** Taken from memory, so not verified. It must be checked at the publisher's site before any decision depends on it.

## 1. Used by the prototypes (development time only; nothing is linked into the app)

| Component | Version | Licence | How checked | Use |
|---|---|---|---|---|
| NumPy | 2.5.3 | `BSD-3-Clause AND 0BSD AND MIT AND Zlib AND CC0-1.0` | Verified offline: installed package metadata (`License-Expression`) | All prototypes |
| SciPy | 1.18.1 | BSD-3-Clause | Verified offline: `scipy-1.18.1.dist-info/LICENSE.txt` | Resampling, filters, FFT convolution |
| scikit-learn | 1.9.1 | BSD-3-Clause | Verified offline: installed metadata | Pinned as instructed; not imported by this increment's code |
| OpenBLAS (inside the NumPy/SciPy wheels, "scipy-openblas") | 0.3.34 | BSD-3-Clause | To verify (no separate metadata installed) | Matrix products |
| FFmpeg command-line tool | 6.1.1 (Ubuntu build, `--enable-gpl`, with libmp3lame) | GPL build of LGPL/GPL code | Version from `ffmpeg -version` | **Run as a tool** to make MP3 and AAC re-encoded test variants. Not linked, not shipped, no code copied. This matches the existing register row "FFmpeg (tool, not linked)" |
| LAME (libmp3lame0) | 3.100 | LGPL-2+ | Verified offline: `/usr/share/doc/libmp3lame0/copyright` | Through the FFmpeg tool only |

The prototypes contain no third-party source code. The published algorithms they implement (Haitsma–Kalker band-difference fingerprint, k-means, product quantisation, IVF, SplitMix64, FNV-1a, and for the pitch-variant prototype the phase vocoder and 4-point Hermite interpolation used to make test variants) are reimplemented from their descriptions. The pitch-variant prototype and the pitch-invariant vector (a Fourier magnitude of a log spectrum, a textbook construction) add no dependency. Patents are covered in §4.

**r8brain-free-src 7.7 in `sv_similarity`** (ninth increment). It is already pinned and registered: MIT, commit `5792291`, for `sv_engine`. The pitch-variant check's C++ port now includes its header-only `CDSPResampler24` as a private dependency, to resample by the implied ratio. Nothing is copied or modified. The dependency register's "where" column needs `sv_similarity` added (lead).

## 2. Fingerprinting libraries considered (none proposed for use now)

| Library | Licence | How checked | Assessment |
|---|---|---|---|
| **Chromaprint** (AcoustID) | **Own code: MIT ("Expat").** The bundled `src/avresample/*` (FFmpeg resampler) is LGPL-2.1+; KissFFT and googletest are BSD-3-Clause | Verified offline for **1.5.1**: `/usr/share/doc/libchromaprint1/copyright` (Debian package `libchromaprint1` 1.5.1-5) | (see below) |
| Essentia (its fingerprint wraps Chromaprint) | AGPLv3 library | Already ✔ in the register (Rejected) | Excluded |
| Panako | AGPL-3.0 | To verify | Would be excluded (AGPL) |
| Olaf | AGPL-3.0 | To verify | Would be excluded (AGPL) |
| audfprint (D. Ellis, Python) | MIT | To verify | Python only; a reference, not a dependency |
| dejavu (Python) | MIT | To verify | Python only; a reference, not a dependency |

**Assessment of Chromaprint.**

*Licence finding.* The stream brief and the Phase 0 notes say "Chromaprint is LGPL". The packaged 1.5.1 copyright file says otherwise: Chromaprint's own code is MIT. LGPL-2.1+ applies to the bundled FFmpeg resampler files. The licence of a built binary also depends on its FFT backend: FFmpeg (LGPL or GPL), FFTW (GPL), KissFFT (BSD) or vDSP on macOS. Upstream's current terms are to verify.

*Not needed for near duplicates.* Chromaprint is designed for identifying music recordings (chroma features over several seconds). It is not designed for short one-shots, which the prototype shows need fine spectral detail.

*Recommendation.* Do not adopt it for near duplicates. Keep it as a possible later option for long music files only, built with KissFFT or vDSP and without avresample, after the licence is verified upstream.

## 3. Vector-index libraries (for the production index; none added in this increment)

| Library | Licence | How checked | Notes |
|---|---|---|---|
| **USearch** | Apache-2.0 | ✔ in the dependency register (checked by the publisher's pages, November 2026); version to pin | Already the Phase 0 proposal (doc 06): HNSW, f16/i8 storage, memory-mapped files, header-only C++. Measure on the reference Mac before adoption |
| hnswlib | Apache-2.0 | To verify (doc 06 lists it, not ✔) | Header-only HNSW; float32 only |
| FAISS | MIT | To verify (doc 06 lists it, not ✔) | IVF, PQ and HNSW. Large: BLAS and OpenMP dependencies. Not recommended for a desktop app if the own IVF-PQ or USearch suffices |
| sqlite-vec | MIT or Apache-2.0 | ✔ in the dependency register | Inside SQLite; brute force or IVF, pre-1.0 |
| Annoy | Apache-2.0 | To verify | Random-projection trees; immutable after build (poor fit for incremental updates) |
| ScaNN | Apache-2.0 | To verify | Heavy build; Linux-first |
| Own IVF / IVF-PQ in C++ | Owned | — | About 500 lines on the evidence of the prototype. No dependency. Brute force needs nothing either |

### 3.1 HNSW candidates: dependency-register proposals (tenth increment; Review 02, item 3)

**Licences come first.** No candidate below is approved by being named. No candidate is fetched or used by any code. The sandbox has no network, and none of them is installed: `hnswlib`, `faiss` and `usearch` are absent from its Python and its system packages, so no licence below could be checked offline in this increment.

**Rows proposed for `docs/registers/dependency-register.md`** (the lead adds them; the format is that register's):

| Dependency | Purpose | Pin | Licence | Where | macOS 13 | Status |
|---|---|---|---|---|---|---|
| USearch | HNSW index (f16/i8 storage, memory-mapped files) | to choose: a tagged release, full commit hash | Apache-2.0 (dependency register, November 2026) | `sv_similarity`, if adopted | to verify | Candidate. Not fetched; needs the lead's approval and a reference-Mac measurement before any code uses it |
| hnswlib | HNSW index (header-only, float32) | to choose | Apache-2.0, as doc 06 lists it; **to verify** from the release's own LICENSE file | `sv_similarity`, if adopted | to verify | Candidate. Not fetched |
| FAISS | IVF, PQ, HNSW | to choose | MIT, as doc 06 lists it; **to verify** | not proposed for the app (BLAS and OpenMP dependencies) | — | Comparison only, if ever fetched; not for the app |

**What was measured instead: an own HNSW implementation.**
- **What it is.** `HnswIndex` (`modules/sv_similarity`, `ann-index/hnsw-f16-0.1-proto`) is own code written from the published algorithm: Malkov and Yashunin, "Efficient and robust approximate nearest neighbor search using Hierarchical Navigable Small World graphs", IEEE TPAMI 2020; arXiv 1603.09320.
- **No dependency.** No third-party source was read or copied.
- **Patents.** The algorithm's patent status is to verify, with the others in §4.
- **Purpose.** The trade-off study (Review 02), measured on generated vectors only. It is not proposed for production by this measurement.

## 4. Patents (to verify; not legal advice)

- **The Philips/Haitsma–Kalker fingerprint scheme** (the baseline here) was patented by Philips around 2001–2002. Shazam's landmark scheme was also patented. Their current status is to verify, and age suggests many have expired, but that has not been checked.
- **The pitch-variant check** (log-spectrum cross-correlation for the shift, then the fine-structure fingerprint after resampling) is an own design from textbook parts. Whether related pitch-robust fingerprinting methods are patented has not been checked; it is to verify on the same terms as the next item.
- **The proposed fine-structure method** is an own design. Related spectral-fingerprint techniques may be covered by patents. To verify if the product is ever distributed beyond personal use (ADR-0007's personal-use posture lowers the exposure today).
- **Product quantisation** (Jégou, Douze and Schmid, 2011) and **HNSW** (Malkov and Yashunin, 2016/2018) are published algorithms. Patent status is to verify. Widely used open-source implementations exist under permissive licences.

## 5. 2-D similarity map (future)

| Option | Licence | How checked | Notes |
|---|---|---|---|
| PCA (own C++ or Accelerate/LAPACK) | Owned / Apple platform | — | Deterministic, fast, linear; first choice for a first map |
| t-SNE in scikit-learn | BSD-3-Clause | Verified offline (installed scikit-learn metadata) | Python, development time; O(N log N), heavy at 1M |
| openTSNE | BSD-3-Clause | To verify | Python |
| umap-learn | BSD-3-Clause | To verify | Python; needs pynndescent (BSD-2-Clause, to verify) and numba (BSD-2-Clause, to verify) |
| umappp (C++ UMAP) | BSD-2-Clause | To verify | Candidate for an in-app C++ projection |

## 6. Proposed register rows

These are for the lead, through the stream report.

**Dependency register, "Phase 0 proposals" or tools:**
- NumPy 2.5.3, SciPy 1.18.1, scikit-learn 1.9.1: development-time prototypes only (`prototypes/similarity/requirements.txt`). Licences as in §1. Status "In use (prototypes only)".
- FFmpeg tool: add "Stream E prototype re-encoded variants (MP3, AAC)" to the existing row's use. Status unchanged: tool use only.
- Chromaprint: correct the "LGPL" note. Own code MIT, as packaged in 1.5.1. The bundled avresample is LGPL-2.1+; the FFT backend decides the rest. Status "Not proposed (designed for music identification, not one-shots)". Upstream terms to verify.
- hnswlib and FAISS: their licences are "to verify". The Phase 0 table already names them without ✔; leave them unchanged until verified.

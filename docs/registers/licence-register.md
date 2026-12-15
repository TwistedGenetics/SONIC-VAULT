# Licence register — ML models and reused code

## Machine-learning models (candidates; none shipped yet)
| Model | Code licence | Weights licence | Commercial use | Status |
|---|---|---|---|---|
| LAION-CLAP | CC0-1.0 ✔ | CC0-1.0 (`lukewys/laion_clap`) ✔; HF ports Apache-2.0 ✔ | Yes | Candidate |
| Microsoft CLAP 2023 | MIT ✔ | MS-PL (Hugging Face) ✔ | Yes, include licence text | Candidate |
| OpenL3 | MIT ✔ | CC BY 4.0 ✔ | Yes, with attribution | Candidate (secondary) |
| YAMNet | Apache-2.0 | Apache-2.0 | Yes | Candidate (fallback) |
| PANNs CNN14 | MIT | Zenodo "Other (Open)" — terms to confirm | Unconfirmed | Benchmark only |
| Beat This! | MIT ✔ | to confirm | Unconfirmed | Candidate after check |
| CREPE | MIT | MIT | Yes | Candidate |
| Basic Pitch | Apache-2.0 | Apache-2.0 | Yes | Candidate |
| MERT | — | CC BY-NC 4.0 ✔ | **No** | Excluded |
| Essentia/MTG models | AGPLv3 (library) ✔ | CC BY-NC-SA / NC-ND, proprietary on request ✔ | **No** (without licence) | Excluded |
| madmom models | BSD (code) | CC BY-NC-SA 4.0 ✔ | **No** | Excluded |
| Apple SoundAnalysis built-in | macOS framework | macOS | Yes (Mac only) | Candidate (extra evidence) |

## Code reused from Twisted Genetics repositories (copied with provenance)
| Copied in | From | Licence | Changes |
|---|---|---|---|
| `modules/sv_analysis/src/Pitch.cpp` (Phase 1) | Paula's Revenge `Source/engine/SampleTools.cpp` `prv::detectPitch`, commit `e9348ec2723df1138a1425829bb9d2944d6b3e27` | Twisted Genetics (owned) | float input; returns a confidence; no tracker dependencies. Paula's Revenge not modified. |

## Third-party data compiled into the application
| Data | Where | Licence | Status |
|---|---|---|---|
| Unicode Character Database 15.1.0 (decomposition, composition, case folding; via Python 3.13's `unicodedata`) | `sv_export` generated tables (Stream F, branch `phase-6/export`) | Unicode License v3 — to verify against unicode.org, including the notice the app must carry | Proposed (2 December 2026) |

## Evaluation-only third-party code (S-5, approved by the lead 14 December 2026, E-9)
**Evaluation only: S-5 measurement, not linked into the app or any shipped target** (rows and pins in the
[dependency register](dependency-register.md)).
| Code | Licence | Commercial use if adopted later | Status |
|---|---|---|---|
| Signalsmith Stretch 1.4.0, Signalsmith Linear 0.6.4 | MIT | Yes, with the copyright notices | Evaluation only (`sv_s5_eval`) |
| Bungee 2.4.43 Basic, with Eigen (MPL-2.0, `EIGEN_MPL2_ONLY`) and PFFFT (FFTPACKv5, BSD-style) | MPL-2.0 (file-level copyleft) | Yes: the app's own code is not affected; Bungee's and Eigen's files, if changed, are published | Evaluation only (`sv_s5_eval`) |
| SoundTouch (LGPL-2.1+), zplane élastique (commercial), Rubber Band (GPL or commercial), AKAIZER (unknown) | — | Owner decisions | Not fetched, not evaluated |

## Planned reuse (later phases)
| Source | Licence | Notes |
|---|---|---|
| Paula's Revenge `e9348ec` (SampleTools, TimeStretch/Akaizer, Oversample, Recorder marker logic) | Twisted Genetics, all rights reserved (no LICENSE file) | Owned; add provenance headers |
| helix-core (Svf, SpscQueue, Denormals, Halfband, EraCrush) | Twisted Genetics | Do **not** import `dnfx` files without re-checking (GPL-derived code was stubbed there) |
| choppage (TransientDetector, Analysis, AudioFile, RexFile) | Twisted Genetics | |
| velociloops (REX2) | Public domain (Unlicense) | |

## Training data policy (shipped models)
Own recordings and synth renders, CC0 and CC BY datasets (attribution kept). No third-party commercial sample-pack audio. NC-licensed items filtered out by licence field.

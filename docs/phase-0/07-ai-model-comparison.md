# 07 — AI model comparison and classification design

## 1. What the models are for

| Job | Needs | Notes |
|---|---|---|
| Category / subcategory classification (kick → 909 kick, bass → Reese) | A good general audio embedding + a classifier head trained on our taxonomy | General models do not know electronic-music subtypes (B-05). |
| Similarity search (§10) | An embedding where "sounds alike" ⇒ "close" | Plus feature vectors for the specialised modes (transient, envelope, spectral). |
| Natural-language search (§9) | A **joint audio–text** embedding (CLAP family) | Lets "dark atmospheric pad" rank audio directly. |
| Characteristics (dark, bright, punchy…) | Zero-shot text prompts + DSP features + small heads | Many characteristics map well to measurable features (centroid, attack, crest factor). |
| Pitch / root note | DSP (YIN/pYIN) first; neural f0 for difficult material | |
| BPM / beat grid for loops | DSP onset + autocorrelation; neural beat tracker for loops | Only for loop-like material (meaningfulness gate). |
| Key | Chroma + key profiles for tonal material; optional note-transcription model | Never for drums. |

## 2. Candidate models

Licences marked ✔ were checked against the publisher's pages in November 2026. Sizes marked ≈ are approximate and will be measured in the Phase 4 evaluation (model file size, parameters, peak memory, latency per 10 s of audio on an M-series Mac).

| Model | What it is | Output | Size | Licence (code / weights) | Fit for electronic-music samples | Verdict |
|---|---|---|---|---|---|---|
| **LAION-CLAP** (HTSAT audio encoder, RoBERTa text encoder; general and music checkpoints) | Contrastive audio–text model trained on LAION-Audio-630K (+ AudioSet; music/speech variants) | 512-d audio and text embeddings; zero-shot labels | Audio encoder small (HTSAT-tiny ≈ tens of millions of params); full checkpoints with text encoder ≈ 0.6–1.9 GB on disk | Code CC0-1.0 ✔; checkpoints CC0-1.0 (`lukewys/laion_clap`) ✔; Hugging Face ports Apache-2.0 ✔ | Good general timbre space; the only candidate that gives natural-language search for free. Subtype knowledge weak without a trained head. | **Primary candidate** for embedding + NL search |
| **Microsoft CLAP 2023** | Contrastive audio–text model (HTSAT-based audio encoder, GPT-2-based text encoder) | Audio/text embeddings; captioning variant | Weights file 690 MB (2023) ✔ | Code MIT ✔; weights MS-PL on Hugging Face ✔ | Similar role to LAION-CLAP; compare head-to-head. MS-PL is permissive but requires including the licence. | **Primary candidate** (A/B against LAION-CLAP) |
| **OpenL3** (music / env variants) | Self-supervised audio–visual correspondence embedding | 512-d or 6144-d embedding, no text | Small (to measure) | Code MIT ✔; weights CC BY 4.0 ✔ | Decent timbre similarity; no text alignment. | **Secondary**: extra similarity feature if it measurably improves recall |
| **YAMNet** | MobileNet v1 trained on AudioSet (521 classes) | Class scores + 1024-d embedding | ≈ 3.7M params (small) | Apache-2.0 (Google AudioSet models) | Knows "drum", "bass", "synthesizer", "speech", "singing"; no subtypes. Very cheap. | **Fallback** tagger / fast first pass |
| **PANNs CNN14** | CNN trained on AudioSet (527 classes), mAP 0.431 | Class scores + 2048-d embedding | Checkpoint ≈ 327 MB ✔ | Code MIT; weights on Zenodo with "Other (Open)" terms ✔ — exact commercial terms to confirm with the authors | Stronger tagger than YAMNet; heavy. | **Benchmark only** until weight terms are confirmed |
| **Apple SoundAnalysis built-in classifier** | On-device classifier, 300+ everyday sound classes ✔ | Class labels + confidence (no embedding) | Part of macOS | Apple system framework | Useful extra evidence (speech/singing/instrument families); macOS only. | **Use as extra evidence on Mac**, never alone |
| **Beat This!** (CPJKU, ISMIR 2024) | Transformer beat/downbeat tracker without madmom's DBN | Beat and downbeat activations at 50 fps | ≈ 20.3M params (≈ 80 MB); small variant ≈ 2.1M params (≈ 10 MB) ✔ | Code MIT ✔; checkpoint terms to confirm | Good for loop tempo/downbeat; avoids madmom's non-commercial models. | **Candidate** for loop BPM/beat grid (after weight-licence check) |
| **CREPE** | Neural monophonic f0 estimator | f0 + voicing confidence per frame | Tiny → full variants | MIT | Robust f0 for basses/vocals where YIN fails (sub-bass with harmonics, noisy material). | **Candidate** for difficult pitch cases |
| **Basic Pitch** (Spotify) | Polyphonic note transcription | Note events, pitch bends | Very small | Apache-2.0 | Root/chord estimation for melodic loops and chord stabs. | **Candidate** (Phase 4/5) |
| AudioSet-efficient taggers (EfficientAT, PaSST, BEATs…) | Modern AudioSet taggers/encoders | Scores + embeddings | Small → large | Licences vary — verify each | Possibly better embeddings than PANNs per MB. | **Evaluate** in Phase 4 if CLAP heads underperform |
| **MERT** (m-a-p) | Self-supervised music understanding model (95M / 330M) | Frame embeddings | 95M–330M params | **CC BY-NC 4.0** ✔ | Strong for music. | **Excluded** (non-commercial) |
| **Essentia / MTG models** (Discogs-EffNet, MusiCNN heads, etc.) | Music taggers and embeddings | Tags, embeddings | Small–medium | Models **CC BY-NC-SA 4.0 / CC BY-NC-ND 4.0**, proprietary licence on request ✔; Essentia library AGPLv3 ✔ | Strong for music genre/mood. | **Excluded** unless a commercial licence is negotiated |
| **madmom** models (onsets, beats, DBN) | Classic MIR models | | | Code BSD; models **CC BY-NC-SA 4.0** ✔ | | **Excluded** |

## 3. Proposed classification design (hybrid)

```mermaid
flowchart LR
  N["Name evidence<br/>filename, folders, pack, embedded tags"] --> F
  D["DSP features<br/>~60 measurements + gates"] --> F
  D --> H
  E["Embedding<br/>CLAP audio encoder"] --> H["Twisted Genetics heads<br/>category, subcategory, characteristics"]
  E --> Z["Zero-shot text prompts"] --> F
  H --> F
  A["SoundAnalysis (Mac)"] --> F
  P["Personal head<br/>user's confirmed examples"] --> F["Fusion + calibration"]
  F --> R["Resolved value, confidence, sources, disagreements"]
```

1. **Name evidence** — a rule-and-dictionary parser (tokeniser for `_ - . space CamelCase`, note/key/BPM/variation regexes, a synonym dictionary per taxonomy node, known pack-folder patterns). Gives a probability per category with a reliability learned on the reference set (filenames are often right, sometimes misleading: "Kick_Bass" is a kick).
2. **DSP features** with meaningfulness gates (see [08](08-database-schema.md) `sample_features` for the list).
3. **Embedding** — one CLAP audio embedding per sample (≤ 10 s windows; long files: mean + max pooling over windows; loops also store per-bar embeddings for rhythmic similarity).
4. **Twisted Genetics heads** — small logistic-regression/MLP heads over [embedding ‖ selected DSP features], one per taxonomy level, trained offline by Twisted Genetics and shipped as tiny ONNX files (kilobytes to a few MB). Hierarchical: the subcategory head is conditioned on the category.
5. **Personal head** — prototype/kNN classifier over the user's *confirmed* examples. Retrained only when the user presses "Learn from my corrections" (or on an opt-in schedule); each training creates a new version; previous versions can be restored; the base model is never touched.
6. **Fusion** — calibrated log-linear combination of the evidence sources with per-source reliability weights fitted on the reference set; temperature scaling for calibration; outputs top-k with probabilities. A *disagreement* is raised when name evidence and audio evidence disagree with both above a threshold — these go to the review queue.

### Training data (licensing-clean)
- **Synthetic, owned:** render labelled one-shots from Twisted Genetics' own engines with randomised parameters — Reese, sub, acid, FM, 808, hoover, pad, pluck, stab from Helix, Crafty, Rollers, Dread Bass, Hoover and Paula's built-in synths; 808/909-style drums from Paula's drum synth. Thousands of labelled examples per class at no licensing risk.
- **Owned recordings:** Twisted Genetics' own sample recordings and resampled hardware.
- **Permissive datasets:** CC0 and CC BY material only (e.g. CC0/CC BY subsets of Freesound-derived datasets, with attribution); NC-licensed items filtered out by licence field.
- **Not used for shipped models:** third-party commercial sample packs (their EULAs usually forbid it). The user's own library is used only by the on-device personal head.

### Natural-language search
A rule-based parser maps known words to structured filters (category, characteristic, note/key, BPM range, duration, format, channels, rating, pack); the remaining words go to the CLAP text encoder for semantic ranking. The parsed filters are shown as editable chips so the user can see and correct the interpretation (§9). No large language model is required; a small local LLM could be evaluated later for paraphrase handling.

## 4. Evaluation protocol (before any accuracy claim)

- **Reference set:** ≈ 3,000 manually labelled samples (stratified over the taxonomy, including deliberately confusing cases: Kick_Bass, 808 kick vs. 808 bass, clap vs. snare, ride vs. crash), split by *pack* so the test set never shares a pack with training data. Labelled by the owner (or with owner review) using the rapid review mode.
- **Metrics:** top-1/top-3 accuracy and macro-F1 per taxonomy level; per-class confusion; expected calibration error; abstention rate at the chosen confidence threshold; similarity recall@10 against owner-judged pairs; NL-search precision@10 on a fixed query list.
- **Cost:** model load time, peak memory, latency per sample (p50/p95) on the reference Mac, throughput per hour for full-library analysis.
- **Draft goals for owner approval** (goals, not claims): top-level category top-1 ≥ 90 %; drum subtypes top-1 ≥ 85 %; bass subtypes top-1 ≥ 75 %; ECE ≤ 0.05; analysis of 100k one-shots overnight on an M-series Mac. If goals are missed, the confidence threshold rises and more items go to review rather than being labelled wrongly.

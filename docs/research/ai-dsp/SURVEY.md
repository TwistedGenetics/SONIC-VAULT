# Stream D research survey: AI and DSP for sample analysis

**Stream D (phase-4/ai-dsp), first increment, 1 December 2026.** Research input for the Phase 4 decisions (D-13 to D-17, SV-R04). This survey is a proposal, not evidence, and it makes no accuracy claim. The only measurements in it are this stream's synthetic validation runs ([VALIDATION.md](VALIDATION.md)).

## How to read this survey

**Sources.** This sandbox has no network access. Everything below is written from the author's own knowledge, not from pages read today, and that knowledge may be out of date.

| Mark | Meaning |
|---|---|
| **R✔** | Recorded as checked against the publisher's pages in the [licence register](../../registers/licence-register.md) or [doc 07](../../phase-0/07-ai-model-comparison.md) (November 2026). It has **not** been re-checked here. |
| **TV** | To verify online before any use: licence, version, size or claim. |
| **✗** | Excluded under CLAUDE.md rule 6 (GPL, AGPL or non-commercial code or weights) unless the owner approves a licence. ADR-0007 allows personal-only exceptions only with owner approval, flagged in the register. |

- **"Licence" means two things.** It is given separately for **code** and for **weights**. A weights licence does not settle the rights in the **training data**: that is a separate question, marked where it applies.
- **Compute costs** are qualitative, or parameter counts marked TV. No latency, memory or throughput figure in this survey was measured. The D-13 benchmark on the reference Mac measures them (section 12).
- **"One-shots" and "loops"** follow the Phase 1 content types (`one_shot`, `loop`, `break`).

## 0. Summary and recommendations

| Topic | Recommended now (local, licence-clean) | Candidates for later evaluation | Decision or blocker |
|---|---|---|---|
| Sample-type and instrument classification | Hybrid of doc 07: name evidence, DSP features with gates, a frozen audio embedding, small heads trained on owned or permissive audio, calibrated fusion | LAION-CLAP vs Microsoft CLAP (D-13); EfficientAT or CED if heads underperform | D-13 shortlist; D-15 training data |
| Drum, bass, break recognition | DSP features (envelope, pitch glide, beating, centroid modulation) and embedding heads; drum-hit classifier for slices (F-12) | Basic Pitch for melodic loops; drum-transcription models after licence checks | Named breaks only from user-confirmed exemplars; shipping commercial break audio is excluded |
| Pitch and root note | pYIN-style tracker with settled pitch, a polyphony check and an octave check (prototyped) | CREPE (MIT R✔) for hard cases | Acceptance thresholds (D-16, SV-R04) |
| Octave errors | Harmonic-series evidence: sub-harmonic ratio, odd-harmonic ratio, octave-stack detection (prototyped); compare written notes using it (KI-64) | — | How Resolve uses the evidence (lead; SV-R41 follow-up) |
| Key | Harmonic part, chroma, key profiles, strict gates; never for drums or single chords (prototyped) | EDM-specific profiles (Faraldo et al.), implemented from the paper | Whether full loops (drums plus music) get a key at all |
| BPM | Onset-strength periodicity in one preferred octave, candidates kept, loop-length snapping with a seam check (prototyped); embedded ACID tempo first | Beat This! (code MIT R✔, weights TV) for beat grids | **Owner decision: preferred tempo octave** (prototype default 88–176 BPM) |
| Genre | No audio genre for one-shots; for loops, only labelled weak evidence; names, packs and the user first | CLAP zero-shot prompts for loops | Owner: is audio genre wanted at all? |
| Embeddings | CLAP family for similarity and natural-language search (D-13); a C2 provider per model | OpenL3 (secondary), EfficientAT or CED (tagging), BEATs (TV) | D-13 evaluation; weights licence checks |
| Confidence | Calibrated probabilities only with a calibration version; raw scores stored as scores; abstention | Conformal prediction sets for the review queue | Calibration data = the D-14 reference set |
| Provenance | Extend C5 evidence with model hash, runtime and execution provider, preprocessing, calibration and gate | — | Lead: method-version rows, the proposed schema |
| Personalisation | Prototype (nearest-class-mean) or kNN head over frozen embeddings, trained only on user-confirmed or overridden labels, versioned and reversible (D-15) | Logistic-regression personal head; Create ML on device (TV) | Owner: when training runs (button only, or an opt-in schedule) |
| Local inference | ONNX Runtime with the CoreML execution provider (ADR-0005) in the analysis worker | Core ML direct (ObjC++), MLX | Runtime licence row; D-17 model manager |

## 1. Sample-type and instrument classification

**Task.** Category and subcategory over the Sonic Vault taxonomy (`schema/taxonomy.json`: drums, bass, instrument, vocals, fx and their children), plus the content type (one-shot, loop, break, ...; Phase 1 `content-type/2.2`).

| Approach | What it does | Evidence | Licence | One-shots and loops | Cost on Apple Silicon |
|---|---|---|---|---|---|
| **DSP features + classical classifier** (Herrera, Peeters and Dubnov 2003; Peeters 2004 "A large set of audio features", CUIDADO; Peeters et al. 2011 Timbre Toolbox) | Envelope (attack, decay, temporal centroid), spectral shape (centroid, spread, flatness, roll-off), MFCCs, zero-crossing rate, pitch features; logistic regression, SVM or gradient boosting | Strong for drum classes in the literature on isolated hits (figures TV); weak for fine synth subtypes | Algorithms (our own code). Timbre Toolbox code is MATLAB (licence TV, not reused) | Natural fit for one-shots; loops need per-slice or windowed features | Negligible (milliseconds per file; measure) |
| **Embedding + linear head** (doc 07 hybrid) | Frozen general audio embedding (CLAP, PANNs, OpenL3, ...) plus a small head trained on our taxonomy | Standard practice; HEAR benchmark (Turian et al. 2022) compares embeddings across tasks (TV) | Per model (section 8) | Short sounds are zero-padded to the model window; long files are pooled over windows | Dominated by the encoder (section 12) |
| **Zero-shot audio–text** (CLAP prompts) | Text prompts ("a kick drum", "a reese bass") scored against the audio embedding | Works for coarse classes; weak for electronic-music subtypes (B-05 in doc 07) | CLAP weights (section 8) | One-shots fine; loops pooled | Text embeddings computed once per prompt |
| **Apple SoundAnalysis built-in classifier** | 300+ everyday sound classes, on device | R✔ that it exists (doc 07); macOS only | Apple system framework | Extra evidence (speech, singing, instrument families), never alone | System-managed |
| **Create ML `MLSoundClassifier`** (Apple AudioFeaturePrint) | Trains a custom sound classifier on the Mac | API and OS requirements TV | Apple SDK | Candidate for the personal head (section 11) | On device; measure |

**Prototype in this increment.** `classifier/0.1.0-proto` takes 19 DSP features from 11 generated classes and uses a grouped split by synthesis family, a multinomial logistic regression and temperature scaling. Its numbers (accuracy 0.985, ECE 0.076 → 0.015) **only show that the evaluation machinery works**: generated classes are far easier than real samples.

**Recommendation.** Keep the doc 07 hybrid. Ship DSP-feature evidence first, since it is cheap and explainable. Add embedding heads after D-13. Train shipped heads only on owned renders and permissive audio (D-15).

## 2. Drum, bass and breakbeat recognition

**Drums (one-shots and slices, F-12).**
- **Features.** Classic features separate kick, snare, hat, clap, tom and cymbal well on isolated hits: sub energy and pitch glide for kicks, a noise and tone mix for snares, high-frequency share and decay for hats.
- **Drum transcription.** A review: Wu et al. 2018, "A Review of Automatic Drum Transcription", IEEE/ACM TASLP. Model candidates, all with code and weights licence TV:
  - ADTOF (Zehren, Alunno, Bientinesi 2021 and 2023): dataset and model terms TV;
  - Omnizart's drum module (MCT Lab, code licence TV, checkpoints TV);
  - madmom's drum models (✗, CC BY-NC-SA R✔).
- **Recommendation.** A per-slice classifier on DSP features and embeddings. Train it on hits the owner renders from his own drum synthesis (Paula's drum synth) and on CC0 or CC BY one-shots, and evaluate it on owner-labelled slices (D-14).

**Bass subtypes (sub, Reese, 808, FM, wobble, acid, distorted).** These are measurable with DSP:
- **808:** a pitch glide (glide cents, settled pitch; the `root-note/0.1.0-proto` prototype reports both);
- **Reese:** detuned beating, an amplitude-modulation peak at 1–12 Hz (`am_depth` in the classifier prototype);
- **wobble:** periodic spectral-centroid modulation, often tempo-synced;
- **sub:** energy below 100 Hz and few harmonics;
- **distortion:** odd/even harmonic balance and crest factor;
- **FM:** sideband structure.

Embedding models trained on AudioSet do not know these subtypes (doc 07), so heads trained on owned renders from Helix, Rollers, Dread Bass and the Hoover units are the realistic route (doc 07, training data).

**Breakbeats.**
- **Loop versus one-shot versus break.** Onset count, periodicity (the tempo prototype's salience), loop-seam continuity (the prototype's seam test) and duration, combined with the Phase 1 name evidence (`content-type/2.2`).
- **Named breaks (Amen, Think, ...).** Identification needs reference audio. The recordings are copyrighted, so Sonic Vault cannot ship references. Two options remain:
  - user-confirmed exemplars as a personal kNN over embeddings or fingerprints (section 11, Stream E);
  - the name parser's named-instance synonyms, which exist today (SV-R21).
- **Fingerprinting algorithms.** Landmark hashing (Wang 2003); Chromaprint (LGPL-2.1, TV); Panako (licence TV, possibly AGPL); audfprint (MIT, TV). Any of these belong to Stream E, and LGPL or AGPL code needs owner review.

## 3. Pitch and root-note estimation

| Method | What it does | Evidence | Licence (code / weights) | One-shots and loops | Cost |
|---|---|---|---|---|---|
| **YIN** (de Cheveigné and Kawahara 2002, JASA 111(4)) | Cumulative-mean-normalised difference function, threshold, parabolic interpolation | Phase 1 `pitch/1.0` (ported from Paula's Revenge); SV-R04 characterisation | Algorithm; our code (owned) | Good on stable tones; refuses glides and short sounds; false tonal on chords (SV-R04) | Negligible |
| **pYIN** (Mauch and Dixon, ICASSP 2014) | Distribution over YIN thresholds → candidate probabilities per frame; HMM/Viterbi smoothing with voicing | Fewer octave and voicing errors than YIN in the paper (figures TV) | Algorithm. Reference Vamp plugin licence TV (believed GPL; do not copy). librosa's `pyin` is ISC (TV) and could be an independent comparison, but is not installed here | Smooth tracks through glides and vibrato; better voicing decisions | Low (milliseconds to tens of ms per second of audio in NumPy; measure in C++) |
| **SWIPE′** (Camacho and Harris 2008, JASA) | Sawtooth-inspired spectral matching | Reported robust (TV) | Algorithm; implement from the paper | Alternative or second opinion | Low |
| **Subharmonic summation / SHR** (Hermes 1988; Sun 2002, ICASSP) | Harmonic sieve; subharmonic-to-harmonic ratio for period doubling | Classic | Algorithms | Used by our octave check | Negligible |
| **CREPE** (Kim, Salamon, Li and Bello, ICASSP 2018) | CNN on 1024-sample frames at 16 kHz; 360 bins of 20 cents | State of the art for monophonic f0 in the paper (TV) | Code MIT, weights MIT (register; no ✔ there, TV) | Range about 32.7 Hz–1.98 kHz (TV): **sub-bass below about 33 Hz is out of range**; not trained on synths | Tiny to full variants (full ≈ 22M parameters, TV); Core ML or ONNX conversion needed |
| **SPICE** (Gfeller et al. 2020) | Self-supervised relative pitch | Less accurate than CREPE in its paper (TV) | Apache-2.0 (TV) | Not recommended | Small |
| **PESTO** (Riou et al., ISMIR 2023) | Very small self-supervised pitch estimator | Good accuracy per parameter (TV) | Licence TV (believed LGPL-3.0: needs review) | Candidate only if the licence is acceptable | Tiny |
| **Basic Pitch** (Bittner et al., ICASSP 2022) | Polyphonic note transcription and multipitch | Instrument-agnostic (TV) | Apache-2.0 code and model (register, TV) | Chords and stabs: note sets → chord root (the polyphony check's next step) | Very small (under about 20k parameters, TV); repository ships Core ML, ONNX and TFLite builds (TV) |
| **RMVPE, FCPE** (vocal pitch in mixtures) | Pitch in polyphonic music | Vocal-focused | Licences TV | Not a priority | Medium |

**Prototype in this increment.**
- **Methods.** `pitch-track/0.1.0-proto` (pYIN-style, independent implementation), `polyphony/0.1.0-proto`, `octave-check/0.1.0-proto` and `root-note/0.1.0-proto`.
- **Validation** on generated tones ([VALIDATION.md](VALIDATION.md)):
  - root notes correct in 549 of 549 sweep cases (MIDI 24–84, six timbres, 44.1 and 48 kHz, random offsets up to ±35 cents);
  - cents error at most 5.64, with 4 cents-tolerance failures at MIDI 84 (finding F-D3);
  - the SV-R04 corpus regenerated independently: the 46.25 Hz Reese and the 808 drop now get correct roots (Phase 1 refused them); the C–E–G chord is "not a single pitch" instead of C2 with confidence 0.99; snare, hat and noise get no root.
- **Not claimed.** Real-library accuracy.

**Recommendation for production (Phase 4).**
- Port the pYIN-style tracker, polyphony check and octave check to C++ as `sv_analysis/src/ml_*`-style DSP files. They are DSP methods, so their names may change with the lead.
- Keep Phase 1 `pitch/1.0` as a recorded comparison until the D-16 thresholds are agreed.
- Evaluate CREPE as a second opinion only on cases the gates flag. Treat Basic Pitch as the route to chord roots.

## 4. Octave-error detection

**Kinds of octave error, and where they enter.**
- **f0 octave errors.** These are sub-harmonic (period doubling) errors, which report an octave too low, and harmonic errors, which report an octave too high. They come from strong 2nd harmonics, missing fundamentals and detuned layers.
- **Written-octave conventions.** C3 = 60 versus C4 = 60 (D-12; SV-R34 and SV-R41).
- **Tempo metrical-level errors.** Half and double tempo (section 6).

**Methods.**
- **Spectral evidence for a given f0.**
  - Sub-harmonic ratio: energy at odd multiples of f/2 relative to multiples of f (Sun 2002; Hermes 1988).
  - Odd-harmonic ratio: no energy at odd multiples means the true pitch is 2f.
  - Explained energy of each candidate's harmonic series.
  - Octave-stack detection: partials only at f·2^j, so the pitch class is defined and the octave is not (Shepard tones, some pads).
- **Temporal smoothing.** pYIN's Viterbi penalises octave jumps.
- **Neural estimators** (CREPE) reduce some errors but have their own range limits.

**Prototype.**
- **Method.** `octave-check/0.1.0-proto` takes an f0 from any source (a detector, a written note, sampler metadata) and returns `consistent`, `suspect_high` (−12), `suspect_low` (+12), `ambiguous` or `inconsistent`.
- **Validation (injected errors).** On 270 cases (nine timbres including missing-fundamental and strong-2nd-harmonic tones, ten pitches, f0 given correctly, doubled or halved), every verdict matched. Shepard tones give `octave_ambiguous` for all 12 pitch classes.
- **Written-note comparison.** `compare_with_written` applies this evidence to KI-64. When the measurement equals the other convention's reading but the octave check says the measurement is an octave off, the result is `measurement_octave_error`, not "other convention". When the check is ambiguous, the result is `octave_undetermined`, flagged for review.

**Recommendation.** Record the octave check as evidence beside every measured root (C5). Ask the lead to use `compare_with_written`'s relations in `Resolve` and in the inspector text, replacing KI-64's silent assumption. This changes Phase 1 code and needs the lead's and the owner's agreement.

## 5. Musical key detection

| Method | Notes | Licence |
|---|---|---|
| **Krumhansl–Schmuckler** with Krumhansl and Kessler (1982) probe-tone profiles | Correlate a chroma vector with 24 rotated profiles | Published data and algorithm; the profile values in the prototype are as reproduced in the MIR literature (**TV against the 1982 paper**) |
| **Temperley (2007) Kostka–Payne profiles** | Corpus-derived profiles; often better on classical corpora (TV) | Published data (TV) |
| **EDM-specific profiles** (Faraldo, Gómez, Jordà and Herrera, ECIR 2016, "Key estimation in electronic dance music") | Profiles tuned on Beatport-style material; relevant to jungle and drum and bass | Implement from the paper. Essentia's implementation is AGPL (✗ R✔ for Essentia); profile table terms TV |
| **HPCP** (Gómez 2006) | Harmonic pitch-class profile with harmonic weighting | Algorithm |
| **CNN key classifiers** (Korzeniowski and Widmer 2017 and 2018) | Strong on datasets (TV) | madmom models ✗ (CC BY-NC-SA, R✔) |

**Ground rules from doc 07.** Key is for tonal material only, never for drums. A single chord or note does not establish a key: a C major triad fits C major, F major, G major, A minor and E minor.

**Evaluation.**
- **Scoring.** The MIREX weighted score: 1.0 same key, 0.5 fifth, 0.3 relative, 0.2 parallel.
- **Datasets.** GiantSteps Key (Knees et al., ISMIR 2015: Beatport previews; annotation and audio terms TV; the audio is not redistributable) is the usual electronic-music reference. For Sonic Vault, the D-14 reference set is the authority.

**Prototype `key/0.1.0-proto`.**
- **Method.** Harmonic/percussive separation (the harmonic part only), a tuning estimate, harmonic-weighted peak chroma and Krumhansl–Kessler profiles.
- **Gates.** `percussive`, `atonal`, `static_harmony` and `ambiguous`.
- **Validation** ([VALIDATION.md](VALIDATION.md)):
  - 71 of 72 progressions and scales correct (MIREX mean 0.993);
  - all detuned cases correct (+30 and −40 cents), with the tuning estimate within ±5 cents;
  - no key on noise, drum loops, single triads, single notes, a Reese or silence.
- **Failure F-D1.** C major played with square waves read as G major (margin 0.022): harmonic weighting also attenuates real octave doublings of the bass.
- **By design.** Drums mixed with a progression are refused by the percussive gate, which is conservative.

## 6. BPM and tempo detection

| Method | Notes | Licence (code / weights) |
|---|---|---|
| **Onset strength + autocorrelation or comb filter** (Scheirer 1998; Bello et al. 2005 onset tutorial; Grosche and Müller 2011 tempograms) | Classic, cheap, explainable | Algorithms |
| **Dynamic-programming beat tracking** (Ellis 2007, JNMR) | Beat positions from onset strength and a tempo prior | Algorithm; librosa's implementation ISC (TV) |
| **RNN or TCN beat trackers** (Böck, Krebs and Widmer 2015; Böck and Davies 2020) | Strong on datasets (TV) | madmom models ✗ (CC BY-NC-SA, R✔) |
| **Beat This!** (Foscarin, Schlüter and Widmer, ISMIR 2024) | Transformer beat and downbeat tracker, no DBN post-processing | Code MIT R✔; checkpoint terms TV (register: "to confirm"); ≈ 20.3M parameters, small ≈ 2.1M (doc 07, R✔) |
| **BeatNet** (Heydari, Cwitkowitz and Duan, ISMIR 2021) | Online beat, downbeat and meter | Licence TV |
| **All-In-One** (Kim and Nam, WASPAA 2023) | Beats, downbeats and structure on demixed audio | Code and weights TV; needs source separation (Demucs, licence TV): heavy |
| aubio, BTrack, Queen Mary Vamp plugins | Libraries | Believed GPL (TV) → ✗ unless verified otherwise |
| Essentia `RhythmExtractor` | Library | ✗ (AGPLv3, R✔) |

**Loop-specific evidence**, in the order the prototype and the architecture use it:
1. The embedded ACID tempo (Phase 1 reads `embeddedBpm`): explicit evidence, like sampler metadata for roots.
2. The name (`name-parser/1.4`).
3. Audio periodicity.
4. Loop-length consistency. A trimmed loop's duration is a whole number of bars, so the BPM is exactly 60·beats/duration.

**Evaluation.** Accuracy 1 (within 4 %) and Accuracy 2 (allowing ×2, ×3, ½ and ⅓) (Gouyon et al. 2006, IEEE TASLP). Datasets: GiantSteps Tempo and Ballroom (terms TV); the D-14 set is the authority.

**Prototype `tempo/0.1.0-proto`.**
- **Method.** Onset strength, a biased ACF, an 8-multiple salience within one preferred octave, half and double candidates kept, and loop-length snapping gated by a loop-seam test.
- **Validation:**
  - 128 of 128 trimmed loops snapped exactly (worst error 0.0005 BPM, which is sample rounding);
  - 24 of 24 random excerpts within 4 % and none wrongly snapped;
  - swing and timing jitter within 4 %;
  - out-of-range tempi (70, 80, 85, 180) correct under Accuracy 2;
  - gates correct for noise, pads, one-shots and silence.
- **Finding F-D2.** The quick run found a swung 174 BPM break refused as `not_rhythmic`: the rhythm gate looks only at the chosen level.
- **Owner decision.** The metrical level is a policy. The prototype reports the preferred octave 88–176 BPM, so drum and bass at 160–175 reads as written, and 85 BPM hip-hop reads 170 with 85 kept as a candidate. Options: this default; a library-wide setting; or per-genre ranges from name evidence.

## 7. Genre classification

- **Why audio genre is weak here.** Genre is a property of tracks and scenes, not of a kick drum. For one-shots, audio genre classification is close to meaningless; for loops it is weak. The schema already says "Genre (pack/folder/user; AI only for loops, labelled)".
- **Models.**
  - Essentia Discogs-EffNet and MusiCNN heads: ✗ (CC BY-NC-SA or NC-ND, R✔).
  - AudioSet genre classes in PANNs and EfficientAT: weights TV.
  - CLAP zero-shot prompts ("a drum and bass loop", "a jungle break") are the licence-light option for loops.
- **Datasets.**
  - GTZAN (Tzanetakis and Cook 2002): licence unclear, with documented faults (Sturm 2013).
  - FMA (Defferrard et al., ISMIR 2017): metadata CC BY 4.0, audio under the artists' Creative Commons licences, including NC, so it must be filtered (TV).
  - MTG-Jamendo: mixed CC licences including NC (TV).
- **Recommendation.** No audio genre for one-shots. For loops, CLAP prompt scores stored as labelled `ai` evidence with low prior weight, never overriding pack, folder or user genre. **Owner question:** is audio genre wanted at all?

## 8. Audio embeddings

| Model | What it is | Output | Licence (code / weights) | One-shots and loops | Cost (TV; to measure) |
|---|---|---|---|---|---|
| **LAION-CLAP** (Wu, Chen, Zhang, Hui, Berg-Kirkpatrick and Dubnov, ICASSP 2023) | Contrastive audio–text; HTS-AT or PANN audio encoder, RoBERTa text encoder; general, music and music+speech checkpoints | 512-d audio and text (TV) | Code CC0-1.0 R✔; checkpoints CC0-1.0 R✔; Hugging Face ports Apache-2.0 R✔. **Training-data rights TV** (LAION-Audio-630K includes sources with their own terms, for example BBC Sound Effects under a non-commercial licence, TV) | 48 kHz, 10 s windows with "feature fusion" for longer input (TV); one-shots zero-padded | Audio encoder tens of millions of parameters (HTS-AT ≈ 30M, TV); text encoder ≈ 125M (TV), needed only for natural-language search and prompts |
| **Microsoft CLAP** (Elizalde, Deshmukh, Al Ismail and Wang 2023; 2023 version: Elizalde, Deshmukh and Wang) | Contrastive audio–text; GPT-2-based text encoder (2023) | Audio and text embeddings (dimension TV) | Code MIT R✔; weights MS-PL R✔ (include the licence text) | Input rate and window TV | Weights file 690 MB (doc 07 R✔) |
| **OpenL3** (Cramer, Wu, Salamon and Bello, ICASSP 2019) | Self-supervised audio–visual correspondence; music and environmental variants | 512 or 6144-d per 1 s window | Code MIT R✔; weights CC BY 4.0 R✔ | Timbre similarity; no text | Small (TV); TensorFlow/Keras → convert |
| **VGGish** (Hershey et al., ICASSP 2017) | VGG-like AudioSet embedding | 128-d per 0.96 s at 16 kHz | Apache-2.0 (TV) | Weak for music timbre (TV) | ≈ 70M parameters (TV) |
| **YAMNet** | MobileNet v1 AudioSet tagger | 521 classes + 1024-d | Apache-2.0 (register, no ✔: TV) | Fast first pass; no subtypes | ≈ 3.7M parameters (doc 07) |
| **PANNs** (Kong et al., IEEE/ACM TASLP 2020) | CNN14 and smaller AudioSet taggers | 527 classes + 2048-d | Code MIT; weights on Zenodo "Other (Open)", terms to confirm (R✔ that they are unconfirmed) | Strong tagger | Checkpoint ≈ 327 MB (R✔) |
| **AST** (Gong, Chung and Glass, Interspeech 2021) | Spectrogram transformer, ImageNet-initialised | Classes + embedding | Code BSD-3-Clause (TV); weights TV (ImageNet DeiT initialisation, TV) | Heavy | ≈ 87M (TV) |
| **HTS-AT** (Chen et al., ICASSP 2022) | Hierarchical token-semantic transformer (LAION-CLAP's audio encoder) | Classes + embedding | Code MIT (TV); weights TV | Efficient transformer | ≈ 31M (TV) |
| **PaSST** (Koutini et al., Interspeech 2022) | Patchout spectrogram transformer | Classes + embedding | Licence TV | Heavy | ≈ 86M (TV) |
| **EfficientAT** (Schmid, Koutini and Widmer, ICASSP 2023) | MobileNetV3 distilled from transformers | Classes + embedding | Code licence TV; weights TV | Best accuracy per MB in its paper (TV) | From under 1M to ≈ 68M parameters (TV) |
| **CED** (Dinkel et al., ICASSP 2024) | Consistent ensemble distillation; tiny to base | Classes + embedding | Licence TV (believed Apache-2.0) | Small variants attractive | ≈ 5.5M (tiny) to ≈ 86M (TV) |
| **BEATs** (Chen et al., ICML 2023) | Self-supervised with acoustic tokenisers | Embedding; fine-tuned taggers | Code MIT (microsoft/unilm, TV); checkpoint terms TV | Strong on AudioSet (TV) | ≈ 90M (TV) |
| **Dasheng** (Dinkel et al., 2024) | Large masked audio encoder | Embedding | Licence TV | Too heavy for overnight 100k? (measure) | 0.6–1.2B (TV) |
| **EnCodec** (Défossez et al., TMLR 2023) | Neural codec | Latent frames | Code MIT (TV); weights TV. **AudioCraft model weights are CC BY-NC 4.0 (TV)**: ✗ if the codec checkpoints share those terms | Latents encode acoustic detail for reconstruction, not semantic similarity: at most near-duplicate evidence (Stream E) | Medium |
| **DAC** (Kumar et al., NeurIPS 2023) | Improved RVQGAN codec | Latent frames | Code MIT (TV); weights TV | As for EnCodec | Medium |
| **MERT** (m-a-p) | Music self-supervised | Frame embeddings | ✗ weights CC BY-NC 4.0 (R✔) | Strong for music | 95M–330M |
| **MusicFM** (Won, Hung and Le, 2023/24) | Music foundation model | Embeddings | Licence TV | Music-focused | Large (TV) |
| **Jukebox embeddings** (Castellon, Donahue and Liang 2021) | Language-model activations | Embeddings | Jukebox licence believed non-commercial (TV) → ✗ | — | Billions of parameters: impractical |
| **M2D / M2D-CLAP** (Niizumi et al., NTT) | Masked modelling; CLAP variant | Embeddings | Licence TV (NTT terms) | — | TV |
| **Apple AudioFeaturePrint** (Create ML) | Apple's sound feature extractor | Feature print | Apple SDK | Personal head candidate | On device |

**Embedding-specific requirements** (contract C2, implemented in `modules/sv_ml`):
- Vectors are L2-normalised.
- `ModelId` carries the weights' SHA-256; `inputHash` = PCM hash + preprocessing version (C2 1.1).
- Vectors from different models or preprocessing are never compared.
- A runtime or execution-provider change (CPU versus Core ML, fp32 versus fp16) can change values. The provider records the runtime, and equivalence is measured before vectors are mixed (ARCHITECTURE.md §6).

## 9. Confidence scoring and calibration

- **Raw scores are not probabilities.** YIN aperiodicity, softmax outputs, correlation margins and ACF salience are all scores. Store calibrated probabilities only with a calibration version, and raw scores as scores (ARCHITECTURE.md §5). Phase 1's single `confidence` column mixes the two today, so the proposed schema keeps the raw score in the evidence.
- **Calibration methods.**
  - Platt scaling (Platt 1999);
  - isotonic regression (Zadrozny and Elkan 2002);
  - temperature scaling (Guo, Pleiss, Sun and Weinberger, ICML 2017), one parameter, preferred for small calibration sets;
  - Dirichlet calibration (Kull et al., NeurIPS 2019).
- **Metrics.**
  - Expected calibration error (Naeini, Cooper and Hauskrecht, AAAI 2015). The estimator is biased with few samples (Kumar, Liang and Ma, NeurIPS 2019), so report the bin counts and a reliability diagram too.
  - Brier score.
  - Per-class reliability.
- **Abstention and the review queue.**
  - Selective classification and risk–coverage curves (Geifman and El-Yaniv, NeurIPS 2017).
  - Conformal prediction (Vovk et al. 2005; Angelopoulos and Bates 2021 tutorial) gives set-valued answers ("kick or 808") with a coverage guarantee under exchangeability. A good fit for review-queue triage; the guarantee does not hold under library shift.
- **Out-of-distribution detection.** Maximum softmax probability (Hendrycks and Gimpel, ICLR 2017), energy scores (Liu et al., NeurIPS 2020) and kNN distance in embedding space (Sun et al., ICML 2022). These flag "none of the known classes".
- **Calibration data.** The D-14 reference set, split by pack or synthesis family. A calibration fitted on synthetic data is not valid for real libraries.
- **Prototype.** `classifier/0.1.0-proto` fits a temperature on a held-out family group. Unit tests check ECE and temperature fitting against analytic cases.

## 10. Metadata provenance

The Phase 1 model (C5) already records each automatic value as an assertion: source, producer, confidence, evidence and `superseded_at`, with user, locked and rejected values protected. For ML and the new DSP methods the evidence must also carry:
- the method version (register row);
- the model name, version and weights SHA-256;
- the runtime and execution provider (for example ONNX Runtime version plus CoreML EP, compute units and precision);
- the preprocessing version;
- the input's PCM hash (C1 `pcmHash`, as in C2's `inputHash`);
- the calibration version;
- the raw score and the calibrated probability;
- the gate result;
- for embeddings, the segment.

W3C PROV-O (2013) is a useful vocabulary: entity = sample or value, activity = analysis run, agent = method or model. No PROV serialisation is proposed; the mapping guides field names (ARCHITECTURE.md §4).

## 11. User corrections and personalised classification

- **Training data.** The schema has `label_feedback` (confirm, override, reject, lock) and `ml_models` with `parent_id` lineage. Personal training uses **only** user-confirmed and user-overridden labels, never automatic ones (no feedback loop), and never items the user merely did not reject.
- **Methods.**
  - Nearest class mean or prototypes (Mensink et al., TPAMI 2013; Snell, Swersky and Zemel, NeurIPS 2017) or kNN over frozen embeddings: instant to retrain, interpretable ("closest to your 12 confirmed Reese basses").
  - Logistic regression once a class has enough examples.
  - Create ML on device (TV).
- **Fusion.** The personal head is one more automatic source in fusion. Its weight is learned by grouped cross-validation on the user's own confirmations, and it never overrides user data (CLAUDE.md rule 4).
- **Active learning** (Settles 2009 survey) orders the rapid review queue (F-01) by uncertainty.
- **D-15 controls.** Enable, review, reject, reset, backup, export, remove and revert. Every training creates a new versioned model row; nothing is uploaded.

## 12. Local Apple Silicon inference

| Runtime | Fit | Licence | Notes |
|---|---|---|---|
| **ONNX Runtime + CoreML execution provider** | C/C++ API fits the C++ analysis worker (ADR-0006); CPU provider on Linux and Windows | MIT (ADR-0005; TV for the pinned release) | Unsupported operators fall back to CPU (partitioning); an MLProgram option in recent releases (TV); prebuilt macOS arm64 binaries (size TV). **Recommended** (ADR-0005) |
| **Core ML direct** (via coremltools conversion) | Best Apple Neural Engine (ANE) use; Objective-C++ bridge in `sv_platform/mac` or `sv_ml/mac` | coremltools BSD-3-Clause (TV); Core ML is a system framework | Compute units (CPU, GPU, ANE) chosen per model; the ANE favours fp16 and static shapes; compile `.mlpackage` at install. Mac only, so a second path for CI |
| **MLX** (Apple) | Array framework with C++, Python and Swift APIs; GPU via Metal | MIT (TV) | Models must be re-implemented in MLX operations; attractive for on-device training of a personal head |
| **BNNS Graph** (Accelerate, macOS 15+, TV) | Runs compiled Core ML models on CPU with no allocations after setup (TV) | System framework | Relevant only if inference ever had to be real-time safe; it does not (ML never runs on the audio thread) |
| **TensorFlow Lite** | YAMNet, VGGish, SPICE and Basic Pitch have TFLite builds (TV) | Apache-2.0 (TV) | Another runtime to carry; prefer ONNX conversions |
| **LibTorch** | Direct PyTorch | BSD-3-Clause (TV) | Hundreds of MB; not recommended |
| **ggml-style C ports** | Custom C inference | MIT (TV) | Maintenance burden per model |

**Measurements owed (D-13).** All on the reference Mac, per model and execution provider (CPU, CoreML EP with ANE, GPU):
- model file size;
- load time;
- peak resident memory;
- latency p50/p95 per one-shot and per 10 s;
- throughput per hour over a 100k-file synthetic library;
- cosine equivalence of embeddings between providers.

None of these figures exists yet. The overnight goal for 100k one-shots (doc 07) is a goal, not a claim.

## 13. Datasets for training and evaluation (licences TV)

| Dataset | Content | Terms (TV) | Use |
|---|---|---|---|
| Owner renders (Helix, Rollers, Dread Bass, Hoover, Crafty, Paula's drum synth) | Labelled synthetic one-shots with parameters | Owned | Shipped heads (D-15); exact labels |
| Owner recordings | Real material | Owned | Shipped heads; evaluation |
| NSynth (Engel et al., 2017) | ≈ 300k 4 s pitched notes, instrument families | CC BY 4.0 (TV) | Pitched one-shots, pitch and instrument-family evaluation |
| FSD50K (Fonseca et al., TASLP 2022) | Freesound clips, AudioSet ontology | Labels CC BY 4.0; clips CC0, CC BY or **CC BY-NC** (filter) (TV) | Filtered CC0 and CC BY subsets |
| Freesound one-shot percussion collections | Drum hits | Per sound (filter NC) (TV) | Drum classes |
| Groove MIDI Dataset (Gillick et al., 2019) | Drummer performances as MIDI | CC BY 4.0 (TV) | **Render through owned drum synths** → licence-clean breaks with exact onsets for tempo and slice classification |
| AudioSet | YouTube references, labels | Labels CC BY 4.0; audio not distributable (TV) | Not for training here |
| ESC-50, GTZAN, MAESTRO, MDB-stem-synth, GiantSteps, Ballroom | Various | Some NC or unclear (TV) | Evaluation only if the terms allow; never shipped training without a check |
| D-14 reference set (≈ 500 owner-confirmed samples) | The owner's library | Personal; never shipped or uploaded | **The authority for every accuracy claim** |

## 14. Licence summary for this increment

| Item | Code | Weights or data | Status here |
|---|---|---|---|
| NumPy 2.5.3, SciPy 1.18.1, scikit-learn 1.9.1 (prototype dependencies, not shipped) | BSD-3-Clause (TV for these releases) | — | Proposed dependency rows (prototypes only) |
| Algorithms implemented (YIN, pYIN-style, HPSS, Krumhansl–Kessler and Temperley profiles, spectral flux, ACF, SHR-style ratios, temperature scaling) | Our own code, from published descriptions | Profile values: published data (TV against the originals) | Prototype |
| Every model in sections 3–8 | As listed | As listed | **None added, none downloaded, none proposed for shipping yet** |

## 15. What this survey did not do

- It did not open any web page: every TV item needs an online check, and every R✔ item should be re-checked at the time of use.
- It did not measure any model's speed, memory or accuracy.
- It did not evaluate on real audio, which needs the owner's D-14 reference set.
- It did not compare the pYIN-style tracker with the reference pYIN or librosa: neither is available in this sandbox, and copying GPL code is excluded.

## References (citation records; URLs and DOIs TV)

- Angelopoulos, A. N., and Bates, S. (2021). A gentle introduction to conformal prediction and distribution-free uncertainty quantification. arXiv:2107.07511.
- Bello, J. P., Daudet, L., Abdallah, S., Duxbury, C., Davies, M., and Sandler, M. (2005). A tutorial on onset detection in music signals. IEEE TSAP 13(5).
- Bittner, R. M., Bosch, J. J., Rubinstein, D., Meseguer-Brocal, G., and Ewert, S. (2022). A lightweight instrument-agnostic model for polyphonic note transcription and multipitch estimation. ICASSP.
- Böck, S., and Davies, M. E. P. (2020). Deconstruct, analyse, reconstruct: how to improve tempo, beat, and downbeat estimation. ISMIR.
- Camacho, A., and Harris, J. G. (2008). A sawtooth waveform inspired pitch estimator for speech and music. JASA 124(3).
- Chen, K., et al. (2022). HTS-AT: a hierarchical token-semantic audio transformer. ICASSP.
- Chen, S., et al. (2023). BEATs: audio pre-training with acoustic tokenizers. ICML.
- Cramer, J., Wu, H.-H., Salamon, J., and Bello, J. P. (2019). Look, listen, and learn more: design choices for deep audio embeddings. ICASSP.
- de Cheveigné, A., and Kawahara, H. (2002). YIN, a fundamental frequency estimator for speech and music. JASA 111(4).
- Défossez, A., Copet, J., Synnaeve, G., and Adi, Y. (2023). High fidelity neural audio compression. TMLR.
- Dinkel, H., et al. (2024). CED: consistent ensemble distillation for audio tagging. ICASSP.
- Elizalde, B., Deshmukh, S., and Wang, H. (2023). Natural language supervision for general-purpose audio representations. arXiv:2309.05767.
- Ellis, D. P. W. (2007). Beat tracking by dynamic programming. JNMR 36(1).
- Faraldo, Á., Gómez, E., Jordà, S., and Herrera, P. (2016). Key estimation in electronic dance music. ECIR.
- Fitzgerald, D. (2010). Harmonic/percussive separation using median filtering. DAFx.
- Foscarin, F., Schlüter, J., and Widmer, G. (2024). Beat this! Accurate beat tracking without DBN postprocessing. ISMIR.
- Gong, Y., Chung, Y.-A., and Glass, J. (2021). AST: audio spectrogram transformer. Interspeech.
- Gómez, E. (2006). Tonal description of music audio signals. PhD thesis, UPF.
- Gouyon, F., et al. (2006). An experimental comparison of audio tempo induction algorithms. IEEE TASLP 14(5).
- Grosche, P., and Müller, M. (2011). Extracting predominant local pulse information from music recordings. IEEE TASLP 19(6).
- Guo, C., Pleiss, G., Sun, Y., and Weinberger, K. Q. (2017). On calibration of modern neural networks. ICML.
- Hermes, D. J. (1988). Measurement of pitch by subharmonic summation. JASA 83(1).
- Hershey, S., et al. (2017). CNN architectures for large-scale audio classification. ICASSP.
- Kim, J. W., Salamon, J., Li, P., and Bello, J. P. (2018). CREPE: a convolutional representation for pitch estimation. ICASSP.
- Kong, Q., et al. (2020). PANNs: large-scale pretrained audio neural networks for audio pattern recognition. IEEE/ACM TASLP 28.
- Korzeniowski, F., and Widmer, G. (2018). Genre-agnostic key classification with convolutional neural networks. ISMIR.
- Krumhansl, C. L., and Kessler, E. J. (1982). Tracing the dynamic changes in perceived tonal organization in a spatial representation of musical keys. Psychological Review 89(4).
- Kull, M., et al. (2019). Beyond temperature scaling: obtaining well-calibrated multiclass probabilities with Dirichlet calibration. NeurIPS.
- Kumar, A., Liang, P., and Ma, T. (2019). Verified uncertainty calibration. NeurIPS.
- Mauch, M., and Dixon, S. (2014). pYIN: a fundamental frequency estimator using probabilistic threshold distributions. ICASSP.
- Naeini, M. P., Cooper, G. F., and Hauskrecht, M. (2015). Obtaining well calibrated probabilities using Bayesian binning. AAAI.
- Peeters, G., Giordano, B. L., Susini, P., Misdariis, N., and McAdams, S. (2011). The Timbre Toolbox. JASA 130(5).
- Scheirer, E. D. (1998). Tempo and beat analysis of acoustic musical signals. JASA 103(1).
- Schmid, F., Koutini, K., and Widmer, G. (2023). Efficient large-scale audio tagging via transformer-to-CNN knowledge distillation. ICASSP.
- Snell, J., Swersky, K., and Zemel, R. (2017). Prototypical networks for few-shot learning. NeurIPS.
- Sturm, B. L. (2013). The GTZAN dataset: its contents, its faults, their effects on evaluation, and its future use. arXiv:1306.1461.
- Sun, X. (2002). Pitch determination and voice quality analysis using subharmonic-to-harmonic ratio. ICASSP.
- Temperley, D. (2007). Music and Probability. MIT Press.
- Turian, J., et al. (2022). HEAR: holistic evaluation of audio representations. NeurIPS 2021 competition track, PMLR 176.
- Wu, C.-W., et al. (2018). A review of automatic drum transcription. IEEE/ACM TASLP 26(9).
- Wu, Y., Chen, K., Zhang, T., Hui, Y., Berg-Kirkpatrick, T., and Dubnov, S. (2023). Large-scale contrastive language-audio pretraining with feature fusion and keyword-to-caption augmentation. ICASSP.
- Zadrozny, B., and Elkan, C. (2002). Transforming classifier scores into accurate multiclass probability estimates. KDD.

# Stream D architecture: local inference, model registry, provenance, confidence and personalisation

**Status: proposal for review** (lead, engineering authority, owner). It refines, and does not replace:
- [doc 05](../../phase-0/05-architecture-overview.md) (layers, processes);
- [doc 07](../../phase-0/07-ai-model-comparison.md) (the hybrid classification design);
- ADR-0005 (ONNX Runtime with the CoreML execution provider, checksummed models);
- ADR-0006 (analysis worker process);
- ADR-0007 (personal use; no uploads);
- the [shared architecture](../../architecture/SHARED-ARCHITECTURE.md);
- [contracts C1, C2 and C5](../../architecture/INTEGRATION-CONTRACTS.md).

Where this document disagrees with them, they win until the lead changes them.

**Implemented:**
- *First increment:* contract C2 (`modules/sv_ml/include/sv/ml/Embedding.h`), its helpers and a deterministic reference provider for tests (`sv::ml::testing::BandEnergyProvider`).
- *Second increment:*
  - the inference interface (`Runtime.h`) and the model registry (`Registry.h`: manifest validation, SHA-256 verification, licence gate, install, verify, list and remove; no download), with a dummy runtime for tests (`testing/LinearRuntime.h`);
  - C++ ports of `tempo`, `key` and `octave-check` 0.2.0 in `sv_analysis/ml_*` ([PORT-VALIDATION.md](PORT-VALIDATION.md));
  - the model-pipeline skeleton (`tools/model-pipeline`).
- Tests are in `tests/streams/ai-dsp/`.

Everything else here is design. The significant decisions are collected in [adr/ADR-proposed-D1-model-registry-and-ml-provenance.md](adr/ADR-proposed-D1-model-registry-and-ml-provenance.md) for the lead to number.

## 1. Where Stream D code runs

```mermaid
flowchart LR
  subgraph App["Main process (JUCE app)"]
    UI["GUI: inspector, review queue, model manager"] --> LIB["sv_library: assertions, resolve (lead)"]
    LIB --> DB[("SQLite")]
  end
  subgraph W["sv-analysis-worker process (ADR-0006)"]
    PCM["C1 PCM reader (sv_audio_io)"] --> DSP["sv_analysis: features (Phase 1) + ml_* DSP methods: key, tempo, root, octave, polyphony"]
    PCM --> EMB["sv_ml: EmbeddingProvider (C2) over InferenceSession"]
    EMB --> HEADS["sv_ml: heads, personal head, calibration, fusion"]
    DSP --> HEADS
    REG["sv_ml: ModelRegistry (verify before load)"] --> EMB
  end
  W -- "results: features, method evidence, embeddings, errors" --> LIB
  MODELS[("Models folder in Application Support (never in a library)")] --> REG
```

**Rules:**
- **Processes and threads.** ML and the new DSP methods run only in the analysis worker. They never run on the audio thread or the message thread (CLAUDE.md rule 3; SV-R26).
- **No database access from `sv_ml`.** The worker returns results; the main process writes assertions through `sv_library` (the lead's code) under the unchanged C5 resolution rule. User-confirmed, overridden, locked and rejected values always win.
- **`sv_ml` dependencies.** It depends on `sv_core` only, plus the ML runtime once the registers accept one. No JUCE, no GUI, no `sv_db`.
- **The models folder** is in the user's data folder (ADR-0007), never in the app bundle and never inside a registered library.
- **The app works with no model installed.** ML stages are then "unavailable: no model" in the stage table (SV-R22), never errors and never guesses.

## 2. Modules and files

| Path (owner: Stream D) | Contents | Status |
|---|---|---|
| `modules/sv_ml/include/sv/ml/Result.h` | `Result<T>`, `Error`: aliases of the shared `sv::Result` and `sv::Error` in `sv_core` (an error has `code` and `message`) | done (aliases since the third increment) |
| `modules/sv_ml/include/sv/ml/Embedding.h` | C2 `embedding/1.1`: aliases of the lead-owned `sv_contracts` types (`PcmInfo`, `ModelId`, `Embedding`, `EmbeddingProvider`) and helpers (`makeInputHash`, `inputHashSource`, `preprocessingOf`, `comparable`), plus sv_ml's own `l2Normalise`, `cosine` and `contractViolation` | done (aliases since the third increment) |
| `modules/sv_ml/include/sv/ml/testing/BandEnergyProvider.h` | Deterministic 32-d reference provider for tests (Stream E may use it; never stored) | done |
| `modules/sv_ml/include/sv/ml/Runtime.h` | `InferenceSession`, `InferenceRuntime`, `CancelToken` (section 3); no runtime linked | done (second increment) |
| `modules/sv_ml/include/sv/ml/Registry.h` | `ModelManifest`, `LicencePolicy`, `VerifiedModel`, `ModelRegistry` (section 4) | done (second increment) |
| `modules/sv_ml/include/sv/ml/testing/LinearRuntime.h` | Dummy runtime and model format for tests (y = Wx + b) | done (second increment) |
| `modules/sv_ml/include/sv/ml/Calibration.h`, `Fusion.h`, `PersonalHead.h` | Sections 5, 7 and 8 | proposed |
| `modules/sv_analysis/src/ml_*`, `include/sv/analysis/ml_*` | C++ ports (DSP methods; the `ml_` prefix is only the ownership convention): `tempo/0.2.0`, `key/0.2.0`, `octave-check/0.2.0` and their spectral helpers, compiled into `sv_analysis` through `modules/sv_ml/module.cmake`; `pitch-track`, `polyphony` and `root-note` still to port | three methods done (second increment) |
| `tools/model-pipeline/` | Developer tools, not shipped: manifest building and verification (same rules as the C++ registry), the D-14 reference-set loader and leakage-free grouped splits, D-13 metrics and protocol, adapters (dummy; ONNX Runtime loaded lazily). Conversion (PyTorch → ONNX and Core ML) is still to come | skeleton (second increment) |
| `prototypes/ai-dsp/` | Python prototypes and the validation harness | done (first increment) |
| `tests/streams/ai-dsp*`, `tests/dsp/ai-dsp/` | C++ tests; DSP validation reports for the ports | C2 tests done |
| `schema/proposed/D-*.sql` | Schema proposals (section 9) | first proposal in this increment |

## 3. Runtime interface (`sv_ml/Runtime.h`)

Implemented in the second increment; the header is authoritative where it differs from the first sketch below. In the header, `run()` takes and returns `Tensor`s (shape and float values), and an `InferenceRuntime` opens sessions only from a `VerifiedModel`.

```cpp
namespace sv::ml {
struct TensorSpec { std::string name; std::vector<std::int64_t> shape; /* -1 = dynamic */ std::string dtype; /* "f32","f16" */ };
struct RuntimeInfo { std::string runtime;           // "onnxruntime/1.xx" (pinned release)
                     std::string executionProvider; // "cpu", "coreml:ane", "coreml:gpu", ...
                     std::string precision; };      // "fp32", "fp16"
class InferenceSession {
public:
    virtual ~InferenceSession() = default;
    virtual RuntimeInfo info() const = 0;
    virtual std::vector<TensorSpec> inputs() const = 0;
    virtual std::vector<TensorSpec> outputs() const = 0;
    // Runs one batch. Not for the audio or message thread; may allocate; honours cancellation between batches.
    virtual Result<std::vector<std::vector<float>>> run (const std::vector<const float*>& inputs,
                                                         const std::vector<std::vector<std::int64_t>>& shapes,
                                                         const CancelToken&) = 0;
};
// Created only from a verified manifest (section 4): the registry hands out sessions, never paths.
Result<std::unique_ptr<InferenceSession>> openSession (const VerifiedModel&, const SessionOptions&);
}
```

- **One backend first.** ONNX Runtime (ADR-0005; MIT, the release still to pin and register), with the CoreML execution provider on macOS and the CPU provider on Linux and Windows CI.
- **Recorded provenance.** The execution provider and precision are part of `RuntimeInfo` and are recorded with every output (section 6).
- **Determinism.** On one machine, the same model, runtime and provider give the same output; this is tested. Across providers, outputs differ (the ANE runs fp16), so they are compared only after a measured equivalence (section 6).
- **Isolation.** One session per worker thread (or a mutex per session). The worker's memory limit and per-file timeout apply (ADR-0006). A crash quarantines the file, not the model, until it recurs on other files.

## 4. Model registry (D-17): user-installed, checksummed, no automatic download

**Manifest** (`manifest.json` beside the model files; canonical JSON as in `sv_core::json::write(…, true)`):

```json
{
  "manifest_version": 1,
  "name": "laion-clap-htsat-music", "version": "music_audioset_epoch_15", "role": "embedding",
  "files": [ { "path": "audio_encoder.onnx", "sha256": "<64 hex>", "bytes": 123456789 } ],
  "licence": { "code": "CC0-1.0", "weights": "CC0-1.0", "training_data_note": "…", "source": "<URL>", "checked": "2026-11-xx" },
  "input":  { "sample_rate": 48000, "channels": 1, "window_s": 10.0, "hop_s": 10.0, "normalisation": "peak" },
  "output": { "dims": 512, "l2_normalised": true, "pooling": "mean+max over windows" },
  "preprocessing_version": "clap-48k-mono-10s/1",
  "runtime": { "format": "onnx", "opset": 17, "precision": "fp32", "coreml_ep": "allowed" },
  "signature": null
}
```

**Install.** Only by a user action:
- **Manual offline install** (default): the user picks a folder containing the manifest and files.
- **User-initiated download** (later; a separate component behind an explicit button): it shows the source, size and licence before downloading, and it never runs automatically. No automatic updates or replacements.

**Install steps:**
1. Parse and validate the manifest: required fields, known role, dimensions, paths inside the model folder, no `..` and no absolute paths.
2. Copy the files into `Models/<name>/<version>/`.
3. Hash every file (SHA-256). Refuse on any mismatch, missing file or extra executable content.
4. **Licence gate.** The weights and code licences must be on the allow-list derived from the licence register (permissive only). A model flagged non-commercial is refused unless the owner has approved it as personal-only (ADR-0007), and is then marked so in the model manager.
5. Record an `ml_models` row with its state (section 9).

**Load.** The worker verifies the SHA-256 of every file before opening a session (ADR-0005), once per worker start; the cost is to be measured on the reference Mac. A changed file is refused, and the model is marked `failed_checksum` until the user reinstalls it.

**Remove.** Deletes only the model's own folder in `Models/`. Embeddings and assertions it produced stay, marked as from a removed model, until the user also removes the derived data. Manual labels are never touched (D-17).

**Signed manifests** (D-17, "where available"): an optional `signature` field verified against a key the user installs. Out of scope until a publisher provides one; the registry records `hasSignature` and does not claim to have verified it.

**As implemented (second increment)** (`modules/sv_ml/src/Registry.cpp`; tests in `tests/streams/ai-dsp/test_registry.cpp`):
- **Strict manifests.** An unknown top-level field is refused (no silent extensions such as an "auto_update" flag). Names, versions and file paths are restricted to safe characters, with no `..`, no absolute paths and no drive letters.
- **Files.**
  - A source folder may hold other files: only the listed files are copied.
  - An installed folder may hold nothing but the manifest and the listed files: anything else is `unexpected_file`.
  - Symbolic links are refused anywhere on a listed file's path.
- **Installation is atomic.** Files are copied into a temporary folder under the models root, verified there, then renamed into place.
- **Reinstalling.** The same model again is a no-op. Different contents under the same name and version are refused until the user removes the old one.
- **The licence is re-checked at every verification.** A stricter policy later refuses a model that is already installed.
- **`weightsSha256` (C2).** The file's SHA-256 for a one-file model; otherwise the SHA-256 of the lines `<path>\t<sha256>\n` in manifest order. `tools/model-pipeline` computes it the same way.
- **The bytes run are the bytes verified.** A runtime should hash the bytes it actually loads and compare them with the manifest (the test runtime does), rather than reopening a path that was verified earlier. ONNX Runtime can create a session from a memory buffer, which allows this.
- **Shared fixture.** `tests/streams/ai-dsp/fixtures/dummy-model` is written by the Python pipeline and installed and run by the C++ registry test, so the two implementations of the manifest format are checked against each other.

## 5. Confidence: scores, probabilities and gates

Three separate quantities, never mixed:

| Quantity | Meaning | Stored |
|---|---|---|
| **Gate** | Whether the method may answer at all (`ok`, `too_short`, `atonal`, `percussive`, `static_harmony`, `not_single_pitch`, `octave_ambiguous`, …) | Evidence and feature columns (`key_gate`, `bpm_gate`, `pitch_gate` exist) |
| **Score** | The method's raw output (correlation, salience, softmax, voiced probability): monotone but not a probability | Evidence (`raw_score`) |
| **Probability** | A calibrated estimate that the value is right, from a versioned calibrator fitted on the D-14 reference set (grouped by pack) | `assertions.confidence`, **only** when a calibrator exists; otherwise `confidence` stays NULL and the evidence says `"calibrated": false` |

- **Today.** Phase 1 writes confidences that are not calibrated probabilities: YIN's 1 − d′, and the name parser's fixed values. This design does not change Phase 1. It asks that new producers follow the table, and that Phase 1's values be labelled as uncalibrated scores in the inspector when the lead next touches that text.
- **Calibrators.** Temperature scaling for multi-class heads; isotonic or Platt scaling for scalar scores. Each calibrator is versioned (`calibration/<target>/<version>`), with ECE, bin counts and a reliability diagram in its evaluation report.
- **Decision thresholds.**
  - Apply automatically only at or above the calibrated threshold.
  - Below it, the value goes to the review queue (F-01) or is withheld.
  - Thresholds come from risk–coverage curves on the reference set and need owner approval.

## 6. Embeddings: contract C2 (`embedding/1.1`) as implemented

- **The contract** is the lead-owned header `sv/contracts/Embedding.h` (`embedding/1.1`, develop `35f3c33`). It adopted this stream's 1.0 shape, including `preprocessingVersion()`. `sv/ml/Embedding.h` aliases its types and helpers, and `sv/ml/Result.h` aliases `sv::Result`, so sv_ml has no copies.
- **Invariants**, checked by `contractViolation()` and by tests:
  - L2-normalised, finite, exactly `dimension()` values;
  - `ModelId.weightsSha256` is 64 lower-case hex digits (for a method without weights, the SHA-256 of its parameter description);
  - `inputHash` = `<pcmHash>/<preprocessing version>`. `pcmHash` is C1's hash text of the canonical PCM (`xxh3-128:<32 lower-case hex>`, method `sv-pcm-f32le/1`, the Phase 1 `audio_hash`), never the hash of the file's bytes. A change of metadata alone keeps every embedding; a change of decoded audio makes it stale. The text contains no '/', so the split at the first '/' is unambiguous even though a preprocessing version may contain '/'.
  - `contractViolation()` refuses a source part that is not a C1 hash text, including the bare hex of 1.0.
- **Comparability.** `comparable(a, b)` holds only for the same `ModelId` and the same preprocessing version.
- **Proposed rule (lead to approve).** The preprocessing version includes the execution provider and precision (for example `clap-48k-mono-10s/1+ort-coreml-fp16`), unless a measured equivalence for that model and pair of providers is recorded: cosine ≥ 0.999 at p99 on a fixed set of synthetic and reference clips. This keeps CPU and ANE vectors from being mixed by accident.
- **Segments.** The C2 `embed()` returns the pooled whole-file vector (`embeddings.segment = -1`). Per-window or per-bar vectors (doc 07: loops store per-bar embeddings) need an `embedSegments()` addition: proposed for `embedding/1.1`, after Stream E says what it needs.
- **Storage.** `embeddings.dtype` allows f16 and i8. Quantisation error against f32 is to be measured per model before f16 is used (recall at 10 in Stream E's benchmarks).
- **Identity kept (Review 02).** Embedding identity stays the PCM hash, with preprocessing in `inputHash` and the model's name, version and weights hash in `ModelId`; vectors are comparable only inside one namespace (`comparable()`). Two additions are proposed to the lead for `embedding/1.2`; neither changes 1.1:
  - **Decoder provenance.** `PcmInfo` names the PCM hash method but not the decoder that produced the PCM. A stored vector should record the decoder's name and version beside `inputHash` (in the evidence JSON of section 9). The identity does not change, since a different decoder output already gives a different `pcmHash`. What changes is that a `pcmHash` change can be traced to a decoder upgrade, which Stream E needs to keep user pair decisions across decoder versions (Review 02, E).
  - **Region identity.** A vector of part of a file (a slice, a bar, a region the user marks) is identified by (`inputHash`, start frame, frame count), counted in source frames of the decoded PCM. The whole file has no region. Putting the region inside `inputHash` would break `inputHashSource()` (C1 matching) or `preprocessingOf()` (comparability), so it needs its own field: an optional `Region { startFrame, frameCount }` in `Embedding`, with `comparable()` unchanged. Regions of the same model and preprocessing then stay comparable with each other and with whole-file vectors.
- **Reference provider.** `BandEnergyProvider` (32 log-band energies, level-invariant). It is deterministic bit for bit on one build and platform, and its errors are stable (`invalid_input`, `non_finite_input`, `silent_input`, `too_short`). It is for tests only and never stored. Stream E's own mock (hash-seeded vectors with planted neighbours) stays E's.

## 7. Classification and fusion (doc 07 hybrid, made concrete)

**Inputs per sample** (each one an assertion with its producer):
- name and folder evidence (Phase 1);
- DSP evidence (features, `key`, `tempo`, `root-note`, `octave-check`, `polyphony`), with gates;
- embedding heads (category, subcategory, characteristics);
- the personal head;
- zero-shot prompts;
- SoundAnalysis on Mac.

**Fusion.**
- **Combination.** Log-linear: z(c) = Σ_s w_s · log p_s(c) + b(c), with per-source reliability weights w_s fitted by grouped cross-validation on the reference set.
- **Calibration.** One temperature on the fused logits.
- **Output.** The top k values with calibrated probabilities.
- **Producer.** `fusion/<version>`.
- **Missing sources** (no model, a gate refusal) are left out of the sum, never imputed.

**Disagreement.** When name evidence and audio evidence both exceed their thresholds and disagree, the value goes to the review queue with both sources shown (doc 07). The SV-R41 octave relations (`compare_with_written`) are one instance.

**Gating by content type.**
- Key: only for tonal content.
- Tempo: only for loop-like content (loop, break, long recording).
- Root note: one-shots and multisamples.
- Genre from audio: loops only, labelled (section 7 of the survey).
The gate decisions are recorded.

**Review 02 policies (D-35, E-115) for any classification head.**
- **Genre of an isolated one-shot** is "unknown", or a suggestion marked low-confidence, unless other evidence supports it independently (a user label, the pack's own metadata, or a loop from the same pack that has a genre). No genre method exists yet in this stream (`classifier/0.1.0-proto` predicts sample type, not genre); the rule binds the first genre head and its fusion.
- **Explicit user labels and overrides are kept.** No automatic source writes over `user_confirmed`, `user_override`, locked or rejected values: the Phase 1 triggers (`trg_attr_protect_user`, `trg_label_protect_user`) enforce it, and `test_schema_proposal.py` checks that migration 10 leaves them in place. Fusion reads user data; it never replaces it.

## 8. User corrections and personal classification (D-15)

1. **Data.** `label_feedback` rows: confirm, override, reject, lock. The training set is **only** user-confirmed and user-overridden labels. Automatic labels, and labels the user merely did not reject, are never used (no feedback loop).
2. **Model.** Nearest class mean or kNN over the frozen embedding (a logistic regression once a class has enough examples, threshold to measure). Its parameters are a small file in `Models/personal/<version>/` with a manifest (role `personal_head`, `parent_id` = the previous version), so the registry, checksums and provenance apply as for any model.
3. **Training.**
   - Runs only when the user presses "Learn from my corrections", or on an opt-in schedule (owner decision).
   - Runs in the worker.
   - Evaluated on a held-out part of the user's own confirmations, grouped by pack or folder.
   - The report (per-class precision and recall, against the previous version) is shown before activation.
4. **Use.** The personal head is one more automatic source in fusion (`personal-head/vN`, source `ai`). It can never override user data (C5 resolution and the Phase 1 triggers). Rejected labels are never re-added (`sample_labels.state = 'rejected'`).
5. **Review 02.** Personal learning stays opt-in: nothing trains until the user starts it, and the schedule option is the owner's decision. It learns from confirmed and overridden labels only (item 1). No personal-head code exists yet; these are the rules its first version must meet, and its tests must show them.
6. **Controls (D-15).** Enable, review, reject, reset, back up, export (manifest plus parameters; no audio), remove and revert (activate a previous version through `parent_id`). Every training creates a new version; `label_feedback.used_in_model` records which version used which feedback. Nothing is uploaded.

## 9. Provenance and schema needs (for the lead)

**Assertion producers** (method-version register rows, proposed):
- `key/…`, `tempo/…`, `pitch-track/…`, `polyphony/…`, `octave-check/…`, `root-note/…`;
- `embedding/<model>/<version>`, `head/<target>/<version>`, `personal-head/v<n>`, `fusion/<version>`, `calibration/<target>/<version>`.

**Evidence JSON for ML and new DSP producers** (proposed minimum):

```json
{ "method": "root-note/0.1.0", "gate": "ok", "raw_score": 0.93, "calibrated": false,
  "input_hash": "<pcmHash>/<preprocessing>", "model": { "name": "…", "version": "…", "weights_sha256": "…" },
  "runtime": { "runtime": "onnxruntime/1.xx", "execution_provider": "coreml:ane", "precision": "fp16" },
  "calibration": null, "details": { "settled_hz": 49.02, "glide_cents": 442, "octave_check": "consistent" } }
```

**Proposed schema** ([`schema/proposed/D-ml-registry-and-provenance.sql`](../../../schema/proposed/D-ml-registry-and-provenance.sql), with its test). It adds:
- registry state to `ml_models` (state, code and weights licences, manifest, origin, verification time, personal-only flag);
- an `ml_calibrations` table;
- an `ml_training_runs` table for personal heads;
- `attribute_defs` rows for the new evidence subjects (`pitch_class` already exists through migration 0006; see the file).

The lead has allocated it **migration 10** (after 0008, Stream A, SV-R44, and 0009, Stream B) and will merge the `analysis_stages` rebuild with other streams' needs. It is independent of Stream B's proposal: both orders apply cleanly (checked against `B-organisation.sql` at `1450e9b`). Nothing here edits `schema/migrations/` or `sv_db`.

## 10. Validation of the C++ ports (next increment)

- **References.** Analytic generators, as in the prototypes. The Python prototype is a **cross-check, not the reference**: the C++ port is derived from it, so agreement between them proves consistency, not correctness. That is why the generated ground truth remains the reference (DSP-Lab: production code is never its own sole reference).
- **Fixtures.** `tests/dsp/ai-dsp/` gets a C++ report in the style of `sv_dsp_report` (Markdown table, PASS/FAIL/ERROR) over the same matrix, with seeds fixed and recorded.
- **Thresholds** stay provisional until the engineering authority sets acceptance criteria (D-16, SV-R04) and the owner approves them.

## 11. Decisions needed

| # | Question | Proposal | Who |
|---|---|---|---|
| 1 | Tempo metrical level | Preferred octave 88–176 BPM by default, a library setting, candidates always stored | Owner |
| 2 | Root note when the fundamental is far weaker than the 2nd harmonic (F-D4) | The physical fundamental is the root when it is within 20 dB, otherwise flagged | Owner and engineering authority |
| 3 | Key for full loops (drums plus music) | Refuse by default (percussive gate); revisit with source separation | Owner |
| 4 | Audio genre | No audio genre for one-shots; labelled weak evidence for loops | Owner |
| 5 | Embedding comparability across execution providers | Provider in the preprocessing version unless equivalence is measured | Lead |
| 6 | C2 additions (`preprocessingVersion()`, helpers, `PcmInfo` mirror, local `Result`) | Decided: `embedding/1.1` in `sv_contracts`, with the PCM hash as the identity; adopted by Stream D | Lead (done) |
| 7 | Using octave-check evidence in `Resolve` (KI-64) | Adopt `compare_with_written`'s relations | Lead, owner |
| 8 | Personal-head training trigger | Button only at first | Owner |

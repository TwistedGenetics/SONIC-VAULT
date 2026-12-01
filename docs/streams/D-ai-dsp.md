# Stream D — Advanced AI and DSP

**Branch:** `phase-4/ai-dsp` (from `develop`; PR into `develop`). **Owns:** `modules/sv_ml/`, new `ml_*` files in `sv_analysis`, `tools/model-pipeline/`, `prototypes/ai-dsp/`, `docs/research/ai-dsp/`, `tests/dsp/ai-dsp/`, `schema/proposed/D-*`, `tests/streams/ai-dsp*`, this file.

## Scope (the owner's list)
Research, architecture, isolated prototypes and validation for: instrument classification; sample-type classification; drum, bass and breakbeat recognition; improved pitch and root-note estimation; musical key detection; BPM detection; octave-error detection; genre classification; audio embeddings; confidence scoring; metadata provenance; user-corrected classifications; personalised classification; local Apple Silicon inference.

## Rules specific to this stream
- **All processing local.** No mandatory cloud, no telemetry. Models are user-installed with checksums (D-17).
- **Licences first:** every paper's code, model and weights is checked and recorded as a proposal for the licence register; non-commercial or GPL/AGPL weights are excluded without an approved licence.
- **Validation is DSP-Lab compatible**, without modifying DSP-Lab: independent analytic or annotated references, never the implementation as its own reference; missing data is ERROR.
- **No accuracy claim** before an evaluation report (doc 07 §4): per-class precision, recall, F1, confusion, calibration.
- Prototypes on synthetic or generated material in this sandbox; real-library evaluation is a later owner step.

## Order of work
1. Research survey and model-licence survey (`docs/research/ai-dsp/`).
2. Architecture: `sv_ml` runtime interface, model registry, provenance (contract C5), confidence, user corrections and personalisation.
3. Prototypes with validation: key, BPM, octave-error detection, root-note estimation; classification baselines from DSP features.
4. Embedding contract C2 (provider side) and a reference provider for tests.

## Acceptance criteria (draft, for review)
- Each prototype has a validation report against independent references, with its method version.
- Licence survey complete for every candidate model before any is proposed for use.
- C2 documented and implemented by a test provider.

## Integration dependencies
Phase 1 PCM and provenance (C1, C5). Provides C2 to Stream E.

## Status

**First increment, 1 December 2026.** Branch `phase-4/ai-dsp`, from `develop` at `b4693c3`. Not pushed: the lead pushes.

**Delivered**
- Research and model-licence survey: [docs/research/ai-dsp/SURVEY.md](../research/ai-dsp/SURVEY.md).
  - Written without network access. Every licence and figure is marked as either recorded in the licence register (R✔, November 2026, not re-checked) or to verify (TV).
  - No model or dependency was added or downloaded.
- Architecture: [docs/research/ai-dsp/ARCHITECTURE.md](../research/ai-dsp/ARCHITECTURE.md) and a proposed ADR (`docs/research/ai-dsp/adr/`, for the lead to number). It covers the runtime interface, model registry, provenance, confidence, personalisation and C2.
- **Contract C2** (`embedding/1.0`) in `modules/sv_ml` (`Embedding.h`, `Result.h`) with the deterministic reference provider `sv::ml::testing::BandEnergyProvider`. Tests: `tests/streams/ai-dsp/test_embedding_contract.cpp`, 5 cases, 71 assertions, passing in the normal build and under ASan and UBSan.
- **Prototypes** in `prototypes/ai-dsp`, validated on generated material only ([VALIDATION.md](../research/ai-dsp/VALIDATION.md)):
  - `key/0.1.0-proto`;
  - `tempo/0.1.0-proto`;
  - `pitch-track/0.1.0-proto`, `polyphony/0.1.0-proto`, `octave-check/0.1.0-proto` and `root-note/0.1.0-proto`;
  - `classifier/0.1.0-proto` (evaluation machinery only).
  - Test suite: 44 unittest tests passing.
  - Full validation run: 1,744 self-checks PASS, 5 FAIL, 0 ERROR (exit 1, recorded and not tuned away).
- Schema proposal `schema/proposed/D-ml-registry-and-provenance.sql`, with its test.

**Findings** (details in VALIDATION.md)
- **F-D1, key.** A square-wave C major progression is read as G major: harmonic weighting also attenuates octave doublings of the bass.
- **F-D2, tempo.** The rhythm gate refused a swung 174 BPM break: the gate checks only the chosen metrical level.
- **F-D3, pitch.** A +5 to 5.6 cent bias at about 1 kHz from the 22.05 kHz analysis rate.
- **F-D4 to F-D6, characterisation:**
  - a sub whose fundamental is 20 dB under its 2nd harmonic reads an octave up;
  - a power chord reads as its implied fundamental;
  - 30 Hz is just outside the search range.

**Not done in this increment**
- C++ ports of the DSP methods (`sv_analysis/src/ml_*`).
- `InferenceSession` and `ModelRegistry` code.
- `tools/model-pipeline`.
- Any model evaluation (D-13 needs the reference Mac, models and licence checks).
- Real-library evaluation (D-14).
- Comparison with reference pYIN or librosa (not available here; GPL code excluded).

**Integration readiness**
- **C2 is ready for Stream E to build against.** The lead decides whether the additive changes stay `embedding/1.0`.
- **Nothing here changes Phase 1 behaviour.** The prototypes, survey and architecture are for review.
- The schema proposal awaits the lead's migration number.

**Owner and lead decisions needed:** listed in ARCHITECTURE.md §11 (tempo octave, sub-dominant fundamentals, key for full loops, audio genre, cross-provider embeddings, C2 additions, KI-64 resolution, personal-head trigger).

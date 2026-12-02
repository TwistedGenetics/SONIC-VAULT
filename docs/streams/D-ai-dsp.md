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

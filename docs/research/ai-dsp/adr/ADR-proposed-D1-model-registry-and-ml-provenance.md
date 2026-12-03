# ADR (proposed, Stream D, number to be assigned by the lead): model registry, ML provenance and confidence

**Status: Proposed** (1 December 2026). It refines ADR-0005 (ML runtime and models) and ADR-0006 (analysis worker); it does not replace them. Detail: [ARCHITECTURE.md](../ARCHITECTURE.md).

## Context
Phase 4 adds models and new analysis methods.
- **D-17** requires user-initiated installation, checksums, offline use and no automatic updates.
- **D-15** requires reversible, local personal learning.
- **CLAUDE.md rules 4 to 6** require that user data wins, that claims rest on measurements, and that licences are checked first.

Phase 1 stores a single `confidence` per assertion. Some of those values are not probabilities (YIN 1 − d′, fixed name-parser values).

## Decision (proposed)
1. **Registry.** Models are folders with a `manifest.json` in the user's data folder, never in the bundle or a library.
   - **Install** only on a user action: manual offline install by default; a download only behind an explicit button, later.
   - **Every file is SHA-256 verified** at install and before each worker loads it.
   - **A licence gate** derived from the licence register refuses non-permissive weights unless the owner has approved them as personal-only (ADR-0007).
   - **Removal** deletes only the model folder; user labels are never touched.
2. **Provenance.** Every automatic value from a new method or model is an assertion whose evidence carries:
   - the method version;
   - the model name, version and weights hash;
   - the runtime, execution provider and precision;
   - the preprocessing version and the input hash;
   - the gate, the raw score, and the calibration version (or "calibrated": false).
3. **Confidence.** Gate, raw score and calibrated probability are separate. `assertions.confidence` holds a probability only when a versioned calibrator fitted on the reference set exists for that producer; otherwise it is NULL.
4. **Embedding comparability (C2).** Vectors are compared only for the same model, weights and preprocessing. The preprocessing version includes the execution provider and precision, unless their equivalence is measured and recorded.
5. **Personal heads** are versioned models trained only from user-confirmed or overridden labels. They are one more automatic source and can never override user values.

## Consequences
- **Positive.**
  - Reproducible values: any value can be traced to the code, model and runtime that made it.
  - No silent mixing of incomparable vectors.
  - Honest confidence display.
  - Reversible personalisation.
- **Negative.**
  - Hashing large models on each worker start (cost to measure).
  - A schema change: `schema/proposed/D-ml-registry-and-provenance.sql`.
  - Phase 1 confidences need relabelling as scores in the interface (the lead's choice of timing).

## Alternatives considered
- **Trust file names or sizes instead of hashes.** Rejected (D-17).
- **Store calibrated and uncalibrated values in the same column.** Rejected: users would read scores as probabilities.
- **Allow cross-provider vector comparison by default.** Rejected until equivalence is measured.

# ADR-0005 — ML runtime and modelling strategy

Status: **Proposed**; model choice confirmed by the Phase 4 evaluation on a labelled reference set.

## Decision
- **Runtime:** ONNX Runtime (MIT) with the CoreML execution provider on macOS, CPU provider elsewhere; models verified by SHA-256 before loading; inference only in the analysis worker process.
- **Architecture:** hybrid. (1) name evidence; (2) DSP features with meaningfulness gates; (3) a frozen general audio–text embedding model (CLAP family) for similarity, zero-shot labels and natural-language search; (4) small trained classifier heads (logistic regression / MLP) on embeddings + DSP features for the Sonic Vault taxonomy; (5) a per-user personal head trained locally from confirmed corrections, on request, versioned and reversible; (6) calibrated fusion.
- **Licensing rule:** no model with non-commercial or unclear terms ships. Shipped heads are trained only on owned or permissively licensed audio.
- **Evaluation before claims:** accuracy, calibration (ECE), per-class confusion and inference cost measured on a held-out, manually labelled reference set; results recorded in `docs/test-results/`.

See [07 — AI model comparison](../phase-0/07-ai-model-comparison.md).

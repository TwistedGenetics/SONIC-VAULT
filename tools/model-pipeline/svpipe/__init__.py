"""Stream D model pipeline (tools/model-pipeline): a developer tool for the D-13 evaluation protocol, not
shipped with the app and never run by it.

Rules it enforces:
    - Local only: no module here opens a network connection or downloads anything (checked by
      test_no_network.py). Models are folders the user installed, verified by SHA-256 against their manifest
      before loading (manifest.py, same rules as the C++ registry in modules/sv_ml).
    - Source audio is read only (opened read-only through the standard library's wave module).
    - Reports name items by opaque id and content hash only, never by file name or path (the reference set is
      the owner's library).
    - No accuracy claim without a report from this protocol on the owner's reference set (doc 07 section 4).

Modules:
    manifest   model manifests: build (hash and size every file), validate, verify a model folder
    refset     the D-14 reference set: loading, validation, grouped splits without (near-)duplicate leakage
    adapters   embedding adapters: a deterministic dummy for tests; ONNX Runtime adapter loaded lazily
    metrics    per-class precision/recall/F1, confusion, top-k, ECE with bins, Brier, risk-coverage, recall@k
    protocol   the D-13 runs (conditions audio, filename_removed, randomised), costs, report writing
"""

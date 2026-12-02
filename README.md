# SONIC-VAULT

Twisted Genetics intelligent sample management and sound design workstation for macOS (Apple Silicon first, Windows later). Working name **Sonic Vault**; the final product name is still to be decided.

**Status:** Phase 0 approved on 30 November 2026 (D-01 to D-08; GUI direction Concept 2, Modular); D-09 to D-20 approved the same day. Phase 1 (core library manager) is implemented on branch `phase-1/core-library`; its acceptance is conditional on the reference-Mac measurements, the visual inspection and the screenshot-baseline approval. See the [Phase 1 review package](docs/phase-1/README.md) and, to test it, [Testing Phase 1 on your Mac](docs/phase-1/TESTING-ON-YOUR-MAC.md) (a ready-made DMG is produced by CI).

## Build and run (macOS 13+, Apple Silicon)
```bash
cmake --preset macos-arm64            # downloads pinned dependencies (JUCE 8.0.15, SQLite, ...)
cmake --build --preset macos-arm64
ctest --preset macos-arm64            # unit, integration, invariant and DSP checks
open build/macos-arm64/app/SonicVaultApp_artefacts/RelWithDebInfo/SonicVault.app
```
Your library folders are only ever read. The database lives in `~/Library/Application Support/SONIC-VAULT/`, peaks in `~/Library/Caches/SONIC-VAULT/`. The command-line tool is `build/macos-arm64/tools/svault/svault` (`svault --help`).

## Start here
| | |
|---|---|
| Phase 1 review package |  [`docs/phase-1/README.md`](docs/phase-1/README.md) |
| Testing Phase 1 on your Mac (install, evidence report) | [`docs/phase-1/TESTING-ON-YOUR-MAC.md`](docs/phase-1/TESTING-ON-YOUR-MAC.md) |
| Visual comparison with the approved mockup | [`docs/phase-1/visual-comparison.md`](docs/phase-1/visual-comparison.md) |
| Roadmap (updated) and additional feature register | [`docs/registers/roadmap.md`](docs/registers/roadmap.md), [`docs/registers/feature-register.md`](docs/registers/feature-register.md) |
| Independent review findings SV-R01 to SV-R12 | [`docs/registers/engineering-issues.md`](docs/registers/engineering-issues.md) |
| Package for the independent reviewer, round 2 | [`docs/reviews/review-2-package.md`](docs/reviews/review-2-package.md) |
| Phase 0 report (16 deliverables) | [`docs/phase-0/`](docs/phase-0/README.md) |
| GUI concepts gallery | [`design/mockups/index.html`](design/mockups/index.html) (open in a browser) and [`design/mockups/screenshots/`](design/mockups/screenshots/) |
| Decisions needed from the owner | [`docs/phase-0/16-decisions-for-approval.md`](docs/phase-0/16-decisions-for-approval.md) |
| Decision register (owner and engineering decisions) | [`docs/registers/decision-register.md`](docs/registers/decision-register.md) |
| Requirements traceability matrix | [`docs/registers/requirements-traceability.md`](docs/registers/requirements-traceability.md) |
| Engineering decision records | [`docs/adr/`](docs/adr/README.md) |
| Database schema (loadable SQL) | [`schema/sonic_vault.sql`](schema/sonic_vault.sql) |
| Processing recipe schema + examples | [`schema/recipe.schema.json`](schema/recipe.schema.json), [`schema/examples/`](schema/examples/) |
| Engineering rules for contributors and AI agents | [`AGENTS.md`](AGENTS.md) |

## Checks that run today
```bash
pip install -r tools/phase0/requirements.txt
python3 tools/phase0/check_schemas.py            # schema loads, triggers work, searches use indexes, recipes validate
python3 tools/phase0/check_schemas.py --scale 1000000   # same, on a 1M-sample synthetic library
```
CI runs the same checks on every push (`.github/workflows/phase0-checks.yml`).

## Non-negotiables (from the master specification)
Source audio is never modified except by an explicit file command; editing is non-destructive; virtual folders hold references; user classifications are never overwritten by rescans; the UI stays responsive during scans; local processing first; audio processing is testable in isolation; the GUI is approved before it is built.

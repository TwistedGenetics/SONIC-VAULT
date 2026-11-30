# SONIC-VAULT

Twisted Genetics intelligent sample management and sound design workstation for macOS (Apple Silicon first, Windows later). Working name **Sonic Vault**; the final product name is still to be decided.

**Status: Phase 0 — research, architecture and GUI concepts, awaiting owner approval.** There is no application code yet, by design (master specification §32).

## Start here
| | |
|---|---|
| Phase 0 report (16 deliverables) | [`docs/phase-0/`](docs/phase-0/README.md) |
| GUI concepts gallery | [`design/mockups/index.html`](design/mockups/index.html) (open in a browser) and [`design/mockups/screenshots/`](design/mockups/screenshots/) |
| Decisions needed from the owner | [`docs/phase-0/16-decisions-for-approval.md`](docs/phase-0/16-decisions-for-approval.md) |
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

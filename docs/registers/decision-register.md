# Engineering decision register

The single list of decisions that shape SONIC-VAULT: owner decisions (D-), confirmations (C-), engineering decisions made during implementation (E-) and the ADRs that record the larger ones. An entry changes only by a new dated row or a superseding ADR; earlier wording is never silently edited.

Status key: **Approved** (owner said yes), **Open** (needs an owner answer before the phase that uses it), **Interim** (unanswered but needed now, so the reversible recommended default is applied and flagged), **Engineering** (implementation choice within approved architecture, reviewable in the phase package).

## Owner decisions

| ID | Decision | Status | Date | Source | Conditions and notes |
|---|---|---|---|---|---|
| D-01 | Framework: C++20, JUCE 8, CMake | Approved | 2026-11-30 | Owner approvals | Pinned dependency versions; modular separation of GUI, audio engine, DSP, AI analysis, database, search, virtual collections and export. ADR-0001 Accepted. |
| D-02 | JUCE licence: Starter | Approved | 2026-11-30 | Owner approvals | Subject to Starter eligibility. Personal use only; no commercial licensing infrastructure. Review if commercialised. ADR-0007. |
| D-03 | GUI direction: Concept 2, Modular (dark) | Approved | 2026-11-30 | Owner approvals | App must closely resemble `design/mockups/concept-2-modular.html` in palette, typography, panel layout, sidebar, controls, waveforms, icons, identity and density. Centralised theme architecture; future themes, accents and skins allowed but not prioritised. Mockup is the reference for screenshot regression. Substantial deviations discussed with the owner first. |
| D-04 | Product licence: private, closed-source, personal use | Approved | 2026-11-30 | Owner approvals | None of: activation, licence keys, subscriptions, payments, accounts, online authentication, trials, commercial analytics, telemetry, mandatory cloud, DRM, tiered features. Architecture stays professional so commercialisation remains possible. ADR-0007. |
| D-05 | Minimum macOS 13 Ventura | Approved | 2026-11-30 | Owner approvals | Apple Silicon first; Intel where practical without hurting performance or schedule; every dependency checked against macOS 13; never raised silently. |
| D-06 | Distribution: standalone app, local builds, optional DMG | Approved | 2026-11-30 | Owner approvals | No App Store. Signing, notarisation and update servers deferred unless needed for reliable personal use. Updates must preserve database, analysis, groups, folders, custom PNG icons, genre icons, classifications, recipes, pack projects and preferences. |
| D-07 | Working name SONIC-VAULT; developer Twisted Genetics | Approved | 2026-11-30 | Owner approvals | Branding configurable for a later rename. Repository `TwistedGenetics/SONIC-VAULT`. |
| D-08 | Windows: core libraries tested on CI from Phase 1 | Approved | 2026-11-30 | Owner approvals | No Windows app yet. Platform code behind abstractions. macOS remains primary and is never delayed by Windows. |
| D-09 | Copying a virtual sample between collections | Open | | | Needed before Phase 2. |
| D-10 | Drag-out render lifetime | Open | | | Needed before Phase 6. |
| D-11 | Default transparent time-stretcher | Open | | | Decided by spike S-5 measurements and listening in Phase 3. |
| D-12 | Note naming in the UI | Interim | 2026-11-30 | Recommendation | Needed in Phase 1 but not answered. Interim: display C3 = MIDI 60 (Ableton convention) with a preference to switch to C4 = 60. Data is stored as MIDI numbers, so the choice never changes stored values. Owner to confirm. |
| D-13 | Embedding model shortlist | Open | | | Phase 4. |
| D-14 | Labelled reference set | Open | | | Phase 4. |
| D-15 | Training data for shipped classifier heads | Open | | | Phase 4. |
| D-16 | Draft quality targets | Open | | | Phase 3. Phase 1 measurement tests state their own analytic tolerances per test. |
| D-17 | Bundled vs downloaded ML models | Open | | | Phase 4. |
| D-18 | Ableton Link | Interim | 2026-11-30 | Recommendation | Not answered. Interim: not included (no code added); nothing to undo if the owner later approves a licence route. |
| D-19 | Paula's Revenge reuse by copying with provenance | Approved | 2026-11-30 | Owner approvals, "Paula's Revenge integration" | Reuse suitable editor components; strip tracker, sequencer and DAW dependencies; never modify the Paula's Revenge repository without authorisation. Copies carry a header naming repository, path and commit. |
| D-20 | Optional features F-01…F-43 | Open | | | The owner's workflow priorities overlap F-10, F-11, F-12 (breakbeat slicing) and F-20 (hardware sampler export); none is in scope until approved. |

## Confirmations

| ID | Confirmation | Status | Notes |
|---|---|---|---|
| C-01 | Paula's Revenge and DSP-Lab stay read-only | Approved for Paula's Revenge; applied to DSP-Lab | The approvals restate it for Paula's Revenge. DSP-Lab is "utilised where appropriate"; its own rules forbid changes without authorisation, so it is treated as read-only. |
| C-02 | Commercial sample packs never committed or used to train shipped models | Applied, not yet confirmed | Applied as a rule regardless: `.gitignore` excludes audio, and test fixtures are generated. |
| C-03 | No telemetry or network use by default | Approved | D-04 and "Do not upload my sample collection, filenames or library metadata to external services without explicit permission". |

## Process decisions

| ID | Decision | Date | Source |
|---|---|---|---|
| P-01 | At the end of each phase, provide a review package for the independent reviewer (ChatGPT): implementation summary, commits, architectural decisions, files added or modified, dependencies, automated test results, DSP validation results, performance measurements, GUI screenshots, known limitations, outstanding issues, deviations from the specification, acceptance criteria with evidence. Nothing fabricated; incomplete work is reported as incomplete. | 2026-11-30 | Owner approvals |
| P-02 | Phase 1 is authorised. Phase 2 starts only after the owner reviews the Phase 1 exit evidence. | 2026-11-30 | Owner approvals, roadmap rule |

## Engineering decisions (Phase 1 onwards)

Added as they are made; each is reviewable in the phase package and reversible unless an ADR says otherwise.

| ID | Decision | Date | Phase | Reason |
|---|---|---|---|---|

## ADR index

See [docs/adr/README.md](../adr/README.md).

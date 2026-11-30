# 16 — Decisions requiring owner approval

Each decision has a recommendation. Nothing beyond Phase 0 starts until these are answered (the GUI direction and D-01 at minimum). Reply with the ID and your choice, e.g. "D-01 A, D-02 Starter, D-03 Foundry with Ledger table".

## Owner decisions, 30 November 2026

D-01 to D-08 were approved by the owner on 30 November 2026 ("SONIC-VAULT – Phase 1 Final Decision Approvals"), and Phase 1 was authorised. The live record of every decision, including the conditions attached to each approval, is the [decision register](../registers/decision-register.md); the requirements added by the approval are in the [requirements traceability matrix](../registers/requirements-traceability.md).

| ID | Approved choice |
|---|---|
| D-01 | C++20 + JUCE 8 + CMake; pinned dependencies; modular separation of GUI, audio engine, DSP, AI analysis, database, search, virtual collections and export |
| D-02 | JUCE Starter, subject to eligibility; personal use, no commercial licensing infrastructure; revisit if the owner decides to commercialise |
| D-03 | **Concept 2 – Modular (dark)**; the application must closely resemble the mockup; centralised theme architecture |
| D-04 | Private, closed-source, personal-use software; no activation, keys, accounts, telemetry, DRM or feature tiers |
| D-05 | macOS 13 Ventura; Apple Silicon first; Intel where practical; never raised silently |
| D-06 | Standalone app built locally, optional DMG; no App Store; updates must preserve all user data |
| D-07 | "SONIC-VAULT" working name, developer identity Twisted Genetics; branding configurable |
| D-08 | Core libraries tested on Windows CI from Phase 1; no Windows app yet |

D-09 to D-20 and C-01 to C-03 were not answered individually; how each is being handled until they are is recorded in the decision register.

## Blocking for Phase 1

| ID | Decision | Options | Recommendation | Why it matters |
|---|---|---|---|---|
| D-01 | Application framework (ADR-0001) | A: C++20 + JUCE 8 + Obj-C++ platform layer; B: Swift/AppKit UI + C++ core; C: Qt 6 | **A** | Real-time audio, custom GUI, Windows without rewrite, reuse of TG code. |
| D-02 | JUCE licence | Starter (free ≤ US$20k annual revenue/funding), Indie (≤ US$300k), Pro, or AGPLv3 (open-source the app) | **Starter now, upgrade when revenue requires** | Closed-source distribution needs a JUCE licence tier (same question as Paula's Revenge). |
| D-03 | GUI direction | Concepts 1–8 or a named combination | Your choice — see [14](14-gui-design-concepts.md) | The formal design specification and Phase 1 UI depend on it. |
| D-04 | Product licence model | Closed-source commercial / open source | **Closed-source commercial** | Sets the dependency licence policy ([06 §3](06-technology-comparison.md)): no GPL/AGPL/NC without a commercial licence. |
| D-05 | Minimum macOS version | 12 Monterey / 13 Ventura / 14 Sonoma | **13 Ventura** | Balances users on older Macs with modern APIs (Core ML, AudioToolbox FLAC, SwiftUI not needed). Confirm against your own machines. |
| D-06 | Distribution channel | Direct download (Developer ID + notarisation) / Mac App Store / both | **Direct download**, design for sandbox anyway | App Store sandbox restricts library access and drag-out; Paula's Revenge CI already notarises. |
| D-07 | Working product name | Keep "Sonic Vault" as codename / choose now | **Keep as codename** | Bundle ID and file extensions (`.svcollection`) can change later without data migration if chosen before Phase 2 release builds. |
| D-08 | Windows timing | Portable libraries on Windows CI from Phase 1 (app later) / Windows app from Phase 1 / macOS only for now | **Portable libraries on Windows CI from Phase 1** | Catches portability problems early at low cost. |

## Needed before the phase that uses them

| ID | Decision | Options | Recommendation | Phase |
|---|---|---|---|---|
| D-09 | Copying a virtual sample between collections (A-01) | Reference (same item, link badge) by default / independent copy by default | **Reference by default; Option-drag = independent copy** | 2 |
| D-10 | Drag-out renders lifetime (B-04) | Pinned in a visible *Rendered* folder until manual clean-up / auto-delete after N days | **Pinned, manual clean-up** | 6 (render path in 3) |
| D-11 | Default transparent time-stretcher (ADR-0004) | Signalsmith Stretch (MIT) / Bungee (MPL-2.0) / buy Rubber Band commercial licence | **Decide after the S-5 listening + measurement spike**; Signalsmith is the default candidate | 3 |
| D-12 | Note naming convention shown in the UI | C3 = MIDI 60 (Ableton, Logic, Yamaha) / C4 = MIDI 60 (scientific) / user preference | **User preference, default C3 = 60** to match Ableton | 1 |
| D-13 | Embedding model shortlist (ADR-0005) | LAION-CLAP (CC0/Apache) vs Microsoft CLAP (MS-PL) evaluated head-to-head; PANNs only if weight terms are confirmed | **Evaluate both CLAPs in Phase 4; ship the better one** | 4 |
| D-14 | Labelled reference set | You label ≈3,000 samples (rapid review tool) / I prepare candidates you confirm / smaller pilot first | **Pilot of 500 first, then 3,000** — accuracy claims depend on it | 4 |
| D-15 | Training data for shipped classifier heads (B-06) | Own synth renders + own recordings + CC0/CC BY only / also licensed third-party data | **Own + CC0/CC BY only** | 4 |
| D-16 | Draft quality targets | Adopt DSP-Lab draft acceptance criteria for the "transparent" profile; character modes get separate targets | **Adopt as draft, revisit with Phase 3 measurements** | 3 |
| D-17 | Bundled vs downloaded ML models | Bundle in the app (bigger download) / download on first use with SHA-256 check | **Download on first use**, with offline "no AI" mode | 4 |
| D-18 | Ableton Link for tempo sync (A-07) | Not included / include with GPL-2.0 (requires open source) / request Ableton's proprietary licence | **Not included for now**; app-level tempo field | 1 |
| D-19 | Reuse code from Paula's Revenge by copying with provenance (no changes to Paula's Revenge) vs. extract shared libraries used by both (requires authorised changes to Paula's Revenge later) | **Copy with provenance now**; consider a shared TG DSP library later as a separate, authorised project | 1 |
| D-20 | Optional features from [03](03-recommended-additional-features.md) to add to scope | Any of F-01 … F-43 | **F-01, F-02, F-10, F-11, F-12, F-20, F-40** as candidates | per feature |

## Confirmations requested (no choice, just "yes")
- C-01: Paula's Revenge and DSP-Lab remain read-only for this project; nothing there was or will be changed without separate authorisation.
- C-02: Third-party commercial sample packs are never committed to the repository and never used to train shipped models.
- C-03: No telemetry or network access by default; model downloads (if D-17) are the only network use and are user-initiated.

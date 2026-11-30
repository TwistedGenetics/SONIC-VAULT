# ADR-0007 — Personal-use licensing and distribution posture

Status: **Accepted** 2026-11-30 (owner decisions D-02, D-04, D-06, D-07).

## Context
Phase 0 assumed a possible closed-source commercial product. On 30 November 2026 the owner stated that SONIC-VAULT is being developed exclusively for personal use, with no current plan to sell or distribute it, while asking that commercial distribution stays possible later.

## Decision
- **JUCE licence:** JUCE 8 Starter tier, provided its eligibility terms are met. Reviewed again only if the owner decides to commercialise.
- **No commercial infrastructure:** no product activation, licence keys, subscriptions, payments, customer accounts, online authentication, trial limits, commercial analytics, telemetry, mandatory cloud services, DRM or licence-tier feature gating. Every implemented feature is available to the owner without restriction.
- **No uploads:** the sample collection, filenames and library metadata are never sent to an external service without the owner's explicit permission. Phase 1 contains no networking code at all.
- **Distribution:** a standalone macOS app built locally, optionally packaged as a DMG. No Mac App Store, no App Sandbox requirement. Developer ID signing, notarisation and update servers are deferred unless needed for reliable personal installation; local builds are ad-hoc signed, which Apple Silicon requires.
- **Data outside the bundle:** the database, analysis results, collections, icons, recipes, pack projects and preferences live in the user's Application Support folder, never inside the app bundle, so replacing the app never touches them. Schema changes are forward migrations that take a backup first.
- **Branding is configuration:** the product name, bundle identifier, company name and data-folder name come from one CMake branding block, so a later rename does not touch architecture.
- **Licence policy unchanged:** dependencies and models stay permissive-first (no GPL, AGPL or non-commercial code or weights without a commercial licence) so that commercialisation is not closed off. A non-commercial component may be proposed for personal builds only with owner approval and must be flagged in the licence register.

## Consequences
- + Less code: no activation, accounts or update service to build and secure.
- + Commercial distribution remains a packaging and licensing exercise, not a rewrite.
- − Some strong models (MERT, Essentia, madmom) stay excluded even though personal use would permit them; revisit with the owner if Phase 4 accuracy falls short.
- − Without notarisation, Gatekeeper asks for confirmation the first time a locally built copy is opened on another Mac.

## Alternatives
Licence-tier feature gating and online activation from the start (rejected: the owner asked for none of it). Using non-commercial models now because use is personal (rejected for now: it would block commercialisation later without a model swap and re-evaluation).

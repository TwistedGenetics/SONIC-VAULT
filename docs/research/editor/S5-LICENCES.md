# S-5: licence review of stretch and pitch-shift candidates (Stream C, Review 02)

Review 02: "Continue licence review … No dependency is approved solely by being named." Nothing here is
added to the build or to `docs/registers/dependency-register.md`. A candidate is added only after the
owner's licence decision and the lead's register entry (CLAUDE.md rule 6). Facts were checked on
2 December 2026; each row names the source and how it was checked.

| Candidate | Licence (as published) | Commercial use in a closed macOS app | Source checked | Notes and blockers |
|---|---|---|---|---|
| Signalsmith Stretch | MIT ("Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd") | yes, with the notice | Qt's attribution page for Signalsmith Stretch 1.0.0 (doc.qt.io), fetched | No licence blocker. Version to pin and its own licence file to be read at import. Recipe example `signalsmith.stretch/1.1`. |
| Bungee (open-source edition) | MPL-2.0 ("Bungee is permissively licensed under the Mozilla Public License Version 2.0") | yes: MPL-2.0 is file-level copyleft (changes to Bungee's own files are published; the app's code is not affected) | github.com/kupix/bungee README, fetched | Bungee Pro is a separate commercial product with "proprietary new algorithms"; its licence terms are not published there, so it needs a quote. |
| Rubber Band Library | GPL v2 or later, or a commercial licence from Particular Programs Ltd (Breakfast Quay) | **only with the commercial licence** (GPL is excluded by CLAUDE.md rule 6; App Store distribution needs the commercial licence) | the library's README (github.com/arthenica/rubberband mirror), fetched | Needs the owner's decision and a purchased licence before evaluation. The GPL source is not linked or measured here. |
| élastique (zplane) | proprietary SDK, commercial licence | only under a licence agreement with zplane | **not checked online in this increment** (from general knowledge; to be confirmed with zplane) | Needs a quote and an SDK licence before any evaluation. |
| AKAIZER | unknown: closed Windows freeware, no published source licence | **blocked** | Paula's Revenge review (PAULAS-REVENGE-REVIEW.md); earlier lead decisions | Blocked until the owner's licence answer. Any "AKAIZER-like" mode would be a reimplementation from a documented algorithm, which also needs that answer. |
| Classic Akai CLASSIC (own implementation) | own code | yes | — | Character mode (S5-CRITERIA.md §2). It needs the documented algorithm or hardware recordings to claim more than "hardware-inspired" (F-10). |
| In-house WSOLA `tg.eval.wsola/1` | own code, test tree only | not a product candidate | — | An evaluation baseline only (S5-EVALUATION-PLAN.md). |

**Proposed order** once licences allow: Signalsmith Stretch, then Bungee open source, measured against
S5-CRITERIA.md. Rubber Band and élastique only after the owner decides to buy a licence.

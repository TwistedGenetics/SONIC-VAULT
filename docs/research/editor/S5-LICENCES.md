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

## Re-check of 14 December 2026 (session of 14 December, Review 03)

Checked again at the publishers where reachable; still nothing fetched, built or registered. Each row
says what was read and how. The pages were read through the session's web-fetch tool, which serves a
stored copy: the date in brackets is that copy's retrieval date as the tool reported it, not always
14 December. "General knowledge" means not read at a source in this session and to be confirmed from
the pinned files at import.

| Candidate | What was read on 14 December | Finding |
|---|---|---|
| Signalsmith Stretch | the repository page (github.com/Signalsmith-Audio/signalsmith-stretch) [copy of 16 Nov 2026], its `LICENSE.txt` (raw file) [13 Dec 2026] and Signalsmith Linear's page [9 Oct 2026] | MIT, "Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd". The README says it uses the **Signalsmith Linear** library for FFTs: a second dependency to register. Linear's repository page states MIT; it is header-only C++11, with optional Accelerate (macOS, on by default in its CMake), IPP and PFFFT back ends, all optional. No release tag was visible on the page: the commit is pinned at import. No licence blocker. |
| Bungee (open source) | the repository page at github.com/bungee-audio-stretch/bungee [copy of 28 Oct 2026] (Review 02 read github.com/kupix/bungee) | MPL-2.0 ("permissively licensed under the Mozilla Public License Version 2.0"). It names its own dependencies: **Eigen** (buffer and vector maths), **PFFFT** (FFT) and cxxopts (the command-line sample tool only). Their licences are not stated on the page; general knowledge: Eigen MPL-2.0 (build with `EIGEN_MPL2_ONLY`), PFFFT a BSD-style (FFTPACK) licence, cxxopts MIT, to be read from the pinned submodules. Every commit to `main` is tagged as a release, so a commit is pinned. Bungee Pro: commercial, no published terms (a quote). No licence blocker for the open-source edition. |
| Rubber Band Library | breakfastquay.com/rubberband/license.html [13 Dec 2026] | Unchanged: GPL-2.0-or-later or a commercial licence from Breakfast Quay / Particular Programs Ltd ("no expiry date, no royalties"; price not on that page). GPL builds cannot be distributed through the macOS App Store. Excluded without the purchased licence (rule 6). |
| élastique (zplane) | licensing.zplane.de/licensing [13 Dec 2026] (first online check) | Commercial, server, in-house and academic licence models; every product has a three-week evaluation period; fees depend on the model and the product and are quoted on request; no published indie option. Needs a quote and an agreement before any evaluation. |
| SoundTouch | Debian's copyright file for the soundtouch package (metadata.ftp-master.debian.org, stable) [date not reported]; the publisher's own licence page could not be fetched | LGPL-2.1-or-later, copyright Olli Parviainen. LGPL is not on the excluded list, but static linking into a closed macOS app carries relinking obligations: owner decision before evaluation (unchanged in substance). |
| AKAIZER | — | Still blocked on the owner's licence answer. |

**Consequence for S-5.** Two candidates have no licence blocker: Signalsmith Stretch (with Signalsmith
Linear) and Bungee open source (with Eigen and PFFFT). Measuring them under S5-CRITERIA.md needs their
code in the test tree, which is a dependency: the lead registers the rows (dependency and licence
registers, evaluation-only, test tree) before they are fetched. Requested in the stream's report of
14 December. Until then no candidate has been measured, the S-5 test keeps failing on the WSOLA
evaluation baseline, and the guard stays 4.0 dB.

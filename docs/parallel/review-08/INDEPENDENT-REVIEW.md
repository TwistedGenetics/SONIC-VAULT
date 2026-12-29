# SONIC-VAULT — Independent Engineering Review 08

**Date:** 29 December 2026  
**Reviewer:** ChatGPT, independent engineering reviewer  
**Reviewed baseline:** D-66 package at `b348816e` on `develop`  
**Correction inspected:** `6cfc4223e23acdd8b8b5cb84f825b84a9381c572`  
**Verdict:** Conditional GO for parallel development of A, B and D.  
**Scope:** Engineering review and development authorisation recommendation, not a release or Mac acceptance sign-off.

This document records the substantive Review 08 requirements already delivered to Jamie in chat. Jamie subsequently accepted proceeding with A, B and D as communicated to Claude. Do not treat that development authorisation as approval for paid builds, merges to main, releases, external licensing commitments, or redesigns.

## 1. Evidence and status

Reviewed [D-66 development package](../package-d66/README.md), [corrections](../package-d66/CORRECTIONS.md), project status/checkpoint and the correction commit's diff. D-65 stereo width passed owner acceptance. The owner reported that Undo followed by Quit still closed without warning; Window menu works. Conflicting versions, deleted edited sample and changed-source warning were not understood or not independently confirmed by the owner: do not claim owner acceptance for those scenarios.

The correction report supplies Linux test evidence, not a new Mac acceptance result. The reported full run was 913 passes out of 921, with four intentional failures and four skipped checks; saved-state runs and sanitizer evidence are limited to their stated scope. The reviewer has not independently executed the candidate. Preserve all previously accepted workflows and the source-audio read-only guarantee.

The core sample manager is substantially accepted in owner tests, including libraries, search, categories, exact duplicate review, organisation, non-destructive editing, slicing, MIDI, Ableton drag-out, Pack Builder and stereo width. Experimental or deferred features are not accepted merely because these workflows are.

## 2. Answers to the eight review questions

| Question | Ruling |
| --- | --- |
| 1. Character and slice stretching first? | Yes. A and B meet the owner's jungle workflow; transparent stretching stays research-only. |
| 2. A3 tolerance of one 16-bit LSB? | Yes, for equivalent quantised PCM references with matching scaling, rounding and clipping; retain independent numerical gates. |
| 3. B3 bit identity and fixed 3 ms fades? | Yes, with explicit pathological-boundary behaviour and preservation of slice attacks. |
| 4. Repeat the Tail in first version? | Yes, provided it passes its own gates; Leave a Gap is default. |
| 5. Recipe 1.1 with immutable points? | Conditional approval; no writes to the owner's real library until rollback safety is proven. |
| 6. D1 resonance mapping, 12/24 dB choices? | Yes, subject to precise digital response and stage-Q specification. |
| 7. One hybrid research run? | Yes, unchanged preregistered S5 T1–T10; no commercial enquiries or purchases without owner approval. |
| 8. SV-ENG-047 Quit change? | Yes in principle; supersedes Review 07 only for undone saved slices whose redo would be lost. Correctness and macOS gates remain. |

## 3. Package A — Classic Akai-style stretch

Approved to start CLASSIC, REVISED and HARD from Twisted Genetics' own Paula's Revenge code with provenance. Exclude AKAIZER until licence clearance. Describe the feature as Classic Akai style, not exact hardware emulation.

- Retain preregistered A1–A9 and V1–V6. Use the stated algorithm IDs, exact output length and deterministic mathematics.
- A3: one 16-bit LSB is appropriate for a comparable quantised reference, with consistent scaling, alignment, clipping and rounding. Record all outliers and causes; do not silently relax a gate.
- Retain A2 independent Python reference, not a translation of the C++ implementation, and 1e-9 full-scale tolerance.
- Retain A4 pitch criterion and report non-convergent fits as ERROR. Any proposed change to this criterion needs independent review before acceptance.
- Verify non-unity ratios, supported sample rates, short inputs, extreme ratios, cycle/end boundaries, level and join behaviour. Verify shared stereo joins, stereo coherence and identical-channel identity.
- Verify output determinism on Linux and macOS, not merely repeat runs on one machine.
- Preserve recipe 1.0 and original sources.

## 4. Package B — Break to tempo by slices

Approved for isolated development of `tg.slicefit/1`. Retain B1–B9 and preregistered held-out tests.

- Preserve bit-identical decoded slice audio up to the fade or the end of its own material, measured at the slice-processing stage independently of other effects.
- Approve the versioned fixed 3 ms fade. Define sample-exact exclusive endpoints and final slice treatment; clamp to available frames. Preserve the initial onset; reject or explicitly handle impossible very-short cases.
- Define zero/region boundaries, duplicate or rounded-colliding markers, overlaps, valid ordering, and maximum slices. Refuse invalid inputs clearly, without partially writing results. Ratio 1.0 bypasses processing, including the last slice, and is bit-identical.
- Both Leave a Gap (default) and Repeat the Tail are approved. Define tail length, forward/reverse traversal, gain decay, fades, turning points and short-slice fallback (or refusal). Tail generation must be deterministic, stereo coherent, without clipping or unintended transients. Preserve gaps and attacks as specified.
- Generated held-out breaks are not a substitute for the owner's real breakbeat listening check; do not claim real-library validation from generated fixtures.

### Recipe 1.1 — compatibility gate

- Store immutable slice points in the recipe; specify source-region coordinates, rate, and mapping across cropping, pitching and time processing. If coordinate combinations cannot yet be verified, refuse those combinations rather than producing misleading output.
- Hash algorithm/version, points, tempo/ratio, tail and all processing parameters; preserve existing recipe 1.0 bytes and hashes.
- Test fallback builds `3e40c8d6` and `44b401ff` against isolated copies. Verify safe refusal on open, save, export, undo and reopen, including startup/restore paths. An older build must not silently overwrite or misrender a newer recipe.
- Existing older binaries cannot be retroactively fixed. If either fallback cannot refuse 1.1 safely, hold B integration and production-library writes. Continue B in an isolated test library/build and propose a safe compatibility design for review. Do not enable 1.1 in the owner's real library until this gate is satisfied.
- No new database version is implied by this approval; any changed migration or compatibility strategy must be reviewed. Preserve original audio. Record A and B decisions in ADRs.

## 5. Package D — Processing

Approve preparation of D1 and D2 specifications. Detailed specifications must receive independent acceptance before stage implementation. D3 may start immediately.

### D1 — Filter

- Approve trapezoidal double-precision SVF, low/high/band/notch modes, proposed Q = 0.5 × 40^r and 12/24 dB choices.
- Specify the prewarped digital analytical response, exact stage/Q behaviour for cascades, and what the slope labels mean for each mode. Keep the 0.01 dB tolerance where meaningful; define a suitable absolute or frequency/attenuation criterion near notch zeros rather than measuring log error at zero.
- Verify resonance/cutoff extremes, supported rates, stability, headroom and clipping, parameter smoothing, stereo behaviour and offline/realtime parity. Address denormals, and avoid locks or allocation on the audio thread.
- Do not change preregistered acceptance thresholds after observing results without independent review.

### D2 — Transient shaper

- Specify the exact fast/slow envelope formulas, attack/release times, linked-channel detection, floor and silence handling, ±12 dB gain bounds, smoothing, latency and headroom.
- Verify stereo linking, near-silence, rapid adjustment, deterministic offline and realtime behaviour, and preservation of transients when bypassed.

### D3 — SV-ENG-018

Proceed with pitch, crop and A/B audio-thread exchanges as proposed. Require 1,000 deterministic exchanges with zero repeated audio blocks. Include rapid changes, loop boundaries and A/B switching; verify timeline correctness, realtime safety and no new audible discontinuities.

## 6. SV-ENG-047 — Undo and Quit

The rationale is valid: before the correction, an editor could follow the library after Undo, become clean, and allow Quit without warning even though Redo would be lost on restart. Normal clean Quit should still close immediately.

Review 07 is superseded **only for the case of undone saved slices whose recovery through Redo would be lost**. Approve a contextual warning in principle. Suggested wording:

> You have undone previously saved slice markers. After quitting SONIC-VAULT, Redo cannot bring them back.

Actions:
- **Restore slices and quit** — restore the relevant saved markers safely.
- **Quit keeping Undo** — retain the current state, knowing Redo will be lost.
- **Cancel** — leave the app and state open.

Use context-appropriate wording for closing an editor rather than quitting the app. This is a proposed improvement to the warning, not approval of unrelated design changes.

The correction diff showed `takenBack` tracking changes in `refreshSliceLinks()`, and restoration loading those earlier markers. It can potentially confuse unrelated marker changes with Undo. Requirements:

- Distinguish actual Undo from other edits; do not silently overwrite newer markers, versions or another editor's work.
- Test multiple editor windows, offset Undo/Redo steps, conflicting versions and changed-source cases. Preserve unrelated edits.
- Examine Undo when the affected editor is not open; document any remaining global Redo persistence limitation. Do not claim this fixes general undo persistence.
- Confirm Save/restore, discard/keep Undo, Cancel, restored state after restart, and normal clean Quit/Close. Convert the restart diagnostic into explicit automated assertions.
- Verify delayed Undo-to-Quit paths as well as immediate paths on macOS.
- Keep SV-ENG-047 open until Mac verification succeeds.

## 7. Remaining corrections

- SV-ENG-046: verify actual macOS focus behaviour, including immediate keystrokes before the 100 ms timer runs; no input leakage into a covered field. Linux evidence is not Mac acceptance.
- SV-ENG-045: retain unresolved; diagnostic instrumentation is not a reproduced or corrected defect.
- Retain monitoring of SV-ENG-040 and SV-ENG-041.
- Explicitly report all failed, skipped, intentional-failure and unverified checks. No unsupported claims of acceptance.

## 8. Packages C and E

C follows A and B. Prepare the manual bars-to-BPM, bar grid, slice/kit export and MIDI groove workflow as specified in D-66. Retain independent MIDI parsing and renderer readback criteria. Do not enable short-loop tempo automatically.

E may undertake one controlled preregistered hybrid investigation under unchanged S5 T1–T10 criteria. If it fails, stop and present options; it must not delay A, B or D. No supplier contact, purchase, licensing commitment or commercial enquiry is authorised without Jamie's explicit approval.

## 9. Development and integration instructions

- Proceed with A, B and D in parallel. Do not stop for routine engineering choices covered by this review.
- Keep separate development branches, integration checkpoints and provenance. Protect approved designs, functionality and all original audio and metadata.
- Do not enable unsupported experimental features or write unverified recipe versions into owner libraries.
- Complete local/Linux verification before requesting paid Mac work. Return one consolidated evidence package for independent review before asking for one consolidated Mac build. Owner approval remains required for paid builds, release and deployment.
- Escalate genuine design changes, compatibility risks, failed gates and owner decisions. Do not silently weaken criteria or omit failures.
- Limit next owner acceptance to new or materially affected functionality: Classic Akai-style stretch; real breakbeat tempo matching and tails in Ableton; filter and shaper; corrected Quit behaviour. Previously accepted workflows need not be retested by Jamie unless affected by a change. Automated regression coverage remains necessary.

**Current owner action:** No new download or testing is required before development begins. The development GO is not a release sign-off.

# SONIC-VAULT status

**Checkpoint (resume from it):** [docs/parallel/CHECKPOINT.md](docs/parallel/CHECKPOINT.md), 25 December 2026, D-64. The owner's retest and Review 05: ([record](docs/parallel/review-05/INDEPENDENT-REVIEW-D61-OWNER-RETEST.md)).
Everything this file said before 24 December is kept word for word in [STATUS-ARCHIVE-2026-12-24.md](docs/parallel/STATUS-ARCHIVE-2026-12-24.md); its open items still stand unless a register closes them.

## Now
- Milestone: 0.2.0 Integrated Beta Test 1. Engineering test build `1c54aa3e` on `integration/2026-12-14` (draft PR #15), Mac run 284, DMG SHA-256 `678e858c…83e51d0`, schema 14: [DELIVERY-D61.md](docs/beta/0.2.0-test-1/DELIVERY-D61.md).
- **Owner's retest, 24 December: 20 of 24 pass, 3 fail (all stereo width), 1 not tested** (folders opening by themselves during a drag). Fallback build: `3e40c8d6` (48 of 49).
- **Cycles D-62 (workflows, width) and D-63 (Review 06: blocker, seven decisions, seven findings) are built and tested on Linux:** first without a Mac build. Review 07 passed them on that evidence. Its narrow checks are done (D-64): **Mac acceptance build `44b401ff`**, run 285: [DELIVERY-D65.md](docs/beta/0.2.0-test-1/DELIVERY-D65.md). Checks: [NARROW-CHECKS.md](docs/parallel/review-07/NARROW-CHECKS.md).

## Implemented, awaiting review (built and tested by Claude; not accepted)
- Width heard while dragging, equal-gain exchange (ADR-0038), root note in render settings (ADR-0037): conditional rulings in Review 05, sections 3 to 5.
- D-63: saved state, Space, Window menu, packs (empty folders, once, missing sources, depth), mono output, stereo notice, SV-ENG-031 to 039. D-64: newer version saved elsewhere, SV-ENG-042 to 044. D-62: plus buttons, pack export of dividers and folders, destination tree, way to the original, storage, opening during a drag, playback on entering the editor.
- Docked editor, waveforms of edited samples, two lists in one model, SV-ENG-013 to 024: [DEFECT-REGISTER.md](docs/beta/0.2.0-test-1/DEFECT-REGISTER.md).

## Open items (outstanding)
- **The question about unsaved changes (blocker of Review 06, SV-ENG-032)** is corrected with red and green tests; Review 07: pass; passes on GitHub's Mac too. Open, cause not known: **SV-ENG-045 (Mac, once: a click in the list gave no sound)**, SV-ENG-040 (list of 5,000 folders at times over 50 ms), SV-ENG-041 (steps heard while Width moves quickly).
- **SV-BETA-002 stereo width: OPEN** until the owner's retest. Reproduced and corrected on Linux: the original was heard under the editor. Not explained: pitch passed. The formula stays.
- Save & Add self-test: 98 of 113 in run 284; corrected; 155 of 155 in run 285. Windows, Linux and sanitizer jobs last ran on `b576c818`, not on the final code.
- SV-ENG-018 (rare repeat of about 0.01 s on pitch, crop, A/B). Four intended test failures stay failing. Off until reviewed: short-loop tempo, mono export, length-preserving stretch, formants.
- Older defects, search gates and limits: [known-issues.md](docs/registers/known-issues.md), `docs/beta/0.2.0-test-1/KNOWN-LIMITATIONS.md` (on `integration/2026-12-14`), the archive.

## Waiting on
- **Jamie:** which sample and output device for the width test; screen and interface size; a "drum kit / instrument" line in the export window; new reference pictures (new window, search, Analysis, wording); side meter and peak warning for width; **the acceptance test of the Mac build `44b401ff`** ([list](docs/beta/0.2.0-test-1/OWNER-ACCEPTANCE-D65.md), width first); repository visibility (recorded wish: private; it is still public); the unanswered questions of the [owner packages](docs/parallel/owner-package-2026-12-22/README.md).
- **ChatGPT:** the rest of [Review 05](docs/parallel/review-05/README.md) (similarity length rule, ADR-0034 to 0036, two-list model), Review 04, ADR-0028 to 0032.

## Accepted (last 5)
- Owner, 24 December: layout, dividers, nested folders, PNG icons, dragging, moving, copying, persistence. Save & Add, reopening, dragging edited audio to Groups. Pack name, folder and ZIP export, Finder folders.
- Owner, 23 December: 48 of 49 checks on `3e40c8d6` ([ACCEPTANCE-REGISTER.md](docs/beta/0.2.0-test-1/ACCEPTANCE-REGISTER.md)). ChatGPT, 24 December: the width formula.

## Decided (all: [decision-register.md](docs/registers/decision-register.md))
- Jamie: D-59 to D-65; the Collections tab stays; the [four workflow designs](docs/parallel/review-05/owner-approved-designs/README.md) of 24 December (direction only; no build authorised).
- ChatGPT: short-loop tempo stays off; the fine-cents proposal is not adopted yet; wider slice sensitivity only as a new method version.

## Standing restrictions
- [CLAUDE.md](CLAUDE.md), AGENTS.md, handover §8 and the [owner instructions](docs/parallel/owner-instructions/). No merge into `main`, no beta or release without Jamie; nothing runs on his computers; source audio read-only; no baseline replaced; Paula's Revenge, DSP-Lab and TG-Development not modified.

## Next
1. Jamie's test, width first. 2. ChatGPT's review of the delivery. 3. SV-ENG-045 and 046, with what he finds. Another Mac build needs a new yes.

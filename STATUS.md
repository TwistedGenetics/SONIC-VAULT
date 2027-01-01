# SONIC-VAULT status

**Checkpoint (resume from it):** [docs/parallel/CHECKPOINT.md](docs/parallel/CHECKPOINT.md), 31 December 2026, D-77. The owner's retest and Review 05: ([record](docs/parallel/review-05/INDEPENDENT-REVIEW-D61-OWNER-RETEST.md)).
Everything this file said before 24 December is kept word for word in [STATUS-ARCHIVE-2026-12-24.md](docs/parallel/STATUS-ARCHIVE-2026-12-24.md); its open items still stand unless a register closes them.

## Now
- Milestone: 0.2.0 Integrated Beta Test 1. Owner-tested build `44b401ff` = `integration/2026-12-14` (draft PR #15), run 285, schema 14: [DELIVERY-D65.md](docs/beta/0.2.0-test-1/DELIVERY-D65.md). Fallback build: `3e40c8d6` (48 of 49).
- **Owner's test of `44b401ff`, 28 December: 13 pass (stereo width among them), 1 fail, 3 deferred** (conflicting versions, deleted edited sample, changed source: automated evidence only). His failure, SV-ENG-047 (Undo, then Command-Q: saved slices lost without a question), and SV-ENG-046 are corrected on `integration-work/d66-lead`, `6cfc4223`, Linux only: [CORRECTIONS.md](docs/parallel/package-d66/CORRECTIONS.md).
- **[Review 09](docs/parallel/review-09/INDEPENDENT-REVIEW.md), accepted by Jamie (D-69): conditional GO to ask him for one diagnostic Mac build, without package B. [Preflight](docs/parallel/preflight-d69/README.md) done: `e8ccb518`.** A and D are in the joint candidate `integration-work/d66-lead`; B is held, switched off. [Requirements](docs/parallel/review-09/REQUIREMENTS.md), [roadmap](docs/registers/roadmap.md), [features against code](docs/registers/feature-status.md).

## Implemented, awaiting review (built and tested by Claude; not accepted)
- Width heard while dragging, equal-gain exchange (ADR-0038), root note in render settings (ADR-0037): conditional rulings in Review 05, sections 3 to 5.
- D-63: saved state, Space, Window menu, packs (empty folders, once, missing sources, depth), mono output, stereo notice, SV-ENG-031 to 039. D-64: newer version saved elsewhere, SV-ENG-042 to 044. D-62: plus buttons, pack export of dividers and folders, destination tree, way to the original, storage, opening during a drag, playback on entering the editor.
- Docked editor, waveforms of edited samples, two lists in one model, SV-ENG-013 to 024: [DEFECT-REGISTER.md](docs/beta/0.2.0-test-1/DEFECT-REGISTER.md).

## Open items (outstanding)
- **The question about unsaved changes (blocker of Review 06, SV-ENG-032)** is corrected with red and green tests; Review 07: pass; passes on GitHub's Mac too. Open, cause not known: **SV-ENG-045 (Mac, twice: a click in the list gave no sound)**, SV-ENG-040 (list of 5,000 folders at times over 50 ms), SV-ENG-041 (steps heard while Width moves quickly).
- Windows, Linux and sanitizer jobs on GitHub last ran on `b576c818`, not on the final code.
- **Failing gates (they stay failed):** Classic Akai A4 and A6; the new L1 and L3; slices to tempo B5 on dense breaks. SV-ENG-047: automatic checks passed on the Mac (runs 286, 287), owner's test to come. SV-ENG-049: passed on the Mac in run 287, the reviewer closes it. **SV-ENG-053** (pitch change, then Akai Revised, on a Mac) is corrected in `0b38ae2c`, Linux only. SV-ENG-018 is corrected on Linux, still in the owner's build. Four intended test failures stay failing. Off until reviewed: short-loop tempo, mono export, length-preserving stretch, formants.
- Older defects, search gates and limits: [known-issues.md](docs/registers/known-issues.md), `docs/beta/0.2.0-test-1/KNOWN-LIMITATIONS.md` (on `integration/2026-12-14`), the archive.

## Waiting on
- **Jamie:** the short checklist for `480edb50`, with the look of the Classic Akai controls; screen and interface size; a "drum kit / instrument" line in the export window; new reference pictures (new window, search, Analysis, wording); side meter and peak warning for width; repository visibility (recorded wish: private; it is still public); the unanswered questions of the [owner packages](docs/parallel/owner-package-2026-12-22/README.md).
- **ChatGPT:** the rest of [Review 05](docs/parallel/review-05/README.md) (similarity length rule, ADR-0034 to 0036, two-list model), Review 04, ADR-0028 to 0032.

## Accepted (last 5)
- Owner, 28 December: stereo width (SV-BETA-002 closed), Window menu, Groups, folders opening during a drag, pack export, persistence.
- Owner, 24 December: layout, dividers, nested folders, PNG icons, dragging, moving, copying, persistence. Save & Add, reopening, dragging edited audio to Groups. Pack name, folder and ZIP export, Finder folders.
- Owner, 23 December: 48 of 49 checks on `3e40c8d6` ([ACCEPTANCE-REGISTER.md](docs/beta/0.2.0-test-1/ACCEPTANCE-REGISTER.md)). ChatGPT, 24 December: the width formula.

## Decided (all: [decision-register.md](docs/registers/decision-register.md))
- Jamie: D-59 to D-77; the Collections tab stays; the [four workflow designs](docs/parallel/review-05/owner-approved-designs/README.md) of 24 December (direction only; no build authorised).
- ChatGPT: short-loop tempo stays off; the fine-cents proposal is not adopted yet; wider slice sensitivity only as a new method version.

## Standing restrictions
- [CLAUDE.md](CLAUDE.md), AGENTS.md, handover §8 and the [owner instructions](docs/parallel/owner-instructions/). No merge into `main`, no beta or release without Jamie; nothing runs on his computers; source audio read-only; no baseline replaced; Paula's Revenge, DSP-Lab and TG-Development not modified.

## Next
1. **Jamie tests the diagnostic build `3e6890be`** ([delivery](docs/beta/0.2.0-test-1/DELIVERY-D78.md), [one checklist](docs/parallel/review-14/ACCEPTANCE-NEXT-MAC.md)). No further paid run without a new yes. 2. For ChatGPT, nothing urgent: [queue](docs/parallel/REVIEW-QUEUE.md) (SV-ENG-053 on the Mac, slices, Phase 1). 3. Beside it: [package 1 of the plan](docs/parallel/ROADMAP-PLAN.md). 4. Jamie, when he likes: hits in four breaks, stretched or lossy, new reference pictures.

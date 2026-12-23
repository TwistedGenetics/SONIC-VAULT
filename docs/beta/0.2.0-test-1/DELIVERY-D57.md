# Delivery of the corrective round (D-57, section 10)

**DRAFT until run 280 has finished.** An engineering test build, not an approved beta. Nothing was merged into `main`, no beta branch was made and
nothing was run on the owner's computers.

| # | Item | Where |
|---|---|---|
| 1 | Defect register | [DEFECT-REGISTER.md](DEFECT-REGISTER.md) |
| 2 | Root causes | [ROOT-CAUSES-D57.md](ROOT-CAUSES-D57.md) |
| 3 | Commits | Candidate `3e40c8d6` on `integration/2026-12-14`, from the owner's build `36039673`. Per entry: item 2 and `fixes/<ID>.md` in the candidate |
| 4 | Regression results | Section 1 below |
| 5 | DSP-Lab | `DSP-LAB-VERIFICATION.md` in the candidate; section 1 |
| 6 | Migration and recovery | `MIGRATION-EVIDENCE-D57.md` in the candidate; section 2 |
| 7 | Checkpoint and roadmap | [CHECKPOINT.md](../../parallel/CHECKPOINT.md); section 5 |
| 8 | Mac DMG and SHA-256 | Section 3 (after run 280) |
| 9 | Focused retest | `OWNER-RETEST-CHECKLIST.md` in the candidate |
| 10 | Open decisions and limits | Section 4; `KNOWN-LIMITATIONS.md` in the candidate |

## 1. Regression results

Linux, cloud workspace, 23 December 2026, build `b38a2244` (product code of the candidate, except that the x of a filter and the "+N" menu now use one
function, `TopBar::removeFilter`, with the same behaviour; the app checks below were repeated with it at four screen sizes).

| Check | Result |
|---|---|
| Full suite, 827 tests | 4 fail, the intended ones; 4 skipped by design of this workspace |
| App self-tests | editor 149, integration 122, similarity 98, selection 69, export 47, MIDI 7: 0 failed |
| Space and Return, 13,012 files, 8 runs | 0 failed |
| DSP-Lab, algorithms and limits unchanged | 122 pass, 4 fail; reference 76 pass, 2 fail; the 6 are explained in the report |
| ThreadSanitizer, AddressSanitizer | no report (scan and editor work; see `fixes/`) |
| Reference screens | 5 of 7 pass; `main-grid-search` and `main-grid-analysis` await the owner's approval of the new look |

macOS, Windows, and Linux in CI: after run 280.

## 2. Migration and recovery

A library made by the owner's build, opened by the new one: schema 14 before and after, no value the person set was lost or changed, source files
identical byte for byte, six forced stops during the first start end in the same state, and going back to the old build works. Not covered: the
owner's real library.

## 3. The Mac build

After run 280.

## 4. Open

- **Owner:** the new look of three screens (search, Analysis, wording) as reference; whether the measured pitch should win over a stored C3
  when they disagree; whether a MIDI input switched off stays off after a restart; whether double-clicking the original after Save As should open the original.
- **Independent reviewer:** Review 04; short-loop tempo (007, built and off); the similarity length rule; slice sensitivity; the DSP-Lab
  report; ADR-0034, 0035 and 0036.
- **Not proven:** 018 and 002 are corrected, but the owner's exact cases were not reproduced; 015 has no defect found and needs the owner's Mac.

## 5. After the retest

Corrections from the retest only; then, if the owner approves a specific candidate, `beta/0.2.0-integrated-test-1` is created from it (D-58, item 1).

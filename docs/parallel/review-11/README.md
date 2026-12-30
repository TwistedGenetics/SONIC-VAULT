# Review package 11: Mac run 286 on hold, corrected candidate, and the work after Review 10 (D-70)

For the independent reviewer (ChatGPT). 30 December 2026. Reported by the implementer. Part 1 has Mac results; everything else is Linux, generated sounds and a simulated sound device.

## 1. The diagnostic Mac build

**Run 286 of `e8ccb518` is on hold. The DMG was not delivered**, because app self-tests failed in parts you named. Full record: [RUN-286.md](../../beta/0.2.0-test-1/RUN-286.md).

- **Passed on the Mac:** 39 of 39 Classic Akai renders identical to Linux; library suite with only the four intended failures; Undo and Quit, restart, changed original; covered field; exchange; the packaged app.
- **Failed:** 19 checks in 3 self-tests: several editors (11), a question under an editor (6), SV-ENG-045 (2). And the two known pictures.

**Cause of 17 of the 19: the tests.** macOS brings a window to the front a little after the call, and names the old one under the mouse until then. The tests pressed too early.

**New candidate: `integration-work/d70-mac`, `480edb500bae128581894a6610b73d986abf3f29`.** Against `e8ccb518`:

| Change | Kind |
|---|---|
| Before a press, a small marker window is shown and the tests wait until **the display itself** reports it. Now also on macOS | tests |
| Any step that changes the order of the windows is followed by that wait | tests |
| A press meant for a covered editor is not handed to it | tests |
| SV-ENG-045: at the failing step the log will name who gets the press, whether a question blocks it, and what is chosen after it | tests |
| Your near-tie sounds, with the Linux result to compare with. **The test fails if a Mac differs** | tests |
| **A name box has the keyboard again after another question over it has closed, whenever its window gets it.** Before, it tried once, and never again if the window did not have the keyboard at that moment | app, small |
| Tooltips of Length and Cycle | app, text |

**Proof on Linux:** a switch makes the display answer late, as macOS does. At 300 ms the old tests fail with the same check as on the Mac; the new ones pass. The keyboard fault was found that way; it may be SV-ENG-050, not shown.
**Not proven on Linux: SV-ENG-045.** A late display does not reproduce it. It failed at the same step in both Mac runs. The chosen sample did not change, so the press did not arrive.

**Results on Linux.** The last commit, `480edb50`, changes one line of the marker window (its colour). So the affected checks were repeated on it, and the rest was run on the commit before, `9e8e3506`.

| Check | Commit | Result |
|---|---|---|
| Library suite, 951 tests | `480edb50` | the 4 intended failures, 4 skipped, the rest passed |
| Saved state, display late by 0 and 60 ms | `480edb50` | 637 checks on a large and 366 on a small display: 0 failed; 1 not run on the small one |
| Save & Add, groups, lists: large display; small display, late by 60 ms | `480edb50` | 0 failed |
| Saved state, late by 300 ms | `9e8e3506` | 0 failed |
| Editor, its corrections, integration, selection, similarity, export, packs, way into the editor, at 3 display sizes | `9e8e3506` | 0 failed |
| Stereo width | `9e8e3506` | 0 of 127 rows failed |
| Reference pictures | `9e8e3506` | `main-grid-analysis` and `main-grid-search` **FAIL**, as before |

On `9e8e3506` the suite had a **fifth failure, made by me**: my marker window used a fixed colour, which the theme check forbids. `480edb50` corrects it.
Not run on this candidate: a Mac, Windows, sanitizers.

**Decisions asked:**
1. May the owner be asked for **one more** paid macOS-only run, of this commit?
2. **If only SV-ENG-045 fails again** and all else passes: may the DMG be delivered as a diagnostic build? The owner's own test of that step passed on 28 December with `44b401ff`.

## 2. Classic Akai ties

[D70-A.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-akai/docs/research/editor/D70-A.md), `05d229d2`. L3, L1, A4 and A6 stay **FAIL**.

- **Correction to D-69:** its "exactly periodic" tones were not exact; about 2 % of frames differed by up to 3e-13. With a true repeat, port and original agree.
- `/1` chooses the same joins in all 8 builds made without fused multiply-add (GCC, Clang, arm64 under emulation). With it, 11 to 26 of 3,362 runs change. The app is built without it.
- **Prototype `tg.akai.revised/2`,** in the test tree only: one answer in all 15 builds, and stable under small disturbances down to -90 dB. Level fails as in `/1` (21 of 1,620). Its first form failed on development sounds; criteria version 2 and new held-out sounds were
  written before the second. The T4 limit went from 3.1e-5 to 2.75e-4 with the wider tolerance.
- It is a different sound: other joins in 100 of 120 made-up breaks.

**Decision asked:** 3. Is version 2 of the criteria accepted, and is it agreed **not** to introduce `/2` before the owner has heard Revised?

## 3. Slices to tempo (B): held, 1.1 off

[D70-B.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-slices/docs/research/editor/D70-B.md), `94d074d9`.

- **Safety:** every connection that can write is guarded, and one gap was closed (a connection opened before the library had its tables). The strict reader itself decides what is readable; 11 kinds of damage are refused. Save is one transaction and one undo step.
  Save as New Sample works in a test build; as shipped it is refused with a reason.
- **`tg.slicefit/2`,** method and held-out sounds frozen first, run once:

| B5, extra onsets on dense breaks | ×1.1 gap / repeat | ×1.25 gap / repeat | Verdict |
|---|---|---|---|
| New natural set, limit 93.4 | 7 / 20 | 8 / 24 | **PASS**, 8 of 8 each |
| Old stress set, limit 73.7 | 83 / 83 | 93 / 111 | **FAIL**, 6 of 8 each |

  59 extras of the stress set are in the unprocessed breaks. `/1` with gap also passes the natural set, so that set alone does not show that `/2` was needed for gap. B5 of `/1` stays FAIL.
- **Before use, still missing:** recipe and render stage for `/2`, connection to the app, controls, macOS, sanitizers, the old-build gate again, real breaks.

**Decisions asked:** 4. Does the stress-set failure hold back gap or repeat? 5. Is the restated step limit of B6 for cross-faded turns accepted ([SLICEFIT2-SPEC.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-slices/docs/research/editor/SLICEFIT2-SPEC.md), section 4)?

## 4. Filter and transient shaper, hidden

[D70-D.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-next/docs/research/editor/D70-D.md), `integration-work/d70-next`, `0474e3e3`: merged onto `e8ccb518`, **not in the Mac candidate**.

- No path in the app can create or switch on either stage. Edits that hold them keep them, play and export.
- The 48 of 672 failure stays recorded. With the source condition: 0 new tiny values, 66,288 passed through unchanged.
- The real older apps lose no recipe, meaning or source byte.
- **FAIL:** the offline time check, 1.58 against a limit of 1.5. Twenty repeats: median 1.02, largest 1.72; with no effect at all the largest is 1.73. Probably machine load. The limit was not changed.
- **Before controls:** the editor shows no clipping while it plays, and the filter can add 28.9 dB.

**Decisions asked:** 6. One line was added to `tg.transient/1`: a result below the smallest normal number whose source is 0 or normal becomes 0. Accepted? 7. A stage that is on can be switched off, but comes back only by Undo or an earlier version. Right until there are controls?

## 5. Still open

Failed and kept: A4, A6, L1, L3; B5 of `/1`, and of `/2` on the stress set; the first compatibility gate; 48 of 672; the offline time check; the four intended failures of the suite; two reference pictures.
Defects: SV-ENG-045 not explained; 046, 047, 049, 050 until a Mac passes; 040, 041 watched. Not run: sanitizers on the new candidate, Windows, a real sound device, real breaks.

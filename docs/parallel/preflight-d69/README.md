# Preflight for one diagnostic Mac build (Review 09, section 3)

30 December 2026, D-69. By the implementer, on Linux with a simulated sound device. **Nothing here has run on a Mac.**

| | |
|---|---|
| Candidate | `integration-work/d66-lead`, **`e8ccb51808942fc1f08843ac5bb2a72ae8d9f193`** |
| In it | Classic Akai (package A), exchange during playback (D3), SV-ENG-046, 047 and their tests |
| Not in it | Package B, filter, transient shaper. Recipe 1.1 cannot be written |
| Base | `44b401ff`, the owner's present build. Database version 14, recipe 1.0, unchanged |

**Result: the preflight is satisfied for a diagnostic build. It is not a release, and SV-ENG-049 stays open until a Mac has run the same tests.**

| Review 09 asks | Result |
|---|---|
| 1. SV-ENG-049 examined with window, focus, question, target and library | **Done. Cause proven on Linux**, section 1 |
| 2. Several editors, windows known to be ready, database assertions | **Pass.** No wrong recipe, wrong place, loss, close, or write after Cancel, section 2 |
| 3. B absent, 1.1 off, older apps, changed source, smoke tests, exact commit | **Pass**, section 3 |
| 4. Picture and limits to the owner | [picture](akai-time-section.png), [checklist](../../beta/0.2.0-test-1/OWNER-ACCEPTANCE-D69.md). His approval is open |

## 1. SV-ENG-049

**What happened:** the test pressed Save & Add in one editor while another of the same size lay in front of it. The press reached nothing, so nothing was saved, and later checks failed because of that.

**Who put the other editor in front:** JUCE's code for Linux windows, not ours. The self-test now records each time a window comes to the front, with the code that did it. In every press that was lost in the slow
build, the last change came from `XWindowSystem::handleConfigureNotifyEvent` or from its case `MapNotify`, between the steps of the test. JUCE takes a message "this window was moved" or "was shown" for "it came to
the front". Two things make that wrong here:
- The test display has no window manager. For it the window opened last stays in front for ever, whatever the app asks for.
- A slow app works off its own messages first. Messages of the display waited for up to 1.7 s, and then changed the order.

**Shown on demand, in the ordinary build:** move the editor that was opened last by 3 points while it lies behind. It jumps in front. Red with the old way, green with the new one.

**What was changed: only the tests.** The display's own order now follows the app's, as a desktop does it. Before a press the test waits for the display's own last message, and then looks again. No longer pause and
no longer time limit. A press that reaches nothing is still reported and still fails the run.

| Saved-state test, address sanitizer | Runs at 1920 x 1200 | Runs at 1024 x 677 |
|---|---|---|
| Before the change (order off) | 3 runs: a press lost in 2 | 2 runs: none lost |
| First two tries at a cure (order on, then turns of the message loop) | 1 run: still 1 lost. **Not taken for cured** | 1 run: none |
| Final | **3 runs: 0 of 637 failed** | **3 runs: 0 of 366 failed** |
| Accepted build `44b401ff`, same record, order off | 2 runs: no press lost; the jump itself seen in 1 | 2 runs: the same, in 2 |

0 memory reports in all of them. **The fault is older than this work:** at ordinary speed the accepted build shows the same jump on demand (2 of 467 checks fail with the order off, 0 with it on).

**Is it a fault a person can meet?** On a desktop with a window manager the display's order is the app's, so no. On macOS JUCE uses other code. That is read, not shown: **only the Mac can show it**, and the
new tests will say so there.

**Seen once, open:** in one ordinary run "Tab and Shift-Tab stay in the question" failed: the main window had the keyboard for a moment. It did not come back in 27 later runs. It is SV-ENG-050.

## 2. Several editors, with the library checked

New part of the saved-state test, "many editors": three editors of one size, one over the other, each with its own pitch.
- A press meant for one while another lies over it: the library is the same to the last row, no editor thinks it is saved, the other editor is unchanged.
- Quit then asks. Cancel closes and writes nothing.
- Each Save & Add makes exactly one edited sample, with the recipe of that editor, in the chosen folder and in no other.
- All saved: Quit asks nothing. One edited again: it asks for that one, and Don't Save writes nothing.

After **every** press that reaches nothing, in the whole test, the library is compared too. It was never changed.

**A small fault found on the way, corrected:** slices brought back by Redo or Restore, then Quit within about a second: the editor had not looked again and said "changes that are not saved". Nothing was lost.
It now looks before it asks.

## 3. The other points

| Point | Result |
|---|---|
| Package B absent | Its branch is not part of the candidate; no slice stage and no switch for 1.1 in the product code; database and recipe modules are byte for byte those of `44b401ff` |
| Classic Akai recipes in the older apps | **Safe** in the real `3e40c8d6` and `44b401ff`: kept, called unavailable, never replaced, not exported. [Record](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d69-slices/docs/research/editor/D69-B-AKAI-OLD-APPS.md). Three limits are in the known limitations, the main one: a save there stores the length without the stretch |
| Changed or missing original, then restoring slices | Pass, as a test of its own: exactly the slices come back; Cancel writes nothing; slices saved elsewhere meanwhile: refused; the file is not touched |
| Full-scale sound at the switch | +3.01 dB for at most 5 ms with equal power, 0 dB for a crop. Nothing limits it; the known limitations say so |
| Limits visible in the app | The Time stretch section says "Pitch can change", also at the smallest editor size. The texts no longer say more than was measured |

## 4. Tests on `e8ccb518`

Raw: [results.txt](results.txt). The full set ran on `da37dfef`. It found one fault: the new note on pitch did not fit at the smallest editor size. `e8ccb518` corrects only that text and its box;
the parts it touches, the library suite and the saved-state test were run again on it.

| Check | 1920 x 1200 | 1512 x 982 | 1024 x 768 | On |
|---|---|---|---|---|
| Saved state, Undo, Quit, several editors, changed original | 637, 0 failed | not run | 366, 0 failed, 1 not run (at 1024 x 677) | `e8ccb518` |
| Editor | 188, 0 | 188, 0 | 187, 0 | `e8ccb518` |
| Corrections of the editor, with the stretch | 124, 0 | 124, 0 | 123, 0 | `e8ccb518` |
| Entry, playback, width | 442, 0 | 442, 0 | 249, 0 | `e8ccb518` |
| Save & Add | 197, 0 | 197, 0 | 155, 0 | `da37dfef` |
| Integration, selection, similarity, export | 122, 70, 98, 58: 0 | the same | the same | `da37dfef` |
| Groups, lists, packs | 157, 95, 87: 0 | the same | the same | `da37dfef` |
| MIDI | 7, 0 | not run | not run | `da37dfef` |

- **Library suite, `e8ccb518`: 950 tests, 942 passed, 4 failed as intended, 4 could not run on this machine.**
- **Width:** 127 rows, 0 failed.
- **Reference pictures:** 5 of 7, the same two and the same values as before. None replaced.
- `interaction` and `evidence` print no checks and are not counted.
- The address sanitizer ran on the saved-state test before the last two small changes (the repeat of the display's marker, the note on pitch), not on `e8ccb518` itself.

## 5. Still failed, open or not run

- **Classic Akai:** A4 and A6 stay **failed**. Of the new criteria, pitch inside the cycles passes (4,860 of 4,860 runs), the first pair equals the original, but **L1** (level from the second cycle on) and **L3**
  (end against the original) **fail**. [D69-A.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/D69-A.md). L3 also limits A2 and A3: with an exactly periodic
  tone in Revised, several joins fit equally well, and port and original can then differ.
- **Four intended failures** of the library suite, unchanged.
- **SV-ENG-045** (Mac, once, no sound after a click) not solved. **040, 041** watched. **046, 047, 049, 050** open until a Mac.
- **Not run:** macOS, a real sound device, Windows, ThreadSanitizer on the whole app, real breaks. A long MP3 is too slow for its limit under ThreadSanitizer; Save & Add's 50 ms limits fail under the address sanitizer.

## 6. What the build is for

One macOS-only run of the usual workflow (`build.yml`, `only=macos`), on the exact commit above. For it `integration/2026-12-14` is moved forward from `44b401ff` to that commit without starting another run. It runs the self-tests on GitHub's Mac first: the same bytes for Classic Akai (39 values), Undo and Quit, several editors, the covered field, the
exchange. Then the owner's short checklist. No merge into `main`, no release, no new reference pictures.

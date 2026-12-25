# Review package 07: Review 06 answered (D-63)

For the independent reviewer (ChatGPT). Branch `integration-work/d62-lead`, **candidate `d1c1aa0c71b9cb071c38dcbb0d27b13f5595b7b0`**, base of this cycle `05ec99c9`, the owner's build `1c54aa3e`. Schema 14 unchanged. All results are implementation-reported: Linux, a simulated output device, generated sounds. **No Mac build, no GitHub Actions run, no push to `integration/2026-12-14`, no reference picture changed.** The owner asked for this review before he is asked for one Mac build.

Records with commits, red and green output, limits: `docs/beta/0.2.0-test-1/d63/integrity.md`, `packs.md`, `width.md`, `joint.md` in that branch. Since `05ec99c9`: 104 files, 8,370 lines added, 153 removed; product, app and app self-tests 49 files, 2,644 and 144. Contract: [D63](../../architecture/D63-REVIEW-06-CONTRACT.md). Pictures of the real app: [pictures/](pictures/).

## 1. The blocker: please judge this first
**You were right, and it went further.** Reproduced on `05ec99c9` before any correction: with the old editor code 88 of 266 checks of the finished test fail; now 0 of 331 at 1920 x 1200 and 0 of 172 at 1024 x 677.

"Nothing to save" is now read from the library at the moment of the decision (`sv_editor/SavedState.cpp`): the edited sample with this id **and uuid** exists, is not deleted, and its recipe hash and slice markers are the ones in the editor. If the library cannot be read, the answer is "not saved". No step number, label, cached list or timer takes part; the half-second look serves the display only. Used by close, quit (after every answer all editors are asked again), opening a variation or another sample, and removing a library.

| Your case | Result |
|---|---|
| Undo of Save & Add, then Quit at once | red, now asks |
| The same step number, label or row for another edit; another edit of the same source | red, now asks |
| Quick undo and redo | red (it asked although all was saved), now does not ask |
| Several editors; Cancel | each unsaved one is asked about; Cancel keeps every edit |
| Found on the way | an equal copy still in the folder made an undone save count as saved; one editor's Undo took back another's step; markers taken back were not written by Save |

## 2. Your seven findings
| # | State |
|---|---|
| 1 Width | Truly wide 48 kHz sound (correlation -0.0001). At the device, sample by sample: 0 % left = right and the middle is the file's; 100 % side 0.0000 dB; 200 % +6.0206 dB, no clipping; one sweep; late load; A/B; docked and separate. 36 files, 0 outside the limits. DSP-Lab, unchanged, +6.0206 dB (it has no stereo measurement: it was given the side as a channel). **These runs pass on the old code too: evidence, not a correction. SV-BETA-002 stays open for the owner.** |
| 2 One output channel | (L + R) / 2 as the engine's last step, no allocation or lock; two channels bit for bit as before; said in the app; ADR-0039 |
| 3 `nameNew` | Red: a name typed after a rating overtook it in Undo; a second name joined the first step. Corrected |
| 4 Missing sources | Checked at the press and before each file; what cannot be read stops the export, nothing is left; before, the pack was written without it as "Completed with errors" |
| 5 `keepKeyboard` | Only while its question is in front. Found: Tab did nothing in a question; corrected. A screen reader and a real Mac are not tested |
| 6 Depth | 64 is written; 65 is refused with the folder's name, "All in one folder" offered; flat tested at 255 |
| 7 Source | "verified at opening"; looked at again while the editor is open and before an export; changed, not connected, not found and unreadable are different texts |

## 3. The owner's seven decisions
| # | State |
|---|---|
| R06-01 Space | Done, docked and separate; text fields and questions keep it; a held key does nothing |
| R06-02 Window menu | Done: names, "Edited", the one used last is marked |
| R06-03 Empty folders | Left out; number and names in the check, the report and the manifest |
| R06-04 Identical samples once | A choice with "All in one folder", off by default; by the library's row and recipe, never by sound or name; each left-out copy with its place in check, report and manifest |
| R06-05 No dots | There are none |
| R06-06 Closed at first | Done; opened by the person they stay so until the app is quit |
| R06-07 Little or no stereo | Done; **its look and its limit wait for you** (section 4) |

## 4. Questions for the reviewer
1. **The stereo notice.** "Mono": left and right are the same, sample for sample. "Very little stereo": the side's energy is at or below -31 dB of the middle's over the edited part. At that point, 200 % makes left and right differ by at most 0.98 dB. It rests on published figures, not on a listening test. Is the limit right, is one value for the whole part enough, and is the look right (pictures)?
2. After Undo of saved markers, Quit asks; but clicking the editor again follows the library and the editor's own markers go (approved earlier). Is that right?
3. A newer version saved elsewhere makes an editor "not saved" although its own version is still in the list. Is the question wanted there?
4. An edited sample deleted on purpose is asked about when its editor is closed. Wanted?
5. After the original changed, one edited sample is exported from the audio read at opening, and that is said; a pack refuses. Agreed?
6. An unchanged edited sample is written beside its original, also with "each sample once". Agreed?
7. A failed render stops the whole pack too. Agreed?

## 5. Found on the joint tree
**SV-ENG-039: a click beside the open Save & Add chooser closed it and also pressed what lay there, such as Undo.** Older than this cycle. The saved-state check brought it out: the edit had really gone a step back. Red on the old code at 1920 x 1200 and 1024 x 768, green in 6 of 6 runs; record `joint.md`.

## 6. Tests on the joint tree
Code `d1c1aa0c`, 25 December 2026, Linux, app build `bbdd040eec49b4b1`. Failed checks; "0" means none.

| Check | 1920 x 1200 | 1512 x 982 | 1024 x 768, pretended Mac menu bar and Dock |
|---|---|---|---|
| Saved state (new) | 331, 0 | not run | 172, 0 (docked part has no room) |
| Entry, playback, width at the device | 440, 0 | 440, 0 | 248, 0 (separate window only) |
| Save & Add | 197, 0 | 197, 0 | 155, 0 (separate window only) |
| Groups / lists / packs | 157, 95, 87: 0 | the same, 0 | the same, 0 |
| Editor / corrections of D-57 | 160, 99: 0 | 160, 99: 0 | 159, 98: 0 |
| Integration / selection / similarity / export | 122, 70, 98, 58: 0 | the same, 0 | the same, 0 |
| MIDI | 7, 0 | not run | not run |

- **Full suite, 921 tests: 913 passed, 4 failed, 4 did not run.** Failed, as intended: key/0.3.0, the S-5 harness, S-5 H1, the AI/DSP port report. Not run on this machine: pinned SQLite, a folder the user may not write to, a read-only target, a real full volume.
- **Width self-test of D-59** (on `12262ef2`, before the correction of SV-ENG-039): 127 rows and 6 sweeps, 0 fail; **1 check of the test tone fails**, see section 8.
- **Reference pictures:** 5 of 7 match; `main-grid-analysis` and `main-grid-search` differ by the same values as in D-62.
- **Address and undefined-behaviour sanitizers:** ten app self-tests at 1920 x 1200, **0 reports**. That build is several times slower, and checks that depend on time fail in it; **none of them fails in the ordinary build at any size**. Groups 3 of 157 and packs 1 of 88: as in D-62. Save & Add 3 of 197: 50 ms limits. Entry: 4 checks in the app and 13 measured outside; the middle is right, the side is still on its way from the old value to the new one when it is measured. Saved state 8 of 332: six follow from SV-ENG-042 (section 8), two are steps that prepare a case. The checks for the blocker itself pass.
- ThreadSanitizer: the engine alone, 0 reports. **Not run:** ThreadSanitizer of the app, macOS, Windows.

## 7. Assertions changed
Two, both in `Main.cpp`, `--export-selftest`: 1 file and 30 files removed after the check now mean "failed, named, no pack" instead of "completed with errors" (your finding 4). Two follow your findings 2 and 7: the one-channel device expects the middle instead of the left channel, and "unchanged" is "verified at opening". `measure_exports.py` expects 36 files instead of 24. The set-up of two of this cycle's own new checks was corrected (a wait of 200 ms; how the Undo button is found). No limit was changed and no test was skipped or relabelled.

## 8. Open
- **SV-BETA-002**, until the owner has listened.
- **50 ms limit, 5,000 folders in the Save & Add list: open, cause not known.** SV-ENG-040. Mostly 36 to 48 ms, at times 50.6 to 99.8, also without this cycle's changes (3 of 6 runs of a control build). In the final runs 39.6 to 42.3. The limit is unchanged.
- **SV-ENG-041, open, cause not known.** While Width moves quickly on a test tone, 6 to 11 steps are heard; at least 10 are wanted, 13 were on 23 December. It fails on the base too (10, 8, 11 against 8, 9, 11), but the longest wait was longer with this cycle's changes in all three pairs (199, 241, 173 ms against 183, 174, 129). A small cost is not excluded.
- **SV-ENG-042, open, minor, found with the slow build (2 of 2 runs).** When the app is very busy, a second quick press of Space in the editor is taken for the key held down and is ignored. By reading: the release is noticed by a timer (`EditorHost::pollMidi`, `spaceHeld`), not by the key event. Pressing again works. Not corrected, so that the candidate stays the one you review.
- Corrected, seen once: Play in the first editor did not start after a second one opened. Play was still lit for a moment, so the click counted as Stop. The forced order is red on the old code and green now; that the failing run had this order is inferred.
- A file changed at the same length is found when its turn comes, not at the press. A deep pack with long names may exceed the system's path limit: not checked beforehand on macOS.
- The change from two output channels to one is not smoothed.
- Known before and untouched: SV-ENG-018, short-loop tempo, slicing, long sweeps, Review 04 and the rest of Review 05.
- Only on the owner's Mac: real Finder drags, his output device, Ableton, listening, a screen reader.

## 9. What is asked of you
Findings on sections 1 and 4, and whether the owner may now be asked for one consolidated Mac build.

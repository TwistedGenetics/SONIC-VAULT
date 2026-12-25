# Save & Add below the window (D-59)

Branch `integration-work/d59-save-add`. Implementation-reported, Linux, generated audio. **No window is built:** the owner approves
the proof of concept first.

**Results on 23 December 2026** (`evidence/final-runs.txt`): 861 of 865 tests pass. The four that fail are the four that fail on purpose
(`key/0.3.0`, the S-5 harness, its finding H1, the ported key report). The Save & Add file: 12 cases, 3,493 assertions. App self-tests:
export 47, editor 155, integration 122, none failed. No Mac build was made, and no sanitizer run on this commit.

One older test was changed. SV-ENG-002's last check expected no note in an edit of a file whose own chunk states note 48. By ADR-0037
the edit now states 48, without the source's loop. The check compares the exact chunk.

## Section 5.7 of the owner's instructions, line by line

Tests are in `tests/integration/export-contracts/test_save_and_add.cpp` unless another file is named. "Restart" there means that every
object is destroyed and the database file is opened again.

| Scenario | Tested by | What only the window, or the owner's Mac, can prove |
|---|---|---|
| Original and edited versions of one source in one folder | "the original and several independent edits of it in one folder" | that the two are easy to tell apart |
| Several independent edits from one source | the same case: a new version of one changes neither the others nor the original | |
| Saving into a nested project folder | "names, destinations and refusals" (nested folder, collection, pack project) | choosing it in the selector |
| Making the destination from the editor | the mandatory scenario: a new divider and folder in the one step | typing it, and seeing the plan before saving |
| Reopening a saved variation | the mandatory scenario: the same recipe hash after a restart | double-click on its row |
| Still there after a restart | the mandatory scenario; "one undo step" | the installed app quit and started again |
| Moving and copying variations | "the original and several independent edits": move, independent copy, linked reference | dragging them |
| Mono and stereo sources | the mandatory scenario runs with both | |
| Packs with originals and variations | the mandatory scenario: the original byte for byte, the variation rendered | the export sheet's words |
| Processed variations in Ableton | **not tested**; the file is measured (below) | all of it |
| Missing source file | "a missing source is said in the folder and in the check before an export"; the pack is blocked and the variation named | how the row looks |
| Undo and redo | "one undo step, all or nothing", also across a restart and with a failure injected at two writes; "undone after the variation was saved again" | Edit > Undo in the app's own order of steps |
| Source files unchanged | every case hashes the library's files before and after | |

**The mandatory scenario** is one test, mono and stereo: a four-bar break, +3 semitones, cropped to bars 3 and 4, -3 dB, looped, named, saved
into Next Track / Breaks (made in the step), heard, the program restarted, reopened, exported in a pack beside the original.

| Exported file | Expected | Measured by the test's own reader | By a NumPy program (`evidence/save-add-measure.py`) |
|---|---|---|---|
| Length | 100,908 frames | 100,908 | 100,908 |
| Tone of bar 3 | 856.229 Hz | 856.22 | 856.239 (+0.020 ct) |
| Tone of bar 4 | 987.042 Hz | 987.04 | 987.037 (-0.009 ct) |
| Level | -3.000 dB | -3.000, -3.001 | -3.000, -3.001 |
| Root, loop | 51; first to last frame | the same | the same |

## The rest

- **Rows of a folder:** one query; 5,000 items, 2,500 of them variations with a recipe each, in 29 ms (Linux build machine, best of 5).
- **Root note (ADR-0037):** a variation states the source's established root, moved by the repitch, as the library has it when the file is made. The
  audio is the same sample for sample. Without a root every render key is the one of the build the owner has.
- **File, programs and name agree** on a variation's root (SFZ, Decent Sampler, MPC, `{root}`): one test compares them, for a root of the
  source and one of the recipe's own. It fails on the code before (`evidence/root-programs-old-code.txt`).
- **Automatic program layout:** decided by the roots before the repitch, so drum hits that all state 60 stay a drum kit however each is
  repitched. With 60 and one root set by the person, originals become a multisample, as before, and so do variations. Variations do not
  count a measured root or one from a folder's name; originals do. No text shows the layout before the export.
- **Opening an original (SV-ENG-007):** the proposed rule is built and tested, and switched off (`openRuleInForce`).
- **Fades (found by the export stream):** an edit that makes the sound shorter now fits the fades and the loop crossfade in the same undo step. The five
  tests were written first; all five failed on the old code (`evidence/save-add-old-code-fades-fail-root-passes.txt`).
- **An edit that cannot be rendered** can still be saved. After Save the window names the stage and says that the original plays
  (`evidence/refused-stage-after-save.png`); the self-test checks it after Save and Save As.
- **Fractions of a semitone** in the root: a proposal for the reviewer, `docs/research/editor/ROOT-PITCH-FRACTION-SUBMISSION.md`.
- **No control for the root in the editor.** A recipe's own root can be set by no control of the window today.

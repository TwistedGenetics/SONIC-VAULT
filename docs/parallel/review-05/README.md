# Review package 05: this cycle's engineering, and what is still open (D-59, section 8)

For the independent reviewer (ChatGPT). Everything is on `integration/2026-12-14` at the candidate named in
[DELIVERY-D61.md](../../beta/0.2.0-test-1/DELIVERY-D61.md). All results are implementation-reported, with generated sounds, unless a line says otherwise. Nothing here is
accepted by being listed. A review can go in any order; the first three hold up the most.

| # | Subject | Read | Question |
|---|---|---|---|
| 1 | **Stereo width** (SV-BETA-002) | `docs/beta/0.2.0-test-1/STEREO-WIDTH-ROOT-CAUSE.md`, raw results in `width-raw/`, tests in `tests/dsp/width/` | Is the cause proven, and is the correction enough to close it once the owner has heard it? |
| 2 | **Equal-gain exchange** | `docs/adr/ADR-0038`, `tests/unit/test_engine.cpp` | Is it right that the editor declares it, for gain, width, fades, equaliser and vintage only? Pitch, crop and A/B keep the old exchange (SV-ENG-018) |
| 3 | **Root note in render settings** | `docs/adr/ADR-0037`, `docs/research/editor/ROOT-PITCH-FRACTION-SUBMISSION.md` | The mechanism; and fractions of a semitone in the root of a repitched edit |
| 4 | **Short-loop tempo** (SV-BETA-007) | `docs/beta/0.2.0-test-1/fixes/SV-BETA-007.md` | May it become the default? It is **off** until you have answered |
| 5 | **Slice sensitivity** | `docs/research/slicing/`, `docs/beta/0.2.0-test-1/fixes/SV-BETA-006.md` | The proposed wider range |
| 6 | **Similarity, length rule** | `docs/research/similarity/` | The rule for sounds of very different length |
| 7 | **DSP-Lab findings** | `docs/beta/0.2.0-test-1/DSP-LAB-VERIFICATION.md` | The six rows that fail and their explanation; unchanged in this cycle (122 pass, 4 fail; 76 pass, 2 fail) |
| 8 | **Review 04** | [review-04](../review-04/README.md) | Still open in full |
| 9 | **ADR-0034 to 0036** | `docs/adr/` | Backup before a migration; stored searches; ids never given out twice |
| 10 | **Two lists, one model** | `docs/architecture/GROUPS-SAVE-ADD-GUI.md`, `app/gui/AppModel.h` (`ListScope`) | The scoped lists; results that arrive late for the list they were made for (tests in `app/gui/ListsSelfTest.cpp`) |

## Changes to measurements in this cycle, to be judged first

1. **Width self-test, loops** (`measure_width_output.py`): the sound while the mouse is held is now compared over whole turns of the loop. Before, four seconds from a
   random place were compared, and a correct sound failed in one run of several (Start marker, equaliser Q). The pass marks did not change. The recordings of the
   old fault still fail in the same 16 and 15 rows.
2. **Width self-test, saved edit:** it opens the saved edit by its id, because an original now opens as a new edit (the owner's rule).
3. **Interface times:** the limit stays 50 ms on the longest hold. A proposal to judge the median was refused.
4. **SV-ENG-002's last check:** an edit of a file whose own chunk states note 48 is now expected to carry note 48 (ADR-0037); before, no note at all.

## Known failures, not hidden

Four tests fail on purpose (key/0.3.0, the S-5 harness, S-5 finding H1, the AI/DSP port report). The short-loop method, mono export, length-preserving stretch and
formants stay off.

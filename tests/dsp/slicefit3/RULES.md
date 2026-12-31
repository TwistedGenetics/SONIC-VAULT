# Rules for `tg.slicefit/3`: `tg.eval.slicefit3/1`

31 December 2026 (Review 13, rulings 3 and 4; D-74). Pushed with the held-out patterns, **before** any held-out sound is made. Method: [SLICEFIT3-SPEC.md](../../../docs/research/editor/SLICEFIT3-SPEC.md).
No limit is weaker than before. All earlier results of `/1` and `/2` stand, the failures too.

## 1. What is judged, and by which limits
`/2` runs beside `/3` on the same sounds and is printed with the same numbers.

| | Limit | Against the older text |
|---|---|---|
| **B5** | R1, R2 >= 0.95; extra <= hits / 7; attacks: at most 1 % of the hits 1 dB weaker, none 3 dB; tails: 95 % <= 1.0 dB, worst <= 3.0 dB ([RULES.md](../slicefit2/RULES.md)). x0.8, x0.9, x1.1, x1.25 | unchanged |
| **Supplementary** | the same, and new onsets <= hits / 20 together and <= hits / 7 in every single break ([BASELINE-RULES.md](../slicefit2/BASELINE-RULES.md)) | unchanged |
| **B6** | about turned tails; `/3` has none | does not apply. Its other half, the last frame of a fade is 0, is in G2 |
| **G1** | every step: own step + `pi / (2 L)` x the greater of the two source frames, `L` the real length of the fade or run-up; where both sound, the two limits added; the step onto the marker: the source's own | the same formula, also asked of the run-up |
| **G2** | the fade ends in exactly +0, and it is exactly +0 from there **to the run-up** | **not as written.** "All of the gap" cannot hold: the run-up lies in the gap. This is a property of `/3`, to be accepted or refused by the reviewer |
| **G3** | the frame at the marker is the source's, bit for bit | as written |
| **G4** | for >= 95 % of the starts behind a gap **on held-out natural breaks, dense and separated each**, the step from silence, where the sound comes back, is at most 0.1 of the slice's own peak | as written |
| **G4, first millisecond** | the same share and the same 0.1 for the loudest value of the first millisecond that sounds | **new, stricter.** One quiet frame, or a cut at a zero crossing, must not pass |
| **G5** | first 10 ms of every accepted slice, and all before the fade: the source's, bit for bit | as written |
| **G6** | whole slice: at most 2.0 dB of steady noise, 1.0 dB from 60 ms on, 48 kHz, 40 noises a length, **from 25 ms on** (shorter ones are refused); on held-out natural breaks 95 % <= 1.0, worst <= 3.0 dB | as written, with the 25 ms of Review 13. Other rates are printed beside it, with 400 noises |
| **G7** | refused exactly when the rule of use says so (25 ms before a gap, 13 ms where a faster tempo cuts) | as written, but in Python: `/3` has no renderer that could name the slice. The renderer's own refusal is tested with `/2` |
| **G8** | ratio 1: the source, bit for bit, never refused | as written |
| **G9** | no break of the held-out natural and stress sets is refused, x0.8 to x1.25 | as written |
| **G10** | markers at random, crowded, close together: refused rightly, or G1, G2, G3, G5 hold | as written, G2 as above |

- G4 and its first millisecond hold for `/3` **almost by construction**: the run-up starts from nothing. The run shows that nothing in real use of the method breaks that. It does not show how it sounds.
- The stress set has its own verdict by B5 and the supplementary gate, always printed beside the natural one and never left out. **`/3` passes only if both sets pass everything.** Only then may it get a hidden stage in the renderer.
- Ratios outside x0.8 to x1.25 are printed as "beside" and claimed nowhere.

## 2. Known when this was written
- On development natural sounds `/3` passes all of it. G4: 100 % (`/2`: 49.0 %); new onsets 0 dense, 2 separated.
- **On development stress sounds B5 and the supplementary gate fail at x1.25, as for `/2`** (dense: 91 extra, limit 73.7; 32 new, limit 25.8; `/2`: 90 and 31). `/3` is not made for that: the generator cuts kicks off after 0.45 s, a click in the source itself. A slower tempo moves it away from the hit that covered it.
  The held-out stress set is therefore **expected to FAIL**. It is run and reported all the same.
- 8000 and 11025 Hz: a few noises of 60 ms lose more than 1.0 dB, with the 15 ms fade of both versions.

## 3. Beside the gates
Every break alone (`.tsv`); how much later or earlier than in the source a hit is heard by the instrument; markers up to 5 ms wrong, as a person sets them (same errors for both versions).

## 4. Sounds
- **Development and frozen stress corpus:** all sets known already: the development seeds, and the held-out sets of D-70, D-71 and D-73, natural and stress ([run_corpus.sh](run_corpus.sh)). The audio's SHA-256 is printed for each. May be run at any time. No evidence of generalisation.
- **Held out:** [heldout-d74.json](heldout-d74.json), new patterns and tempos; natural seeds 874100001 and 874100101; stress seeds 874200001 and 874200101, offset 0.85; laws with seed 874300001. Annotated by `annotate.py` from each sound alone, as before. **Run once** by [run_once.sh](run_once.sh), which refuses a second time.
  No change of method, rules or scripts afterwards. A script that breaks before it prints a score may be repaired, and that is reported.
- These are generated sounds. Real breaks: NOT RUN ([protocol](../../../docs/research/editor/REAL-BREAKS-PROTOCOL.md)).

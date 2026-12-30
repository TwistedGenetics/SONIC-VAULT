# Preregistration: the supplementary gate `tg.eval.slicefit.baseline/1`

30 December 2026. Pushed before any of the fresh sounds below was made. Rules: [BASELINE-RULES.md](BASELINE-RULES.md), pushed before any number (`2b5eb9dc`).

## Frozen
Python 3 with NumPy and SciPy as in [PREREGISTRATION.md](PREREGISTRATION.md). Method, judge, instrument and generators are the files of D-70, unchanged. First 16 digits of SHA-256:

| File | SHA-256 |
|---|---|
| `tests/dsp/slicefit2/baseline.py` | `c8964d255e304e9b` |
| `tests/dsp/slicefit2/events.cpp` | `cf51b80a759c18db` |
| `tests/dsp/slicefit2/run_baseline_once.sh` | `d926639767a501fd` |
| `tests/dsp/slicefit2/heldout-d71.json` | `1b2b4b680fe029de` |
| `tests/dsp/slicefit2/BASELINE-RULES.md` | `3c6ce179e34f5e2c` |
| `tests/dsp/slicefit2/judge.py` | `0a3df69359e1ea47` |
| `tests/dsp/slicefit2/natural.py` | `b431532218a3fe2a` |
| `tests/dsp/slicefit2/annotate.py` | `471db97e188ab43e` |
| `tests/dsp/slicefit2/tool.cpp` | `ac7c66f09d219e83` |
| `tests/dsp/slicefit2/build.sh` | `61066d534921a179` |
| `tests/dsp/slicefit2/heldout.json` | `445de7ca948c8ce0` |
| `tests/dsp/onset2/onset2.py` | `8e76ee6b0ecc704e` |
| `tests/dsp/slicefit/HeldOutBreaks.h` | `0d8d3b2715c2420a` |
| `tests/streams/editor/BreakGenerator.h` | `9b89318e8ff21aa6` |
| `modules/sv_dsp/src/SliceFit.cpp` | `b4cfdc3ea489886c` |
| `modules/sv_dsp/include/sv/dsp/SliceFit.h` | `4fc897317f678147` |
| `modules/sv_dsp/src/Fades.cpp` | `6c7073c0bb488da8` |
| `modules/sv_dsp/src/DetMath.cpp` | `f0de0a2ac4ca1e12` |

## The runs, once
`run_baseline_once.sh PYTHON TOOL EVENTS WORK_DIR docs/research/editor/d71-b docs/research/editor/d70-b`, all parts whatever comes out:

| Part | Method | Sounds | Counts for |
|---|---|---|---|
| `fresh-natural-2` | `/2` | 826100001 dense, 826100101 separated; tempos and patterns of [heldout-d71.json](heldout-d71.json), never used | **the supplementary gate** |
| `fresh-stress-2` | `/2` | old generators, 826200001 and 826200101, tempo offset 0.65: never used | **the supplementary gate** |
| `d70-natural-2`, `d70-stress-2`, `d70-stress-1`, `d69-stress-2` | `/2`, `/2`, `/1`, `/2` | the sounds of D-70 and D-69: known | results per break. The B5 totals must equal the record |

## Known before the run
Development sounds (stress 910000, 920000; natural 960000, 960100): natural, both tails 8 of 8. Stress, both tails 6 of 8: dense breaks fail at x1.1 and x1.25. New onsets there: `gap` 25 and 31, `repeat` 26 and 51, limit 25.8.
All 25 and 31 of `gap` lie where the generator cuts a kick off after 0.45 s. **The same FAIL is expected on the fresh stress set.** Nothing was changed because of it.
Real breaks: NOT RUN, there are none. The way for them was tried on six development breaks written as WAV files.

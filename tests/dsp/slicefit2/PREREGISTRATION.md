# Preregistration: B5 of `tg.slicefit/2`

30 December 2026. Pushed before any of the held-out sounds below was made. Rules: [RULES.md](RULES.md), pushed before the method. Method: [SLICEFIT2-SPEC.md](../../../docs/research/editor/SLICEFIT2-SPEC.md).

## Frozen
Python 3 with NumPy 2.5.3 and SciPy 1.18.1; the tool is built by [build.sh](build.sh) from the product's own source files. First 16 digits of each file's SHA-256:

| File | SHA-256 |
|---|---|
| `tests/dsp/slicefit2/natural.py` | `b431532218a3fe2a` |
| `tests/dsp/slicefit2/annotate.py` | `471db97e188ab43e` |
| `tests/dsp/slicefit2/judge.py` | `0a3df69359e1ea47` |
| `tests/dsp/slicefit2/tool.cpp` | `ac7c66f09d219e83` |
| `tests/dsp/slicefit2/build.sh` | `61066d534921a179` |
| `tests/dsp/slicefit2/run_once.sh` | `68e6d056d8c6ae71` |
| `tests/dsp/slicefit2/heldout.json` | `445de7ca948c8ce0` |
| `tests/dsp/slicefit2/RULES.md` | `b6161d1eaf5593d6` |
| `tests/dsp/onset2/onset2.py` | `8e76ee6b0ecc704e` |
| `tests/dsp/slicefit/HeldOutBreaks.h` | `0d8d3b2715c2420a` |
| `tests/streams/editor/BreakGenerator.h` | `9b89318e8ff21aa6` |
| `modules/sv_dsp/src/SliceFit.cpp` | `b4cfdc3ea489886c` |
| `modules/sv_dsp/include/sv/dsp/SliceFit.h` | `4fc897317f678147` |
| `modules/sv_dsp/src/Fades.cpp` | `6c7073c0bb488da8` |
| `modules/sv_dsp/src/DetMath.cpp` | `f0de0a2ac4ca1e12` |

## The run, once
`run_once.sh PYTHON TOOL WORK_DIR docs/research/editor/d70-b`, all five parts whatever comes out:

| Part | Method | Sounds | Counts for |
|---|---|---|---|
| `b5-natural-2` | `/2` | natural, 812344001 dense, 812344101 separated; new patterns and tempos of [heldout.json](heldout.json) | **the gate**, `gap` and `repeat` apart |
| `b5-natural-1` | `/1` | the same sounds | comparison |
| `b5-stress-new-2`, `-1` | `/2`, `/1` | old generators, 812355001 and 812355101, tempo offset 0.4: seeds and tempos never used | stress verdict, comparison |
| `b5-stress-old-2` | `/2` | old generators, 740227001 and 740227101, offset 0.9: the sounds on which `/1` failed in D-69 | comparison; these sounds are known |

No change and no second run afterwards. `repeat` that fails stays unavailable by itself.

## Known before the run
- Development, natural: `/2` passes all 16 conditions (960000 for the choice of the constants, 961000 once as a check: extra at most 23 of 85.7).
- Development, stress (910000): **`/2` fails** on dense breaks at x1.1 and x1.25: `gap` 83 and 90, `repeat` 84 and 110, limit 73.7. 59 are in the unprocessed break already, and about 25 more are the generator's cut-off kicks that a slower
  tempo uncovers. No tail fade can take them away. The same is expected on the held-out stress sets.
- The held-out patterns were only counted (22 to 30 hits a break, 14 to 16 on even steps) and compared with the older ones: none is the same. No sound was made from them.

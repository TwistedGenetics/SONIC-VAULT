# Preregistration: the held-out run of `tg.slicefit/3`

31 December 2026. Pushed before any of the held-out sounds of [RULES.md](RULES.md), section 4, was made. Criteria, seeds and patterns were first pushed with `8c8e345d`; since then `judge3.py` can place a hit that is no marker (for real breaks). Its output on the development set stayed the same, byte for byte.
The frozen corpus ran before this: `/2` gave the recorded totals of D-70, D-71 and D-73 again (B5, new onsets, 39.3 % for G4). `/3`: natural sets pass everything, stress sets fail B5 and the supplementary gate as `/2` does.
Expected here: natural PASS, stress **FAIL**.

First 16 digits of SHA-256:

| File | SHA-256 |
|---|---|
| `tests/dsp/slicefit3/slicefit3.py` | `f3738e52994262e1` |
| `tests/dsp/slicefit3/slicefit3_reference.py` | `7324abdae5f15051` |
| `tests/dsp/slicefit3/laws.py` | `ed9d8323523999fc` |
| `tests/dsp/slicefit3/judge3.py` | `681afd52a3ed600a` |
| `tests/dsp/slicefit3/run_once.sh` | `0e240164ea29de69` |
| `tests/dsp/slicefit3/heldout-d74.json` | `07b687a2ec395fb1` |
| `tests/dsp/slicefit3/RULES.md` | `4492a59b3c8f93b3` |
| `docs/research/editor/SLICEFIT3-SPEC.md` | `354986b43354e9d9` |
| `tests/dsp/slicefit2/judge.py` | `0a3df69359e1ea47` |
| `tests/dsp/slicefit2/baseline.py` | `c8964d255e304e9b` |
| `tests/dsp/slicefit2/natural.py` | `b431532218a3fe2a` |
| `tests/dsp/slicefit2/annotate.py` | `471db97e188ab43e` |
| `tests/dsp/slicefit2/attenuation.py` | `43c5d6caf05715fe` |
| `tests/dsp/slicefit2/tool.cpp` | `ac7c66f09d219e83` |
| `tests/dsp/onset2/onset2.py` | `8e76ee6b0ecc704e` |
| `tests/dsp/slicefit/HeldOutBreaks.h` | `0d8d3b2715c2420a` |
| `tests/dsp/slicefit/slicefit_reference.py` | `111501e4c52e105e` |
| `tests/streams/editor/BreakGenerator.h` | `9b89318e8ff21aa6` |
| `modules/sv_dsp/src/SliceFit.cpp` | `341126b23aa31d5e` |
| `modules/sv_dsp/src/Fades.cpp` | `6c7073c0bb488da8` |
| `modules/sv_dsp/src/DetMath.cpp` | `f0de0a2ac4ca1e12` |

Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1. The tool is built by tests/dsp/slicefit2/build.sh.

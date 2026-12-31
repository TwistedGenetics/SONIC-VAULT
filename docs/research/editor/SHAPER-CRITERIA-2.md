# Transient shaper: criterion of tiny values, version 2 (D-77)

31 December 2026. **Committed before any run it judges.** Independent Review 14, ruling 2, choice (a). Method `tg.transient/1` and its 18 recorded hashes are not changed.
[SPEC-TRANSIENT-1](SPEC-TRANSIENT-1.md) with addenda 1 to 3 stays; this text replaces one sentence of addendum 1 **as the gate for showing the controls**, and nothing else.

**The first wording** ("no result between 0 and 2^-126" on the separate sounds) **stays recorded: FAIL, 48 of 672.** `measure.py` goes on printing it as FAIL. It is not a PASS under this text either: this is another question.

## Words
- *Tiny*: not 0, and subnormal once rounded to a 32-bit float (addendum 3).
- *Source*: the value the stage gets, at the same frame and channel. *Result*: what the product gives, both as `renderAudio`'s double and as the 32-bit float in the WAV that the product's encoder writes from it.
- *Unity*: the gain of the independent reference ([reference.py](../../../tests/dsp/transient/reference.py)) is exactly 0 dB at that frame.

## Judged, on every run
| # | Criterion |
|---|---|
| V1 | **None new:** no result is tiny while its source is 0 or normal. Double and float |
| V2 | **Unchanged at unity:** every result has the bits of its source: tiny values, -0 and +0 among them. Double and float |
| V3 | **Finite:** every result |
| V4 | **Nothing unexplained:** away from unity a result is source x 10^(g/20), g from the reference, within 1e-9 **of its own size** (not of full scale). One exception: where that product is tiny and the source is not, the result is +0. A source of 0 keeps its sign |
| V5 | **Neutral:** Attack and Sustain 0 (also -0), and bypass: every byte as before |
| V6 | **The file:** the 32-bit float WAV holds exactly the doubles rounded to float, frame for frame |
| V7 | \|g\| at most 12 dB; identical channels stay identical, a channel turned over stays turned over; the same bytes when rendered again |

Within 1e-9 (relative) of a border of "tiny", either side of the border is accepted in V4; such frames are counted. V1 has no such allowance.

**It must be able to fail.** The judge is first tried on stand-ins with one fault each (rule missing, all tiny values set to 0, one value changed at unity, -0 lost, one infinite value, 1e-6 too loud): each must be found by the criterion it breaks. And a set counts only if
it holds, in total: tiny sources at unity and away from it, new-tiny cases set to 0 of both signs, sources of exactly 2^-126, the float below and the float above it, and -0; each at least 100 times in the fresh set.

## On what
1. The 672 runs of the separate sounds (addendum 1): 56 sounds, 12 settings.
2. **A fresh set,** [fixtures2.py](../../../tests/dsp/transient/fixtures2.py), committed with this text; its seed is the commit of Review 14 (`d46a76c4`). Nothing was run on it before. Each sound with the 12 settings, 6 drawn ones and 3 neutral ones.

Both once, through `renderAudio` and `encodeWav` (`sv_effect_tool`), by `tests/dsp/transient/tiny2.py`. Reported by kind of sound and by setting.

## Every older quality limit
T1 to T10, T12, T14 and the other lines of `measure.py`, run again: all PASS, except the line `separate`, the FAIL kept above. `test_transient.cpp` (18 hashes), `test_effects_tiny.cpp` (borders, chains, threads, FTZ and DAZ): all pass.

## If something fails
The controls stay hidden and the lead is told. Neither this text, the sounds nor the method is changed after the run.
A pass is a reason to show the controls in a **diagnostic** build. It is not a production approval: T11 (ARM, Windows), T13 (real time) and T15 (listening) stay open.

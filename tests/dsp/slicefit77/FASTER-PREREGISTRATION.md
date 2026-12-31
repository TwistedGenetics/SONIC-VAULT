# Preregistration: the held-out run for faster tempos

31 December 2026. Pushed before any sound of [heldout-d77-faster.json](heldout-d77-faster.json) was made. Criteria, limits, seeds and patterns: [FASTER-RULES.md](FASTER-RULES.md), pushed before the first measurement; **none of them has changed.**

## 1. What runs
| | |
|---|---|
| `/2` (the same as `/3` here) | 3 ms fade-out, then the hit out of silence |
| Plain splice | nothing is done |
| Cross-fade 3 ms, 5 ms | the old slice goes out while the source's last 3 or 5 ms before the marker come in; both end at the marker |
| **Handover 3/5** | the candidate, below |
| Bridge | **no candidate.** Shows what it takes to meet T1 to the letter |

**Handover 3/5**, where a slot `d` is shorter than its slice (else nothing is done). `A`, `B`, `C` are 3, 5 and 10 ms in whole frames (`rhe`). `k = min (1, max (0, d - C) / 2A)`; `e = f = floor (A k)`, `q = floor (B k)`.
1. The old slice fades out over `f` frames, raised cosine, to 0, and is silent from `e` frames before the marker on.
2. The source's last `q` frames before the marker are added in the slot's last `q` frames, the frame `j` before the marker with the gain `1 - w (j / q)`.
3. From the marker on: the slice, bit for bit, on its place. In a loop the end of the source runs up to frame 0.

So the old sound is out of the way before the new one comes, and the 10 ms before a hit are a little quieter than with a cross-fade. That is why quiet hits stay audible to the instrument. It is the run-up of `/3`, moved to faster tempos, with the old sound cut 3 ms sooner than `/2` cuts it.

## 2. Known from development ([faster-development.txt](../../../docs/research/editor/d77-slices/faster-development.txt))
- **T1 cannot be met on dense breaks by any method that leaves the sound around the marker as it is.** The source's own step at the marker is over the limit in 18 % of the dense natural joins, 31 % in the loops, 15 % in the stress set: hats and snares that still ring make such steps all the time (in 97 to 100 % of these joins there is one as great in the 5 ms before). Seen after the limits were pushed; the limits stay.
- Cross-fades of 3 and 5 ms fail T6 on the loops at x0.8 (R1 0.931 and 0.936): quiet hits drown in the old sound.
- Handover 3/5: T2 to T8 hold everywhere; T1 fails exactly where the source steps by itself.
- The bridge: T1 100 %, by turning the source's step into a bump; T7 fails.
- **Expected:** T1 FAIL for every candidate on dense sets, loops and seams; PASS on separated breaks. T2 to T8 PASS for the handover. T2 FAIL for `/2` and the plain splice.

**Changed after the first development run, before this text:** the end of a loop's two rounds was counted as an onset (the third round's first hit begins there), which gave 14 "new" onsets that were none. Now the first 0.1 s of a third round are played too and not counted. The words "source steps as far before" and "step beyond the source's own" were added as numbers beside the gates.

## 3. Checks
Second version of the handover, frame by frame ([faster_reference.py](faster_reference.py)): equal on 200 renders. Five faults put in on purpose are noticed (`faster.py mutants`).

First 16 digits of SHA-256:

| File | |
|---|---|
| `tests/dsp/slicefit77/faster.py` | `a8ae5af63ac35fe9` |
| `tests/dsp/slicefit77/loops77.py` | `4ff595e06d34c803` |
| `tests/dsp/slicefit77/faster_reference.py` | `f16de09d2adf6802` |
| `tests/dsp/slicefit77/FASTER-RULES.md` | `2198b5ddf08eb286` |
| `tests/dsp/slicefit77/heldout-d77-faster.json` | `62fbe791ed663eb0` |
| `tests/dsp/slicefit77/attribution.py` | `9a06976e7442d5b0` |
| `tests/dsp/slicefit77/CleanBreaks.h` | `26835575964f104e` |
| `tests/dsp/slicefit77/clean.cpp` | `fe8adb64c140d6fc` |
| `tests/dsp/slicefit77/run_faster_once.sh` | `7da98ff9b5a2e8ef` |
| `tests/dsp/slicefit3/slicefit3.py` | `f3738e52994262e1` |
| `tests/dsp/slicefit2/natural.py` | `b431532218a3fe2a` |
| `tests/dsp/slicefit2/annotate.py` | `471db97e188ab43e` |
| `tests/dsp/slicefit2/judge.py` | `0a3df69359e1ea47` |
| `tests/dsp/slicefit2/baseline.py` | `c8964d255e304e9b` |
| `tests/dsp/onset2/onset2.py` | `8e76ee6b0ecc704e` |

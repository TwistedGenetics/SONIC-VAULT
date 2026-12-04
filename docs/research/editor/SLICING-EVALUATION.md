# Breakbeat slicing: onset detection evaluation (Stream C)

Measured 2 December 2026 on this sandbox (Linux x86-64, GCC 13.3, `-O2`), stream branch
`phase-3/sample-editor`. Method `tg.onset.flux/1` (`modules/sv_dsp/include/sv/dsp/Onsets.h`).

## Material and scoring
- **Breaks:** `tests/streams/editor/BreakGenerator.h`. 24 generated breaks per set: four 2-bar
  patterns (rollers, busy hats, ghost notes, fills), 136–181.5 BPM, kick / snare / ghost snare
  (−14 dB) / closed and open hat, some humanised (±4 ms), with flams (8–20 ms), a diffuse room tail,
  8 kHz low-pass with 12-bit quantisation, mono, 48 kHz, or a −50 dB noise floor. 516 annotated onsets
  per set.
- **Ground truth:** the exact frame each hit starts on; hits within 30 ms of an earlier one (flams, a
  hat on a kick) are one onset at the earlier frame.
- **Sets:** set 1 was used to choose the parameters; set 2 (other seeds, tempos and timing) is held
  out and only reported.
- **Scoring:** one-to-one matching within **±10 ms**; precision, recall, F; for matched onsets the
  absolute timing error (median, 95th percentile, share within 1 ms).

## Results

| Detector | Set | P | R | F | median abs. error | 95th pct. | within 1 ms |
|---|---|---|---|---|---|---|---|
| `tg.onset.flux/1` (sensitivity 0.5) | 1 tuning | 0.977 | 0.975 | **0.976** | 0.34 ms | 0.48 ms | 0.994 |
| `tg.onset.flux/1` | 2 held out | 0.988 | 0.975 | **0.981** | 0.36 ms | 0.48 ms | 0.994 |
| `tg.onset.flux/1`, snapped back to a zero crossing (≤ 0.3 ms) | 2 held out | 0.988 | 0.975 | 0.981 | 0.39 ms | 0.54 ms | 0.994 |
| Paula's Revenge choppage `TransientDetector`, sensitivity 0.3 (its best F) | 1 | 0.976 | 0.942 | 0.959 | 0.09 ms | 0.57 ms | 0.988 |
| same, sensitivity 0.5 | 1 | 0.936 | 0.969 | 0.952 | 0.09 ms | 0.66 ms | 0.978 |
| same, sensitivity 0.3 | 2 | 0.988 | 0.942 | 0.964 | 0.09 ms | 0.68 ms | 0.973 |
| same, sensitivity 0.5 | 2 | 0.942 | 0.971 | 0.956 | 0.09 ms | 0.79 ms | 0.968 |

Paula's Revenge was run at sensitivities 0.3, 0.5, 0.7 and 0.9 (F 0.937–0.964 across both sets); the
two best are shown. It was built unmodified from
`third_party/choppage/src/TransientDetector.cpp` at commit `e9348ec` in a scratch folder outside both
repositories, with a harness that feeds it the same breaks and scores it with the same function. It
was not tuned on these breaks; `tg.onset.flux/1` was tuned on set 1, so set 2 is the fair comparison.

**Decision:** not ported. `tg.onset.flux/1` has the higher F on the held-out set (0.981 against at
most 0.964) and the better 95th-percentile timing. Paula's Revenge places matched onsets closer
(median 0.09 ms against 0.36 ms). Its last step finds the first sample above the level before the hit,
which is a candidate improvement for `tg.onset.flux/2` (it would be ported with a provenance header).

**Known bias:** `tg.onset.flux/1` places 74 % of matched onsets early, by 0.20 ms on average (tuning
set). A slice therefore starts a fraction of a millisecond before the hit, and is then moved back to a
zero crossing. Most misses (11 of 13 on set 1) are ghost snares under the tail of a snare.

**Limits of this evaluation:** synthetic drums only; no real breaks were used (the owner's material
stays on the owner's Mac). The thresholds in `test_slicing.cpp` are regression guards just under the
measured values, not acceptance criteria. Phase 3b's exit asks for an annotated break set, which this
generator provides in synthetic form; a real annotated set needs the owner.

## Development history (tuning set only)
1. Flux over all bins: kicks missed (a few low bins drowned by broadband hits) → three bands, each
   normalised by its own maximum.
2. Refinement by a 1 ms before/after energy ratio: a kick's own cycles looked like new onsets one
   period later → compare with the loudest 0.5 ms in the previous 15 ms.
3. One energy measure missed hits that are new only in one band → separate x² (lows) and first
   difference² (highs); the larger ratio counts; a ratio below 1.3 means a flux bump in a decay.
4. The first room model (two strong discrete echoes) made echoes that are real new onsets; replaced
   by a diffuse velvet-noise tail (a generator fix, not a detector change).

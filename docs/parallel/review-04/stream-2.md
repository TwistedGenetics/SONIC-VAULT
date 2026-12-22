# Review 04, Stream 2 (DSP, sample editor and intelligence): the sample editor's submission for the independent reviewer

**Which of the 13 engineering decisions this file covers (D-54, D-55):** Q23, Q24, Q36 and the limit part of
Q13 in "Editor engineering decisions" below; Q40, Q48 and Q49 in section K; Q53 (which budget set applies to similarity search) in N.8 and
Q56 (the fingerprint cache) in N.9 of "Near duplicates and similarity". Q25's DSP policy is in `stream-3.md` with the export worker's measurements.

D-52 and D-53 (owner directions of 22 December 2026). This file was started as `stream-C.md`; D-53 merged the
former Stream C into Stream 2. The former Streams D and E add their own sections after this one.
 The reviewer decides every measurement correction. Stream C
prepares the evidence and changes no criterion, threshold, target or measurement method. Every result here is
**implementation-reported**: none has been accepted by the reviewer.

## Targets written before measuring (22 December 2026, 08:57 UTC, commit a7cfdf80)

*Correction of 09:25 UTC: this heading first said 09:10 UTC, written without checking the clock. The commit's
time is 08:57 UTC. The text below is otherwise as committed then.*

These are additions for item 2 (mono conversion, `tg.channels/1`). They were committed before the tests that
measure them were built or run. They add to DSP-SPECIFICATIONS §2.1's (Ca) to (Ch); they replace nothing.
All run with proposed methods enabled, because the gate `sv::render::channelsByDefault` stays false.

- **(Ci) More channel counts.** `mono_sum` of 3, 5, 6 and 8 channels of float32 noise equals
  `((0 + x0) + x1 + …) / C`, bit for bit.
- **(Cj) More rate changes.** In `convert()`, stereo to mono with each offered rate change (44.1 → 48,
  44.1 → 96, 48 → 44.1, 48 → 96 kHz) equals the rate change of the formula's result, sample for sample. Six
  channels to mono without a rate change equals the mean, bit for bit.
- **(Ck) 16-bit material.** `mid` and `side` equal their formulas bit for bit, and M + S = L and M − S = R
  exactly at every frame.
- **(Cl) Tiny values.** For every pair drawn from the float32 values {smallest denormal, 1e-40, smallest
  normal, −1e-42, 0, 0.25}, `mid`, `side` and `mono_sum` equal their formulas bit for bit and are finite.
- **(Cm) NaN and infinity in the source: recorded, no target.** §2 does not define the behaviour. The test
  prints what happens (refused or rendered, and the value) and asserts nothing.
- **(Cn) Bounds.** On float32 noise, |M| and |S| never exceed max(|L|, |R|). At the four full-scale corners
  (L, R = ±1), `mid` is exactly 1, 0, 0, −1 and `side` exactly 0, 1, −1, 0.

Not covered by any test, and stated as such in item 2: 32-bit integer and 64-bit float sources (the render
path holds sources as float32), and recipes that combine a channel mode with other stages.

For item 1 (H1), the proposed correction is evaluated in `tests/streams/editor/test_h1_proposal_eval.cpp`
with the evaluation copy `eval/SineFitProposal.h`. Its expectation, written now: the fit started from the
zero-crossing estimate is within 0.01 cents on all 168 (H1) fixtures, all 3,328 (L1) fixtures, the 8 (L2)
phases, and 832 further fixtures at drifts of 1.5, 2, 5 and 20 cycles. Noisy and two-tone signals are
recorded without an expectation.

*Correction of 09:25 UTC: "832 further fixtures" above is an arithmetic error. Four drift values times 128
fixtures is 512, and 512 were run.*

---

## Item 1. Finding H1: the T2 instrument does not converge on some signals

**What the reviewer is asked to decide:** which instrument T2 uses, and how the fit is started. Nothing has
been changed: `SineFit.h`, the S-5 test, its thresholds and its verdict are as they were, and the H1
regression test is gating (one of the four intended failures).

### 1.1 The criterion as written

`docs/research/editor/S5-CRITERIA.md` line 34 (last changed in 584172fd, before any candidate was measured):

> | T2 | Pitch accuracy | 440 Hz sine, frequency from the four-parameter fit (§6 of the DSP specifications), cents against 440 × pitch ratio | within ±1 cent |

### 1.2 The instrument as it is

| what | where |
|---|---|
| the four-parameter fit (IEEE 1057), 12 iterations from a start frequency | `tests/streams/editor/SineFit.h:45` (`fit4`), `:84` (`fitMiddle`, the middle 80 %) |
| T2's value, started at the nominal 440 Hz | `tests/streams/editor/eval/StretchHarness.h:145` (`evaluate`) |
| the same for pitch shifts, started at 440 × pitch ratio | `StretchHarness.h:243` (`evaluateShift`) |
| the zero-crossing estimate beside it | `StretchHarness.h:70` (`detail::frequency`), used at `:144` and `:242` |
| T2 verdict of the candidate tools, by the fit, ±1 cent | `eval/s5_candidates.cpp:69`, `eval/s5_pghi.cpp:104` |
| the gating S-5 test's pitch checks, by the zero crossings | `test_stretch_eval.cpp:61` (reference, 0.01 cent) and `:74` (**5.0 cents**) |

Two things follow from this table and are for the reviewer:
- The gating S-5 test does not use the criterion's instrument or the criterion's ±1 cent. It uses the zero
  crossings with a 5 cent guard. The ±1 cent fit is applied only in the candidate tools.
- The fit is shared with the resampling tests (`test_resampling.cpp`), which start it at the known frequency.

### 1.3 Evidence (all implementation-reported)

Environment for every row: cloud workspace, Linux x86-64 6.18, 2 shared cores, GCC 13.3.0 RelWithDebInfo,
through `svrun.sh`.

| evidence | result | commit, job |
|---|---|---|
| zero crossings on 168 analytic sines, 44.1 and 48 kHz | largest error 2.01e-05 and 1.75e-05 cents | d5599dd4, `c-batch4` |
| fit started at the true frequency, same 168 | largest error 3.84e-13 cents | d5599dd4, `c-batch4` |
| fit started at 440 Hz on tones +1.186 and −0.739 cents off | wrong at **6 of 48**: the +1.186 cent tone of 4 s, errors +16.9 to +198.5 cents | d5599dd4, `c-batch4` |
| drift sweep, 3,328 fixtures (drift = \|f − f₀\| × 0.8 × T) | none wrong up to **0.76** cycles; 128 of 128 wrong at **0.78**; 120 to 128 of 128 wrong from 0.78 to 0.94; all wrong from 0.96 | d4b29b0a, `c-batch5` |
| 880 Hz +1.186 cents, 48 kHz, 2 s, started at 880 Hz | wrong at 8 of 8 phases (reads +19.4 to +28.6 cents) | d4b29b0a, `c-batch5` |
| recorded verdicts decided by the fit | **7 of 56** rest on an unreliable fit; none would change by the zero crossings | d4b29b0a, `c-batch5` |

The seven rows, the per-condition drift for all 56, and the method's limit are in
`docs/research/editor/S5-CORRECTION-2026-12-22.md` and `S5-FIT-DRIFT-2026-12-22.txt`. The records themselves
(`S5-CANDIDATES-run1.txt`, `-run2.txt`, `S5-PGHI-run1.txt`) are not edited. Full write-up:
`S5-EVALUATION-PLAN.md` §10.3 and §11.1.

### 1.4 The proposed correction, evaluated in a separate copy

**Proposal A: start the fit from the zero-crossing estimate.** The evaluation copy is
`tests/streams/editor/eval/SineFitProposal.h` (`proposal::fitMiddleFromZeroCrossings`). It calls the unchanged
`fitMiddle` with a different start. Nothing in the harness or the candidate tools calls it. Results at
ab81d767, job `c-batch8`, 22 December 09:14 UTC:

| fixtures | instrument as it is (start at nominal) | proposal A | zero crossings alone |
|---|---|---|---|
| (H1) 168 pure sines | 6 of the 48 detuned ones wrong | 0 of 168 wrong, largest 3.84e-13 cents | largest 2.01e-05 cents |
| (L1) 3,328 pure sines, drift 0.50 to 1.00 | wrong from 0.78 cycles | 0 of 3,328 wrong | within 0.01 cents on all |
| drift 1.5, 2, 5 and 20 cycles, 512 pure sines | 512 of 512 wrong | 0 of 512 wrong | not recorded for these |
| (L2) 880 Hz +1.186 cents, 8 phases | 8 of 8 wrong | 0 of 8 wrong | within 0.01 cents |
| tone + noise at −40 dB, 4 s, 8 phases per rate | 8 of 8 wrong (up to 75 cents) | 0 wrong (2.9e-05 cents) | 0 wrong (0.0018 cents) |
| tone + third harmonic at −20 dB | 8 of 8 wrong (up to 71 cents) | 0 wrong (1.1e-05 cents) | 0 wrong (4.6e-05 cents) |
| tone + noise at **−20 dB** | 8 of 8 wrong (41 and 133 cents) | **8 of 8 wrong (525 and 633 cents)** | **8 of 8 wrong (525 and 631 cents)** |
| tone + noise at **−6 dB** | 8 of 8 wrong (45 and 29 cents) | **8 of 8 wrong (2,977 and 3,111 cents)** | **8 of 8 wrong (2,977 and 3,111 cents)** |

- Proposal A fixes every pure-sine case and tolerates noise at −40 dB and a harmonic at −20 dB.
- **Proposal A is not robust to broadband noise at −20 dB or more.** The zero crossings themselves are then
  wrong by hundreds of cents (noise adds crossings), and the fit started there stays there. This also means
  the gating S-5 test's own pitch instrument is unreliable on such an output. No recorded candidate output
  was checked for its noise level.
- The noisy rows had no expectation written beforehand; they are recorded as measured.

**Other options, not evaluated** (named so the reviewer can choose; no code exists for them):
- B: start the fit from the largest bin of a windowed FFT of the output.
- C: keep the nominal start, and report ERROR when the fit and the zero crossings disagree by more than a
  stated amount, instead of a verdict.
- D: make the zero crossings the T2 instrument (the gating test already uses them), with the ±1 cent
  criterion. The −20 dB noise rows above count against this as much as against A.

### 1.5 Reproduce

```
/home/claude/lead/svbuild.sh <worktree> gui
B=<worktree>/build/local-gui/tests/sv_tests_editor
$B "[harness]"        # H1 checks, the gating finding (6 failures), L1, L2, the stereo instrument's checks
$B "[h1proposal]"     # proposal A on the same fixtures and the noisy ones
python3 -I tests/streams/editor/tools/s5_fit_drift.py 0.76 docs/research/editor/S5-CANDIDATES-run1.txt \
    docs/research/editor/S5-CANDIDATES-run2.txt docs/research/editor/S5-PGHI-run1.txt
python3 -I tests/streams/editor/tools/pghi_bias.py
```

---

## Item 2. Mono conversion and channel modes, `tg.channels/1`

**What the reviewer is asked to decide:** the amplitude-preserving convention (E-115), the amendment to
target (Ca), what a non-finite source sample should do, and whether the method may be enabled. The gate
`sv::render::channelsByDefault` is **false** (`modules/sv_render/include/sv/render/Render.h`). With default
options every channel mode, polarity, and `convert()`'s C → 1 and 1 → 2 are refused. Export shows mono as
unavailable.

### 2.1 Target (Ca) as written, and its result

DSP-SPECIFICATIONS §2.1, committed in 2f14ebd5 before measuring:

> (Ca) **Formulas, bit for bit.** Every mode, checked on three sources: float32 sines, float32 noise and
> 24-bit integer material. […] The output equals §2's formulas bit for bit. M + S = L and M − S = R exactly.

Result at b010a18b (job `c-ch-run1`, GCC 13.3, 15 December): every mode equals its formula bit for bit on all
three sources. **"M + S = L and M − S = R exactly" fails at 19 of 8,820 frames of the float32 sines.** It
holds at every frame of the noise and of the 24-bit material.

The 19 frames are n = 441 k for k = 1 to 19. There L is −1.2e-15 to −1.2e-13 (the double residue of
0.5 sin(2π · 10k), stored as float32) and R is 0.4456. L + R needs more than 53 bits, so it is not exact in
double. M + S − L is between −2.5e-17 and 2.7e-17, at most 0.49 ulp of max(|L|, |R|); M − S − R is 0. The
frame-by-frame values are recorded in DSP-SPECIFICATIONS §2.1 ("Why (Ca) failed"), and the test prints the
count every run. No processing change can meet the clause: M = fl(L + R)/2 is already correctly rounded.

### 2.2 The proposed wording, and its result

> exact wherever L + R and L − R are exact in double, which includes all 16- and 24-bit material; otherwise
> within 1 ulp of max(|L|, |R|)

This restores the condition §2's own text states ("exactly whenever L ± R is exact … and otherwise within one
rounding"). Result at 9320fe62 (job `c-batch2`): 0 frames fail; the largest error is 0.49 ulp, at the same 19
frames. The lead declined to apply the amendment to the gate; it is here for the reviewer. The test
(`test_channels.cpp`) checks the proposed form and prints, every run, that 19 frames fail the clause as
written. That is a test written after the measurement.

### 2.3 Everything measured (implementation-reported)

| target | result | commit, job |
|---|---|---|
| (Ca) as written | **not met**: 19 of 8,820 frames (float32 sines) | b010a18b, `c-ch-run1` |
| (Ca) as proposed | met: 0 frames; 0.49 ulp | 9320fe62, `c-batch2` |
| (Cb) levels against \|cos(φ/2)\|, \|sin(φ/2)\| | 28 levels within 1.6e-08 dB | b010a18b |
| (Cc) orthogonal tones | −6.020600 dB, both | b010a18b |
| (Cd) four channels | mean bit for bit; 0 dB | b010a18b |
| (Ce) `convert()` 2 → 1, 44.1 → 48 kHz | −1.249387 dB against −1.249387 dB; identical to r8brain of the formula | b010a18b |
| (Cf) refusals | same code and message from `render()` and `keyFor()` | b010a18b |
| (Cg) NumPy and SciPy | 15 of 15 bit for bit; 3.4e-06 dB | b010a18b |
| (Ch) golden renders | unchanged | b010a18b, 9320fe62 |
| (Ci) 3, 5, 6, 8 channels | mean in channel order, bit for bit, all four | ab81d767, `c-batch8` |
| (Cj) 2 → 1 with 44.1→48, 44.1→96, 48→44.1, 48→96 kHz | sample for sample equal to the rate change of the formula, all four; 6 → 1 bit for bit | ab81d767 |
| (Ck) 16-bit material | formulas and exact reconstruction: 0 of 8,820 frames fail | ab81d767 |
| (Cl) float32 denormals and tiny values, 36 pairs | formulas bit for bit; no non-finite output | ab81d767 |
| (Cn) bounds | \|M\|, \|S\| ≤ max(\|L\|, \|R\|) at all 8,820 frames; full-scale corners exact | ab81d767 |
| (Cm) NaN and infinity, recorded only | see 2.4 | ab81d767 |

Three SciPy `OptimizeWarning`s in (Cg) are explained (a zero finite-difference Jacobian column for a DC term
of about 1e-16; DSP-SPECIFICATIONS §2.1 and S5-EVALUATION-PLAN §11.1 (K)); the fitted levels are unaffected.

### 2.4 Still unvalidated or undefined

- **Non-finite source samples are rendered, not refused.** With NaN or ±infinity in one frame, `mid`, `side`
  and `mono_sum` render and that frame holds NaN or infinity ((+inf) + (−inf) gives NaN in `mid`). The other
  frames stay finite. §2 defines nothing here. This was seen through the channel modes; whether the render
  path as a whole should refuse a non-finite source is a wider question and was not tested outside them.
- **32-bit integer and 64-bit float sources.** The render path holds a source as float32
  (`SourcePcm::channels`, `Render.h`), so such files are reduced to float32 before any channel mode. No test
  covers them.
- **A channel mode combined with other stages** (repitch, EQ, fades, normalisation, dither, 16-bit output) in
  one recipe: only the two golden cases cover it.
- **Mono to stereo** is checked as two identical copies only.
- **macOS and Windows:** the (Ca) to (Cf) tests ran with the suite in CI at 2043c3a9 on all platforms; (Ci)
  to (Cn) have run on Linux only.
- **Listening and the convention itself** (1/2 against 1/√2): not a measurement; E-115, for the reviewer.

### 2.5 Reproduce

```
B=<worktree>/build/local-gui/tests/sv_tests_editor
mkdir -p /tmp/chdump && SV_CHANNELS_DUMP=/tmp/chdump $B "[channels]"
python3 -I tests/streams/editor/tools/check_channels.py /tmp/chdump
python3 -I tests/streams/editor/tools/diag_curve_fit_cov.py /tmp/chdump
$B "[channelsmore]"
```

---

## Item 3. Vintage sampler styles, `tg.vintage/1`: measured against the targets as first written

No retuning was done for this review. The targets are DSP-SPECIFICATIONS §12, committed in 5e249ad3 before
the implementation. Measurements are those of 15 December (GCC 13.3, Linux x86-64; final run at 2a5da159,
`sv_tests_editor "[vintage]"`, with `tools/check_vintage.py` for SciPy). All implementation-reported.
**Status in the specification: measured, not accepted.**

Where the nominal values come from: the word length and rate are published figures (Wikipedia "E-mu SP-1200"
and "Akai S1000"; soundprogramming.net "Akai MPC60", read 15 December). **Every numeric target below comes from
our own definition**, not from a hardware measurement: the styles are "hardware-inspired" and no emulation is
claimed (D-41).

### 3.1 SP-1200 style (12-bit, 26,040 Hz, no filters)

| target as first written | source of the target | measured | met? |
|---|---|---|---|
| (Va) agrees with a long-double re-implementation within 1e-9 of full scale, away from rounding boundaries | our definition, independent reference | within 4.8e-15 over all 108 renders of the three styles; 20 boundary samples, all in this style, each a neighbouring level | met |
| (Vb) every sample is k/2048; a full-scale ramp gives all 4,096 levels | published 12-bit word length | all k/2048; 4,096 levels | met |
| (Vc) value changes only where a machine sample starts; 26,040 machine samples in 1 s at 44.1 kHz | published 26.04 kHz rate | no change off the grid; 26,040 | met |
| (Vd) a sine at 0.75 fm gives an alias at fm − f above −40 dB re the input (recorded, a characteristic) | our choice of no input filter | 19,530 Hz gives 6,510 Hz at −4.42 dB (SciPy −4.4236 dB) | met |
| (Vg) a full-scale sine never exceeds full scale | our definition | peak 1.000000 | met |
| (Vh) no NaN, infinity or denormal; silence exact; repeatable; length kept; mix 0 bit for bit | §8 defects | all hold | met |

### 3.2 MPC60 style (12-bit, 40,000 Hz, 4th-order Butterworth filters at 0.45 fm)

| target as first written | source of the target | measured | met? |
|---|---|---|---|
| (Va) as above | our definition | within 4.8e-15; no boundary samples | met |
| (Ve) at 96 kHz, **f = 30,000 Hz**: alias with the filter over alias without it = −28.02 dB within 0.05 dB | analog Butterworth at the warped frequency (our filter) | −27.9945 dB against −28.0240 dB (0.030 dB) | met as first written |
| (Ve) **as changed after measuring**: f = 30,050 Hz, −28.15 dB within 0.05 dB | the same formula at the new frequency | −28.1479 dB against −28.1470 dB (0.0009 dB) | met as changed |
| (Vg) a full-scale sine never exceeds full scale | our definition | **first measurement: peak 1.076046** | **missed as first measured** |
| (Vg) the same target **after the processing change** (step 5 limits the output filter to full scale, 2a5da159) | unchanged target | peak 1.000000 | met after the change |
| (Vh) defects | §8 | all hold | met |

### 3.3 S1000 style (16-bit, 44,100 Hz, the same filters)

| target as first written | source of the target | measured | met? |
|---|---|---|---|
| (Va) as above | our definition | within 4.8e-15; no boundary samples | met |
| (Ve) at 96 kHz, **f = 30,000 Hz**: −23.59 dB within 0.05 dB | analog Butterworth (our filter) | −23.3489 dB against −23.5946 dB: **0.246 dB off** | **missed as first written** |
| (Ve) **as changed after measuring**: f = 30,050 Hz, −23.72 dB within 0.05 dB | the same formula | −23.7173 dB against −23.7172 dB (0.0001 dB) | met as changed |
| (Vf) at 44.1 kHz, −6 dBFS tones **from 100 Hz to 19 kHz** equal \|H\|² within 0.01 dB where \|H\|² > −40 dB | our filter | 9 tones **from 100 Hz to 21 kHz**, within 0.00006 dB | met; see the note |
| (Vg) drive: +20 log10(g / tanh g) dB within 0.01 dB at drive 0.25, 0.5, 1 | our definition | +2.3651, +6.3376, +12.0433 against +2.3655, +6.3388, +12.0470 (0.0037 dB) | met |
| (Vg) a full-scale sine never exceeds full scale | our definition | **first measurement: peak 1.015548** | **missed as first measured** |
| (Vg) the same target after the processing change | unchanged target | peak 1.000000 | met after the change |
| (Vh) defects | §8 | all hold | met |

For all styles: (Vi) golden renders unchanged and (Vj) refusals identical from `render()` and `keyFor()` were
met. One vintage render is in the golden table and is byte-identical on Linux, macOS and Windows (CI run
49480464423).

### 3.4 The two changes made after measurement, for the reviewer

1. **(Ve)'s stimulus, 30,000 → 30,050 Hz.** A target change. At 30,000 Hz the S1000 style missed by 0.246 dB.
   The explanation given is that the alias then has two paths (the hold's pattern repeats every 300 Hz and
   2f − fm is a multiple of it), so the single-path formula does not apply. The implementation was not
   changed. Both results stand in §12. **The explanation was not tested independently**, for example by a
   stimulus that is predicted to fail in the same way.
2. **Step 5's limit to [−1, 1].** A processing change, made so that (Vg)'s unchanged peak target holds. It is
   a hard clip of the output filter's ringing (7.6 % and 1.6 % over full scale before it). A hard clip adds
   its own distortion; **that distortion was not measured**. (Va)'s long-double reference includes the same
   limit (`test_vintage.cpp:140`), so (Va) shows that the code follows the changed definition, not that the
   change is right.

**Note on (Vf):** the target says tones up to 19 kHz; the record says tones up to 21 kHz were measured. The
record's range is wider than the target's, so the target's range is covered, but the texts differ and I have
not re-run it to confirm which tones were used.

Reproduce: `$B "[vintage]"`, then `SV_VINTAGE_DUMP=<dir> $B "[vintage]"` and
`python3 -I tests/streams/editor/tools/check_vintage.py <dir>`.

---

## Item 4. Isolation audit: what the app can reach, and its validation status

**Result: every unvalidated function is refused with the options the app uses.** One labelling gap was
found and narrowed: the vintage styles (see 4.3).

### 4.1 How the app reaches the renderer

- `app/gui/AppModel.cpp:3059`: `const render::FileRenderer renderer;` (default options).
- `modules/sv_editor/src/EditorDocument.cpp:96`: `render::RenderOptions {}` for the editor's controller.
- No source under `app/`, `modules/` or `tools/` turns `enableProposedMethods` or `acceptVersionMismatch` on,
  and `channelsByDefault` is false. Proven by the ctest "editor: isolation audit: nothing under app/, modules/
  or tools/ turns proposed (unreviewed) methods on" (`tools/check_proposed_methods_off.cmake`; 324 files read).

### 4.2 Unvalidated functions: refused by default (proven by test)

`tests/streams/editor/test_isolation_audit.cpp`, at ab81d767, job `c-batch8`: **22 of 22 refused**
(`unsupported_stage`) with default options, and `convert()`'s channel changes refused (`unsupported_settings`).

| function | why it is not validated |
|---|---|
| DC removal (`tg.dc-remove/1`) | proposed, not reviewed |
| channel modes `mono_sum`, `left`, `right`, `swap`, `mid`, `side`; polarity; `convert()` C → 1, 1 → 2 | `tg.channels/1` held: (Ca) not met as written |
| pitch shift keeping the length or the formants; time stretch | no stretcher passes S-5 |
| filter, compressor, saturation, soft clip, transient shaper | not implemented |
| linear-phase EQ; stereo width with bass mono | not implemented |
| vintage sampler S950 and Amiga styles | rate not decided (Q38) |
| amplitude envelope | not implemented |
| loudness normalisation (`tg.loudness/1`) | proposed, not reviewed |

The editor's panels show the refusal's reason for these (`modules/sv_editor/gui/EditorWindowA.cpp`, the
`k…` texts at lines 28 to 40).

### 4.3 Functions that render by default: all implementation-reported

None of these has a recorded acceptance by the independent reviewer, so none is "validated" in D-52's sense.
They are measured against written targets in DSP-SPECIFICATIONS and by the editor's tests.

| function | method | note |
|---|---|---|
| crop, reverse, gain, peak normalisation | renderer 0.3.0, `tg.normalise.peak/1` | exact definitions |
| true-peak measurement and normalisation | `tg.truepeak/1`, `tg.normalise.true-peak/1` | |
| fades | `tg.fade/1` | |
| repitch (speed change) | `r8brain.24/7.7` | |
| loop points and baked crossfade | `tg.loop-xfade/1` | |
| EQ, minimum phase | `tg.eq.biquad/1` | |
| stereo width without bass mono | `tg.width/1` | |
| sample-rate conversion in `convert()` | `r8brain.24/7.7` | 33 measured rate pairs |
| word length and TPDF dither | `sv-dither/1` | |
| spectrogram, slicing, keyboard audition | `tg.spectrum/2`, `tg.onset.flux/1` | display and markers; they change no audio |
| **vintage sampler: SP-1200, MPC60, S1000 styles** | `tg.vintage/1` | **two changes after measurement wait for the reviewer (item 3.4)** |

**The gap, and what was done.** The vintage styles render by default and were labelled only as
"hardware-inspired, no emulation claimed". Nothing told the user they are not independently reviewed. The style
control's tooltip now adds: "Measured by its developers (DSP-SPECIFICATIONS 12); not yet independently
reviewed." (`EditorWindowA.cpp`, 8f570b24). A tooltip is a weak label. A visible badge, or switching the three
styles off for the beta until the reviewer accepts items 3.4, are an owner and lead decision (owner question
C-18); neither was built, because a visible change is a design change.

Not audited here: the former Streams D and E (analysis, similarity), which are separate sections of this file.

Reproduce: `$B "[isolation]"` and
`cmake -DSOURCE_DIR=<worktree> -P tests/streams/editor/tools/check_proposed_methods_off.cmake`.

---

## Editor engineering decisions (Q23, Q24, Q36, Q13 limit)

Added 22 December 2026, 11:45 UTC, documentation only: no code, build or new measurement. Everything is
**implementation-reported**. Where the record holds no measurement the entry says **ERROR**, never pass.
Paths are from the repository root; "spec" is `docs/research/editor/DSP-SPECIFICATIONS.md` and "D-16 table" is
`docs/research/editor/D-16-ACCEPTANCE-CRITERIA-PROPOSAL.md` (first committed 0b02cba9, 2 December; last changed
fda0f14c, 15 December).

Cross-platform, for all four: the editor and organisation suites run in the integration CI on macOS arm64,
Windows x64, Linux x64 (ASan) and macOS TSan. The latest run on record is 50972931882 (integration e392b525);
its only failures are the four intended ones. Job numbers for that run are not recorded in this file. Earlier
runs with job numbers: 49480464423 and 50930092256 (item 2 and DSP-SPECIFICATIONS §2.1). The Python
cross-checks (`tests/streams/editor/tools/check_*.py`) are **not run on macOS or Windows**; they ran in the
Linux cloud workspace only.

### Q23. The editor's acceptance criteria (D-16)

**The decision asked:** whether the targets below are the editor's acceptance criteria. D-16 adopts DSP-Lab's
provisional standards "with independent validation". DSP-Lab has no code yet, so no row was measured through
DSP-Lab; the references are this repository's own independent ones (D-16 table lines 13 to 30).

**Every criterion as first written, where it lives, and its state.** Line numbers are in the D-16 table.

| process | criterion as written (where) | state |
|---|---|---|
| gain, stage 9 | bit-identical to the NumPy reference (line 36) | met |
| clipping and overs | exact counts, no hidden limiter (line 37; spec §3) | met; **ERROR:** no systematic NaN/Inf test per stage |
| peak normalise | bit-identical; default −0.3 dBFS stored (line 38; spec §4) | met |
| true-peak normalise | measured true peak equals the target within 1e-12 (line 39) | met |
| true peak `tg.truepeak/1` | EBU 3341 tolerance +0.2/−0.4 dB; never below the sample peak; over-read ≤ +0.2 dB (line 40) | met on the cases run; **ERROR:** the other EBU 3341/3342 cases. See Q24 |
| loudness `tg.loudness/1` | EBU 3341 tests 1 to 5 within ±0.1 LU; coefficients within 1e-12 (line 41) | met; refused by default; **ERROR:** EBU tests beyond 1 to 5 |
| fades `tg.fade/1` | bit-identical; first and last faded frame silent (line 43) | met; **ERROR:** no click measure at fade ends |
| loop crossfade | equal to the written formula (line 44) | met; **ERROR:** no independent (non-ported) reference |
| DC removal `tg.dc-remove/1` | output mean < 1e-15; sine returned within 1e-15 (line 45; spec §1) | met; refused by default. See Q36 |
| DC high-pass `tg.dc-highpass/1` | as specified in spec §1 (line 46) | **ERROR: not implemented** |
| channel modes `tg.channels/1` | bit-exact; M + S = L and M − S = R exactly (line 47; spec §2.1 (Ca)) | **changed after measurement, not accepted:** item 2.1 and 2.2 above |
| stereo width `tg.width/1` | any width within 6 ulp of max(\|L\|,\|R\|) (line 48; spec §11) | met (2.20 ulp); **the bound was changed from 2 to 6 ulp after the first measurement**, disclosed in spec §11 |
| EQ `tg.eq.biquad/1` | within 0.0001 dB and 1e-6 rad where above −60 dB; 0 dB bands identity (line 49; spec §10) | met; **amended after measurement** (0 dB bands are skipped), disclosed in spec §10; linear phase **ERROR: not implemented** |
| resampling and repitch | ±0.01 dB to 0.9 × Nyquist; ≥ 100 dB stopband; ±0.1 cent; latency ±0.01 sample; THD+N < −100 dB (line 50; spec §6) | met; **ERROR:** r8brain's THD+N below the float32 floor |
| export conversion | as resampling (line 51; spec §9) | met |
| dither `tg.tpdf/1` | mean 0; variance 1/4 LSB²; \|error\| ≤ 1.5 LSB; same key, same bytes (line 52; spec §7) | met; **ERROR:** no stated confidence interval for the variance test |
| determinism | byte-identical renders across platforms (line 53) | met: 18 of 18 golden renders on three platforms (CI 49480464423) |
| pitch shift keeping length; time stretch | S5-CRITERIA.md T1 to T11 (lines 54, 55) | **no candidate passes.** T2's instrument has finding H1 (item 1). T9's instrument is not reviewed. **T11 ERROR** (owner's test) |
| classic Akai stretch; AKAIZER-like | S5-CRITERIA.md V1 to V6 (lines 66, 67) | **ERROR: not implemented** |
| vintage sampler `tg.vintage/1` | spec §12 (Va) to (Vj) (line 68) | **(Ve) and (Vg) changed after measurement, not accepted:** item 3 above |

**Changed after measurement, in one list:** (Ve) and (Vg) of the vintage sampler (item 3.4); (Ca) of the channel
modes (item 2); the stereo width bound, 2 to 6 ulp (spec §11); the EQ's 0 dB-band amendment (spec §10). The last
two were made on 2 December and are disclosed in the spec; I have not re-derived them for this review.

**Limitations.** The D-16 table's "measured" cells cite the commits of each measurement; they were not re-run for
this section. The table is a proposal: nothing in it is accepted.

Reproduce any row: `<worktree>/build/local-gui/tests/sv_tests_editor "[editor]"`, and for a single area its tag,
for example `"[truepeak]"`, `"[eq]"`, `"[vintage]"`, `"[channels]"`.

### Q24. True peak: is a 4× oversampled meter enough?

**Method as implemented.** `modules/sv_dsp/src/TruePeak.cpp` (last changed c59c8a3d): 4× interpolation with a
97-tap Kaiser-windowed sinc, 25 taps per phase (line 11); `truePeak()` at lines 90 and 91. It follows the method
of ITU-R BS.1770-4 Annex 2 (oversample, then take the largest magnitude). It is never below the sample peak.

**Criterion as first written** (D-16 table line 40): EBU Tech 3341 tolerance +0.2/−0.4 dB; never below the
sample peak; over-read ≤ +0.2 dB.

**Measured** (spec §4, lines 245 to 282; commit 2b678337; Linux, GCC 13.3, 48 kHz, one channel). The reference
is `tests/streams/editor/tools/check_truepeak.py`: the ideal band-limited peak by 64× FFT zero-padding with
parabolic refinement, written apart from the meter. Values are the meter minus the reference, in dB.

| signal | reference (dBTP) | `tg.truepeak/1` | libebur128 |
|---|---|---|---|
| EBU 3341 test 15, fs/4, 0.5 FS | −5.933 | +0.019 | +0.016 |
| fs/4, 0.5 FS, other phase | −5.808 | −0.039 | −0.100 |
| EBU 3341 test 17, fs/6 | −6.012 | −0.009 | −0.009 |
| EBU 3341 test 18, fs/8 | −5.960 | +0.007 | +0.017 |
| EBU 3341 test 19, fs/4, 1.41 FS | +3.072 | +0.019 | +0.016 |
| tone at 0.45 fs | −6.02 | −0.108 | the same |
| two equal adjacent samples | −3.922 | −0.056 | −0.149 |
| two opposite adjacent samples | −5.255 | −0.163 | −0.276 |
| step | −4.873 | −0.066 | −0.115 |
| Gaussian noise σ 0.2 | −0.919 | −0.221 | −0.509 |
| Gaussian noise σ 0.2, another seed | −0.892 | **−0.256** | −0.263 |

- **Worst over-read found: +0.019 dB.** Worst under-read found: **−0.256 dB**, on noise.
- EBU 3341 tests 15 to 19 are within tolerance, and the test asserts it (`tests/streams/editor/test_measure.cpp:231`;
  the other true-peak cases are at lines 74 and 132).
- The spec also gives a bound from the 4× grid alone: at most −20 log10 cos(π f / 4 fs) for a component at f,
  which is 0.05 dB at fs/8 and 0.38 dB at 0.75 × Nyquist (spec §4, lines 242 to 244). That is a formula, not a
  measurement, and it does not include the interpolator's roll-off near Nyquist.

**The trade-off for the reviewer.** The meter meets the EBU tolerance on the cases run and reads closer to the
reference than libebur128 on every case in the table. Its under-read on noise (0.22 to 0.26 dB) is inside the
EBU tolerance of −0.4 dB but is not zero, so a file normalised to −0.3 dBTP by this meter can have a true peak
near 0 dBTP. An 8× meter was **not built or measured**; how much it would recover is **ERROR (no measurement)**.

**Limitations.** One rate (48 kHz) and one channel in the reference comparison. The other EBU 3341 and 3342
cases are **ERROR (not run)**. `check_truepeak.py` has not run on macOS or Windows.

Reproduce: `mkdir -p /tmp/tp && SV_TP_DUMP=/tmp/tp $B "true peak: EBU*"`, then
`python3 -I tests/streams/editor/tools/check_truepeak.py /tmp/tp`; and `$B "[truepeak]"`.

### Q36. DC removal: the region's mean now, a high-pass later, or both?

**What is implemented.** `tg.dc-remove/1`: per channel, the region's mean is subtracted (spec §1, lines 13 to 16).
Code: `modules/sv_render/src/Render.cpp:270`. **It is refused by default** (`Render.cpp:144`,
`unsupported_stage`), and the editor shows the reason (`modules/sv_editor/src/EditorController.cpp:371`). The
isolation audit proves the refusal (item 4.2).

**What is not implemented.** `tg.dc-highpass/1`: a 2nd-order Butterworth high-pass at 5 Hz, run forward and
backward. It is specified only (spec §1, lines 30 to 37). **ERROR: no code and no measurement.**

**Criterion as first written** (D-16 table line 45): output mean below 1e-15; a sine returned within 1e-15.

**Measurements on record** (commit 5dc389b; `tests/streams/editor/test_processing.cpp:259`; Linux, GCC 13.3):
the criterion is met on a constant offset plus a sine; a channel without offset changes by less than 1e-17;
silence stays exactly zero; reversing before or after gives the same result within 1e-16 (spec §1, test plan).
The individual figures behind "met" are not written in the spec beyond these bounds.

**The trade-off, from the specification (not measured):**

| | region mean (implemented, refused) | 5 Hz high-pass (specified only) |
|---|---|---|
| a constant offset | removed exactly | removed |
| a drifting offset in a long recording | **not removed** | removed |
| audio above 0 Hz | untouched | −6.02 dB at 5 Hz, −0.26 dB at 10 Hz, −0.017 dB at 20 Hz |
| edges | none | two-sided impulse response: pre-ringing on a sample that starts at full level, unless the edges are handled |
| matches the recipe schema's wording ("high-pass at 5 Hz, zero-phase") | **no**: the schema text would need the lead's change | yes |

**Known limitations.** No measurement on real material with drift. No measurement of the high-pass's edge
behaviour, because it does not exist. Whether "both" (mean by default, high-pass as an option) is wanted is a
product question as well as an engineering one.

Reproduce: `$B "proposed DC removal*"`.

### Q13, limit part. The 4,096 slice-marker limit

**Where it is enforced.** In code only: `modules/sv_virtual/include/sv/virtual/Slices.h:87`
(`maxSliceMarkers = 4096`), checked when a marker set is validated and when one is changed
(`modules/sv_virtual/src/Slices.cpp:110` and `:306`; last changed 15f1c2d8). The editor's "equal" slicing clamps
its count to 1 to 4,096 (`modules/sv_editor/src/EditorController.cpp:587`).

**Where it is not.** `docs/adr/ADR-0031-slice-markers-table.md` and `schema/migrations/0013_slice_markers.sql`
(e8620efb) do not state the number. The table has no CHECK on the count: its key is `(virtual_id, seq)` with
`seq >= 0`. So the database itself would hold more; only the module refuses.

**What was measured at the limit.**
- 4,097 markers are refused with `invalidArgument`, and nothing is written
  (`tests/streams/organisation/test_slices.cpp:195`).
- **ERROR: no test saves exactly 4,096 markers and reads them back.**
- **ERROR: no time, memory or interface measurement at 4,096 markers is on record** (saving, loading, drawing
  the markers, making 4,096 virtual samples from them, undo and redo of that step).

**What a larger limit would need** (not built, not measured):
- the measurements above, at the new limit, before the constant changes;
- no schema change, since the table does not hold the limit;
- a check of anything sized from the constant in `sv_virtual` and the editor's marker drawing;
- a decision whether an existing library's markers above an old limit could ever exist (they cannot today,
  since the module refuses them).

**Limitations.** `sv_virtual` was the former Stream B's module; this subsection reads its code and tests and
did not run them.

Reproduce the refusal: `<worktree>/build/local-gui/tests/sv_tests_organisation "*slice*"` (the case containing
line 195).

# Near duplicates and similarity (former Stream E): submission for the independent reviewer (D-52)

Written 22 December 2026 on `integration-work/E-d52`. **Everything here is implementation-reported.** All audio is
generated: **no figure is real-world accuracy**; what real-world evaluation needs is in N.6. Nothing in this submission
changes a threshold, a test or the method in the app: `near-duplicate/0.1-proto` stays until the reviewer answers.
The owner's concern (D-52): near-duplicate precision 0.071 on 10,000 generated tonal one-shots (RESULTS.md §8.1).

## N.1 Root cause: why different notes of one timbre score as near duplicates

**Method.** `prototypes/similarity/study_adjacent_notes.py`, development class set, seed 701 (96 originals of 12
generated families; 6,576 pairs), run once on 22 December at commit `435d0290`+ (script unchanged since `3115038c`),
cloud workspace. Raw output: `prototypes/similarity/results/d52_adjacent_notes_dev701.{json,txt}`. Reproduce:
`cd /tmp && OPENBLAS_NUM_THREADS=1 python3 -I <repo>/prototypes/similarity/study_adjacent_notes.py --out out.json` (needs FFmpeg; about 1 minute).

**How the 0.1 score is made.** `fingerprint/0.1-proto` keeps, per time-frequency cell, the sign of the spectral fine
structure (level minus its ±3-bin average; bins of 21.5 Hz) and a mask bit for cells within 35 dB of the sound's loudest
cell. The score of a pair is the share of agreeing signs **over the cells masked in both sounds only**, at the best
time offset, provided those shared cells are at least half of the smaller mask and a quarter of the larger.

**Score distributions (development seed 701):**

| Class | Pairs | 0.1 score p05 / p50 / p95 | At or above medium (0.8748) | At or above high (0.9726) | Cells in both ÷ cells in either (median) |
|---|---|---|---|---|---|
| near duplicate (true variants, 8 relations) | 768 | 0.897 / 0.997 / 1.000 | 96.2 % | 81.5 % | 0.958 |
| same sound, other note: 1 semitone | 112 | 0.000 / 0.546 / 0.887 | 7.1 % | 3.6 % | 0.347 |
| 2 semitones | 112 | 0.000 / 0.601 / 0.845 | 4.5 % | 2.7 % | 0.353 |
| 3 semitones | 112 | 0.000 / 0.582 / 0.869 | 4.5 % | 2.7 % | 0.364 |
| 5 semitones | 112 | 0.000 / 0.559 / 0.867 | 3.6 % | 0.9 % | 0.347 |
| 7 semitones (a fifth) | 112 | 0.000 / 0.648 / 0.939 | 17.9 % | 0.9 % | 0.391 |
| 12 semitones (an octave) | 112 | 0.000 / 0.696 / 0.977 | 33.9 % | 7.1 % | 0.398 |
| other note, all distances | 672 | 0.000 / 0.606 / 0.947 | 11.9 % | 3.0 % | 0.369 |
| repitched copy (varispeed ±1, ±2, ±12) | 576 | 0.000 / 0.564 / 0.975 | 14.8 % | 5.2 % | 0.385 |
| similar, same family, different sounds | 336 | 0.000 / 0.550 / 0.942 | 10.4 % | 1.8 % | 0.337 |
| unrelated, other family | 4,224 | 0.000 / 0.000 / 0.583 | 0.1 % | 0.0 % | 0.000 |

By family, other notes reach the medium threshold for 20.8 % of plucks and stabs, 18.8 % of pads, 17.7 % of plain
tones, 3.1 % of basses, 1.0 % of Reese and FM sounds. In a tonal sound 76 to 88 % of the masked cells carry a positive
sign (they are spectral peaks); in a clap 65 %.

**Cause 1: established on this development set.** The score ignores every cell that only one of the two sounds has.
For two notes of one patch only about 37 % of the masked cells are shared (0.958 for true variants), but those shared
cells are where harmonics of both fall, and at a harmonic the sign is positive in both, so they agree. The coverage
rule (half of the smaller mask) lets such pairs through. It is strongest where harmonics coincide: an octave (33.9 %)
and a fifth (17.9 %), then a semitone (7.1 %, the main lobes of low harmonics overlap). The same mechanism makes a
repitched copy pass (14.8 %); the app already classifies those first as pitch relationships (D-44), which the
fingerprint alone does not.

**Cause 2: still a hypothesis, not measured here.** The 10,000-sound set is denser than a semitone grid: random
fundamentals, many within a fraction of a 21.5 Hz bin of each other. There the fine structure itself is nearly equal
(limitation L1 since December: two low sine tones at 73 and 82 Hz scored 0.99). The class set has no pairs closer than
a semitone, so this run cannot separate cause 2 from cause 1; the validation below adds such pairs.

**Why precision falls with library size.** Each sound's 20 nearest spectral neighbours are verified. True variants per
sound stay constant; same-timbre neighbours grow with the library, so false pairs grow about linearly in N while true
pairs do not (0.238 at 1,000, 0.071 at 10,000). Any fix has to lower the false-positive rate per comparison of
same-timbre sounds, not the candidate count.

## N.2 Taxonomy and decision procedure (what the code does today)

Two separate functions with separate outputs. **Duplicate detection** answers "is this the same recording?"
(`duplicatesOf`, `pitchRelationsOf`; classes 1, 2, 3, 5, 6). **Sound discovery** answers "what sounds like this?"
(`findSimilar`; class 4), is never stored as a duplicate (`duplicate_groups.kind` rejects it) and never offers a
decision. A match in the discovery list may carry a duplicate label, taken from the duplicate functions.

| # | Class (approved wording, D-43) | Definition | Evidence | Must never be confused with |
|---|---|---|---|---|
| 1 | Identical file | the same bytes | equal content hash (xxh3-128 of the file) | 2: different bytes |
| 2 | Same audio | other bytes, the same decoded audio | equal PCM hash (rate and channels included) | 3: any changed sample, another sample rate |
| 5 | Repitched copy | one recording at another speed: pitch and length change together | pitch-variant check passes at a shift of 0.5 semitone or more that beats no shift; durations scale with the shift | 3 (D-44: never a near duplicate); 6 |
| 6 | Same sound, other note | the shift check passes and the durations do not scale: a length-kept shift, or another note of one instrument | as 5, durations not scaling | 3; 5; and it is not evidence of one recording (L6) |
| 3 | Near duplicate | the same recording after gain, trim, rate conversion, re-encoding, moderate noise or mild EQ | verified fingerprint score at or above the threshold (medium 0.8748, high 0.9726) | 5, 6 (decided first); 4: an embedding or vector never makes a near duplicate |
| 4 | Similar sound | not a duplicate: sounds alike | cosine of comparable vectors (today two DSP vectors; no model, D-13) | every duplicate class |

**Decision order for a pair** (`classify()`, `Classification.cpp`), first match wins: 1 equal content hash; 2 equal PCM
hash; 5 or 6 if a pitch shift explains the pair better than no shift (if it does but scores below its own threshold:
nothing, and not a near duplicate either); 3 fingerprint score at or above medium; 4 otherwise, by vector similarity.
In the app a pair's pitch check runs only for the selected sample's 10 nearest pitch-independent neighbours, so the
stored near groups are built **without** the pitch check: there the order 5/6 before 3 is not enforced (a gap; N.4).

**Deterministic tests per class today:** `test_classification.cpp` (every class and the order, hand-built evidence);
`test_kinds.cpp` (one kind per pair; no group holds two sounds with the same audio); `test_library_similarity.cpp`
(generated WAV files through the real scanner and schema: a byte copy = 1; the same PCM with another chunk = 2; −6 dB
and 48 kHz copies = 3; a +2 semitone varispeed copy = 5; the same patch 3 semitones up at the same length = 6; a gain
copy never 5 or 6); `test_near_duplicates.cpp` (your decisions win; star groups); the app self-test (the same through the tab).
**Proposed per-class set for validation:** N.5.

## N.3 What was prototyped (development seed only; nothing adopted)

At the best offset of the 0.1 score, `union` = agreeing cells ÷ cells masked in **either** sound inside the overlap.

| Development seed 701, 768 positives, 5,808 negatives | Threshold | Recall | False positives | Precision in this set |
|---|---|---|---|---|
| 0.1 score at its medium threshold | 0.8748 | 0.962 | 206 (other note 80, repitched 85, same family 35, other family 6) | 0.782 |
| 0.1 + the 0.2 duration gate, medium | 0.8748 | 0.958 | 147 (other note 80, repitched 47, same family 18, other family 2) | 0.834 |
| 0.1 score at 1 % of negatives | 0.9698 | 0.831 | 58 | 0.917 |
| `union` at 1 % of negatives | 0.7438 | 0.854 | 58 | 0.919 |
| 0.1 score at 0.1 % of negatives | 1.0000 | 0.001 | 0 | n/a |
| `union` at 0.1 % of negatives | 0.9218 | 0.566 | 5 | 0.989 |

Reading: for other notes `union` has a 95th percentile of 0.45 (0.65 for plain tones, the worst family; the maximum was not recorded) while true variants have a median of 0.94, so `union`
separates the class that causes the problem, and gives an operating point at 0.1 % that the 0.1 score does not have.
It costs recall on trims, AAC and the combination (their `union` p05 is 0.56 to 0.60), and the duration gate does nothing
for other notes (same length). Neither is sufficient alone. These thresholds were read off the development set and are
not proposed as they stand.

## N.4 Proposed improvement (for the reviewer's answer before anything is built into the app)

`near-duplicate/0.3` (name reserved, not implemented), each part to be developed on development seeds only:
1. **Union-normalised agreement** as the score, with the best offset chosen for it (not for the 0.1 score), and a
   tolerance band for trims: cells outside the overlap in time are not counted against the pair.
2. **Pitch relationships decided first for stored groups too:** a candidate pair is checked for a shift before it can
   be a near duplicate (D-44 in the grouping, closing the gap of N.2). Cost: one pitch check per candidate pair that
   passes the fingerprint (2.3 ms in C++, RESULTS §4.3).
3. **The duration gate of 0.2** kept as a cheap pre-filter (fresh-set result: RESULTS §7).
4. **Near-unison tonal sounds (cause 2):** a finer-resolution check for pairs that pass 1 to 3 (for example the phase
   or exact-frequency agreement of the strongest partials over time). To be researched; no claim yet.
Alternatives considered and not proposed: lowering the candidate count (hides recall, not the rate); raising the 0.1
threshold (no operating point at 0.1 %: the table above); embeddings (blocked on D-13, and never a duplicate test).

## N.5 Validation specification (proposed; the reviewer's to change)

**Datasets** (`prototypes/similarity/fresh_sets.json`, key `d52_near_duplicate_validation`; committed at `563c6958`,
before any candidate code): generated, deterministic, seeded.
- **Class set** (`audio_gen.py`): per original, a byte copy (1), the same PCM in another container chunk (2), the 8
  near-duplicate relations (3), varispeed at ±1, ±2, ±12 (5), the same patch at ±1, ±2, ±3, ±5, ±7, ±12 semitones (6),
  same-family and other-family pairs and noise twins (4 or nothing). To add before the evaluation seed is touched, on
  the reviewer's agreement: near-unison pairs at ±5, ±10, ±25, ±50 cents (cause 2), and velocity layers of one note.
  Development seed **701**; evaluation seed **801**, untouched.
- **Tonal library set** (the app's own service, real scanner): random detuned-saw one-shots with gain and 48 kHz
  variants. Development seed **20261215** (1k, 10k); evaluation seeds **811** (1k), **812** (10k), **813** (100k), untouched.
- Spent and never reused as fresh: 202, 302, 501, 502, 601, 602.
- The evaluation sets are generated and scored **once**, after the reviewer has answered this specification and the
  candidate is frozen in a commit; the 0.1 method is scored on the same sets in the same run.

**Metrics**, per class and overall, for 0.1 and the candidate: precision, recall, false positives per 1,000 sounds in
the library, and for the class set the confusion matrix over the six classes plus "nothing"; on the tonal library set
at 1k, 10k and 100k. Counts always given beside rates. Confidence bands (medium, high) separately.

**Proposed acceptance thresholds (proposals only; nothing is changed by this document):**

| Measure | Proposed | 0.1 today (generated data) |
|---|---|---|
| Class set, evaluation seed: recall of near duplicates at medium | ≥ 0.93 | 0.963 (seed 601) |
| Class set: other-note pairs called near duplicate, at medium | ≤ 1 % | 11.9 % (dev 701) |
| Class set: repitched copies called near duplicate after the class order | ≤ 1 % | 14.8 % by the fingerprint alone (dev 701) |
| Class set: classes 1 and 2 | exact (100 %, by hash) | exact |
| Tonal library, 10k: precision at high confidence | ≥ 0.90 | 0.092 |
| Tonal library, 10k: precision at medium | ≥ 0.70 | 0.071 |
| Tonal library: recall of the generated variants | ≥ 0.95 | 1.000 |
| Tonal library: false near-duplicate pairs per 1,000 sounds, at 1k, 10k, 100k | ≤ 20 at high confidence, and not growing faster than linearly | at high confidence about 1,000 at 1k (1,487 pairs, 492 true) and about 4,700 at 10k (51,527 pairs, 4,766 true) |

If the candidate misses any of these on the evaluation seeds, that is the result: it is recorded, 0.1 stays, and the
suggestions stay behind the experimental switch.

**Performance and memory budgets for the candidate** (cloud workspace figures, labelled; the Mac is not measured):
first pass from audio ≤ 60 ms per decoded sound at 10k (0.1: 29.3 ms); a new sound indexed at 100k ≤ 100 ms (25 ms);
Similar-tab query p95 < 100 ms at 1M (21 ms); added memory no higher than today's (1,120 MiB at 1M, itself above the
owner's pending budget, E-Q4); cache no more than 1.5 times today's bytes per sound.

## N.6 What generated data cannot show, and what real-world evaluation needs

Generated sounds have ideal harmonics, no room, no layered processing, and variants made by known operations. Real
libraries contain multisampled instruments, velocity layers, round-robin takes, re-sold and re-normalised packs. A
real-world figure needs pairs from a real library judged by a person: owner question E-Q5 (about 200 proposed pairs
marked same / not the same, frozen before any method revision, nothing leaving the owner's Mac). Until then every
near-duplicate result is labelled generated-data, and the suggestions are labelled experimental in the app.

## N.7 In the app now (this branch)

- **The experimental near-duplicate suggestions switch.** One constant, `service::experimentalNearDuplicatesDefault`
  (`LibrarySimilarity.h`), currently `true` (today's behaviour; the owner has not answered item 3). Off: no "Near
  duplicate" is listed, labelled or offered for a decision; "Identical file", "Same audio", Find Similar Sounds and the
  pitch-relationship section are unchanged (tested: the same matches, the same scores); decisions already recorded are
  kept. The Similar tab shows the switch and says what experimental means. A choice made by the user is saved and
  wins over the default.
- **Suggestions only, by test:** `similarity service: the experimental near-duplicate suggestions switch, both states;
  and nothing in the library or the catalogue changes`: after indexing, both switch states, every query, a decision,
  its withdrawal and two regroupings, every library file is byte-identical with the same size, time and name, no file
  or folder was added or removed, and the sample, attribute and catalogue rows are unchanged. With the two source
  scans (`test_kinds.cpp`, `test_service_invariants.cpp`).
- Open for a later round (P2, not started): memory at one million sounds; the bench design is in
  `docs/streams/E-checkpoint-2026-12-22.md`.

## N.8 Engineering decision Q53: which budget set applies to similarity search (D-47, provisional)

**Decision asked.** D-47 (`docs/registers/decision-register.md:170`) keeps two budget sets side by side until the
owner chooses; neither replaces or relaxes the other. Owner question E-Q4 (`docs/parallel/owner-questions/E.md`). Stream
E changed neither set. Everything below is implementation-reported; cloud workspace (2 shared vCPU, Linux x86-64),
generated or seeded data: not the reference Mac, not real-world.

**The two sets as first written.**

| Axis | Draft budgets (`docs/research/similarity/ARCHITECTURE.md:337`, §6.1; written 1 December for 512-value embeddings through an approximate index, on the reference Mac) | Reviewer's proposed targets (D-47, 2 December) |
|---|---|---|
| Query latency | ANN plus exact re-rank, one query at 1M: p95 ≤ 50 ms; end to end with SQL filters and rows: p95 ≤ 150 ms | warm search p95 < 100 ms; cold search p95 < 500 ms |
| Recall | recall@10 of the ANN against exact ≥ 0.95, on real embeddings | recall@10 ≥ 0.95 |
| Memory | ≤ 256 MiB resident of similarity structures per model at 1M (mapped vector files may add reclaimable page cache) | < 1 GB of additional similarity-engine memory at 1M |
| Sizes | 1M | 10k, 100k, 1M and 5M |
| Build | full build at 1M ≤ 15 min, background | indexing throughput measured |
| Incremental | ≤ 1 ms amortised per insert (into the index) | incremental update cost measured |
| Other | off the interface thread | never on the GUI or audio threads; indexes persist across restarts; configurable background-indexing limits; peak memory and storage measured |

Earlier side-by-side record for the December index study: `docs/research/similarity/BUDGETS-SIDE-BY-SIDE.md`.

**What the app does, so which rows apply.** Exact search only (no approximate index, D-47), over two DSP vectors of 66
and 160 values in `feature_vectors`; no embedding model (D-13). Recall against exact is therefore 1 by construction, not
a measurement of an ANN: the recall rows are **not applicable today and not evidence for either set**.

**Criteria fixed before the runs.** `docs/research/similarity/SCALE-VALIDATION-PROTOCOL.md:35-42` (C1 to C8), commit
`d66f4d47`, pushed before the bench existed: C1 takes the draft's 50 ms for warm `findSimilar`, C2 and C3 the
reviewer's 100 ms and 500 ms, C5 both memory figures; C4, C6, C7 and C8 are Stream E's own engineering criteria.

**Procedure** (hidden benches, not run by ctest; each through the shared slot; raw output in
`prototypes/similarity/results/scale-2026-12-22/`):
- seeded libraries: `tests/streams/similarity_service/bench_scale.cpp:119`;
  `SV_SCALE_N=10000 build/local-gui/tests/sv_tests_similarity_service "[.scale]"`, likewise `100000`, and
  `SV_SCALE_DIR=<dir with 6 GB free> SV_SCALE_N=1000000 …`;
- from audio, 10,000 generated files: `tests/streams/similarity_service/bench_service.cpp:91`;
  `SV_BENCH_FILES=10000 build/local-gui/tests/sv_tests_similarity_service "bench: the similarity service on a generated library"`;
- before: commit `ee954537`; after: code of `8e1fac7f` (threaded exact search for interface queries,
  `modules/sv_similarity/src/VectorIndex.cpp:282`; regrouping reads only named sounds; two bytes of cache state per item).
  One run each; the after run is the one complete run of 22 December 02:22 to 02:28 UTC (interrupted runs discarded).
  Records: `docs/research/similarity/RESULTS.md:965` (§8.1) and `:1010` (§8.2).

**Raw measurements** (p95 in ms unless said; each cell "before → after"; a second figure in brackets is another run before):

| Measure | 10k | 100k | 1M |
|---|---|---|---|
| warm `findSimilar`, Spectral (66 values) | 1.01 → 1.26 | 4.85 (3.31 in a first run) → 4.40 | 43.2 → 20.8 |
| warm `findSimilar`, Pitch-independent (160 values) | 1.08 → 1.28 | 7.02 (4.26) → 5.63 | 54.9 → 31.3 |
| warm Similar-tab query (`findSimilar` + `duplicatesOf`, with rows) | 1.16 → 1.40 | 4.98 (3.49) → 4.64 | 43.5 → 21.0 |
| cold first query (guest page cache dropped; not a reboot) | 2.2 → 2.2 | 6.3 (4.8) → 4.8 | 47.3 → 28.0 |
| start-up until searchable | 55 → 64 | 606 (657) → 581 | 7,244 → 7,001 |
| a new sound indexed at N, per sound (decode, methods, writes, 20 candidates verified) | 19.2 → 21.9 | 25.4 → 25.0 | 82.8 → 72.6 |
| a pass with nothing new | 27 → 23 | 394 → 308 | 8,440 → 7,739 |
| added resident memory after start-up, MiB | 49 → 49 | 442 → 438 | 1,273 → 1,120 |
| added resident memory after a pass, MiB | n/a → 60 | 576 → 549 | 1,763 → 1,453 |
| first pass from audio, per decoded sound | 29.3 ms (10,000 generated files; scan 162.6 s on one thread) | not measured | not measured |

**Against each set.**

| Budget | Result |
|---|---|
| Draft: query p95 ≤ 50 ms at 1M (written for ANN plus re-rank; applied here to the exact search) | **before: missed** for Pitch-independent (54.9), met for Spectral (43.2); **after: met** (20.8 and 31.3), with 2 threads per query |
| Draft: end to end ≤ 150 ms | met at every size (≤ 43.5 before, ≤ 21.0 after); no SQL filters exist in the tab, so the filtered case is **ERROR** (not measured) |
| Reviewer: warm p95 < 100 ms | met at every size, before and after |
| Reviewer: cold p95 < 500 ms | met at every size (≤ 47.3) for a dropped guest page cache; after a real reboot **ERROR** (not measured) |
| Draft: ≤ 256 MiB of similarity structures at 1M | **missed**, before and after (heap 1,016 → 864 MiB after start-up) |
| Reviewer: < 1 GB additional engine memory at 1M | **missed** on added resident memory (1,273 → 1,120 MiB after start-up; 1,763 → 1,453 after a pass) |
| Draft: full build at 1M ≤ 15 min | start-up from stored vectors 7.0 s: met for that; the first pass from audio at 1M is **ERROR** (extrapolated only: 16 to 23 hours of background work here) |
| Draft: ≤ 1 ms per insert | not comparable: the measured 22 to 83 ms per new sound includes decoding and fingerprint verification; the index insert alone **ERROR** (not measured in the service) |
| Reviewer: 5M | **ERROR** (not measured; not feasible in this workspace) |
| Reviewer: configurable background-indexing limits | not built (the indexer pauses during scans and "Pause analysis"; no setting) |
| Reviewer: indexes persist across restarts | vectors persist in the database; the in-memory indexes are rebuilt at start-up (7.0 s at 1M) |
| Either set on the reference Mac | **ERROR**: nothing has run on a Mac (owner question E-Q9) |

**The memory miss broken down (1M, after the fixes).**

| Part | After start-up | After a pass |
|---|---|---|
| Added resident memory | 1,120 MiB | 1,453 MiB |
| of which anonymous (the service's own heap) | 864 MiB | 952 MiB |
| of which file-backed (SQLite's memory-mapped database pages; reclaimable; `mmap_size` 256 MiB per connection) | 256 MiB | 501 MiB |
| The two exact float16 indexes, computed from 22.0 and 45.5 MiB at 100k (`RESULTS.md:870`, §6.2) | about 675 MiB of the heap | the same |
| The rest of the heap: per-sound hash maps (audio to item, both ways, per mode), the checked set, the row index | about 190 MiB (by subtraction, not instrumented) | about 280 MiB |

So the draft's 256 MiB cannot be met by exact in-memory search of both vectors at 1M (the indexes alone are 2.6 times
it), and the reviewer's 1 GB is missed by the whole added resident set but not by the heap alone. Which of the two is
"the engine's memory" is part of the decision.

**Options not yet measured: all ERROR.** (a) the float16 rows searched from a memory-mapped file (answers would be
bit-identical: the same kernel on the same rows; heap near zero, page cache instead); (b) one mode's index loaded on
demand (saves about 220 or 455 MiB until first use; first-use cost not measured); (c) an int8 first scan with exact
float16 re-ranking (identical only when the true results are among the re-ranked candidates: to be counted, never
assumed). A bench design for all three is in `docs/streams/E-checkpoint-2026-12-22.md`; the lead set this aside as P2.

**Cross-platform.** The benches are hidden and ran in the Linux cloud workspace only: **not run on macOS or Windows**,
not in CI. The service's tests (not the benches) are part of the suite of CI run 50972931882 at `e392b525` (jobs
157362472728 macOS arm64, 157362473000 Windows x64, 157362472782 Linux sanitizers, 157362472824 macOS ThreadSanitizer;
those jobs conclude "failure" on the four intended gating failures the lead records). I did not read that run's
per-test logs for the similarity tests.

**Proposed answer (a recommendation; no criterion is changed by it).** Take the reviewer's targets as the acceptance
set, because they are end to end and cover cold search, 5M and resource limits, and state the memory target as a
measure that can be checked: "added anonymous memory of the similarity service at 1M < 1 GiB, mapped database pages
reported beside it". Keep the draft's 50 ms and 256 MiB as engineering goals for an approximate index over real
embeddings, which is what they were written for. Under that reading today's result at 1M is: latency met; memory met
after start-up (864 MiB) and after a pass (952 MiB) with little margin. Under either set as first written, memory is
a miss and stays recorded as one.

**Known limitations.** One run per figure on a shared machine (two 100k runs differed by up to 60 %); seeded libraries
above 10k (the vectors are perturbed copies of 64 generated sounds; cost figures, not accuracy); generated audio only;
2 vCPU, so the threaded search uses the whole machine for the length of a query; no Mac, no 5M, no reboot-cold figure;
the pitch-relationship query (it decodes files) is not measured at scale.

## N.9 Engineering decision Q56: may the similarity cache keep a fingerprint of every sound?

**Decision asked.** Owner question E-Q7. The app keeps, for every distinct decoded sound, its near-duplicate
fingerprint in a cache file, without limit. Approve, or set a limit. Implementation-reported; generated or seeded data.

**What is stored, and where.**
- File: `similarity-cache.sqlite` beside the peaks cache, in the app's cache folder (`app/gui/AppModel.cpp:153`); a
  separate SQLite file, not the library database. Opened and, if its format differs, emptied and rebuilt:
  `modules/sv_similarity_service/src/LibrarySimilarity.cpp:336` (`openCache`).
- Layout `similarity-cache/1` (`LibrarySimilarity.cpp:245-252`): table `items` (decoded-audio hash, the methods'
  version, outcome `ok` / `silent` / `too_long` with its reason, the fingerprint, whether its candidates were verified,
  the decoder, a time) and table `pairs` (two audio hashes, the method, the verified score at or above the threshold,
  the time offset). Written at `LibrarySimilarity.cpp:609` and `:721`; read at `:468` (`cachedFingerprint`).
- The fingerprint: `fingerprint/0.1-proto` of the first 10 s of the mono mix (`modules/sv_similarity/include/sv/similarity/Fingerprint.h`),
  in format SVFP 1 (`modules/sv_similarity/src/SimilarityFeatures.cpp:71` encode, `:117` decode): the parameters, the
  mask bit of every time-frequency cell, the sign bit of the cells inside the mask only, and an xxh3-128 checksum; a
  damaged entry is refused. It is not audio and audio cannot be played back from it; it does encode where the
  sound's spectral peaks lie over time.
- Not in the cache: the two similarity vectors (in the library database, `feature_vectors`, 837 bytes per sound for
  both), your pair decisions (`near_duplicate_decisions`, user data, never derived) and the near groups.
- Introduced in commits `6d96c03b` (SVFP 1) and `ea4aaa5a` (the service and its cache).

**Sizes measured** (the main file after closing; `RESULTS.md:883` §6.3, `:965` §8.1; raw files as in N.8):

| Library | Sounds | Cache | Per sound |
|---|---|---|---|
| 1,000 generated files of 0.3 to 2 s, from audio | 1,000 | 8.2 MiB | 8.4 KiB |
| 10,000 generated files of 0.3 to 2 s, from audio | 10,000 | about 90 MiB | 9.2 KiB (67,356 stored pairs included) |
| seeded, fingerprints of sounds of 0.15 to 0.4 s | 10,000 | 29.1 MiB | 3,046 bytes |
| seeded, the same | 100,000 | 290.4 MiB | 3,046 bytes |
| seeded, the same | 1,000,000 | 2,904.7 MiB | 3,046 bytes |

The size grows with a sound's length up to 10 s and then stops. Not measured: **ERROR** for sounds of 10 s or more
(the largest entry), for real libraries, and for a million sounds of realistic lengths; from the two generated rows
above, a million one-shots of 0.3 to 2 s would be about 8 to 9 GiB (extrapolated, labelled so).
Reproduce: the two benches of N.8 print the cache size.

**Derived data: deleted and rebuilt.** Test `similarity service: duplicates and Find Similar Sounds end to end on the
real schema` (`tests/streams/similarity_service/test_library_similarity.cpp:199`; the cache part at `:380-390`)
deletes the cache files, restarts the service and checks that every sound is computed again, that the stored vectors
are kept as they were (the same row count) and that a known near-duplicate pair is grouped again. That proves the
rebuild works; it does **not** compare every pair and score before and after. **A test that a rebuilt cache gives
identical results in full: none exists (ERROR).** The methods are deterministic (the fingerprint is bit-exact against
its Python reference, `tests/streams/similarity/test_fingerprint.cpp`; a decoded SVFP 1 entry compares exactly like the
original, `tests/streams/similarity/test_spectral_summary.cpp:174`), so identity is expected, not shown. Your decisions
are not in the cache: they are rows of the library database, which deleting the cache file does not touch.

**Privacy.** Nothing leaves the machine: `sv_similarity` and `sv_similarity_service` contain no network code (they link
`sv_core`, `sv_contracts`, `sv_db`, `sv_audio_io`, `sv_library` and the r8brain resampler only), and the cache holds no file name or path, only audio hashes.
The source scans (`tests/streams/similarity/test_kinds.cpp`, `tests/streams/similarity_service/test_service_invariants.cpp`)
check for deletions, moves and database writes; **they do not check for network use: no test asserts it (ERROR)**; it
rests on the modules' link dependencies.

**The cost of not keeping them.** A near-duplicate check needs both sounds' fingerprints. Without the cache each
verification would decode the other file again: every new sound is verified against 20 candidates
(`LibrarySimilarity.h`, `Options::candidates`), so about 20 extra decodes per new sound instead of 20 reads of about
3 to 9 KB. The cost of one decode-and-compute here is the 29.3 ms per sound of §8.1 (generated 0.3 to 2 s files); the
resulting pass time without a cache is **not measured (ERROR)**; by arithmetic it is on the order of twenty times
today's. Offline drives would also make those sounds unverifiable until reconnected.

**Options.** (1) Keep as built, no limit, and show the cache's size in Library Health later. (2) A size limit, above
which the oldest fingerprints are dropped and those sounds are verified by decoding again. (3) Keep fingerprints only
while the experimental near-duplicate suggestions are switched on (N.7); with the switch off today the indexer still
writes them. **Recommended: (1) for the beta**, with (3) worth considering if the owner turns the suggestions off by
default: then a library that never uses them would not pay 3 to 9 KB per sound.

**Cross-platform.** The end-to-end test (with the cache deletion) is in the suite of CI run 50972931882 at `e392b525`
on macOS arm64, Windows x64 and Linux (job numbers in N.8); I did not read its per-test result in that run's logs.
Cache sizes were measured in the Linux cloud workspace only: **not run on macOS or Windows**.

**Known limitations.** Sizes are from generated sounds and seeded libraries; no size limit, no eviction and no display
of the cache's size exist; the cache is one file per library database location and is not cleaned of sounds that no
longer exist (it is small per entry, and deleting the file rebuilds it).


---

# Key, tempo and analysis (former Stream D): submission for the independent reviewer (D-52, D-54)

Branch `integration-work/D-d52`. **Everything here is implementation-reported; nothing is reviewer-accepted.** Every
accuracy figure is from **generated (synthetic) material** and is never real-world accuracy. **No untouched validation set
exists today** (K.3), so nothing in this section judges a method revision, and no method was changed for it.
Environment of every run named here: the shared Linux x86-64 cloud VM (2 vCPU), Python 3.13, NumPy 2.5.3, SciPy 1.18.1,
through `svrun.sh`. Cross-platform: the Python references ran on Linux only; the C++ ports of the same methods are tested
on macOS, Windows and Linux in integration CI (run 26, 50972931882: the two tests of K.1 fail on every platform, as intended).

## K.1 The two failing gating tests (they stay failing and gating)

| | Catch2 `key/0.3.0: the opening bass gives natural-minor loops their key; one detuned note has none` | ctest `ai_dsp_port_validation_report` |
|---|---|---|
| Source | `tests/streams/ai-dsp/test_ml_dsp.cpp`, the loop over MIDI 29 and 33 (two assertions fail for MIDI 29) | `tests/streams/ai-dsp/ai_dsp_report.cpp` (`sv_ai_dsp_report`, exit 1 on any FAIL or ERROR) |
| Criterion as written | one sustained detuned note (5 saws, ±20 cents, 3 s, 44.1 kHz) has no key: `gate == "static_harmony"` and `singleSeries == true` | every gating row PASS: "a single detuned note has no key", any gate except ok (0.4.0: or relative_ambiguous) |
| Result | MIDI 29: `gate ok`, **F major**, `singleSeries` false. MIDI 33 passes | **463 PASS, 2 FAIL, 0 ERROR of 465** gating rows; the two: `CPP-KEY3-SINGLE-reese-29-5saws-20c` (key/0.3.0) and `CPP-KEY4-SINGLE-reese-29-5saws-20c` (key/0.4.0), both "ok: F major". Characterisation 32 PASS, 4 FAIL of 36 (not gating) |
| Record | `docs/research/ai-dsp/PORT-VALIDATION.md`; `docs/research/ai-dsp/validation/port/cpp-analytic-report.md` lines 189 and 368 | the same |
| Reproduce | `svtest.sh <wt> gui -R "key/0.3.0: the opening bass"` | `svtest.sh <wt> gui -R ai_dsp_port_validation_report`, or run `build/local-gui/tests/sv_ai_dsp_report` |

**Why it fails (finding F-D12).** key/0.3.0's single-series rule calls the harmony static when every loud 0.5 s segment is one
harmonic series. The note's last, partial segment (its release tail) is not one series, so the rule does not fire, and the
profile then reads the note's partials as a key. It is the method, not the port: the Python reference `key/0.3.0-proto` gives
F major for the same note (parity fixture `reese-29-5saws-20c`). key/0.4.0 kept the rule, so it has the same row.

**What an honest pass needs.** Not a change to these tests and not a change to key/0.3.0 or 0.4.0: a frozen version is never
edited (rule 13). Later versions already refuse this note: `key/0.5.0` (full segments only) and `key/0.6.0`; their Catch2 cases
("key/0.5.0: full segments only, so the MIDI 29 Reese has one series ..." and "key/0.6.0: ...") pass. The two failures therefore
end only by a **decision**, not by code: if the reviewer accepts a later version as the default (K.4, Q40), these two tests remain
as the record of why 0.3.0 and 0.4.0 were replaced, and the reviewer decides whether a retired version's known failure still
gates. Until then they gate.

**Evidence that is missing (missing is ERROR, not PASS).**
1. The analytic report has rows only for key/0.2.0, 0.3.0, 0.4.0, tempo/0.2.0 to 0.4.1, root-note/0.3.0, 0.4.0, octave-check/0.2.0
   and written-compare. **It has no rows for the ports key/0.5.0, key/0.6.0, tempo/0.4.2 to 0.7.0, root-note/0.5.0 and 0.6.0.** Their
   C++ evidence is Catch2 cases and parity with Python (1,563/1,563), and parity shows consistency, not correctness
   (ARCHITECTURE.md section 10). An analytic-report status for those ports is ERROR today. Adding the rows is authorised work that
   was not done; it needs a build and is proposed for after the beta checkpoint.
2. No real-world evidence for any key version (K.6).
3. No untouched set for key/0.5.0 (fresh9 was declared used before its run, K.3).

## K.2 and K.4 Q40: accuracy against coverage of every key version, and which one the app should suggest from

**The decision (Q40).** The app's key suggestions come from `key/0.3.0` today (the last accepted default, E-116). Should they come
from a later version?

**Source.** Python references `prototypes/ai-dsp/svproto/key.py` (key/0.1.0-proto to 0.6.0-proto, frozen; last method commit
`e2fd3c5a`); C++ ports `modules/sv_analysis/src/ml_Key.cpp` (0.2.0 to 0.6.0; parity 1,563 of 1,563 over all methods,
`PORT-VALIDATION.md`); the app's choice is `suggestionKeyMethod` in `modules/sv_analysis/include/sv/analysis/ml_SuggestionMethods.h`.

**Procedure.** Stored results first: `key-accuracy-coverage/tabulate_stored.py` classifies every committed key record (21 stored
runs) without running a method. The stored runs cover only some version and dataset pairs, and carry no raw margin, so each frozen
version was also run on all nine used key datasets (3,070 records each; `run_key_matrix.py`, `run_all.sh`; `svrun` jobs
"intD-keymatrix-*", 22 December 2026, 10:22 to 11:38 UTC, about 10.5 minutes per version on both cores). **Every re-run cell that has
a stored counterpart reproduces it exactly** (fresh3 0.2.0 and 0.3.0, fresh7 0.3.0 and 0.4.0, fresh8 and fresh9 0.4.0, fresh9 and
fresh10 0.5.0, fresh11 0.3.0 and 0.6.0). Raw records, one line each with gate, answer, raw score, raw margin and class:
`docs/research/ai-dsp/key-accuracy-coverage/results/`; all tables: [`results.md`](../../research/ai-dsp/key-accuracy-coverage/results.md).

```
python3 -I docs/research/ai-dsp/key-accuracy-coverage/tabulate_stored.py
docs/research/ai-dsp/key-accuracy-coverage/run_all.sh OUT key/0.6.0-proto      # per version; through svrun.sh
python3 -I docs/research/ai-dsp/key-accuracy-coverage/aggregate.py OUT > results.md
```

**Classes (never merged).** For material that has a key: *right*; *wrong key*; *wrong pair* (a relative pair reported that does not
hold the key); *pair holding the right key* (deliberately undetermined between a major key and its relative minor); *refused*
(deliberately undetermined, a gate other than ok). For material with no key (single notes, single chords, drums, noise): *refused
correctly*, or *a key given* (wrong). "Wrong" below is wrong key + wrong pair + a key given; it never includes a refusal.

**What each set was to each version.** A version was developed on the sets that existed before it, so its result on those is
in-sample. Out-of-sample results exist only where a set was committed later than the version; **none of them was an untouched
single run except fresh10 for key/0.5.0's set and fresh11 for key/0.6.0** (K.3).

| Dataset (records) | 0.2.0: right / wrong / undetermined | 0.3.0 | 0.4.0 | 0.5.0 | 0.6.0 |
|---|---|---|---|---|---|
| fresh7 (600) | 326 / 208 / 66 | 343 / 184 / 73 | 205 / 100 / 295 | 288 / 0 / 312 *(in-sample)* | 257 / 0 / 343 *(in-sample)* |
| fresh8 (432) | 238 / 164 / 30 | 238 / 164 / 30 | 234 / 142 / 56 | 359 / 26 / 47 *(in-sample)* | 333 / 0 / 99 *(in-sample)* |
| fresh9 (384), used before any run | 134 / 206 / 44 | 134 / 197 / 53 | 125 / 187 / 72 | 295 / 0 / 89 *(development run)* | 286 / 0 / 98 *(in-sample)* |
| fresh10 (456) | 117 / 276 / 63 | 117 / 270 / 69 | 104 / 225 / 127 | **311 / 82 / 63** *(its single run)* | 178 / 0 / 278 *(in-sample)* |
| fresh11 (532) | 239 / 221 / 72 | **214 / 243 / 75** | 201 / 226 / 105 | **252 / 252 / 28** | **134 / 0 / 398** *(its single run)* |
| All nine (3,070), a count, not an accuracy | 1,469 / 1,192 / 348 | 1,512 / 1,116 / 381 | 1,233 / 927 / 885 | 1,921 / 360 / 764 | 1,587 / 0 / 1,458 |

(The 61 remaining records of the nine sets are tuning and either-key characterisation records, listed apart in `results.md`.
key/0.1.0, run with its harness setting (Temperley profile where the harness asks for it): all nine sets 1,491 right / 1,197 wrong /
324 undetermined; fresh11 247 / 229 / 56. Per set in `results.md`.)

**Undetermined, split** (all nine sets): key/0.3.0: 240 refused where a key existed, 141 refused correctly, no pairs. key/0.6.0:
840 refused where a key existed, 456 pairs holding the right key, 162 refused correctly.

**What the figures say.**
1. **key/0.3.0 answers wrong about as often as right on the later sets** (fresh11: 214 right, 243 wrong), and gives a key to 21
   single notes or detuned chords across the sets.
2. **key/0.5.0 is not a candidate.** Its in-sample sets show no wrong key, but on fresh11 it is wrong as often as right
   (252 / 252) and on its own single run 82 wrong. Its good figures elsewhere are development results.
3. **key/0.6.0 gave no wrong answer on any of the 3,070 records**, but eight of the nine sets were its development material. Its
   one out-of-sample result is fresh11: 134 right, 0 wrong, 398 undetermined (370 refused where a key existed). Record by record
   against 0.3.0 on fresh11 (`key060-review/README.md`): 0.6.0 refuses 120 that 0.3.0 gets right and removes 243 wrong answers.
4. **fresh11 was built around the ambiguous families**, so 74 % refusal there is a worst case by construction, not an estimate
   for a library. Across all nine sets 0.6.0 gives more right keys than 0.3.0 (1,587 against 1,512), which is in-sample.

**The curve: can a refusal threshold on 0.3.0 do the same?** Adding, after the fact, a threshold on the raw margin (best minus
second-best correlation) to key/0.3.0, pooled over the nine sets (records that have a key; descriptive only, since every set is
used; no threshold is proposed):

| key/0.3.0, margin at least | right | wrong | undetermined | wrong share of answers |
|---|---|---|---|---|
| 0.02 (the method's own gate) | 1,512 | 1,095 | 240 | 0.42 |
| 0.05 | 1,358 | 884 | 605 | 0.39 |
| 0.10 | 1,076 | 617 | 1,154 | 0.36 |
| 0.15 | 827 | 360 | 1,660 | 0.30 |
| 0.20 | 581 | 169 | 2,097 | 0.23 |
| 0.30 | 211 | 14 | 2,622 | 0.06 |

A threshold on the raw score does less (score at least 0.9: 607 right, 260 wrong). So 0.3.0 reaches a low wrong share only by
refusing nine tenths of the material, and still answers wrong; **the raw margin and score do not separate right from wrong** on this
material. key/0.6.0's refusals come from a different test (which scales the used pitch classes fit), not from a threshold on the
same score; its own recorded threshold study (the "used" level 0.12 / 0.16 / 0.2: 16 / 1 / 0 fresh10 loops still wrong, 112 / 166 /
216 right keys lost) is in `validation/session-2026-12-14/revision-0.7.0-development.md`. For 0.5.0 and 0.6.0 the margin is 1.0 for
most answers, so a margin threshold changes nothing (`results.md`).

**Original criterion and proposed change.** The harness criterion for these records ("no wrong key": right, refused, or a pair
holding the key all pass) is unchanged, and so is the method. The proposal is a choice of default, not a corrected criterion:

**Recommendation (implementation-reported, for the reviewer).** Suggest from **key/0.6.0**, and show three distinct states, never
merged: a *suggestion* (gate ok); *"undetermined: relative major or minor"* naming the pair, or *"undetermined: several keys fit"*
(the pair display itself is the owner's item, Q42); and *"none"* with its reason for material with no key (percussive, one chord
or note, too short). Showing nothing at all would hide the difference between "not measured" and "measured, undetermined".

**Its cost, explicit.**
- Coverage: on fresh11, 120 of the 214 keys 0.3.0 gets right become "undetermined" (89 two-chord vamps, 24 III-i-VII-i loops).
  Over the nine sets, right answers do not fall (in-sample).
- Evidence: one untouched run on generated material. No real-world evidence for any version (K.7). The reviewer may reasonably
  ask for a new set committed first and run once on 0.6.0 and 0.3.0 before the switch; none exists.
- The switch: one constant pair (`suggestionKeyMethod`, `suggestionKeyVersion`); every analysed file's suggestions are measured
  again once (cost per file: `validation/session-2026-12-15/suggestion-pass-cost.md`); two new reasons need plain words in the
  Analysis tab. The analytic C++ report has no key/0.6.0 rows yet (K.1, missing evidence).
- The two gating failures of K.1 concern 0.3.0 and 0.4.0 and would remain as records.

**Limitations and risks.** Synthetic chord loops in three timbres; no drums with harmony (K.6), no vocals, no modal or chromatic
material, no detuned or sampled instruments beyond Reese basses; expected keys come from the generator, and some loops are
genuinely ambiguous to a musician, where "wrong" is the generator's view. In-sample results flatter 0.5.0 and 0.6.0. Python
references measured; the C++ ports rest on parity.

## K.3 Which datasets are used, and since when (from git history)

Commands: `git log --reverse -S"def validate_key_<set>" -- prototypes/ai-dsp/run_validation.py` (first commit of the generator),
`git log --diff-filter=A -- 'docs/research/ai-dsp/validation/**/<set>*'` (first record), `git log -- prototypes/ai-dsp/svproto/key.py`
(method commits). Times are commit times, UTC.

| Set | Generator committed | First run with real methods (record commit) | Judged | State now |
|---|---|---|---|---|
| original | `34b0ed4d` 1 Dec, with the 0.1.0 methods | same increment | nothing (development from the start) | development |
| fresh | `8ff2648c` 2 Dec 00:10, **the same commit as the 0.2.0 methods** | `5e2c1375` 00:15 | 0.2.0 by the stream's statement only: git cannot show the set preceded the method | development |
| dnb | `56ac4ef8` 2 Dec 00:59, after the 0.2.0 methods | `07c3da01` 01:06 | characterised 0.1.0 and 0.2.0 (Review 01); 0.3.0 was developed on it | development |
| fresh3 | `41103a00` 2 Dec 02:25, **the same commit as the 0.3.0 methods** | `b79e7458` 2 Dec 02:46 | 0.3.0 by the stream's statement only: git cannot show the set preceded the method | development |
| fresh4 | `ab530375` 2 Dec 03:57 | `ef7aec33` 04:26 | tempo/0.3.0 | development |
| fresh5 | `74ce565b` 04:31 | `ffd7094a` 04:46 | tempo/0.3.1 | development |
| fresh6 | `c33b614e` 05:25 | `2520a09f` 05:42 | tempo/0.4.0 | development |
| fresh7 | `d8280e5b` 11:12 | `628c3e18` 12:19 | key/0.4.0 (`0b10a819` 11:40, after the set), tempo/0.4.1, root-note/0.4.0. Note `a46ff0ee` 11:52 changed key/0.4.0's bass ratio "on fresh3" before the fresh7 run | development |
| fresh8 | `e9973d55` 13:02 | `ed371336` 13:42 | tempo/0.4.2 | development |
| fresh9 | `92476330` 2 Dec 13:55, before key/0.5.0 (`c5a2b24c` 14:11) and tempo/0.5.0 (`0f201dd9` 14:15) | **declared used `a3c04376` 14 Dec 00:07** (real methods had processed its quick subset; `validation/session-2026-12-14/fresh9-verification.md`); run as development `b61f5c64` 00:23 | nothing | development |
| fresh10 | `bc48eff7` 14 Dec 00:14, before tempo/0.6.0 and root-note/0.5.0 (`6fe58f74` 05:10) | frozen `24ea6385` 05:10, run once `c01ab8be` 06:28 | set 0.6.0 (key/0.5.0 unchanged in it, tempo/0.6.0, root-note/0.5.0) | used |
| fresh11 | `4f541203` 14 Dec 09:00, before key/0.6.0, tempo/0.7.0, root-note/0.6.0 (`e2fd3c5a` 11:31) | frozen `dfc30d89` 11:32, run once `16d61287` 12:49; key records re-run 15 Dec for the 0.3.0 comparison (`241227f7`) and 22 Dec for K.4 | set 0.7.0 | used |

**Conclusion: no dataset is untouched.** Only fresh10 and fresh11 have a git-provable "committed before the method, run once"
history, and both are spent. key/0.5.0 never had an untouched run. A new set must be committed before any next method revision.
No method or tuning commit exists after `e2fd3c5a` (14 December): the changes of 15 December (`b85ca5ee`, `a91df539`) are the
bit-identical cost work, guarded by `test_cost_identity.cpp`.

## K.5 Q48: root note when the fundamental is much weaker than its octave (finding F-D4)

**The decision.** For a bass whose fundamental is far weaker than its second harmonic: (a) octave undetermined, pitch class
given, both octaves offered as candidates; (b) the strongest partial's octave; (c) the lowest partial present.

**Where it is implemented.**
- `modules/sv_analysis/src/ml_OctaveCheck.cpp` (`checkOctave`, octave-check/0.2.0): verdict `weak_fundamental` when a partial one
  octave below the pitch tested lies between **−30 dB** (`weakFundamentalDb`) and −10 dB (below `subRatioMin` 0.1 in energy) of that
  pitch's strongest harmonic and the lower octave explains at least 90 % of the partial energy; no shift is proposed.
- `modules/sv_analysis/src/ml_RootNote.cpp` (`estimateRootNote`): for `weak_fundamental` or an octave stack the gate becomes
  `octave_ambiguous`: pitch class only, no root. root-note/0.4.0 and later add `octaveCandidates` (the note, an octave below and
  above, each with its explained energy and partial level).
- In the app (root-note/0.3.0 as a suggestion): "E, octave undetermined"; `app/gui/AppModel.cpp`, the suggestion rows.
  root-note/0.3.0 stores no candidates. No resolved value is ever changed by it.

**Cases on record (all synthetic, implementation-reported).**

| Record | Material | Result |
|---|---|---|
| F-D4, original matrix, root-note/0.1.0 (`VALIDATION.md` line 71) | 41.2 Hz sub (E1, MIDI 28) whose 2nd harmonic is 20 dB louder | read an octave up, MIDI 40, octave check "consistent": **rule (b)'s answer, by accident** |
| fresh matrix, root-note/0.2.0: ROOTF-WEAKFUND (`VALIDATION.md` lines 140 to 141, 164) | 60 weak-fundamental tones; 9 octave-check band cases | 0.1.0: 40 of 60 without a wrong octave; 0.2.0: **60 of 60 no wrong octave** (flagged, not decided); band 9 of 9 |
| fresh7, root-note/0.3.0 and 0.4.0 (`VALIDATION.md` lines 530 to 531) | 30 weak-fundamental tones | no wrong root 30 of 30 in both; octave candidates holding the written note: 0 (0.3.0 has none), **30 of 30** (0.4.0) |
| C++ analytic report (`validation/port/cpp-analytic-report.md` lines 242 to 247, 322, 424 to 430) | `CPP-OCT-WEAK` at 36.71, 55, 73.42 Hz, fundamental −15 and −25 dB; `CPP-ROOT-GATE-weak-fundamental` (41.2 Hz, −20 dB); `CPP-ROOT4-*-weak-33/41` at −12 and −20 dB | 6 of 6 `weak_fundamental`; `octave_ambiguous`, pitch class 4; the ROOT4 tones: gate ok at the written note (33, 41) with candidates one octave either side |

**What each rule would give** on the F-D4 case (E1 at 41.2 Hz, 2nd harmonic 20 dB louder): (a) "E, octave undetermined", candidates
E1 and E2 (today); (b) E2, an octave above the note played; (c) E1.

**Limits and risks.**
- The recorded cases disagree at −20 dB: the 41.2 Hz gate case is `octave_ambiguous`, the ROOT4 tones at −20 dB are decided
  (gate ok at the fundamental). The stimuli differ (number of harmonics); **the boundary between "decided" and "undetermined" has
  not been characterised**, and no record sweeps the level in fine steps. That evidence is missing.
- Owner question D-9's wording ("within 20 dB") does not match the code's band (−30 to −10 dB for the sub-octave partial). If (a)
  is confirmed, the wording should follow the code, or the code changes as a new method version on a set committed first.
- Rule (c) is exposed to hum, DC-adjacent rumble and sub-bass layered under another sound (not tested). Rule (b) contradicts how a
  sampler maps a sub played at E1. Neither has a recorded test.
- No real basses (808s with pitch drops, distorted subs): generated tones only.

**Recommendation (implementation-reported):** (a), as the code does. Engineering part for the reviewer: the band and its missing
characterisation. Product part (how the undetermined octave is shown) is the owner's.

## K.6 Q49: key for full loops with drums

**The decision.** (a) No key until a validated method exists (today), or (b) a low-confidence key from the tonal part.

**Where it is implemented.** `modules/sv_analysis/src/ml_Key.cpp` (`detectKey`): median-filtering HPSS (17 frames × 81 bins), chroma
from the harmonic part only; gate `percussive` when the harmonic part holds less than **85 %** of the energy
(`minHarmonicRatio = 0.85`, every version 0.2.0 to 0.6.0). The app shows "none: mostly percussive".

**Evidence on record: one case and controls, all synthetic.**

| Record | Material | Result |
|---|---|---|
| `VALIDATION.md` line 77 (original matrix, key/0.1.0) | a D minor progression mixed with a generated break at gains 0.25, 0.5 and 1 | gains 0.25 and 0.5: key kept (harmonic ratios 0.94 and 0.91); gain 1: refused `percussive` (ratio 0.82) |
| every matrix's drum-loop and noise controls ("no key" records; K.4's column "a key for material with none") | drum loops, noise, hits | refused; the wrong answers in that column are single notes and detuned chords (F-D12), not drums |
| `test_app_suggestions.cpp` | a generated 174 BPM drum loop through the app's pass | no key suggestion; the stage records the refusing gate |

**What is missing (ERROR, not PASS).** No dataset of loops that mix drums with bass or chords at realistic balances; no measurement
of how right or wrong the key from the harmonic part is when the gate is bypassed; no measurement of how often a real full loop
falls under 0.85 (possibly most of them, so the gate may remove nearly all coverage for full loops: unknown). The single case
shows the mechanism only.

**Risks.** Option (b) without that evidence would show keys nobody measured; D-51 and D-52 forbid presenting unvalidated output
as a result. Option (a) costs coverage on exactly the material a jungle producer has most of (breaks with bass); that cost is
unmeasured.

**Recommendation (implementation-reported):** (a) for the beta. To consider (b): a generated mix set (progressions and basses with
breaks at stepped gains) committed before any method work, the result per gain with right / wrong / refused apart, then real loops
from the reference set (K.7). Source separation is a model question (D-13, rule 6: licence register first).

## K.7 Notes only (P2, not started): the real-world reference set and the jungle / drum & bass tempo study

- **Reference set procedure.** Basis: `docs/research/ai-dsp/D-14-REFERENCE-SET-PLAN.md` (the owner's material, read-only, on the
  owner's machine, hashes and opaque ids only; owner question D-6, permission required, nothing leaves the machine without it).
  Still to write: licensing of any public set (register row before download, rule 6); freeze and hash before any method sees it;
  the single-run rule; a manifest of every dataset (commit, first-use date, method versions that have seen it; K.3 is its first
  draft); a test that fails when development code references an evaluation set (today only `run()`'s guards for fresh10 and
  fresh11 exist, and calling a validator directly bypasses them); reporting with wrong and refused apart.
- **Jungle and drum & bass tempo.** Not started; nothing measured. Planned per-mode generated sets: 160 to 175 full-time, above
  the 176 BPM edge (F-D17: reported at half), half-time patterns, loops written at 80 to 87, chopped and re-sequenced breaks,
  grain-timestretched breaks, swung ghost notes, sparse intros, pitched-up breaks; classes right / octave error / other level /
  wrong / refused. Known findings: F-D17, F-D22, F-D28, F-D30. The tempo range is the owner's (item 33, D-2); any octave rule
  would be a suggestion beside stored candidates and never overwrite a user value (rule 4). Follows the beta.

# L. Tempo of loops shorter than two seconds (SV-BETA-007), for the reviewer's decision

**Asked of the reviewer:** may `tempo/0.8.0` replace `tempo/0.4.0` as the method the app suggests tempos from? Until then it is
off. One constant holds it back: `suggestionTempoMethod` in `modules/sv_analysis/include/sv/analysis/ml_SuggestionMethods.h`.

All results are implementation-reported, on generated drums. **They are not real-world accuracy.** No recorded break was used.

## L.1 Every wrong and every half or double answer, one by one
All 16 from the one run on the untouched set `fresh12` (307 files). Case 1 is new with `tempo/0.8.0`. Cases 2 to 16 are files
of 2 s or more, where `tempo/0.4.0`, the method in the app now, gives exactly the same answer.

| # | File | Length | True tempo | Answer | Kind | Why |
|---:|---|---:|---:|---:|---|---|
| 1 | `F12-EXCERPT-techno-134-1.83s` | 1.83 s | 134 | 131.15 | wrong | A piece cut from a loop. Its length is only 39 ms from a true bar (1.791 s), and its best grid starts 18.9 ms from the file's start, inside the 25 ms limit. All tests passed, so the tempo followed the file's length. |
| 2 | `F12-LOOP-dnb-fast-fr_step-180-2bar-kit0` | 2.67 s | 180 | 89.92 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 3 | `F12-LOOP-dnb-fast-fr_step-180-2bar-kit1` | 2.67 s | 180 | 89.90 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 4 | `F12-LOOP-dnb-fast-fr_step-180-2bar-kit2` | 2.67 s | 180 | 90.05 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 5 | `F12-LOOP-dnb-fast-fr_step-180-4bar-kit0` | 5.33 s | 180 | 90.00 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 6 | `F12-LOOP-dnb-fast-fr_step-180-8bar-kit0` | 10.67 s | 180 | 90.00 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 7 | `F12-LOOP-dnb-fast-fr_step-180-16bar-kit0` | 21.33 s | 180 | 90.00 | half | 180 is above the preferred range of 88 to 176 BPM, so its half was chosen. |
| 8 | `F12-LOOP-hiphop-slow-fr_hop-85-1bar-kit0` | 2.82 s | 85 | 170.00 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 9 | `F12-LOOP-hiphop-slow-fr_hop-85-1bar-kit1` | 2.82 s | 85 | 170.39 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 10 | `F12-LOOP-hiphop-slow-fr_hop-85-1bar-kit2` | 2.82 s | 85 | 169.46 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 11 | `F12-LOOP-hiphop-slow-fr_hop-85-2bar-kit0` | 5.65 s | 85 | 170.00 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 12 | `F12-LOOP-hiphop-slow-fr_hop-85-2bar-kit1` | 5.65 s | 85 | 169.89 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 13 | `F12-LOOP-hiphop-slow-fr_hop-85-2bar-kit2` | 5.65 s | 85 | 170.15 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 14 | `F12-LOOP-hiphop-slow-fr_hop-85-4bar-kit0` | 11.29 s | 85 | 169.99 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 15 | `F12-LOOP-hiphop-slow-fr_hop-85-8bar-kit0` | 22.59 s | 85 | 170.00 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |
| 16 | `F12-LOOP-hiphop-slow-fr_hop-85-16bar-kit0` | 45.18 s | 85 | 169.99 | double | 85 is below the preferred range of 88 to 176 BPM, so its double was chosen. |

What case 1 means in use: **a badly trimmed one-bar loop will get a tempo from its length, not from its drums.**
Cases 2 onward are the open question F-D17 (which octave to prefer). This change does not touch it.

## L.2 The problem
The owner's one-bar jungle break at 172 BPM lasts about 1.39 s. The app's method, `tempo/0.4.0`, refuses every file under 2.0 s
(`minSeconds`, `ml_Tempo.cpp`), so no one-bar loop above 120 BPM can get a tempo. The owner's 22.07 s break at 174 BPM was
measured correctly; that path must not change.

## L.3 The method
From 2.0 s up, `tempo/0.8.0` calls `tempo/0.4.0` and returns its result unchanged. Under 2.0 s:

1. **Hypothesis.** The file is one 4/4 bar, so its tempo would be 240 / duration. Only 118 to 200 BPM is considered.
   The length gives a hypothesis, never an answer.
2. **Enough hits.** At least 6 attacks, with one in every beat of the bar.
3. **On the grid.** The attacks sit on the bar's sixteenth-note grid. The measure is the length of their mean phase vector, weighted
   by the square root of strength: 1 when all are exactly on it. It must reach 0.70, with late off-beat sixteenths (swing) allowed.
   The grid must begin within 25 ms of the file's start.
4. **Better than other bars.** The same measure is taken as if the file held 3, 5 or 7 beats. Four beats must lead by 0.25.
5. **Repetition.** The onset envelope, wrapped round, must repeat (correlation 0.15 or more) at a half bar, a beat or half a beat.
6. **Which octave.** If beats 2 and 4 are strong (0.36 of the strongest attack or more), one tempo is given. If not, the answer is
   "undetermined", with the tempo **and** its half as candidates and no single tempo.

Failing 2 to 5 gives "undetermined" with no tempo at all.

## L.4 How it was judged
- The untouched set `fresh12` (307 files) was committed before any method code: `e7d13834`, 18:39 UTC, 22 December 2026, SHA-256
  `25818a31…cb4e` in `prototypes/ai-dsp/short_loops_manifest.json`.
- The method was developed on `dev12` and generated stress material only, then frozen by hash: `5f3354fc`, 18:41 UTC.
- `fresh12` was run **once**, at 18:52 UTC. Nothing was changed after it. The record is in
  `docs/research/ai-dsp/short-loops/fresh12-run/`. `fresh12` is now used and cannot judge another revision.
- "Right" means within 1 % of the written tempo.

## L.5 Results on fresh12

| Loops | Files | Method | Right | Half or double | Wrong | Both offered | No tempo |
|---|---:|---|---:|---:|---:|---:|---:|
| 1 bar, under 2 s | 51 | 0.4.0 (now) | 0 | 0 | 0 | 0 | 51 |
| 1 bar, under 2 s | 51 | **0.8.0** | **30** | 0 | 0 | 12 | 9 |
| 1 bar, 2 s or more | 6 | both alike | 3 | 3 | 0 | 0 | 0 |
| 2 bars | 57 | both alike | 49 | 6 | 0 | 0 | 2 |
| 4 bars | 19 | both alike | 17 | 2 | 0 | 0 | 0 |
| 8 bars | 19 | both alike | 17 | 2 | 0 | 0 | 0 |
| 16 bars | 19 | both alike | 17 | 2 | 0 | 0 | 0 |

"Both offered" always contained the written tempo. Files of 2 s or more whose result differs between the two versions: **0**.

| Not a loop, under 2 s | Files | Refused | Wrong tempo given |
|---|---:|---:|---:|
| Random hits, single hits, crashes, risers, noise, tones, flams and others | 104 | 104 | 0 |
| Pieces cut out of longer loops | 32 | 31 | **1** |

One-bar loops under 2 s, by style (3 files a row unless shown):

| Style | Right | Both offered | No tempo |
|---|---:|---:|---:|
| Jungle (9) | 5 | 1 | 3 |
| Jungle, chopped | 0 | 3 | 0 |
| Drum & bass (6) | 4 | 0 | 2 |
| Drum & bass, 180 BPM | 3 | 0 | 0 |
| Garage (6) | 5 | 0 | 1 |
| Speed garage | 2 | 1 | 0 |
| House | 3 | 0 | 0 |
| Techno (6) | 5 | 1 | 0 |
| Breaks, 128 BPM | 3 | 0 | 0 |
| Half-time drum & bass | 0 | 3 | 0 |
| Dubstep, half-time | 0 | 3 | 0 |
| Half-time, sparse | 0 | 0 | 3 |

## L.6 Other failures: refusals and undecided loops

The wrong tempo and the half and double answers are in L.1. Case 1 measured: grid 0.85, best rival 0.28, repetition 0.21.

**Refused although it is a loop.**

| File | What stopped it | Measured | Needed |
|---|---|---:|---:|
| Jungle 172 BPM, kit 1 | lead over other bar lengths | 0.21 | 0.25 |
| Jungle 172 BPM, kit 2 | repetition | 0.07 | 0.15 |
| Jungle 166 BPM, kit 2 | lead | 0.18 | 0.25 |
| Drum & bass 174 BPM, kit 1 | lead | 0.21 | 0.25 |
| Drum & bass 173 BPM, kit 2 | lead; repetition | 0.22; 0.06 | 0.25; 0.15 |
| Garage 130 BPM, kit 2 | repetition | 0.10 | 0.15 |
| Half-time sparse 170 BPM, kits 0 to 2 | number of attacks | 4, 5, 4 | 6 |

The first two are the owner's own case, a one-bar jungle break at 172 BPM: of three such files, **one** got its tempo.

**Two tempos where a listener would want one.** Chopped jungle at 168 BPM offers 84 and 168 in all three files, because its snare is
moved off beat 4 (beat strengths 0.97, 0.11, 0.00, 0.21 in kit 0). Techno at 146 BPM, kit 0, offers 73 and 146: beat 4 measured
0.356 against the limit of 0.36.

## L.7 Development results that limit the claim
From `docs/research/ai-dsp/short-loops/dev-stress.txt`. This is development material, so it is optimistic.
- **Loose timing.** With hits spread by 10 ms (standard deviation), 12 to 15 of 30 one-bar loops got the right tempo. At 15 ms it was
  4 to 8 of 30. Most of the rest were refused. Played breaks may well be this loose.
- **Random hits.** Of 500 files, 1 got a tempo and 3 got a pair.
- **Cut pieces.** Of 400, 2 got a wrong tempo and 9 a wrong pair.

## L.8 What it does not do
- It takes a short file for one bar only. A two-beat loop, a two-bar loop under 2 s, and other time signatures are not recognised.
- It has not met a recorded break. The real-world reference set (K.7) does not exist yet.
- When the answer is "undetermined", the app would today show no tempo and record only the reason. Showing both candidates needs a
  small addition to the suggestion record and the Analysis tab. It is not built, pending this decision.

## L.9 The C++ version
`ml_Tempo.cpp`, `TempoMethod::v080`. On the 254 development files it gives the same gate, tempo and candidates as the Python
reference (0 differ). On the 90 files of 2 s or more, every field equals `tempo/0.4.0`. `fresh12` was run with the reference, not with C++.

## L.10 Questions
1. Is one wrong tempo in 32 cut pieces acceptable for a suggestion that is never applied by itself?
2. Should it become the default now, stay off until recorded breaks have been measured, or be offered as "undetermined" only?
3. If a revision is wanted (for example a stricter grid start, against badly trimmed loops), a new untouched set comes first.

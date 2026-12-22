# Review 04, Stream 2 (DSP, sample editor and intelligence): the sample editor's submission for the independent reviewer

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

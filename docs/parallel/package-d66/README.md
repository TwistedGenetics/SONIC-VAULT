# Next development package: time, breaks, processing

**For independent review by ChatGPT. Nothing in it is built.** 28 December 2026, prepared by the lead (D-66, item 6). The criteria below are written before any code and any measurement.
Questions for the reviewer are in section 8, for the owner in section 9.

## 1. Why this order

No transparent stretcher passes our own criteria: all four measured candidates blur attacks ([comparison](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/STRETCH-COMPARISON-2026-12-22.md)).
Jungle does not need one first. Two ways to change a break's tempo leave attacks alone or are wanted for their sound, need no foreign licence, and can be specified exactly:

| | Package | Gives the owner | Needs |
|---|---|---|---|
| **A** | Classic Akai stretch (F-11) | the metallic 90s stretch, on breaks, vocals and basses | port of Twisted Genetics' own code (D-19); recipe unchanged |
| **B** | Break to tempo, by slices | a 136 break at 170 with its hits untouched and its pitch kept | recipe 1.1 (section 7) |
| **C** | Break workflow | bars to BPM, a bar grid, break out as kit plus MIDI groove | A or B for the tempo part |
| **D** | Processing: filter, transient shaper; rest of SV-ENG-018 | shaping of hits and basses | specifications accepted first |
| **E** | Transparent stretch, research only | an answer, not a feature | one preregistered run |

A, B and D touch different code and can run in parallel after the review; C follows A and B. E is separate and never holds up the others.

## 2. Package A: Classic Akai stretch

- **Source:** `Source/engine/TimeStretch.*` of Paula's Revenge: CLASSIC, REVISED, HARD. Copied with a provenance header; that repository is not changed. **AKAIZER is left out**: derived from another author's program, licence not cleared.
- **What it does:** fixed cycles read from `output position / factor`. CLASSIC crossfades over two thirds of a cycle, REVISED lines up the joins by correlation, HARD butts them.
- **Adapter:** `OfflineStretcher`, marked `character`; algorithm IDs `tg.akai.classic/1`, `tg.akai.revised/1`, `tg.akai.hard/1`. Stage 5b, `time.mode` ratio and bpm_sync, ratios 0.25 to 4. Double precision, `DetMath` instead of `std::sin` and `std::pow`.
- **In the app:** the time section of the approved editor design. Controls: mode, tempo or ratio, cycle length. Named "Classic Akai style"; no claim of emulation (D-41).

The criteria V1 to V6 for vintage modes ([S5-CRITERIA.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/S5-CRITERIA.md), preregistered on 2 December) stay as they are. These make them exact for this port:

| # | Criterion (fixed now) |
|---|---|
| A1 | Length exactly `round-half-even (frames x ratio)` for 7 ratios (0.25, 0.5, 0.8, 1, 1.25, 2, 4) at 44.1, 48 and 96 kHz |
| A2 | An own reference in Python, written from the description and not from the C++ code: largest difference 1e-9 of full scale |
| A3 | Paula's Revenge golden outputs reproduced within 1 LSB at 16 bits. Every sample that differs by more is listed, with the cause |
| A4 | Sine 440 Hz: pitch within 1 cent, measured with DSP-Lab's fit over a whole number of cycles. If the fit does not converge the result is ERROR |
| A5 | Joins lie where the cycle rule puts them, to the frame. Outside joins no step greater than the source's own largest step |
| A6 | Level between neighbouring cycles within 1 dB on a steady tone, CLASSIC and REVISED. HARD is reported, not judged |
| A7 | Same input, same bytes; Linux and macOS alike |
| A8 | Stereo: both channels use the same joins; identical channels stay identical, bit for bit |
| A9 | The owner's ears: section 6 |

## 3. Package B: break to tempo by slices (`tg.slicefit/1`)

Every slice keeps its sound and pitch and moves to its place at the new tempo.

- **Position:** slice i, at `s_i` frames from the region start, begins at `round-half-even (s_i x ratio)`. Ratio = source BPM / target BPM.
- **Faster:** the slice is cut where the next one begins, with a short fade-out before that point. **Slower:** the gap is filled by the chosen tail: **Leave a gap** (fade to silence), **Repeat the tail** (the last part of the slice, forwards and backwards, falling in level).
- The start of a slice is never faded or changed.
- **Fades:** 3 ms, equal for all; recorded in the algorithm version, not a control.
- Refused, with the reason shown: no markers; ratio outside 0.5 to 2; more than 4,096 slices.

| # | Criterion (fixed now) |
|---|---|
| B1 | Total length exact, as A1 |
| B2 | Every slice starts on its computed frame, error 0 |
| B3 | From its start to the beginning of its fade, or to the end of its own material, each slice is **bit-identical** to the source |
| B4 | At ratio 1 the output is the source, bit for bit |
| B5 | Independent onset instrument `tg.eval.onset/1`, on breaks not used in development: recall at least 0.95, at most 1 extra onset per 7 hits, at 0.8, 0.9, 1.1 and 1.25 |
| B6 | Every fade ends at 0. "Repeat the tail": no step at a turning point greater than the source's own largest step in that slice |
| B7 | Same input, same bytes; both channels cut at the same frames |
| B8 | 100 random marker sets: monotonic positions, no read outside the region |
| B9 | The owner's ears: section 6 |

**Untouched data:** a new set of generated breaks with new seeds is committed before the code, and run once. It says nothing about real breaks; that is the owner's listening test.

## 4. Package C: break workflow

1. **Bars to BPM.** The person says "this is 2 bars"; the app computes BPM from the region: `240 x bars x rate / frames` in 4/4. Exact arithmetic, no detection. Short-loop tempo stays off and is not used.
2. **Bar grid** over the waveform, and slices on 1/8 or 1/16 from it.
3. **Target tempo**, typed, or taken from the song project the sample is in.
4. **Break out:** one step writes the slices as a kit (SFZ, already built) plus a standard MIDI file with the break's own groove, for Ableton. One note per slice, positions as found, ticks 960 per beat.
   Criteria: the file read back by an independent parser gives every slice within 1 tick; playing kit and MIDI back in our own renderer gives the source within the fades.
5. **Not in this package:** drum classes and harvesting by class (they need an evaluated classifier), rearranging slices in a pattern (own proposal, with a mock-up first), REX2 (licence not read).

## 5. Package D: processing

Each stage gets a specification, accepted by the reviewer, before code ([open points](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/REFUSED-STAGES.md)). Proposed order, by use on breaks and basses:

| | Stage | Proposal to review |
|---|---|---|
| D1 | Filter `tg.svf/1` | trapezoidal state-variable filter in double precision; low, high, band, notch; 12 and 24 dB per octave only; resonance 0 to 1 as Q = 0.5 x 40^r (0.5 to 20); cut-off limited to 0.45 x rate and shown so. Response within 0.01 dB of the analytic one, 20 Hz to 0.4 x rate |
| D2 | Transient shaper `tg.transient/1` | two envelope followers, fast and slow; gain from their ratio, limited to 12 dB either way; linked channels; exact formula in the specification |
| D3 | SV-ENG-018 | pitch, crop and A/B exchanged in the audio thread, as gain, width and fades are (ADR-0038). 1,000 exchanges, 0 repeated blocks |
| later | Compressor, saturation, S950 and Amiga styles | after D1 and D2 |

## 6. What the owner would test, and only this

Three listening checks on his own breaks, through his own output, about 15 minutes: Classic Akai at two tempos and two cycle lengths; one break to 170 BPM by slices, both tails, in Ableton against his project; filter and shaper on one bass and one break.
Everything else is covered by automatic tests. Nothing accepted before is tested again unless a change puts it at risk.

## 7. Recipe and data

- A: no change; `akai_classic`, `akai_revised` and `akai_hard` are already in recipe 1.0.
- B: recipe **1.1**, a minor version as doc 09 allows: `time.algorithm` gains `slices`, and `time.slice_points` (source frames) and `time.tail` are added. The points must be in the recipe: markers can change later, a recipe cannot. Recipes that do not use them stay 1.0 with the same bytes and the same hash.
- **An older app must refuse a 1.1 recipe clearly and never save over it.** Corrected on 29 December: a newer version number alone gives only a warning, but every new field or mode is refused, proven by the test `[compat11]` on `6b1e3487`; the recipe reader is byte for byte the one of `3e40c8d6`. So 1.1 may be written only when something new is used. Still to do: the fallback app itself. The fallback build `3e40c8d6` is tested for this on a copy before 1.1 is written into any library. If it does not, B waits.
- No new database version. Originals stay read-only; results are recipes as before.
- One ADR for A and one for B.

## 8. For the reviewer

1. Is the order right: character and slices first, transparent later?
2. A3: is 1 LSB the right limit for a port from 16-bit code to double precision?
3. B: is bit identity up to the fade (B3) the right centre? Is a fixed 3 ms fade acceptable?
4. B: is "Repeat the tail" acceptable as a first version, or only the gap?
5. Recipe 1.1 with the slice points inside: agreed?
6. D1: the mapping of resonance, and only 12 and 24 dB?
7. E: one preregistered run of a hybrid (attacks copied, the rest stretched by Signalsmith or our own phase vocoder), under the unchanged S5 criteria T1 to T10. If it fails, stop and give the owner the choice of a paid library. Agreed?
8. SV-ENG-047's correction (section 10): an editor that followed Undo asks at Quit. Review 07 allowed it to quit without asking.

## 9. For the owner, after the review

- A yes to start A, B and D. No Mac build is needed to start.
- Whether prices should be asked for a paid stretch library (zplane élastique, Rubber Band). Nothing is contacted or bought without that.

## 10. State before this package

Work branch `integration-work/d66-lead`, on top of `44b401ff`: the correction of SV-ENG-047 (found by the owner) and SV-ENG-046. Evidence: [CORRECTIONS.md](CORRECTIONS.md).
Open and reviewed: SV-ENG-018 (D3 above), 040, 041, 045. Off until accepted: short-loop tempo, mono export, length-preserving stretch, formants, near duplicates.

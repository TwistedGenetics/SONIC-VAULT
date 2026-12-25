# S-5: preregistered acceptance criteria for stretchers (Stream C, Review 02)

**Status: preregistered.** Written and committed on 2 December 2026, **before any alternative
stretcher has been measured**. The only stretcher measured so far is the in-house WSOLA evaluation
baseline `tg.eval.wsola/1` (S5-EVALUATION-PLAN.md §7), which is not a candidate. The thresholds below
do not change after a candidate's results are seen. A change needs a new version of this document,
the reason, and the results of every candidate already measured under both versions. Measures that
need an instrument not yet built say so: the instrument is defined and committed before any candidate
is measured with it (lead decision E-103: no production DSP as its own reference).

Review 02 asks for separate criteria for transparent processing and for intentionally vintage
processing; they are §1 and §2. No candidate is approved by being measured. Licences come first:
S5-LICENCES.md and the owner's decisions.

## Material and conditions (both sections)

- **Material.** The harness's generated material: a 440 Hz sine; seven decaying noise-and-tone bursts;
  five tones over noise. Plus, once built, a stereo set: identical channels, opposite channels,
  partially correlated noise (ρ = 0.5), and a click pair 0.5 ms apart between the channels. No
  commercial samples and none of the owner's files.
- **Rates.** Time ratios ×0.5, ×0.8, ×1.25 and ×2. Pitch shifts (length kept) of −12, −7, +7 and
  +12 semitones.
- **Rendering.** Each at 44.1 kHz and 48 kHz, in float, through the stretcher adapter
  (`sv::dsp::OfflineStretcher`), deterministic settings.

## 1. Transparent modes (`transparent`, and the percussive and tonal presets)

Every criterion must hold at every ratio and shift. The objective criteria gate first: a candidate that
fails one is not taken to listening.

| # | Property | Measure (instrument) | Criterion |
|---|---|---|---|
| T1 | Duration | length error, frames (harness; the adapter contract) | exactly 0 |
| T2 | Pitch accuracy | 440 Hz sine, frequency from the four-parameter fit (§6 of the DSP specifications), cents against 440 × pitch ratio | within ±1 cent |
| T3 | Transient preservation, detection | `tg.eval.onset/1` recall (±20 ms) | ≥ 0.95 |
| T4 | Transient preservation, timing | `tg.eval.onset/1` median and 95th-percentile error | ≤ 5 ms and ≤ 10 ms |
| T5 | Transient preservation, no doubling | onsets detected minus expected, per 7 bursts | ≤ 1 |
| T6 | Transient preservation, sharpness | 10–90 % attack out / in (harness envelope) | ≤ 2.0 |
| T7 | Pre-echo | energy 1–10 ms before against 0–10 ms after the scaled onset (harness) | ≤ −20 dB |
| T8 | Spectral fidelity | `tg.eval.lsd/1` | < 4.0 dB (the existing guard, unchanged) |
| T9 | Stereo coherence | `tg.eval.stereo/1` (to be defined before use): inter-channel correlation of the stereo set, and the click pair's inter-channel time difference | correlation within ±0.05 of the input's; time difference within ±0.1 ms |
| T10 | Determinism | the same input and settings, twice | identical bytes |
| T11 | Musical quality | owner listening test: blind, randomised, MUSHRA-style 0–100, with a hidden reference and a low anchor, on at least 8 items (owner-chosen material, played on the owner's system; Stream C supplies the renders and the protocol) | median ≥ 70 per mode, and not clearly worse than the best candidate; the owner's decision |

## 2. Intentionally vintage modes (Classic Akai CLASSIC, and any AKAIZER-like mode once licensed)

These modes are meant to sound like the hardware, so the transparent criteria T3–T8 and T11 do not
apply as pass marks. They are still measured and reported, to describe the character. The test is
whether the mode does what its documented characteristics say (DSP-SPECIFICATIONS §8), and nothing
else.

| # | Property | Criterion |
|---|---|---|
| V1 | Duration | exactly the length the mode's definition gives (as T1) |
| V2 | Pitch | within ±1 cent of the expected pitch (time stretch keeps pitch) |
| V3 | Named characteristics | each written down before measuring, with its measurement: cycle length, crossfade shape and join positions (CLASSIC: from the documented algorithm or recordings of the hardware; until recordings exist the mode is "hardware-inspired", F-10) |
| V4 | Defects | no click at a join outside the cycle rule (a discontinuity detector on the joins); no level jump above 1 dB between cycles; no denormals; no crash |
| V5 | Determinism | identical bytes, as T10 |
| V6 | Musical quality | owner listening against hardware recordings where they exist; otherwise against the mode's description; the owner's decision |

## 3. Reporting

For every candidate and mode: every measure at every ratio, the instrument versions, the commit and
the environment. Failures are listed one by one, never averaged away. Missing data is an error, never a
pass.

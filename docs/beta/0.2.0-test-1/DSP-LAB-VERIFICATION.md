# Measuring Sonic Vault's output outside its own code (D-57 section 6)

**Implementation-reported, for the independent reviewer.** Linux, 22 December 2026, branch `integration-work/fix-D`, based on
`69787c12`. Generated signals only: nothing here is real-world accuracy or a listening test.

Two kinds of check, never mixed:
- **DSP-Lab**: its released command line measured the files. Only these rows are DSP-Lab results.
- **Reference**: our own independent check (`tests/dsp/dsplab/`), against the signal's formula or the scan's database.
  **This is not DSP-Lab verification.**

## 1. What failed
The run ends with exit code 1. A failed row stays failed until the cause is corrected.

| Rows | By | Expected | Got | Cause | Decision |
|---:|---|---|---|---|---|
| 1 | Reference | Loop 12000 to 35999 in the exported WAV | No `smpl` chunk | **Defect SV-ENG-001.** `Renderer.cpp:152` calls the WAV encoder without the loop, and `Encode.cpp` writes no such chunk | Corrected on `fix-F`; measured again with this unchanged fixture |
| 1 | Reference | Root note 69 in the exported WAV | No `smpl` chunk | The same defect | The same |
| 4 | DSP-Lab | Fundamental 440 Hz at width 200 % (two channels, export and preview) | 1000 Hz, status "resolved" | **Our fixture.** Mid and side are equally loud at 200 %, so there is no single fundamental. The strongest tone was measured at 440 Hz | Rows kept. A signal with a quieter side was added, not substituted |
| 2 | Reference | Key C major and A minor from one held triad | No suggestion (`static_harmony`) | A refusal against **our expectation**. A single chord does not establish a key (`docs/research/ai-dsp/SURVEY.md`, line 139) | Expectation and rows kept; key method unchanged |

One earlier run also had an ERROR: an export was never made. The app had **refused** to write it, because our test had put the source
beside the output folder (`output_next_to_source`). The test was corrected and the file then measured.

## 2. DSP-Lab as used
| | |
|---|---|
| Commit | `0195b443905586cc323fb379f30aa9e3769931aa` (`main`), exported to a scratch copy; its source compared equal to the commit |
| Version | 0.2.0 |
| Configuration | `dsp-lab-m1` 1.0.0, its default, no overrides, SHA-256 `f4b840f30eb935d1580dc7d1bd90724cff2f31b4ef96ea1a24c4227b9d0d32b5` |
| Its own validation, run first | 65 of 65 pass |
| Python | 3.13.18. DSP-Lab's reference is 3.13.17, so its reports say `is_reference_version: false` |

Nothing in DSP-Lab was changed. The limits were fixed before the first run: frequency 0.1 cent and level 0.01 dB (DSP-Lab's proposed
targets), and THD+N at most -100 dB (this project's D-16).

**What DSP-Lab cannot measure**, so nothing here may be called DSP-Lab verified for it:
- stereo width, mid and side, or anything between two channels (its limitation LIM-12);
- tempo, key and chords;
- true peak and loudness (LIM-11);
- loop points, metadata, duplicates and file identity;
- the uncertainty of a single measurement (LIM-08).

## 3. Results
| Run | By | Pass | Fail | Error |
|---|---|---:|---:|---:|
| Fixtures rendered by our tool (`run4`, 20:14 UTC) | DSP-Lab | 122 | 4 | 0 |
| The same run | Reference | 74 | 4 | 0 |
| Worker B's exported files (section 4) | DSP-Lab | 102 | 0 | 0 |
| The same files | Reference | 48 | 0 | 0 |

| Area | By | Result |
|---|---|---|
| 55 and 440 Hz sines, 55 Hz saw and square, distorted bass, bass detuned by 20 cents: exported | DSP-Lab | Frequency and level as expected. Sines: THD+N -154 dB |
| Gain -6 dB; transposed +12, -12 and +7 semitones: export and preview | DSP-Lab | As expected; THD+N -150 dB or lower |
| Untouched recipe, reverse, region 12345 to 45678: export and preview | Reference | Bit for bit |
| Preview against export at the same rate: transpositions and widths | Reference | Bit for bit |
| Stereo width | Both | Section 4 |
| Root note: sines, saw, square, distorted, detuned, distinct notes | Reference | Right in all |
| Root note: triads, percussion, noise | Reference | None given, as expected |
| A4 whose file says C4 | Reference | 69 suggested; the file's own 60 kept beside it |
| Four bars at 120 BPM | Reference | 120 |
| One bar at 140 BPM (1.7 s) | Reference | No tempo. Counted as a pass because a refusal is allowed under 2 s; see SV-BETA-007 |
| Exact copies, renamed copy, same audio with other metadata, unrelated sounds | Reference | Grouped and kept apart correctly |
| SHA-256 of all 29 source files, before and after | Reference | Unchanged |

## 4. Stereo width (SV-BETA-002)
Twenty WAV files exported by worker B's own test, through the editor's commands (`fix-B`, files written 19:59 UTC, SHA-256 in
`dsp-lab-raw/width-files.sha256`). There is no preview file among them: that B's preview equals the export sample for sample is
**B's own measurement**. Left and right levels in dBFS.

| Signal | Width | Expected L / R | **DSP-Lab** L / R | **DSP-Lab** frequency | Reference: mid and side against the formula |
|---|---:|---:|---:|---|---|
| Mid only, 440 Hz | 0 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Mid only, 440 Hz | 50 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Mid only, 440 Hz | 100 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Mid only, 440 Hz | 150 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Mid only, 440 Hz | 200 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Side only, 1 kHz | 0 % | silence | not measured | not measured | pass; every sample 0 |
| Side only, 1 kHz | 50 % | -23.0103 / -23.0103 | -23.0103 / -23.0103 | 1000.000 Hz | pass |
| Side only, 1 kHz | 100 % | -16.9897 / -16.9897 | -16.9897 / -16.9897 | 1000.000 Hz | pass |
| Side only, 1 kHz | 150 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 1000.000 Hz | pass |
| Side only, 1 kHz | 200 % | -10.9691 / -10.9691 | -10.9691 / -10.9691 | 1000.000 Hz | pass |
| Mid 440 Hz, side 1 kHz | 0 % | -13.4679 / -13.4679 | -13.4679 / -13.4679 | 440.000 Hz | pass |
| Mid 440 Hz, side 1 kHz | 50 % | -13.2046 / -13.2046 | -13.2046 / -13.2046 | 440.000 Hz | pass |
| Mid 440 Hz, side 1 kHz | 100 % | -12.4988 / -12.4988 | -12.4988 / -12.4988 | 440.000 Hz | pass |
| Mid 440 Hz, side 1 kHz | 150 % | -11.5297 / -11.5297 | -11.5297 / -11.5297 | 440.000 Hz | pass |
| Mid 440 Hz, side 1 kHz | 200 % | -10.4576 / -10.4576 | -10.4576 / -10.4576 | Not asked | pass |
| Noise | 0 % | -21.7357 / -21.7357 | -21.7357 / -21.7357 | Not asked | pass |
| Noise | 50 % | -20.7831 / -20.7667 | -20.7831 / -20.7667 | Not asked | pass |
| Noise | 100 % | -18.7564 / -18.7358 | -18.7564 / -18.7358 | Not asked | pass |
| Noise | 150 % | -16.6551 / -16.6361 | -16.6551 / -16.6361 | Not asked | pass |
| Noise | 200 % | -14.7875 / -14.7710 | -14.7875 / -14.7710 | Not asked | pass |

- Largest difference of any mid or side sample from its formula: 3.3e-8 of full scale (reference).
- "Not asked": the noise has no tone, and at 200 % the two tones are equally loud. For noise, the formula is applied to its input file.
- Our own fixtures were measured in export **and preview**, at the same widths, and the two are bit for bit equal. Bypassed width is bit for bit the source. A mono file is refused with a
  code in both paths, and no audio is made.
- This shows that the renders are right. It does not show that the window plays them; that is B's part of SV-BETA-002.

## 5. Not covered
macOS, listening, and real recordings. Also the pack-export screens: the renderer they use was measured, not the screens.

## 6. Raw outputs and how to repeat
In `dsp-lab-raw/`: `run1.txt` (first run), `run3.txt`, `run4.txt` and `run4.json` (current), `width-from-editor-exports.txt` and `.json`,
`width-files.sha256` and `validate-lab.txt`. The raw output of run 2, the one with the ERROR, was overwritten by run 3 and is not kept. Repeat with
`tests/dsp/dsplab/verify.py` and `measure_width_dump.py`; both print their options.

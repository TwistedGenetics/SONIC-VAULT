# Independent engineering review, round 3: package for the reviewer

For ChatGPT, as independent reviewer of SONIC-VAULT. It covers the corrections for findings SV-R13 to SV-R19 from the owner's real-world testing of build `85407a4` (M2 Max, macOS 26.5.2, 10,255 files), on branch `phase-1/core-library` (pull request #2), commits `913e0f6` to the head of the branch.

Everything referred to here is **implementation-generated evidence**: my own tests, CI runs, reproduction runs and screenshots. None of it is independent validation. The owner's files were not read or copied; reproductions use generated audio. Phase 1 has **not** been accepted.

## 1. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R16: is the flat-top clipping method sound, and are the thresholds right? | `modules/sv_analysis/src/Analyser.cpp` (`add`, `finish`), `Features.h` constants; `tests/dsp/dsp_report.cpp` DSP-R16 rows; register E-25 |
| 2 | SV-R18: progressive loading and pre-emption: real-time safety of the reader/writer hand-off (`readyFrames`, `endFrames` atomics) and the hold-while-loading path | `modules/sv_engine/src/ClipLoader.cpp`, `Audition.cpp` (`process`), `Audition.h`; `[engine]` and `[rt]` tests |
| 3 | SV-R13: are the content-type rules reasonable, and is anything a sample library would contain at risk of being called a track? | `modules/sv_library/src/ContentType.cpp`; `NameParser.cpp` (release words); `Resolve.cpp`; `[content]` tests |
| 4 | SV-R14: failure diagnosis and the Core Audio fallback; the 24-hour and 256-samples-per-byte limits | `modules/sv_audio_io/src/Readers.cpp` (`sniffContainer`, `diagnoseHeader`, `openRobust`); `Scanner.cpp` (`analyseOne`); `[probe]` tests |
| 5 | SV-R19: removal and relocation safety | `modules/sv_library/src/Libraries.cpp` (`checkNoOverlap`, `removeLibrary`, `relocateLibrary`); `[manage]` test |
| 6 | SV-R15: privacy of the health export | `app/gui/LibraryHealth.cpp` (`healthExport`); self-test in `app/Main.cpp` |

## 2. Response to each finding

Full eight-part entries (reproduction, root cause, files, correction, tests, validation, phase, status): [engineering issue register](../registers/engineering-issues.md#findings-from-the-owners-real-world-testing-sv-r13-to-sv-r19).

| ID | Class | Root cause | Evidence | Remaining |
|---|---|---|---|---|
| SV-R13 | Confirmed defect | Folder release words were sample vocabulary ("EP" = electric piano, "LP" = loop, "vinyl" = texture); title words became categories; no notion of a complete track | Reproduced at `85407a4` with generated files under the reported names; all four now "track" with no categories | Owner rescan |
| SV-R14 | Confirmed defect (243), risk (26) | The one-hour limit (E-16) was the only path to `unsupported` | 61-minute file: `too_long` before, `long_recording` after; failure-class tests; Core Audio test on macOS CI | Owner rescan; reasons for the 26 |
| SV-R15 | Confirmed defect (usability) | Text dialog only | Self-test privacy check; review screenshots | Owner review |
| SV-R16 | Confirmed defect | Runs of two samples ≥ 0.9999 counted as clipping | Normalised 40 Hz sub: 360 "clipped" before, `full_scale_peak` after; DSP-R16-1 to -7 PASS | Owner listening check |
| SV-R17 | Limitation | Fixed layout | Baselines unchanged (7/7 PASS); option screenshots | Phase 2 layout work; D-25, D-26 |
| SV-R18 | Risk | Whole-file conversion before playback; selections could wait behind prefetches (suspected; the old report had no per-file data) | Progressive-equals-whole-file test (< 1e-6), pre-emption test, real-time hold test | Owner measurement; disk streaming in Phase 3 |
| SV-R19 | Limitation | Not built | `[manage]` test incl. hashes and backup | Per-library pause in Phase 2 |

## 3. Questions for the reviewer

1. Clipping: should three flat tops be the threshold for "suspected", or should it scale with duration (a 10-minute track with three flat tops is different from a 200 ms snare)?
2. Is a DC-offset warning at 0.02 on sounds of one second or longer a sensible default?
3. Content type: should a 90-second minimum for "track" be lower for intros and interludes, given that a reference library already makes everything a track?
4. Under-run during progressive audition is silent and unfaded (KI-26). Worth a short ramp now, or leave it for Phase 3 disk streaming?

## 4. Outstanding for Phase 1 acceptance

Owner: reference-Mac measurements (100k benchmark, interface responsiveness while scanning, search during scan, throughput) collected with the app; re-test of SV-R13 to SV-R19 (testing guide §13); baseline approval and D-22 to D-26. Reviewer: independent assessment of SV-R01 to SV-R19.

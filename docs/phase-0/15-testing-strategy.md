# 15 — Testing strategy

Tests are written from Phase 1 day one and run in CI on every push. Rules adopted from DSP-Lab: every test has a stable ID, units, stimulus, reference, tolerance and explicit **PASS / FAIL / SKIP / ERROR** (missing data or a crashed check is ERROR, never PASS); production code is never its own sole reference; baselines are never auto-approved.

## 1. Test pyramid

| Layer | Tooling | What | When |
|---|---|---|---|
| Unit | Catch2 | Every module's public API; filename parser cases; recipe validation; canonical hashing; query builder; naming templates | Every push |
| DSP | `svault render` + DSP-Lab (`dsp_lab` Python) | Frequency response, aliasing, pitch accuracy, SRC quality, null tests, determinism, extreme values, NaN/denormal handling, real-time vs. offline difference | Smoke subset every push; full matrix nightly |
| Integration | Catch2 + scripted scenarios | scan → analyse → search → collect → edit → export; offline drive; relink; crash during scan; DB migration and restore | Every push (short), nightly (long) |
| Real-time safety | allocation/lock hooks, TSan | Audio callback under load with hooks armed: zero allocations, zero blocking locks | Every push |
| Fuzz | libFuzzer | Decoders (WAV/AIFF/FLAC/MP3/OGG/REX2 headers and chunks), recipe JSON parser, filename parser, portable-collection import | Nightly + before release |
| Performance | Google Benchmark + scenario benchmarks | Scan throughput per storage class, search latency at 100k/1M, ANN query, audition selection-to-sound, render throughput, memory | Nightly on the reference Mac; results recorded |
| GUI | snapshot + layout tests | Screenshot baselines per theme and scale; layout assertions against the approved design spec; responsiveness (message-thread stall detector) | Every push (baselines), approval needed to change |
| ML evaluation | Python pipeline | Accuracy, macro-F1, calibration, confusion, latency on the labelled reference set | On model change |

## 2. The invariant tests (always on)

| ID | Test |
|---|---|
| INV-01 | **Source files never change.** Before and after every integration/test run, SHA-256 every file in the fixture library and every registered test location; any difference fails the run. File-operation tests use a dedicated scratch library. |
| INV-02 | Recipe determinism: each golden recipe rendered twice in separate processes → identical bytes; equal to the stored golden hash for that platform. |
| INV-03 | Export reproduces the recipe: rendering via export equals rendering via `svault render` for the same recipe (bit-exact before encoding; within dither for 16/24-bit). |
| INV-04 | Virtual sample isolation: editing virtual sample A never changes the recipe hash or rendered output of B sharing the same source. |
| INV-05 | User values survive: rescan, re-analysis and model upgrade never change `user_confirmed`/`user_override`/locked/rejected values. |
| INV-06 | Deleting collections or virtual samples never removes files or `sample_files` rows. |
| INV-07 | Offline volume: all metadata, peaks, recipes and collections remain; reconnect restores access without rescan of unchanged files. |
| INV-08 | No audio-thread allocations or blocking locks under the load scenario. |

## 3. Representative audio test collection (§29)

Generated where possible (so it is redistributable and exactly known), recorded/owned otherwise:

| Group | Contents | Source |
|---|---|---|
| Analytic | sines at off-bin frequencies, sweeps, impulses, white/pink noise, silence, DC, square/saw (band-limited), two-tone | generated (seeded) |
| Drums | kicks (808/909-style synthetic + recorded), snares, claps, hats, cymbals, percussion | Twisted Genetics drum synth renders + owned recordings |
| Bass | sub, Reese, acid, FM, 808 bass, distorted at several notes | Twisted Genetics synth renders (Helix, Rollers, Dread Bass, Hoover, Crafty) |
| Melodic | pads, plucks, stabs, chords, keys | own synth renders |
| Loops & breaks | drum loops 85–180 BPM, breakbeats with known tempo/bars, construction-kit style sets | own programming/renders |
| Vocals | spoken, sung, shouts (owned or CC0) | owned / CC0 |
| Problem files | truncated headers, wrong chunk sizes, 0-length, 1-frame, huge (> 2 GB, sparse), 8-channel, 384 kHz, NaN/Inf floats, clipped, heavy DC, lead/tail silence, mislabelled extension, misleading filenames (Kick_Bass, F#_but_in_G), duplicate audio in different containers, same name different audio, Unicode/emoji paths, very long paths, read-only and permission-denied files | generated |
| Scale | 100k and 1M synthetic tiny files (short generated sounds) for scan/search benchmarks | generated |

Third-party commercial samples are never committed; if used locally for evaluation, they are listed by manifest only.

## 4. DSP test plan (mapped to DSP-Lab IDs)

| Area | DSP-Lab tests | Sonic Vault specifics |
|---|---|---|
| Repitch / SRC | DSP-026 interpolation, DSP-008 aliasing, DSP-001 response, DSP-019 rate consistency | sweep repitched ±24 semitones: passband ripple, stop-band rejection, alias residual vs. analytic reference; transposition accuracy in cents |
| Pitch detection | DSP-012 | off-bin tones, harmonic-rich bass, sub with harmonics, noisy, vibrato; report cents error and gate decisions |
| Filters/EQ | DSP-001/002/004, DSP-018, DSP-022 | analytic biquad/SVF responses, automation without clicks, extreme Q/cut-off stability |
| Saturation/clip | DSP-005/006/008 | THD and alias level vs. oversampling factor |
| Stretch | DSP-016 null where applicable, DSP-017 envelope timing, DSP-020 block-size consistency | transient position error on breaks, duration accuracy |
| Fades/gain/normalise | DSP-010, DSP-023 true peak, DSP-024 loudness | BS.1770 conformance fixtures |
| Playback engine | DSP-028 voice stealing, DSP-029 MIDI timing, DSP-025 real-time performance | click detection on switch/stop (spectral flux spike detector), sample-accurate note timing |
| Export | DSP-016 null vs. offline render, DSP-010 DC, word length/dither statistics | ZIP/folder structure, manifest correctness, collision handling |

## 5. Classification accuracy (§29)
Measured on the manually labelled reference set (≈ 3,000 samples, split by pack) — see [07 §4](07-ai-model-comparison.md). Reports include per-class confusion and calibration plots; regressions block a model update.

## 6. GUI verification (§12)
- Design tokens generated from one JSON source into both the mockups' CSS and the C++ theme, so colours/sizes cannot drift.
- Per approved screen: baseline screenshot at 1× and 2× in each theme; perceptual diff threshold agreed with the owner; layout assertions (panel proportions, row heights, control sizes from the graphical specification) checked numerically.
- Any intentional deviation needs owner approval and a baseline update in a dedicated commit (§12: discuss major deviations before implementing).

## 7. Evidence and reporting
Each CI run uploads a JSON + HTML report (same schema approach as DSP-Lab: test ID, commit, environment, stimulus, metric, unit, tolerance, verdict, artifact hash, reproduction command). Benchmarks and test results that support a claim are committed under `docs/test-results/` and `docs/benchmarks/` with commit IDs. No performance or quality claim is made without such a record.

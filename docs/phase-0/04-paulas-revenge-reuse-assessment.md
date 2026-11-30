# 04 — Read-only assessment of reusable Paula's Revenge code

| | |
|---|---|
| Repository | `TwistedGenetics/Paula-s-Revenge` |
| Commit reviewed | `e9348ec2723df1138a1425829bb9d2944d6b3e27` ("Skins: MUTATOR and POLAR", 29 Nov 2026) — the same snapshot DSP-Lab uses as its audit baseline |
| Method | Source reading only. Paula's Revenge was **not built, run or modified**. No measurements were taken; statements about DSP quality are from reading the algorithms, and are hypotheses to be confirmed by measurement before any code is integrated (DSP-Lab rule: distinguish source observation from measured defect). |
| Also reviewed | `TwistedGenetics/DSP-Lab` `main` (`beaf816`, specification) and `development/m1-core` (`1283e53`, M1 implementation awaiting review) — read only. |

## 1. Summary

Paula's Revenge is a large (≈67,000 lines in `Source/`, plus vendored Twisted Genetics engines), feature-rich JUCE 8 tracker with a good separation between a plain C++ engine library (`prv_engine`, no JUCE) and the JUCE UI. It contains several algorithms worth reusing, a proven CI/signing pipeline, and a lot that is unrelated.

The single most important finding is that **Paula's data model is not suitable for Sonic Vault**: instruments store audio as 16-bit integers (`std::vector<int16_t>`) at Amiga-convention rates, and the sample editor edits that data destructively in place (with whole-instrument undo snapshots). Sonic Vault needs float, multi-rate, non-destructive recipes. Reuse is therefore at the level of **algorithms and utilities ported to float and wrapped in Sonic Vault's own interfaces** — not classes, not the editor component, and not the playback engine.

Second, **real-time safety patterns must not be carried over**: the audio thread and UI share a `juce::SpinLock`, the preview buffer is swapped under that lock, and `processBlock` can allocate when the block size grows.

## 2. Component inventory and verdicts

Verdicts: **Port** = bring the algorithm over, converted to float and Sonic Vault interfaces, with new tests. **Adapt** = reuse the design/pattern, rewrite the code. **Reference** = keep as a test oracle or design reference only. **Exclude** = out of scope (§3 of the master spec).

### 2.1 Sample editor and waveform

| Component | Location | Observations | Verdict |
|---|---|---|---|
| Sample editor UI | `Source/ui/SampleEditor.{h,cpp}` (1,914 lines) | JUCE `Component` with pixel-font `PixButton`/`NumberBox` widgets; operations (cut, crop, reverse, fade, normalise, gain, loop-to-selection, to-mono, slicing, stretch panel) mutate `Instrument` data through `commit()`; undo = full instrument copies. Tightly coupled to `PaulaProcessor`. | **Adapt** — reuse the *operation list*, keyboard behaviours and slicer interactions as a feature checklist; rewrite as recipe-producing UI. |
| Waveform drawing | `SampleEditor::paintLane` | Min/max per pixel column computed from raw samples on every paint; zoomed-in view draws Paula-style steps. No peak cache/mip-maps, so cost grows with sample length — fine for tracker samples, not for long files or 200-row browser lists. | **Adapt** — keep the look of the zoomed-in sample dots as an option; implement a multi-resolution peak cache. |
| Browser mini-waveform | `SampleBrowser::audition` | Decodes the whole file **synchronously on the message thread** (`loadFileAsData` + decode) to draw peaks and start preview. | **Exclude** pattern (UI blocking); Sonic Vault decodes on workers. |
| Spectrum / analyser drawing | `Source/ui/Spectrum.*`, `Source/ui/Analyser.h` | 4096-point JUCE FFT, 104 bands at 1/12 octave, smooth line + fill + peak-hold drawing helper. Clean and self-contained. | **Adapt** — drawing style is a good starting point for the inspector spectrum. |

### 2.2 Audio playback

| Component | Location | Observations | Verdict |
|---|---|---|---|
| Tracker replayer | `Source/engine/Player.*` (2,465 + 501 lines) | Song/pattern/effect-command playback, Paula channel model, mixer. Voice interpolation is either stepped (box-integrated or BLEP) or **linear** — not band-limited, so repitching upward will alias. | **Exclude** (tracker) |
| Preview playback | `PaulaProcessor::startPreview/renderPreview` | Linear interpolation; no declick ramp on start, stop or switch (a mid-sound stop or switch steps the output → audible click); buffer swapped under the shared `SpinLock`; the old buffer is handed back to the caller and freed off the audio thread (good). | **Adapt** the "retire old buffer off the audio thread" idea; rewrite the rest. |
| BLEP stepped output | `Source/engine/Blep.h` | High-quality minimum-phase band-limited step synthesis for Paula's staircase (after OpenMPT / Lankila). Excellent but specific to Amiga emulation. | **Reference** — candidate for an optional "Amiga playback" character stage (F-10). |
| 4× oversampler | `Source/engine/Oversample.h` | Polyphase 96-tap Kaiser (β = 8) up/down sampler, fixed latency 23 samples, no allocation. Suitable for saturation/soft-clip anti-aliasing. | **Port** (after measuring stop-band rejection with DSP-Lab). |
| Half-band decimator | `third_party/helix-core/include/helix/Halfband.h` | 47-tap linear-phase half-band, stated ~80 dB rejection. | **Port** (measure first). |

### 2.3 Pitch, resampling and time stretch

| Component | Location | Observations | Verdict |
|---|---|---|---|
| Offline resampler | `Source/engine/Recorder.cpp` `resample()` | Two passes of a single RBJ biquad low-pass at 0.45 × target rate, then 4-point Hermite interpolation. Transition band and stop-band rejection will be far short of the DSP-Lab draft target for high-quality SRC (≥ 100 dB rejection, < 0.01 dB ripple). | **Reference** only — replace with a polyphase windowed-sinc resampler. |
| Editor RESAMPLE | `SampleEditor::resampleTo` | `juce::IIRFilter` ×2 + `juce::LagrangeInterpolator`; "RAW" mode = nearest sample (intentional vintage character). | **Reference** — keep "raw/nearest" as a named character option. |
| `pitchBy` | `Source/engine/SampleTools.cpp` | Repitch via `resample()` above; correctly remaps loop points, play range and slices after the length change — that bookkeeping logic is useful. | **Port** the marker-remapping logic; replace the resampler. |
| Akai cyclic stretch (CLASSIC / REVISED / HARD) and AKAIZER | `Source/engine/TimeStretch.*`, `third_party/choppage/src/Akaizer.cpp`, golden data `Tests/AkaizerGolden.h`, reference `Tests/tools/akaizer_ref.js` | Deliberately characterful "jungle stretch" algorithms, documented as measured from real recordings, with golden-output tests. Operates on 16-bit interleaved data in AKAIZER mode by design. | **Port** as named character modes (F-11), keeping the golden tests. Not a transparent stretcher. |
| `StretchSync` | `Source/engine/StretchSync.*` | Renders stretches off the audio thread then swaps (`apply`) "under the audio lock". The make-then-swap structure is right; the lock is not. | **Adapt** |

### 2.4 Analysis and DSP utilities

| Component | Location | Observations | Verdict |
|---|---|---|---|
| YIN pitch detector | `SampleTools.cpp` `detectPitch` | Classic YIN (CMND, threshold 0.15, fallback to the deepest dip if < 0.4) on the single loudest window, 30 Hz–2 kHz, int16 input, parabolic lag interpolation; returns 0 for "no clear pitch". No confidence output and no pitch track, so no stability measure. | **Port** to float as the seed of `sv_analysis::pitch`, extended to a frame-wise track with pYIN-style probabilities, a confidence value and a stability metric; validate on off-bin tones (DSP-Lab LAB-FRQ). |
| `tuneToC`, `suggestSyncLines` | `SampleTools.cpp` | Small helpers (note/cents from Hz; beat-sync length suggestion). | **Port** (trivial) |
| Silence bounds, DC removal, loop crossfade, gain | `SampleTools.cpp` | Simple and correct for int16; DC removal subtracts the mean of the whole range (fine offline). Loop crossfade is linear (not equal-power). | **Port** to float; add equal-power option. |
| Transient detector | `third_party/choppage/src/TransientDetector.cpp` | SuperFlux-style onset detection in three bands + high-passed burst detector, peak refinement to the sample, zero-crossing snap, 40 ms flam merge. Runs off the audio thread. Thoughtfully designed. | **Port** (transient markers, break slicing F-12). |
| Slice badges + tempo guess | `third_party/choppage/src/Analysis.cpp` | `classify()` badges slices KICK/SNARE/GHOST/HAT/OPEN/OTHER from three band energies, peak and decay; `estimateTempo()` works from **length and a number in the filename**, not from the signal. | **Port** `classify` as an early DSP drum heuristic; use `estimateTempo` only as a *filename prior*, never as signal evidence. |
| TPT state-variable filter | `helix-core/include/helix/Svf.h` | Zavalishin/Simper TPT SVF, stable under modulation. | **Port** (editor filters). |
| Flush-denormals guard | `helix-core/include/helix/Denormals.h` | Scoped FTZ for AArch64/ARMv7/x86. | **Port** |
| SPSC queue | `helix-core/include/helix/SpscQueue.h` | Fixed-capacity, power-of-two, acquire/release atomics, no allocation after construction. Correct pattern. | **Port** (or use an equivalent; add a TSan stress test). |
| Radix-2 FFT | `helix-core/src/FFT.cpp`, `choppage` `FastFft` | Simple double/float radix-2 FFTs, documented as not for the audio thread. | **Reference** — use Accelerate vDSP (macOS) / PFFFT (portable, BSD-like) behind one interface. |
| EraCrush sampler-era crusher | `helix-core/third_party/eracrush/eracrush_dsp.h` | SP-1200 / MPC60 / S950 / S1000 / Amiga character chain (drive → AA filter → clip → S&H → quantiser → output filter). Uses a **mutable global `inline float kSampleRate`** — unsafe for several instances at different rates. | **Port** as a vintage-sampler recipe stage (F-10) after removing the global and measuring. |

### 2.5 Audio import and export

| Component | Location | Observations | Verdict |
|---|---|---|---|
| `decodeAudioFile` | `Source/SongFile.cpp` | Reads the whole file into memory, then JUCE `AudioFormatManager::registerBasicFormats()` plus minimp3 and Amiga formats (8SVX, IFF). Whole-file loading is fine for short samples but not for large files. | **Adapt** — Sonic Vault decoders are streaming and header-first. |
| Choppage `AudioFile` | `third_party/choppage/src/AudioFile.cpp`, `RexFile.cpp` | Dependency-free WAV/AIFF/AIFC reader (PCM 8–32, float 32/64, EXTENSIBLE), REX2 via velociloops (public domain), 24-bit WAV writer. | **Port** the WAV/AIFF reader as the fallback/portable decoder and **REX2** support (F-13); fuzz it before shipping. |
| `helix::WavIO` | `helix-core/src/WavIO.cpp` | Bounds-checked WAV parser ("never reads out of bounds"), reads Serum `clm` chunk. | **Reference** for chunk parsing; fuzz-test whichever WAV reader is chosen. |
| Bounce / export | `Source/engine/Bounce.cpp`, `PluginEditor.cpp` | DSP-Lab's integration guide records known "false-pass and export error handling" issues in Paula's Revenge's product issue register. | **Exclude** — Sonic Vault's export engine is new, with explicit per-file error reporting. |

### 2.6 MIDI and keyboard

| Component | Location | Observations | Verdict |
|---|---|---|---|
| MIDI input | `PaulaProcessor::processBlock` (`pushMidiInput`, note on/off with sample offsets, full-velocity option) | Standard JUCE `MidiBuffer` handling with sample-accurate positions. | **Adapt** |
| Computer-keyboard notes | `SampleEditor` `heldKeys` map; `keyNoteOn/Off` | Tracker-style key layout, key-up handling. | **Adapt** — Sonic Vault needs a configurable layout and must handle key repeat and focus loss (Paula's `focusLost` handling is a useful reference). |
| MIDI out, CV out, sysex, Akai sysex | `MidiOut*`, `CvOut*`, `AkaiSysex*` | Hardware integration for the tracker. | **Exclude** (AkaiSysex is a **Reference** if hardware-sampler export F-20 ever sends programs over MIDI). |

### 2.7 Machine learning and infrastructure

| Component | Location | Observations | Verdict |
|---|---|---|---|
| ONNX Runtime integration | `Source/engine/stems/OnnxModel.cpp`, CMake block in `CMakeLists.txt` | Downloads ORT 1.20.1 (GitHub, falls back to NuGet), builds a universal macOS dylib with `lipo`, sets `@rpath`, isolates the model behind an interface with a no-ORT stub. Demucs v4 model used for stems. | **Adapt** — the CMake recipe and stub pattern are directly useful for Sonic Vault's ML runtime. |
| CI and release | `.github/workflows/build.yml` | macOS universal + Windows builds, engine tests, Developer ID signing and notarisation when secrets exist, ad-hoc otherwise, GitHub Releases. | **Adapt** — template for Sonic Vault CI. |
| Test program | `Tests/EngineTest.cpp` | One 8,155-line custom test executable with roughly a thousand checks across many `test*` functions; golden data for Akaizer and stems; Python reference tools. | **Adapt** — keep the habit (golden references, independent reference implementations) but use a test framework (Catch2) and DSP-Lab-style IDs. |
| Fonts | `Resources/fonts/*` | Inter, JetBrains Mono, Space Grotesk, Barlow Condensed, Montserrat, Nunito — all SIL OFL. | **Port** (licence-compatible; the mockups use Inter, JetBrains Mono, Space Grotesk and Barlow Condensed). |

### 2.8 Excluded outright (spec §3)
Tracker pattern editor, song/sequence/blocks/phrases, arrangement, transport, mixer and send buses, built-in synths (SUB, REESE, RAVE, ROM, MORPH, ACID, TG 101, HELIX, CRAFTY, PAD, granular, 808/909), plug-in hosting, internet radio, chord tools, groove, CV out, MIDI out, live mode, stems separation (could return later as an optional feature, but it is not in the specification), the pixel-font UI toolkit and skins.

## 3. Thread-safety findings to avoid repeating

1. **Shared `juce::SpinLock`** between the message thread and the audio thread for all song/player state (`PaulaProcessor::lock`, `withLock`). Audio blocks whenever the UI holds the lock → priority inversion and possible dropouts under heavy edits. Sonic Vault: no locks on the audio thread; commands via SPSC queues, immutable shared data swapped with atomic pointers, retired objects freed on a housekeeping thread.
2. **Allocation in `processBlock`** when the device block size increases (`scratch*.allocate`). Sonic Vault: preallocate for the maximum block size at `prepareToPlay`; treat a larger block as a split loop.
3. **Synchronous decoding on the message thread** in the sample browser. Sonic Vault: all decoding on workers with cancellation.
4. **Mutable globals in DSP code** (`eracrush::kSampleRate`). Sonic Vault: per-instance state only.

## 4. Licensing and dependencies of reusable code

| Code | Origin | Licence | Notes |
|---|---|---|---|
| Paula's Revenge sources | Twisted Genetics | No `LICENSE` file in the repository root (all rights reserved by default) | Owned by Twisted Genetics, so reuse is permitted; add explicit provenance headers when copying. |
| helix-core, crafty, choppage | Twisted Genetics (Twisted-Helix, Crafty-Synth, Choppage repositories) | Own code | `helix-core/PAULA-NOTES.md` records that GPL-3.0-derived effect code (`dn_fxc.c`, the limiter) was stubbed or rewritten for closed-source use — **do not import any `dnfx` file without re-checking**. |
| velociloops (REX2) | third party | Public domain (Unlicense text) | OK. |
| minimp3 | third party | CC0 | OK (Core Audio covers MP3 on macOS anyway). |
| tonal chord data | third party | MIT | Not needed. |
| JUCE 8.0.4 | Raw Material Software | AGPLv3 or JUCE 8 EULA | Shared decision with Sonic Vault framework choice (ADR-0001). |
| ONNX Runtime 1.20.1 | Microsoft | MIT | OK. |
| Demucs model | Meta (MIT) | MIT | Not needed. |

## 5. Integration procedure (applies to every "Port")

1. Copy the file(s) into the target Sonic Vault module with a provenance header (source repo, path, commit `e9348ec…`, original licence). Paula's Revenge itself is not modified.
2. Convert to float (32-bit for real-time, 64-bit for offline analysis/render where it matters); remove int16 assumptions; remove globals; make allocation explicit (`prepare()` / no allocation in `process()`).
3. Write tests *before* changing behaviour: an independent reference (analytic or Python/NumPy, per DSP-Lab rules), positive fixtures and negative fixtures.
4. Measure with the DSP-Lab method (frequency response, aliasing, pitch accuracy, determinism, extreme values, NaN/denormal behaviour). Record results; fix or document.
5. Run under ThreadSanitizer/AddressSanitizer for anything with threads or buffers; fuzz any parser.
6. Register the dependency and licence in `docs/registers/`.

## 6. Recommended first ports (Phase 1–3)

| Order | Item | Phase |
|---|---|---|
| 1 | SPSC queue, denormal guard | 1 |
| 2 | Choppage WAV/AIFF reader (as portable fallback decoder) + fuzzing | 1 |
| 3 | YIN → float pitch detector with confidence | 1 (basic), 4 (pYIN) |
| 4 | Silence bounds, DC, gain, loop crossfade (float) | 3 |
| 5 | TPT SVF, 4× oversampler, half-band | 3 |
| 6 | Transient detector + slice badges | 3 / 4 |
| 7 | Akai/Akaizer stretch modes with golden tests | 3 |
| 8 | EraCrush vintage stage (global removed) | 3 (optional, F-10) |
| 9 | REX2 import | 1 (optional, F-13) |

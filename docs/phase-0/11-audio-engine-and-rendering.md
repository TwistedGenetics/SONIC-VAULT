# 11 — Audio playback and rendering architecture

Two engines share one DSP library:

| | **Real-time engine** (`sv_engine`) | **Offline renderer** (`sv_render`) |
|---|---|---|
| Used for | Browser audition, keyboard/MIDI playing, editor preview | Export, drag-out renders, preview cache, pack builder, DSP-Lab tests |
| Precision | float32 voices, float32/float64 where needed in filters | float64 throughout, float32 only at the encoder |
| Interpolation | polyphase windowed-sinc, real-time kernel (shorter) | same design, longer kernel |
| Stretch | Signalsmith Stretch real-time mode (or cached preview render) | Signalsmith Stretch offline mode / Akai character modes |
| Determinism | not required (live) | **required**: bit-identical per build+platform |
| Threads | audio thread only | worker threads (one render = one thread) |

Differences between the two modes are documented per stage and measured (null test real-time vs. offline, reported in dB) so the user hears in audition what they will get in export, within stated limits (spec §24).

## 1. Real-time engine

### 1.1 Threading contract (spec §24)
The audio callback **never**: takes a lock that the UI can hold, allocates or frees memory, touches the file system or database, runs inference, logs synchronously, waits on another thread. Verified by: an allocation hook and a lock-detector in debug/test builds (DSP-Lab rule 4), TSan builds, and a CI test that runs the engine under load with these hooks armed.

```mermaid
sequenceDiagram
  participant UI as Message thread
  participant Q as SPSC command queue
  participant AT as Audio thread
  participant R as Retire queue
  participant HK as Housekeeping thread
  UI->>UI: build immutable Voice program (sample buffer ref, recipe RT graph)
  UI->>Q: push PlayCommand(program*)
  AT->>Q: pop at block start
  AT->>AT: start voice, declick old voice (5 ms equal-power)
  AT->>R: push finished/replaced programs
  HK->>R: pop and free (off the audio thread)
  AT-->>UI: playhead/meters via SPSC event queue (~60 Hz)
```

### 1.2 Data paths
- **Short samples** (default ≤ 30 s, configurable): decoded fully into an immutable, reference-counted float buffer held in the decoded-audio LRU (default budget 512 MB). The voice holds a reference; eviction never frees a buffer a voice still uses (the last reference is released on the housekeeping thread).
- **Long files**: streamed. A disk-reader thread fills a lock-free ring per voice (prefetch ≥ 500 ms ahead, larger for network volumes). Underrun → the voice fades out and reports, rather than glitching.
- **Instant start**: on selection the reader decodes the first ~64k frames at high priority; neighbours in the current sort order are pre-decoded in the background (B-03). Metric: selection-to-first-sample latency, measured in benchmarks.

### 1.3 Voices
- Fixed pool allocated at start-up (default 32 voices, configurable 1–128); stealing policy: oldest released → quietest → oldest.
- Per voice: source reader → resampler (pitch ratio from note, root note, transpose, cents and pitch bend; band-limited — the kernel cut-off follows the ratio when pitching up) → optional RT recipe graph (gain, fades, filters, reverse, envelope, simple effects) → amplitude envelope (ADSR, optional) → pan/gain → mix.
- Trigger modes: **one-shot** (plays to end), **gate** (release on note-off), **hold-to-play** (browser: plays while mouse/space held), **loop** (forward/ping-pong using recipe loop points), **reverse**; mono (legato/retrigger, glide optional) and poly.
- **Click-free switching**: any voice stopped or replaced gets a short equal-power fade (default 5 ms); parameters are smoothed (gain, filter cut-off: 10–30 ms one-pole or linear ramps).
- **Loudness-matched audition** (optional): per-sample gain from `loudness_lufs` (> 3 s) or `loudness_max_momentary` (shorter) to a reference level, capped at ±12 dB (A-08).
- **BPM-synced loop audition**: the loop is stretched in real time (or a preview render is made) to the audition tempo from the current song project or the tempo field.

### 1.4 Keyboard and MIDI
- Sources: on-screen keyboard (mouse velocity from vertical click position), Mac keyboard (configurable layout, octave keys, key-repeat ignored, all notes off on focus loss), Core MIDI inputs (USB, network, Bluetooth LE after pairing) with per-device enable and channel filter.
- Note-on/off with sample-accurate offsets in the block; velocity curve (linear/soft/hard/fixed); pitch bend (range ±1–24 semitones, default ±2); sustain pedal; all-notes-off/panic.
- **Capture pitch**: an explicit button/shortcut copies the last played note into the editor's `target_note` (and therefore `transpose_semitones`); nothing else ever writes the auditioned note into a recipe (§14).

### 1.5 Audio device
JUCE `AudioDeviceManager` over Core Audio: device, sample rate, buffer size chosen in preferences; graceful handling of device loss/change (voices fade, engine re-prepares off the audio thread, audition resumes).

## 2. Offline renderer

### 2.1 Contract
`render(source PCM, recipe, RenderSettings) → Result<RenderedAudio>` — a pure function: no global state, no clock, no unseeded randomness, no dependence on thread scheduling. `RenderedAudio` carries float64 frames, output rate, channel count, mapped loop points and root note, and the list of algorithm versions actually used.

Build rules for the renderer and DSP library: `-ffp-contract=off`, no `-ffast-math`, same FFT implementation for a given platform, denormals flushed explicitly and identically, no `std::` math functions whose results differ between standard libraries in hashed code paths without a documented tolerance.

### 2.2 Pipeline
Follows the fixed stage order of [09 — Recipe spec](09-processing-recipe-spec.md). Each stage implements `process()` and `mapFrame()` (marker mapping for loop points, slice markers and fades).

### 2.3 Export conversion
Sample-rate conversion (r8brain-free-src, linear phase, very high quality setting; or none when rates match) → channel format → word length: 16/24-bit integer with TPDF dither (seeded by the recipe hash, so deterministic) and optional noise shaping; 32-bit float without dither → encoder (WAV/AIFF own writer with `smpl`, `inst`, `acid` chunks; FLAC via libFLAC). Clipping protection: a true-peak check before quantisation reports any overs per file; it never silently limits unless the user enabled a limiter in the recipe.

### 2.4 Export job (spec §19 steps 1–11)
```mermaid
flowchart LR
  A[Resolve items] --> B{Original, unedited,<br/>same format?}
  B -- yes --> C[Copy file]
  B -- no --> D[Locate + validate source<br/>online, audio_hash]
  D --> E[Load pinned recipe] --> F[Render] --> G[Convert + dither + encode]
  C & G --> H[Write to temp in destination] --> I[fsync + atomic rename] --> J[Folder structure] --> K[ZIP if selected] --> L[Manifest + report]
```
Pre-flight (before anything is written): destination writable, free space ≥ estimated size × 1.1, name-template collisions resolved by the chosen rule (suffix/skip/overwrite-with-confirmation), all sources online. Per-item failures (missing source, render error) are recorded and the job continues; cancellation leaves no half-written files (temp files removed). The completion report lists every item with its state.

## 3. Drag-out
- Originals: file URL of the original (read-only promise not needed).
- Virtual samples: render to the pinned *Rendered* folder at drag start (most samples render in milliseconds), provide that file URL; very long renders use a file promise and render on drop. Names follow the virtual sample name. See B-04 for lifetime.

## 4. Real-time vs. offline differences (to be measured and documented in Phase 3)
| Stage | Real-time | Offline | Expected difference |
|---|---|---|---|
| Repitch | shorter sinc kernel, float32 | longer kernel, float64 | Small high-frequency/stop-band differences; quantified by null test |
| Stretch | Signalsmith RT block size | offline mode | Different transient smearing; listening + measurement |
| Saturation | 2× oversampling default | recipe value (e.g. 4×) | Aliasing level differs; reported |
| EQ linear-phase | minimum-phase substitute while editing | linear-phase | Phase/latency differences |

# What the D-31 mockups need from the engine (Stream C)

Checked 2 December 2026 against `phase-3/editor-mockups` at `ae687c3` (variants A Studio, B Modular
rack, C Break workstation; README and 1680 × 1050 PNGs), and against `phase-3/sample-editor`. Whichever
variant the owner picks, the engine has to support everything all three show. Status words:
**ready** (in the engine, tested), **partial**, **missing**, **not engine** (GUI, database or
another stream).

## Waveform, views and navigation

| Shown | Variants | Engine status |
|---|---|---|
| Overview strip, zoomed stereo view, 1 : 1 samples, sample-level view with dots | A, B, C | **ready**: `columnPeaks` from PCM; the overview uses `sv_waveform` (drawing only) |
| Stereo / Mid / L / R view selector | A, B | **partial**: L and R are a channel choice; Mid needs `tg.channels/1` (proposed, under review) |
| Spectrogram tab | A, B | **ready**: `tg.spectrum/2` spectrogram (columns × bands, bounded; low bands resolved with larger FFTs) |
| Pitch tab (pitch track) | B | **missing**: Phase 1 YIN gives one value per file; a frame-wise track for display is Phase 4 (pYIN) work |
| Bar/beat ruler, "Region bars 2–3" | A, B, C | **missing** (small): frames ↔ bars from a tempo and an offset (D-18 tempo system) |
| Playhead, Follow, position | A, B, C | **not engine** beyond `AuditionEngine::positionFrames()` (ready) |
| Snap to zero crossings toggle | A, B, C | **ready** |
| Onset-strength curve with the threshold line | C | **partial**: the detection function and threshold exist inside `tg.onset.flux/1` but are not returned; small change |

## Recipe stages

| Shown | Variants | Engine status |
|---|---|---|
| Source verified, unchanged | A, B, C | **ready** (PCM hash) |
| Region, markers, crop, reverse | A, B, C | **ready** |
| DC removal on/off | A, B, C | **proposed** `tg.dc-remove/1` (refused by default until reviewed) |
| Channels "stereo as recorded" | A, B, C | **ready** (`preserve`); other modes **proposed** |
| Pitch: semitones, cents, root and source, target, capture played note | A, B, C | **ready** (repitch); "Keep length" and "Keep formants" **missing** (S-5) |
| Time stretch: transparent, percussive, tonal, Classic Akai, repitch, off; BPM source → target, ratio, length, transients toggle | A, B, C | **missing** (S-5 harness and baseline exist; library choice pending; Classic Akai is the Phase 3b port; percussive and tonal need recipe 1.1, P-9). The ratio and length arithmetic of doc 09 §3 is small and can come first |
| Effects block: filter (high-pass 40 Hz, low-pass 900 Hz), saturation, vintage sampler "SP-1200 style", compressor, width, bypass, reorder | A, B, C | **missing** (model and validation ready in `sv_recipe`; renderer refuses active effects) |
| Loop forward / ping-pong, crossfade length and curve | A, B, C | **ready** |
| Fades with five curves, frames and ms | A, B, C | **ready** |
| Gain | A, B, C | **ready** |
| Normalise peak −0.3 dBFS; true peak −1 dBTP | A, B, C | **ready** (both) |
| Recipe and render-key hashes | A, B, C | **ready** |

## Slicing

| Shown | Variants | Engine status |
|---|---|---|
| Transients with sensitivity, slice count | A, B, C | **ready** (`tg.onset.flux/1`, evaluated) |
| Beat grid 1/16, Equal N | A, B, C | **missing** (small: grid from tempo and offset; equal division) |
| Min gap 40 ms | C | **ready** (`OnsetParams::minGapMs`) |
| Add at cursor, remove, undo detect | A, C | **ready** |
| Slice lengths in ms, play slice, pads with per-slice waveform | A, B, C | **ready** (slice recipes, `columnPeaks`, audition) |
| Per-slice pitch, gain, reverse (overrides in the slice's own recipe) | C (and the slicers in A, B) | **missing** (small): overrides stored with the slices and applied by `sliceRecipes()`; needs the storage of P-8 |
| Slices → N virtual samples, name pattern, collection, independent or linked, key-mapped kit | A, B, C | **partial**: `sliceRecipes()` ready; names, collections, links and key maps are Stream B / lead (database) and F (kit export) |

## Audition, keyboard, history, variations

| Shown | Variants | Engine status |
|---|---|---|
| A · Processed / B · Original | A, B, C | **ready** (render clip versus source clip in `AuditionEngine`) |
| Keyboard plays the sample (root, zone C2–C4), keys play slices | A, B, C | **missing**: the real-time voice resampler and keyboard mapping (Phase 3a, `sv_engine`); plan in ARCHITECTURE §8 |
| Capture played note | B | **ready** (`captureTargetNote`) |
| C3 = 60 / C4 = 60 names | A, B, C | **not engine** (display, D-12) |
| History with one step per action, values in the names, redo struck through | A, B, C | **ready** (labels); values in labels **missing** (small) |
| "Unsaved: 7 steps", saved versions v1/v2 | B | **partial**: `isModified()` ready; a step count since save is small; saved versions are `virtual_recipe_history` (lead) |
| Save as new variation, drag out (renders first) | A, B, C | **ready** in the engine (recipe, C4 render); records are database work |

## What this increment added for the mockups
True peak and true-peak normalisation (B's Level module), spectrogram and spectrum data (the
Spectrogram tab), proposed DC removal and channel modes (the DC and Channels rows, and the Mid view once
reviewed), and the S-5 harness (the Stretch module's eventual modes).

## Small items proposed next
Onset curve and threshold output; beat-grid and equal slicing; per-slice overrides; tempo ↔ bars
helper and doc 09 §3 stretch arithmetic; history labels with values; steps since save.

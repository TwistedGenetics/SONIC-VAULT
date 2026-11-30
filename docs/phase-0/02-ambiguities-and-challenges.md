# 02 — Ambiguities and technical challenges

Each item has an ID so it can be referenced in reviews. "Proposed resolution" is a recommendation; anything that changes scope is repeated in [16 — Decisions](16-decisions-for-approval.md).

## A. Ambiguities in the specification

| ID | Ambiguity | Why it matters | Proposed resolution |
|---|---|---|---|
| A-01 | **Copying a virtual sample between collections** (§17) — is the copy the same virtual sample appearing twice, or an independent duplicate? | If it is the same entity, editing it in one folder changes it in the other; §16 says editing one virtual sample must not change others. | Plain drag = *reference* (same virtual sample, like a playlist entry, shown with a link badge). Option-drag or "Duplicate" = *independent copy* (new virtual sample, recipe copied). Editing always asks "update everywhere / save as new variation" when the virtual sample is referenced in more than one place. |
| A-02 | **Selected pitch vs. transposition** (§14, §16). The recipe lists "selected pitch", "root note", "fine tuning", "pitch mode". | Two ways to express the same shift can contradict each other. | `transpose_semitones` + `fine_cents` are the only values the renderer uses. `root_note` and `target_note` are stored alongside and must agree (`target − root = transpose`); the schema check rejects inconsistent recipes. Drums with no root note use semitones only. |
| A-03 | **"Final rendered pitch"** for repitched loops. | Repitching a loop changes its tempo too. | The recipe states pitch mode explicitly (`repitch` changes duration; `shift` preserves duration). The inspector shows resulting duration and BPM for every recipe. |
| A-04 | **Hold-to-play vs. gate mode vs. one-shot** (§13, §14). | Three overlapping trigger behaviours. | One-shot: plays to the end regardless of key release. Gate: stops (with release envelope) on key release. Hold-to-play: browser audition plays only while the mouse/space is held — the browser-side equivalent of gate. |
| A-05 | **Genre per sample** (§5.1, §6). | A kick drum has no reliable genre. | Genre is a pack/folder/user attribute; per-sample AI genre only for loops, labelled "AI suggestion". |
| A-06 | **"Key or root note"** in the browser (§11). | One-shots have a root note, loops/chords a key. | One column, "Tonality": shows `F#2` (root note) for pitched one-shots, `F# min` (key) for tonal loops, `—` with a tooltip reason otherwise. |
| A-07 | **BPM-synchronised loop auditioning** (§13) needs a reference tempo. | There is no host. | An app-level tempo field (defaults to the selected collection's tempo, e.g. a song project at 174). Ableton Link is a possible later addition but its licence is GPL-2.0 or a separate proprietary licence from Ableton — needs a decision before inclusion. |
| A-08 | **Loudness-matched audition** (§13) for very short one-shots. | Integrated LUFS is meaningless for a 60 ms hit. | Use integrated loudness for material > 3 s, the maximum momentary loudness (400 ms window) for shorter material, and cap the gain change (default ±12 dB) so silent files are never boosted into the speakers. |
| A-09 | **"Song projects"** in the sidebar. | Not defined elsewhere. | A song project is a virtual folder with extra metadata (tempo, key, notes) used as the audition tempo source; no arrangement features (those are excluded by §3). |
| A-10 | **"Network storage, where supported"**. | SMB/AFP/NFS behave differently. | Support SMB volumes mounted in Finder; no FSEvents reliance (poll instead), lower default I/O concurrency, longer timeouts, and the library marked "network" so heavy analysis can be deferred. |
| A-11 | **Pitch-independent similarity** (§10). | Not a standard measure. | Compare embeddings of pitch-normalised audio (shifted to a common root before embedding) plus envelope/spectral-shape features that are invariant to transposition. Research spike in Phase 5. |
| A-12 | **Export "Original sample rate"** when a pack mixes rates. | Packs normally need one rate. | Per-pack export setting; "keep original" is allowed but the export preview warns about mixed rates. |
| A-13 | **"Apply the selected pitch" as a separate export step** (§19 step 5). | Order of operations affects quality (pitch before or after filters/saturation). | The recipe defines a fixed canonical stage order (see [09](09-processing-recipe-spec.md)) with only the effects block reorderable; export follows the recipe, not a separate order. |
| A-14 | **Undo scope** (§15 says "complete undo and redo"). | Editor-only or across the whole app (bulk metadata edits, collection moves)? | One command journal for the whole app, persisted per session; editor steps are grouped per editing session. File-system operations use the Trash as their undo. |
| A-15 | **Product name and licensing model**. | Affects which third-party licences are acceptable. | Assume a closed-source commercial product. This rules out GPL/AGPL and non-commercial ("NC") licensed code and models unless a commercial licence is bought. |

## B. Technical challenges

### B-01 Scale of first scan (I/O bound, not CPU bound)
Content hashing and full analysis require reading every byte. 1M samples at an average 1 MB is about 1 TB. At ~150 MB/s from an external spinning disk that is around 2 hours of pure reading; at ~2 GB/s from internal NVMe it is minutes. **Resolution:** three-stage scan (discover → probe → analyse) so browsing and name search work within seconds; per-volume I/O scheduling (one sequential reader per spinning disk, several for SSDs); analysis ordered by what the user is looking at; pause during music-making. Throughput is benchmarked per storage class, not promised.

### B-02 Storage footprint of derived data at 1M samples (planning estimates, to be measured)
| Item | Per sample | ×1M |
|---|---|---|
| Database row set (metadata, features, assertions) | ~2–4 KB | 2–4 GB |
| Overview waveform peaks (e.g. 1,024 min/max pairs × 2 ch × int8) | ~4 KB | ~4 GB |
| Audio embedding 512-d float16 | 1 KB | ~1 GB (+ ANN graph, roughly 0.5–1×) |
Detail waveform mip-levels and spectrograms are generated on demand and evicted (LRU, user-set budget). Embeddings may be quantised to int8 if recall tests allow.

### B-03 Instant audition across 1M files
Opening and decoding a file on selection must start sound in well under 50 ms. **Resolution:** decode-ahead of neighbours in the current sort order, an LRU of decoded PCM (budgeted, default 512 MB), and streaming from disk for long files. Measured as "selection-to-first-sample" latency in benchmarks.

### B-04 Drag-out of virtual samples into DAWs
Some DAWs (Ableton Live among them) reference a dropped file in place until the set is "collected". If the temporary render is deleted later, the user's project breaks. **Resolution:** renders made for drag-out go to a persistent, user-visible *Rendered* folder (content-addressed names), recorded in the database, never deleted automatically — only by an explicit "Clean up renders" command that lists what will go. Whether to use file promises (`NSFilePromiseProvider`, rendered lazily) or render-before-drag is decided per DAW from compatibility testing; most samples render in milliseconds, so render-before-drag is the default.

### B-05 Classifying specialist electronic sounds
General audio models (AudioSet-trained) know "bass guitar" and "drum", not "Reese vs. wobble vs. sub". **Resolution:** frozen general embeddings + small trained heads on a curated, labelled electronic-music set + DSP features + name evidence, fused. Accuracy is measured on a held-out, manually labelled reference set before any claim is made.

### B-06 Training-data licensing
Commercial sample-pack licences usually allow use in music but not redistribution or machine-learning training. A classifier *shipped* with the product must not be trained on third-party commercial pack audio unless that is licensed. **Resolution:** ship heads trained only on owned or permissively licensed audio (Twisted Genetics' own recordings and synth output, CC0/CC-BY datasets with attribution). The per-user personal head is trained locally on the user's own library and never leaves the machine.

### B-07 Model licences
Several strong music models are non-commercial: MERT (CC BY-NC 4.0), Essentia/MTG models (CC BY-NC-SA / proprietary on request), madmom models (CC BY-NC-SA). These are excluded unless licensed. See [07](07-ai-model-comparison.md).

### B-08 Real-time safety of reused code
Paula's Revenge shares one `SpinLock` between the audio thread and the UI and can allocate inside `processBlock` when the block size grows. That pattern must not be copied. Sonic Vault uses lock-free queues, immutable shared buffers and deferred reclamation (see [11](11-audio-engine-and-rendering.md)).

### B-09 Deterministic rendering across versions
Recipes must reproduce the same audio years later. Compiler flags (no fast-math), FFT library choice, thread scheduling and algorithm changes all threaten determinism. **Resolution:** every recipe pins `engine.render_version`; algorithms are versioned and old versions are kept callable (or the user is warned and shown the difference); render regression tests store output hashes; within one build and platform, renders must be bit-identical; across platforms, within a stated tolerance (null test below −120 dBFS RMS proposed, DSP-Lab acceptance draft).

### B-10 File identity when things move outside the app
Files are renamed/moved in Finder, drives are renamed or reformatted. **Resolution:** layered identity — security-scoped bookmark (follows moves on the same volume), volume UUID + relative path, file ID, size + mtime, content hash (xxHash3-128 of the bytes) and decoded-audio hash. Relink proposes matches with a confidence and never silently re-points a reference with low confidence.

### B-11 Mac App Store vs. direct distribution
The App Store requires the sandbox: every library location then needs a user-granted security-scoped bookmark (we plan these anyway), and drag-out/temporary files are more constrained. Direct distribution (Developer ID + notarisation, as Paula's Revenge's CI already does) is simpler. Design for the sandbox; ship direct unless decided otherwise.

### B-12 GUI performance with dense waveform lists
Hundreds of waveforms on a Retina display, scrolling at display refresh, is demanding for CPU-rasterised drawing. **Resolution:** precomputed peak data, cached per-row images keyed by (sample, width, zoom, theme), virtualised lists (only visible rows exist), and a Phase 0b rendering spike that measures frame times on a real M-series Mac before the framework decision is closed. A Metal-backed waveform view is the fallback if measurements require it.

### B-13 Near-duplicate detection of pitched/resampled versions
Exact and decoded-audio duplicates are straightforward (hashes). Pitched or resampled variants defeat hashes and many fingerprints. **Resolution:** candidate generation by embedding neighbours + duration ratio consistent with a pitch ratio, verified by cross-correlation after resampling the candidate by the implied ratio. Always presented as a suggestion with a score.

### B-14 Key and BPM for short or ambiguous material
Detectors return *something* for any input. **Resolution:** meaningfulness gates (minimum length, tonality/periodicity strength, stability) and an explicit `unknown` with a reason; BPM candidates stored with half/double alternatives; loops confirmed by checking that length is a whole number of beats at the candidate tempo.

### B-15 Interaction of macOS privacy permissions with scanning
Desktop, Documents, Downloads, removable and network volumes trigger TCC prompts; scanning can fail silently without them. **Resolution:** registration flow uses an open panel (which grants access), stores bookmarks, and the library health report lists any location the app cannot read and why.

### B-16 Font and rendering differences between mockups and implementation
HTML mockups render text and anti-aliasing differently from JUCE/CoreGraphics. **Resolution:** the formal design specification fixes fonts (licensed OFL fonts bundled with the app), sizes and metrics; screenshot regression compares the implementation against *its own approved baseline* (pixel tolerance) and against the mockup by layout measurements (positions/sizes of key regions), not pixel identity.

### B-17 Bluetooth MIDI on macOS
BLE MIDI devices must be paired (Audio MIDI Setup or an in-app pairing panel via CoreAudioKit) before they appear as Core MIDI endpoints. **Resolution:** detect and list them like any Core MIDI device; add a "Pair Bluetooth MIDI…" button that opens the system pairing panel.

### B-18 Licensing of JUCE itself
JUCE 8 is dual-licensed: AGPLv3 or the JUCE commercial licence (Starter free up to US$20k annual revenue/funding, Indie up to US$300k, Pro unlimited). A closed-source commercial product needs the appropriate JUCE tier. Paula's Revenge already uses JUCE 8.0.4 under the same terms.

# Stream C (sample editor): open owner questions, 15 December 2026

This file is for the lead's consolidated package (D-51). Each question has the same parts: the
question, the options, a recommended answer with the reasons, what is paused until it is answered,
and a preview image where one helps. Decisions already in the decision register (D-01 to D-51) are
not asked again. Two of them shape the questions below:
- D-16: DSP-Lab's provisional standards, with independent validation;
- D-20, F-10 (vintage sampler) and D-41 (hardware-inspired names, with no emulation claim).

The preview images are crops of the editor's component gallery. They show the gallery's example data, the
approved mockup's recipe, on synthesised audio; they are not real samples. The gallery commits are:
- `564bad51` (phase-3);
- integration `2d86122e`, rendered under gui-asan.

The images are in `docs/parallel/owner-questions/C/`. None of them is a screenshot baseline.

Nothing below stops other editor work. Each question pauses only the feature it names.

---

## Processing acceptance (D-16)

### C-1. The editor's acceptance criteria

- **Question:** should the proposed acceptance criteria in
  `docs/research/editor/D-16-ACCEPTANCE-CRITERIA-PROPOSAL.md` become the editor's targets? They are
  Table 1 (transparent processing), Table 2 (character and vintage processing) and rules 1 to 3.
- **Options:**
  - (a) approve as proposed;
  - (b) approve with changes to named rows;
  - (c) keep them as engineering proposals only.
- **Recommended: (a).**
  - Each target was written before its measurement, and every change made after a measurement is
    disclosed.
  - The targets are DSP-Lab's provisional ones, or stricter where we measured more. Gain, normalise and
    fades are byte-identical to an independent reference, where DSP-Lab asks for ±0.01 dB.
  - A row with no measurement stays ERROR, never PASS.
- **Paused until answered:** only the word "accepted". The processing is built and measured, but each
  row now reads "meets the proposed target", not "accepted".

### C-2. True-peak meter: is a 4x meter enough?

- **Question:** is the true-peak meter's under-read on noise (−0.256 dB at worst, `2b67833`) acceptable,
  or must the meter oversample more than 4x?
- **Options:**
  - (a) accept 4x;
  - (b) require 8x or 16x for true-peak normalisation only;
  - (c) require 8x or 16x everywhere.
- **Recommended: (a).**
  - The worst under-read is within EBU Tech 3341's tolerance (+0.2 / −0.4 dB). The worst over-read is
    +0.019 dB, and the meter never reads below the sample peak.
  - libebur128 under-reads the same case by −0.509 dB.
  - A higher rate would change the true-peak render keys of saved recipes.
- **Paused until answered:** nothing. True-peak normalisation works; its acceptance waits.

### C-3. The dither default for exports

- **Question:** what should exports do by default when they reduce the word length?
- **Options:**
  - (a) TPDF dither (`tg.tpdf/1`) whenever an export reduces the word length (for example 24 → 16-bit),
    and none for bit-perfect copies or when nothing is reduced;
  - (b) never dither by default; the user turns it on;
  - (c) always dither, including at 24-bit.
- **Recommended: (a).**
  - Reducing to 16 bits without dither adds distortion correlated with the signal.
  - TPDF is measured: mean 0, variance 1/4 LSB², |error| ≤ 1.5 LSB, deterministic per render key
    (`8a58c43`).
  - Bit-perfect copies stay untouched (`588d2d9`).
- **Paused until answered:** the default in Stream F's export profiles; the editor itself is not
  affected.

### C-4. Listening tests for time stretch (criterion T11)

- **Question:** who listens, to what material, and with which software, for the preregistered listening
  criterion T11 (MUSHRA median ≥ 70)?
- **Options:**
  - (a) the owner and at least two other experienced listeners, on the material in
    `S5-EVALUATION-PLAN.md`, with an offline MUSHRA tool;
  - (b) the owner alone;
  - (c) drop T11 and decide on the objective measures only.
- **Recommended: (a).**
  - D-11 asks for both measurement and listening.
  - One listener gives no spread to judge a median by.
  - The plan's material covers breaks, Reese basses, vocals and pads, the owner's genres.
  - The tool would be webMUSHRA or similar, licence checked before use.
- **Paused until answered:** the T11 verdict for any stretcher. T11 only matters once a candidate passes
  T1 to T10, and none has yet.

---

## Time stretch (S-5, D-11)

### C-5. Which stretchers may be evaluated (A-8)

- **Question:** may we evaluate a stretcher that needs a licence decision: SoundTouch (LGPL-2.1), or a
  commercial one (zplane élastique, Rubber Band)?
- **Options:**
  - (a) approve SoundTouch for evaluation only, in the test tree and never linked into the app, as the
    S-5 candidates already are (E-9);
  - (b) ask zplane for élastique's evaluation SDK (a three-week evaluation; terms on request);
  - (c) buy Rubber Band's commercial licence (the GPL edition is excluded by rule 6);
  - (d) none: keep to Signalsmith Stretch, Bungee (open source) and our own evaluation baseline.
- **Recommended: (a) and (b) now, and (c) only if élastique cannot be licensed.**
  - Neither licence-free candidate meets the transparent criteria on synthetic material, so the beta has
    no pitch-preserving stretch.
  - Evaluation-only use creates no distribution obligation.
  - élastique is the most widely used commercial engine and offers a free evaluation period.
  - Shipping any of them needs a separate decision and the lead's register entries.
- **Paused until answered:** stage 5b (time stretch) and 5a's "Keep length" and "Keep formants". Both
  stay refused by S-5's gates. D-11's choice of the default stretcher also waits.
- **Preview:** `C/effects-rack.png` shows the Time stretch module, unavailable with its reason.

### C-6. An "AKAIZER-like" mode

- **Question:** may we build an AKAIZER-like character mode by reimplementing its documented behaviour?
  AKAIZER is closed Windows freeware with no published licence.
- **Options:**
  - (a) yes, from published descriptions only, named "AKAIZER-style", with no emulation claim (D-41);
  - (b) no, Classic Akai only;
  - (c) only with the author's permission.
- **Recommended: (b) for the beta, then (c).** Classic Akai (`S5-CRITERIA` V1 to V6) covers the same
  sound family with our own documented algorithm. A reimplementation of a named closed tool carries
  legal risk that only the owner can accept.
- **Paused until answered:** the AKAIZER-like mode only (blocked since Review 02).

### C-7. Storing percussive and tonal presets (A-6, P-9)

- **Question:** should recipe 1.1 store the percussive and tonal stretch presets that the mockup shows
  ("Percussive")?
- **Options:**
  - (a) yes, as a minor schema version (lead-owned);
  - (b) no, transparent only.
- **Recommended: (a), when a stretcher passes S-5.** The approved mockup shows the presets, and a minor
  version keeps 1.0 recipes byte-identical.
- **Paused until answered:** the preset fields. They are not needed until a stretcher passes.

---

## Views and controls built where the mockup draws only part (D-34, D-42)

### C-8. The Spectrogram view (SG-1 to SG-8)

- **Question:** should the Spectrogram view be approved as built (GUI-DEVIATIONS §5b)? The approved
  mockup draws only the tab.
- **Options:**
  - (a) approve as built;
  - (b) change named items, for example:
    - a perceptual colour map such as magma instead of the token map (SG-2);
    - the frequency labels on the left (SG-3);
    - fades drawn over it (SG-6).
- **Recommended: (a).**
  - The colours come from the design tokens, and a silent part is exactly the background.
  - The labels are 15 px semibold ink on backplates, the design's largest ruler text, for the owner's
    preference for big, high-contrast text.
  - A/B and the lane control work as on the waveform.
  - The colour map is tested: luminance rises with the level, and silence draws the floor colour.
- **Paused until answered:** a screenshot baseline for the view. The view itself works.
- **Preview:** `C/spectrogram.png` (L and R lanes, the loop, slices and playhead, at 15 px labels).

### C-9. The parameter bodies (PB-1 to PB-10)

- **Question:** should the bodies that set the fades, gain, equaliser bands and stereo width be approved
  as built (GUI-DEVIATIONS §5c)? The approved mockup shows these values but not how to change them.
- **Options:**
  - (a) approve as built;
  - (b) change named items, for example:
    - the drag steps (PB-4);
    - draft 1's curve icons (PB-5);
    - where refusals appear (PB-9: over the waveform);
  - (c) a different interaction, such as dragging fade handles on the waveform.
- **Recommended: (a), and fade handles later as an addition.**
  - The bodies use only the rack's own shapes: Pitch's value boxes at 21 px bold and the stage colour
    bars.
  - Nothing is drawn until a body is opened, so the approved screens are unchanged.
  - Every value is typed exactly or dragged, and each change is one undo step.
  - The ranges are the recipe schema's.
- **Paused until answered:** baselines with a body open.
- **Previews:**
  - `C/params-fades.png`: the Fades body (fade-in and fade-out lengths; five curves per fade; Tension
    unavailable for equal power);
  - `C/params-refused.png`: a refused fade, with the renderer's reason over the waveform.

### C-10. Slices made into virtual samples (V-1 to V-6; A-5)

- **Question:** should the slice behaviour be approved as built (GUI-DEVIATIONS "Slices in the integrated
  app"), and what are slices named and where do they go?
  - The behaviour: only slices not yet made are counted; "Make slices?" asks first; new versions are
    offered when markers move; markers outside the region are kept or removed only after asking.
- **Options for naming:**
  - (a) "<name> S01" (Stream B's provisional default, in use);
  - (b) "<name>_s01";
  - (c) "<name> slice 1".
- **Options for the collection:**
  - (d) none; they appear under the sample's virtual samples;
  - (e) the sliced sample's collections;
  - (f) a new collection named after the sample.
- **Recommended: approve V-1 to V-6, (a) and (d).**
  - No slice information is ever dropped without asking (rule 4, D-51).
  - "S01" sorts correctly and reads clearly in a sampler's file list.
  - Putting slices into collections automatically would change the owner's organisation without asking.
- **Paused until answered:** nothing. The provisional answers are in use and can be changed later.
- **Preview:** `C/slices.png` (16 slices, the slicer and "Slices → 16 virtual samples…"; the gallery has
  no store, so the button is dimmed there; in the app it is live).

### C-11. The keyboard: velocity curve (K-2) and root and zone (K-3)

- **Question 1 (K-2):** should velocity set the note's gain with the square law (v/127)², or linearly
  (v/127)?
- **Question 2 (K-3):** should the editor get a control to set the sample's root note, and should the
  playable zone be adjustable? Today the zone is fixed at an octave either side of the root.
- **Options for K-2:**
  - (a) square law: 100 plays at −4.2 dB, 64 at −11.9 dB;
  - (b) linear: 64 at −6.0 dB.
- **Options for K-3:**
  - (c) a Root field in the Pitch module: type a note, or "Capture pitch" from the key played (the
    session commands exist);
  - (d) (c) plus a zone control;
  - (e) neither.
- **Recommended: (a) and (c).**
  - The square law gives the wider, more natural dynamic range that most samplers use.
  - A root control lets a sample with no detected or file-name root play in tune.
  - The fixed zone is enough until the export of keygroups (Stream F) needs zones.
- **Paused until answered:** the Root control and any zone control. The keyboard plays today.
- **Preview:** `C/keyboard.png` (the root information line and the zone bar).

### C-12. Differences inside the app (I-1 to I-6)

- **Question:** should the in-app differences in GUI-DEVIATIONS §9 be approved?
  - I-1: the system title bar.
  - I-2, updated 15 December: Render to store and Export… are unavailable until the editor is wired to
    Stream F. The tile drags the virtual sample into a sidebar folder or collection. Dragging a rendered
    WAV out waits for the render store.
  - I-3: "Into collection" is not connected.
  - I-4: a saved version can be loaded but not compared.
  - I-5: the MIDI line covers every channel.
  - I-6: the version text in the title.
- **Options for I-4:**
  - (a) keep "load" for the beta;
  - (b) build a compare view (A/B between two versions) for the beta.
- **Recommended: approve all six, and (a) for I-4.** Each item is the honest state of the integrated
  app. A compare view is new interface work with no approved design.
- **Paused until answered:** a compare view.

---

## Effects and stages that need a decision before they are built

### C-13. A compressor (GUI-DEVIATIONS S-4)

- **Question:** should a compressor be built for the beta? The recipe schema already has its parameters:
  threshold, ratio, attack, release, knee, makeup, detector, stereo link, lookahead.
- **Options:**
  - (a) build `tg.comp/1` (feed-forward, peak or RMS detector, soft knee) to those parameters, measured
    against its own written static curve and time constants, as a transparent dynamics process;
  - (b) leave it unavailable for the beta.
- **Recommended: (b) for the first beta, then (a).** The approved mockup shows it bypassed. The algorithm
  needs a reviewer's design decision first (detector, knee and release law) so it cannot change after
  users have saved recipes with it.
- **Paused until answered:** the Compressor row, which stays "Unavailable".
- **Preview:** `C/effects-rack.png`.

### C-14. DC removal (stage 3; GUI-DEVIATIONS S-5)

- **Question:** should the region-mean DC removal (`tg.dc-remove/1`) be enabled?
- **Options:**
  - (a) enable `tg.dc-remove/1`, which removes the region's mean;
  - (b) wait for a high-pass version (`tg.dc-highpass/1`, specified, not built);
  - (c) both: the mean now, the high-pass later as a second method.
- **Recommended: (c).** The region mean is measured (output mean < 1e−15; a sine without offset comes
  back within 1e−15, `5dc389b`) and is exact for a one-shot sample. A high-pass is better for long
  material with drifting offset.
- **Paused until answered:** the DC removal row (refused unless proposed methods are enabled).

### C-15. Filter types and the other character effects

- **Question:** should the editor get the recipe's "filter" effect (`tg.svf/1`: high-pass, low-pass,
  band-pass and notch with resonance, slopes 6 to 48 dB/oct), and saturation, soft clip and the
  transient shaper?
- **Options:**
  - (a) yes, each specified and measured first;
  - (b) for the beta, only the measured equaliser bands. The mockup's "Filter, High-pass 40 Hz · 12 dB/oct"
    is an equaliser band, built and measured.
- **Recommended: (b) for the first beta, then the SVF filter first.** The equaliser covers the mockup's
  filter exactly. Resonance and steep slopes are the next most useful for the owner's genres (Reese
  basses). Saturation and the transient shaper need character targets (Table 2) before building.
- **Paused until answered:** those four effects ("not implemented" in the Add menu).

### C-16. What the vintage sampler styles are based on (S-3, F-10; not paused)

- **Question:** may each style's characteristics come from the machines' published nominal
  specifications, with no hardware measurement and no emulation claim (D-41)?
- **The specifications:**

  | Style | Word length | Sample rate |
  |---|---|---|
  | "SP-1200 style" | 12-bit | 26.04 kHz |
  | "MPC60 style" | 12-bit | 40 kHz |
  | "S950 style" | 12-bit | its variable rates |
  | "S1000 style" | 16-bit | 44.1 kHz |
  | "Amiga style" | 8-bit | its period-based rates |

- **Options:**
  - (a) yes, with each source cited;
  - (b) only after hardware recordings.
- **Recommended: (a).**
  - F-10 is approved, and D-41 keeps the names without claims.
  - Each characteristic is measured on our own output against its written target: word length,
    effective rate, aliasing and anti-alias behaviour, drive curve and filter.
  - Nothing is presented as hardware-accurate.
- **Paused until answered:** the S950 and Amiga styles only. They need a rate: the recipe has no rate
  parameter, and those machines' rates vary. Options:
  - a fixed typical rate per style;
  - a rate parameter in recipe 1.1 (the lead owns the schema).

  **Recommended:** the recipe parameter, so the choice is the user's.
- **Status, 15 December:** built on the recommended answer (a) as `tg.vintage/1`. The SP-1200, MPC60 and
  S1000 styles render and are measured (DSP-SPECIFICATIONS §12). Two measurement changes made after the
  first run wait for the independent reviewer:
  - (Ve)'s test frequency;
  - an output limit added so the full-scale target holds.
- **Preview:** `C/vintage.png`. The Effects module shows the mockup's own vintage sampler, unavailable
  because it names another method, and below it one added from the menu. Its body is open, set to the
  MPC60 style at drive 0.30 and mix 70 %.

### C-17. Earlier appearance items still open

- **A-1:** the word "Unavailable" with a hollow dot for a stage that cannot run. The alternatives are
  another word or a lock icon. **Recommended:** keep "Unavailable", because it says what the user meets.
- **A-2:** a recipe asking for a refused stage shows it in the warning colours. The alternative is to
  open it with that stage switched off. **Recommended:** keep the warning colours, so the user's request
  is never silently dropped.
- **A-3:** vector icons for ↶ ↷ ⌘ ⇧ ✕ → ✓ ▶ instead of the fallback-font glyphs.
  **Recommended:** yes, because they then look the same on every platform.
- **A-4:** the order in which text is dropped in narrow windows, and the minimum size of 1360 × 860.
  **Recommended:** approve as built.
- **A-7:** how the editor is opened. Today there are two ways:
  - Edit › Open in Sample Editor (⌘E) on the browser's selection;
  - since 15 December (Stream A), a double-click on a virtual sample in a folder or collection.

  A double-click on a catalogue sample keeps Phase 1's behaviour (its click auditions it), and the row's
  context menu has no editor item. **Recommended:** add "Open in Sample Editor" to the row's context
  menu, and keep double-click on catalogue samples as it is, so that auditioning while browsing never
  opens windows. Stream A owns the browser.
- **Paused until answered:** A-3's icons and A-7's context-menu item only.

### C-18. The vintage sampler styles in the beta, while the reviewer has not accepted them (22 December)

- **Question:** the SP-1200, MPC60 and S1000 styles render by default, and two changes made after their
  first measurement wait for the independent reviewer. How should the beta show that?
- **Options:**
  - (a) keep them on, with the tooltip added on 22 December ("Measured by its developers; not yet
    independently reviewed") and a line in the beta's known limitations;
  - (b) add a visible "not yet reviewed" badge on the effect's row (a design change, so it needs your
    approval and a new screenshot baseline);
  - (c) switch the three styles off for the beta until the reviewer accepts them.
- **Recommended:** (a) now, and (b) if you want it visible without hovering. (c) loses a working feature
  that damages nothing: the processing is non-destructive and the originals are untouched.
- **Paused until answered:** only the badge. The tooltip is built.
- **Preview:** none (a tooltip; no layout change).

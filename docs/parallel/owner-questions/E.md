# Stream E (similarity): owner questions for SONIC-VAULT 0.2.0 Integrated Beta Test 1 (D-51)

Branch `integration-work/E-app`, 15 December 2026. Each question gives the options, Stream E's recommended answer
with its reasons, and what is paused until it is answered. Nothing below was built on an assumption that the
answer is yes, unless the question says so and says how to undo it. Preview images are renders of the integrated
app's own Similar tab, made by its self-test (`SonicVault --similarity-selftest OUTDIR --db FILE --peaks FILE`) on the
generated showcase library plus a generated test library (generated sounds only, never recordings).

## Already decided (not asked again)

| Earlier open point (ARCHITECTURE.md section 13) | Decided by | What the app does |
|---|---|---|
| F-32's label "similar" for near duplicates collides with musically similar samples; the wording of the kinds | **D-43** (six classifications, approved wording) | Duplicates are labelled "Identical file", "Same audio" and "Near duplicate"; "Similar sound" is never used for a duplicate. Request to the lead: F-32's own text in the feature register still says "similar" and could cite D-43 |
| Are pitch variants near duplicates? (decision 7) | **D-44** (no, by default) and **D-45** ("Same sound, other note" shown) | Since 15 December (branch `integration-work/E-app2`): the Similar tab lists "Repitched copy" and "Same sound, other note" for the selected sample, with D-45's own filter and the note only where you set the root notes; never grouped; a pair the shift explains is never also a "Near duplicate" (deviation SIM-2 below) |
| Your pair decisions after a decoder change (the carry-over proposal) | **D-46** ("Keep my earlier decisions", confirmed, with preview, undo and audit trail) | Decisions are stored keyed by decoded audio and never edited or deleted. The action itself waits for the scanner to record audio-hash successions (a request to Stream A and the lead, not a question) and for its screen (E-Q6) |
| Budgets provisional, both sets reported | **D-47** | Both sets are still reported side by side; which one applies is E-Q4 |

## E-Q1. May the beta show near duplicates and Find Similar Sounds made with prototype DSP methods, labelled experimental?

- **Question.** Beta Test 1 can show near duplicates and closest matches computed with `fingerprint/0.1-proto`,
  `fp-summary/0.1-proto` and `pitch-invariant-summary/0.1-proto`: DSP measurements, not an AI model, measured only on
  generated audio. May it?
- **Options.**
  1. Show them, labelled experimental (as built).
  2. Show only the exact kinds ("Identical file", "Same audio"); hide near duplicates and closest matches until they
     are validated on real material.
  3. Hide the Similar tab's content entirely.
- **Recommended: option 1**, with the measured precision above in mind: the beta's purpose is to see how these
  suggestions behave on your material, and every wrong one costs one "Not a duplicate", which is kept for good. If
  wrong suggestions would get in the way of testing, option 2 is the safe alternative. D-51 asks for complete duplicate and similar-sound functionality. Nothing is automatic:
  every result is a suggestion, no file is deleted, moved or merged, and your decisions win over every later analysis.
  The tab and the "This build" text say what the methods are and that their accuracy on real libraries is not
  measured. Real-world accuracy can only be measured with your own judged material (E-Q5), which the beta is the
  natural way to collect.
- **Measured on generated sounds (RESULTS.md section 6.4).** On 1,000 generated detuned-saw one-shots with gain and
  48 kHz variants, every variant was found (recall 1.000), but only 492 of 2,063 suggested pairs were real variants
  (precision 0.238; 0.331 at high confidence): neighbouring pitches of one timbre match. Real libraries are not
  measured. A fix (a duration-consistency gate, `near-duplicate/0.2`) is proposed, to be evaluated before it changes
  the app.
- **It gets worse with more similar sounds (22 December, RESULTS.md section 8.1).** On 10,000 such generated one-shots
  precision was 0.071 (67,356 suggested pairs, 4,766 real variants). Generated material; your library is not measured.
- **The switch (22 December, D-52).** The Similar tab now has "Near-duplicate suggestions: on / off (experimental)"
  with a plain-words explanation. It starts **on** (today's behaviour) until you answer; turning it off by default is
  a one-line change. Off hides only near-duplicate suggestions: Identical file, Same audio, Closest matches and the
  other-notes section stay. **Recommended: off by default for the beta**, given the measured precision on generated
  tonal sounds; your own choice in the tab is remembered either way. Previews:
  [E/similar-tab.png](E/similar-tab.png) (on), [E/similar-tab-near-off.png](E/similar-tab-near-off.png) (off).
- **A known error you will see (limitation L1).** Tonal synth sounds on the same note can be suggested as near
  duplicates. The beta's own generated showcase shows it: "Reese_Wide_Detuned_G1_172" and "Dread_Bass_Donk_G1_172"
  (two different generated basses, both on G1) are verified at a fingerprint score of 0.999, and the two generated F#1
  Reese basses at 0.999 too. They are suggestions only; "Not a duplicate" removes such a pair for good.
- **Paused until answered.** Nothing; with option 2 or 3 the tab hides the sections (a small change).
- **Previews.** [E/similar-tab.png](E/similar-tab.png); the L1 example [E/similar-tab-same-note.png](E/similar-tab-same-note.png).

## E-Q2. Is the inspector's Similar tab acceptable for the beta in place of the full "Similar sounds" window? (deviation SIM-1)

- **Question.** The approved screen `design/mockups/screens/similar.html` is a full window: reference with waveform,
  "Compare by" chips, a similarity map, a threshold slider, filter chips, the ranked list and an A/B compare area.
  The beta has the same content at inspector size instead. May the beta ship it?
- **What is built (smallest design consistent with the app).**
  - Reference: the selected sample's name and place.
  - "Compare by" chips in the mockup's order. Spectral and Pitch-independent can be chosen; Overall, Timbre,
    Transient, Envelope, Tonal and Rhythmic are shown dimmed, with their reason in a tooltip (Overall needs an
    embedding model, D-13).
  - **Duplicates** (not in the mockup; added): "Identical file", "Same audio" and "Near duplicate" rows with the
    fingerprint score, a high or medium confidence (the near-duplicate thresholds of D-43), the likely relation
    (gain, trim, resample, encoding or processed), and the buttons **Not a duplicate**, **Is a duplicate** and, once you
    have decided, **Undo**.
  - Closest matches: the ranked list of the mockup (name, details, score), without the small waveforms; a match that
    is also a near duplicate carries that label. Click a match to hear it.
  - A status line: how many sounds are indexed, whether indexing runs, and how long the search took.
- **Not built:** the map (it needs a projection; SIMILARITY-MAP.md), the threshold slider (no calibrated threshold
  exists for these DSP vectors), the filter chips, the A/B compare area and the mini waveforms.
- **Options.** 1. Accept the tab for the beta; the full window follows the approved mockup later. 2. Build the full
  window before the beta. 3. Change the tab (say what).
- **Recommended: option 1.** It uses the approved main window's existing Similar tab, needs no new window, and
  shows only what is real. The full window's map and threshold need measurements that do not exist yet.
- **Also asked here:** the wording of the two decision buttons, "Not a duplicate" and "Is a duplicate" (stored as
  `not_duplicate` and `confirmed_duplicate`).
- **Paused until answered.** The full window, the map and the threshold slider.
- **Previews.** [E/similar-tab.png](E/similar-tab.png) (spectral), [E/similar-tab-pitch-independent.png](E/similar-tab-pitch-independent.png),
  [E/similar-tab-decision.png](E/similar-tab-decision.png) (after "Not a duplicate").

## E-Q3. Where should near duplicates be listed library-wide?

- **Question.** Near duplicates are grouped and stored (`duplicate_groups`, kind `near`), but the beta shows them only
  per sample in the Similar tab; the rail's Duplicates list and Library Health's Duplicates section still show
  Phase 1's identical files only. Should they include near duplicates?
- **Options.** 1. Library Health › Duplicates lists near-duplicate groups too, each labelled, with the decision
  buttons. 2. The rail's Duplicates list includes them. 3. Both. 4. Per sample only (as built).
- **Recommended: option 1** for the beta: Library Health is where duplicates are reviewed, and Phase 1's rail list
  keeps its approved meaning ("Identical file").
- **Paused until answered.** The library-wide list (the groups are already stored and tested).

## E-Q4. Which budget set applies to similarity search (D-47)?

- **Question.** D-47 keeps two sets side by side: Stream E's draft budgets (ARCHITECTURE.md section 6.1: Find Similar
  p95 ≤ 50 ms at 1M through an approximate index, ≤ 150 ms end to end, ≤ 256 MiB of similarity structures) and the
  reviewer's targets (warm p95 < 100 ms, cold p95 < 500 ms, < 1 GB of additional engine memory at 1M, sizes 10k to
  5M, resource limits). Which applies?
- **What the beta does.** Exact search (every result scored against every item; no approximate index, so no recall
  loss) over the two DSP vectors. Measured in the cloud workspace (RESULTS.md section 6, generated data, one run):
  exact search p95 about 2 ms at 100k items for either vector (22 and 45.5 MiB); the Similar tab's whole query with
  its rows p95 0.9 ms on a 1,000-sound library; indexing 33 ms per sound. On 22 December (RESULTS.md section 8, cloud
  workspace, generated data, not a Mac): at 1M sounds the Similar tab's query p95 is 21 ms warm and 28 ms cold, start-up
  7 s, and the added memory 1.1 to 1.5 GB, which misses both sets' memory figures (under 1 GB; 256 MiB). Nothing at 5M.
- **Options.** 1. The draft budgets. 2. The reviewer's targets. 3. The reviewer's targets as the acceptance set,
  the draft's stricter latency and memory figures kept as engineering goals for 1M.
- **Recommended: option 3.** The reviewer's targets are end to end and cover cold search, 5M and resource limits,
  which the draft does not; the draft's figures were written for 512-value embeddings through an approximate index,
  which the beta does not use.
- **Paused until answered.** The choice of an approximate index (it also waits for real embeddings, D-13, and the
  reference Mac).

## E-Q5. Will you judge a set of pairs from your own library, and when?

- **Question.** No accuracy figure on real material exists (missing data is ERROR, never PASS). The Phase 5 exit
  (doc 12) needs recall measured on owner-judged sets. Will you judge pairs from your own library?
- **Options.** 1. During Beta Test 1: the app exports about 200 proposed pairs (near duplicates and closest
  matches, with no file names leaving your Mac unless you choose) for you to mark same / not the same, frozen
  before any method revision (rule 13). 2. Later, after Beta Test 1. 3. Not at all: similarity stays experimental.
- **Recommended: option 1.** It is the only route to a real-world figure, and rule 13 needs the set committed before
  the methods are revised.
- **Paused until answered.** Any real-world accuracy statement, thresholds chosen on real material, and moving the
  methods from `0.1-proto` to `1.0`.

## E-Q6. The "Keep my earlier decisions" screen (D-46)

- **Question.** D-46 approved the action; no screen for it is approved. Proposed smallest design: after an update
  whose decoders give unchanged files new audio, Library Health › Duplicates shows "Keep my earlier decisions…",
  which opens a list (each decision: kept, or to review with its reason), then Apply or Cancel; after Apply, Undo.
- **Options.** 1. Build that. 2. Wait for a mockup.
- **Recommended: option 1.** Since 15 December the scanner records audio-hash successions (Stream A, migration 0014),
  and the preview over them is built and tested on real scanner output (a hash-method change keeps both decisions; a
  decoder whose frames changed sends them to review). It is read-only: apply, undo and the screen wait for this answer.
- **Paused until answered.** The screen. (Also blocked by the scanner hook, independently of this question.)

## E-Q7. May the similarity cache keep fingerprints of every sound?

- **Question.** Verifying near duplicates needs each sound's fingerprint (its first 10 s). The app keeps them in a
  rebuildable cache file beside the peaks cache (`similarity-cache.sqlite`); deleting it costs only recomputation.
  Measured: 8.4 KiB per sound on generated one-shots of 0.3 to 2 s (RESULTS.md section 6.3); a sound's fingerprint
  grows with its length up to 10 s (about 6 to 10 KiB per second of audio by the format). Approve, or set a limit?
- **Options.** 1. Approve (no limit; Library Health could show its size later). 2. A size limit, above which near
  duplicates are verified by decoding again (slower).
- **Recommended: option 1.** It is derived data in the cache folder, and decoding again would cost far more time.
- **Paused until answered.** Nothing (built as option 1).

## E-Q8. Should "Keep my earlier decisions" wait for you even when only the hash method changed?

- **Question.** When only the way the decoded audio is hashed changes and every frame is proven identical
  (`frames_identical` on every side), should your earlier decisions still wait for your confirmation (as D-46's
  rule `keep-decisions/0.1-proto` does now), or be kept on their own?
- **Options.** 1. Always wait for your confirmation (as built). 2. Keep them on their own in that one case, with the
  audit trail and Undo.
- **Recommended: option 1.** It is the more conservative reading of D-46 ("a confirmed action"), and the preview
  costs one click.
- **Paused until answered.** Nothing (built as option 1; DECODER-CHANGE-CARRY-OVER.md section 7).

## E-Q9. May the reference-Mac similarity benchmark run on your Mac?

- **Question.** No similarity figure exists from Apple Silicon (RESULTS.md section 5). Part A uses generated vectors
  only and reads no library file; part B reads a copy of your library database's vectors through the read-only
  exporter, and nothing leaves the Mac (REFERENCE-MAC-BENCHMARK-PLAN.md). Music Production Protection (rule 12)
  means nothing runs on your computers without your permission.
- **Options.** 1. Part A now, part B after D-13's model exists. 2. Part A only. 3. Neither (hosted macOS CI runners
  only, which are not the reference Mac).
- **Recommended: option 1**, at a time you choose, outside music production.
- **Paused until answered.** Every reference-Mac figure, and so the choice of an approximate index for large libraries.

## Deviations recorded

| Id | What | Where | Preview |
|---|---|---|---|
| SIM-1 | The "Similar sounds" window is the inspector's Similar tab; map, threshold, filters, A/B and mini waveforms not built; a Duplicates section added | E-Q2 | E/similar-tab*.png |
| SIM-2 | D-44 and D-45 in the tab (no approved design): a section "Other notes and repitched copies" between Duplicates and Closest matches; rows with D-43's labels, the shift in semitones, the score and its confidence, and the notes only where you set root notes; D-45's own filter as one switch ("Showing / Hiding "Same sound, other note""); a match that is a pitch relationship carries that label among the closest matches. Checked on request for the selected sample (its 10 nearest by pitch-independent features, each decoded), so it appears a moment after the rest | covered by E-Q2 (accept with the tab, or change) | [E/similar-tab-pitch.png](E/similar-tab-pitch.png), [E/similar-tab-pitch-filtered.png](E/similar-tab-pitch-filtered.png) |
| SIM-3 | SV-BETA-010 (D-57), no design covers it: the Similar tab says first whether the sample has exact copies and lists them with their place; "Compare by" moved down beside the closest matches it acts on; near duplicates, repitched copies and other notes under one "Experimental suggestions" switch, off (item 3 = b); a new window, Library > Review Duplicates, in the style of Library Health | the lead shows the owner the preview | [E/duplicate-review.png](E/duplicate-review.png), [E/similar-tab-default.png](E/similar-tab-default.png) |

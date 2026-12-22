# Owner questions from Stream A (core, app, audio engine)

For the consolidated D-51 package. Each item gives the question, the options, Stream A's recommendation and
why, and what is paused until it is answered. Decisions already in the register (D-01 to D-51) are not asked
again. The images are next to this file in `A/`; images marked **now** are renderings of this build's real
code (self-test output, synthetic showcase library), images marked **sketch** are schematic drawings of a
proposal, not the app, and the A-Q3 images are the app's real rendering of a proposed text behind a switch that is
off by default.

## A-Q1. Where should edited samples and slices (virtual samples) appear outside folders and collections?

Today they can be made in the sample editor ("Save", "Save as variation", "Slices → N virtual samples") and are
used from the folders and collections they are put in (integration-work/A-virtual): listed with a **Virtual**
mark, auditioned (rendered first), opened in the editor. Nowhere else lists them, so a slice not put in a
collection cannot be found again. Images: `A/virtual-rows-list-now.png`, `A/virtual-rows-grid-now.png` (now);
`A/aq1-option-a-sketch.png`, `A/aq1-option-b-sketch.png`, `A/aq1-option-c-sketch.png` (sketches of the options).

**Options.**
- **a. Under their original.** In the browser, a sample with edits gets a disclosure arrow or a count ("3
  edits"); opening it lists its virtual samples beneath it, indented.
- **b. A sidebar entry.** "Edited samples" (below All Samples) lists every virtual sample, newest first,
  with the same search box and filters, plus the source's name in a column.
- **c. Mixed into the library list and search.** Virtual samples are rows like any sample in All Samples, a
  library's list and search results, with the Virtual mark.

**Recommended: b now, with the count of a on the original's row as a later step.**
- It makes every virtual sample findable with one click, and search works on them, without changing what the
  library lists and searches return. The Phase 1 search results, counts, benchmark (100,000 samples, 95th
  percentile under 100 ms) and the approved screenshots all stay as accepted.
- c changes every search and count, mixes renders-on-demand into lists that today play files directly, and puts
  a virtual sample beside its original with the same name (A-Q7): easy to confuse.
- a needs rows inside rows in a flat list (keyboard navigation, sorting and selection all change); its value,
  seeing a sample's edits where the sample is, can be added to b later as a count on the original's row.

**Paused until answered:** any listing of virtual samples outside folders and collections (the D-51 scope
"virtual sample discoverability"). Nothing of a, b or c is built.

## A-Q2. Are the marks for virtual samples acceptable (AV-1 to AV-7)?

No approved design draws virtual samples in the browser. What is built (full table in
`docs/streams/A-core-stability.md`, "GUI deviations for the owner"):
- **AV-1** a text-only "Virtual" tag in the list (sky outline, as Stream B's "Linked" tag; in the rating's place
  when the row is narrow); "Virtual" in sky in the grid and cards; nothing in the compact and waveform views.
- **AV-2** offline source: the amber "<library> offline" tag in the list, "Source offline" in the grid and
  cards (doc 10's offline badge).
- **AV-3** a virtual sample never shows "Review" (it is not in the Review queue).
- **AV-4** "Make slices?" offers "Put them in" a folder or collection (default: none).
- **AV-5** the editor's tile drags into the sidebar only, not out to a DAW or the Finder (that needs the render
  store, Stream F).
- **AV-6** a double-click opens the editor on a virtual row only (see A-Q5).
- **AV-7** selecting a virtual row shows nothing in the inspector.

**Options:** approve as built; or ask for changes (say which).
**Recommended: approve AV-1 to AV-5 and AV-7 as built; decide AV-6 with A-Q5.** They are minimal and reuse
existing styles; AV-7 is better solved with A-Q1's listing (an inspector tab for a virtual sample).
**Paused:** nothing; changes would be small.

## A-Q3. May two texts in the approved screenshots change? They still say "arrive in Phase 3".

They are drawn in the approved main-window screenshots, so they stay until you approve:
1. Audition bar, over the keyboard: "Keyboard and MIDI playback arrive in Phase 3" (6 of the 7 baselines, all but
   `main-grid-search.png`). The keyboard there still does not play; the sample editor's keyboard does.
2. Module rack, under the large waveform (the default, D-25; all 7 baselines): "Original (never modified).
   Processing modules take this space in Phase 3." With View › Large Waveform in Module Rack turned off, the rack
   shows instead "Processing modules (Region, Time, Filter, Pitch, sampler character) arrive with the sample editor
   in Phase 3. Edits will be saved as recipes; your original files are never changed." (in no screenshot).

**Proposed wording.**
1. "Play the keyboard in the sample editor (⌘E)".
2. "Original (never modified). Edit it in the sample editor (⌘E)." and, with the large waveform off: "Processing
   modules (Region, Time, Filter, Pitch, sampler character) are in the sample editor: Edit › Open in Sample Editor
   (⌘E). Edits are saved as recipes; your original files are never changed."

**Candidate images** (15 December, this branch at `38a54b92`, Linux, the app's own screenshot mode as CI runs it):
- `A/aq3-now-and-proposed.png`: the two texts in `main-list.png`, now and proposed.
- `A/aq3-proposed-main-list.png`: the whole proposed screen.
- Command: `SonicVault --screenshot OUT --db … --peaks … --select Amen_Break --query "jungle bass & breaks around 170"
  --layouts --candidate-texts`. Without `--candidate-texts` the app draws the approved texts, and all 7 renders are
  pixel for pixel the Linux baselines.
- With `--candidate-texts`, only those two texts change (no other pixel). CI's comparison
  (`tools/gui/compare_screenshots.py`: mean difference at most 1.5, at most 0.5 % of pixels off by more than 48)
  still reports PASS for them: mean 0.18, 0.15 % of pixels (`main-grid-search.png`: 0.10, 0.07 %). So CI alone
  would not catch a change of these texts. That is why they stay behind the switch until you approve; the
  tolerance itself is unchanged.

**Recommended: approve the proposed wording and the new screenshots.** The current texts are now false.
**Paused:** only the two texts and their screenshot baselines. (Two texts outside the baselines, the Collections
tab's message and the inspector's Recipe tab, are corrected without asking.)

## A-Q4. Will you run the Finder-alias check (SV-R44) on your Mac with this build?

SV-R44 (files found through a Finder alias) was corrected with migration 0008 (D-30). CI passes the four
mounted-alias tests on the hosted Mac with real Finder aliases, but your runtime check (Phase 1 guide §20, about
15 minutes, your external drive) is still outstanding, plus one case CI cannot do: move or rename an alias's
target in Finder while its drive stays mounted, then audition it without rescanning.
**Recommended: yes, as part of the beta test** (your own Mac and drive, not studio hardware, so D-51's hardware
deferral does not cover it). **Paused:** closing SV-R44's acceptance; nothing in the app.

## A-Q5. How should the sample editor open? (Stream C's A-7)

Today: Edit › Open in Sample Editor (⌘E) on the browser's selection; a double-click opens it on a virtual row only.
**Options:** a. ⌘E only; b. also a double-click on any row; c. also "Open in Sample Editor" in the browser's
right-click menu; d. b and c.
**Recommended: d.** A double-click is the common way to open a sample for editing, and the right-click menu makes
⌘E discoverable. A single click keeps auditioning, as in Phase 1.
**Paused:** the double-click on original rows and the menu item.

## A-Q6. The keyboard's velocity curve (provisional since K-2)

Each note plays at gain (velocity / 127)², the square law (127: 0 dB; 100: −4.2 dB; 64: −11.9 dB). The
computer keys use velocity 100; the on-screen keys give a velocity by where you press (lower is louder, 13 to
127), as Stream C's window already showed.
**Options:** keep the square law; linear (velocity / 127); a fixed full level for on-screen keys.
**Recommended: keep the square law and the on-screen velocity.** The square law gives more dynamic range
(velocity 13: −40 dB, against −20 dB with linear), which is how many samplers respond; linear makes soft notes
louder. Change it only if soft playing feels too quiet when you play.
**Paused:** nothing.

## A-Q7. Default name of a new edited sample

A virtual sample saved from an original takes the original's file name (`Amen_Break_Chopped_170.wav`), so in a
collection it looks the same as the original (`A/virtual-rows-list-now.png`, rows 1 and 2). Slices are named
"<name> S01" and on (Stream C's A-5).
**Recommended: "<name> edit" for the first, "<name> edit 2" and on**, renamable as now. This is Stream C's
naming code; Stream A recommends, C implements.
**Paused:** nothing.

## A-Q8. A third-party UBSan report in Linux sanitizer runs (KI-71), if the SQLite update does not remove it

**Question:** until SQLite resolves it, may that one listed third-party report stay in every Linux sanitizer
run's log? **Recommended: yes, listed, never suppressed silently**, and re-checked with SQLite 3.55.0 (ADR-0029)
first. **Paused:** nothing.

## A-Q9. Should the top bar's scope control disappear while you browse a folder or collection? (organisation screen 01, deviation 8)

The approved organisation mockups (screens 01 and 07) draw no scope control in the top bar. The approved Phase 1 design
has one ("All libraries", "Collection: Breaks"…): it is requirement SV-R43, which you asked for so that the search scope
is always visible and can be changed. The two approved designs disagree, so nothing was changed.
Image: `A/aq9-screen01-rail-and-scope.png` (mockup; before; now; candidate).

**Options.**
- a. Keep the scope control everywhere (today).
- b. Hide it while a folder or collection of the organisation is browsed with an empty search field (the breadcrumb
  already names it); show it again as soon as you type, so a search always shows its scope. This is the candidate render
  (`--candidate-no-scope`, off by default).
- c. Remove it and show the scope only in the breadcrumb.

**Recommended: a.** It is the one place that always says where a search looks, and it is how you leave a collection for
"All libraries" without the sidebar. b matches the mockup's picture but makes the control come and go.
**Paused:** only this; the control stays. No Phase 1 screenshot baseline changes under a or b (they browse All Samples).

## A-Q10. The audition bar in the organisation mockups (screen 01, deviation 9)

The organisation mockups draw the bar with keys labelled C2 to C7, no text over the keyboard, no tempo button and no
volume slider. The approved Phase 1 bar (all 7 screenshot baselines) has keys C1 to C6, the text of A-Q3, the tempo button
and the volume slider.
- **The key labels are the same keys.** Both show MIDI notes 36 to 96. The labels follow your note-naming setting
  (Preferences: middle C is C3, the default, or C4). With "C4" the app shows C2 to C7, as the mockup.
- **The text** is A-Q3's.
- **The volume slider and the tempo button** are in the approved Phase 1 design and the volume is in use; the organisation
  mockups were drawn to show the sidebar, not to redesign the bar.

**Recommended: keep the Phase 1 bar; record the organisation mockups' bar as a simplified drawing.** If you want the
mockup's bar instead (no volume there), all 7 baselines change; say where the volume should go.
**Paused:** nothing built; no baseline changes.

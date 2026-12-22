# Stream F (export): owner questions for the consolidated package (D-51)

**Prepared by** Stream F, 15 December 2026, on `integration-work/F-gui`; updated on `integration-work/F-gui2`
(F-13 added). **For** the lead's consolidated, numbered owner package. Decisions already in the register (D-01
to D-51) are not asked again.

**What D-51 changed.** The export GUI is built now, to Stream F's proposed screens of 2 December
(`docs/streams/F-mockup-approval-package.md`), which the owner has not approved. Where a question below is still
open, the screens implement Stream F's recommended answer **only if it is easy to change**, and it is marked
**provisional** here and in the code. Anything that cannot be reversed is paused.

**Previews.** Every built screen is rendered by the app's own self-test (`SonicVault --export-selftest`), on the
generated showcase library, at 1600 x 976 in the Linux GUI build (JUCE's software renderer under Xvfb), at
`e0d8a506` on `integration-work/F-gui2` (the integration head `0f3a3656` and F's later work). They are in
`docs/parallel/owner-questions/F/`. The approved screenshot baselines are not changed.

| Preview | Screen |
|---|---|
| ![](F/export-01-settings.png) `F/export-01-settings.png` | 01 Export settings with the live checks (generic folder, SFZ and MPC programs) |
| ![](F/export-02-refusals.png) `F/export-02-refusals.png` | 02 Refusal: a destination inside the library, refused before anything is written |
| ![](F/export-03-kit-builder.png) `F/export-03-kit-builder.png` | 03 Kit builder, pad 1 with two velocity layers, SFZ |
| ![](F/export-03-kit-builder-mpc-refused.png) `F/export-03-kit-builder-mpc-refused.png` | 03 Kit builder, MPC program: a round robin is refused |
| ![](F/export-03-kit-drop.png) `F/export-03-kit-drop.png` | 03 Kit builder: a sample dropped on pad 10, and a file dragged over pad 11 (F-7) |
| ![](F/export-04-previews.png) `F/export-04-previews.png` | 04 Previews: the source playing (A) beside the file as exported, level matched (F-8, provisional) |
| ![](F/export-04-progress.png) `F/export-04-progress.png` | Progress with Stop (not in the mockups; same style) |
| ![](F/export-05-pack-qa.png) `F/export-05-pack-qa.png` | 05 Pack QA of the plan |
| ![](F/export-06-report.png) `F/export-06-report.png` | The final report: every file read back and checked (not in the mockups) |
| ![](F/export-07-pack-builder-tab.png) `F/export-07-pack-builder-tab.png` | The Pack builder tab (replaces its placeholder message) |
| ![](F/export-08-sidebar-export.png) `F/export-08-sidebar-export.png` | Right-click > Export… on a pack project in the sidebar (not in the mockups; the approved menu style) |
| ![](F/export-09-failed-report.png) `F/export-09-failed-report.png` | The report of an export that failed: "Failed", "Nothing was written", the reason, and no pack (22 December) |

---

## F-1. Kept renders: are they deleted, or moved to the Trash?

- **Options.** (a) Deleted, after the two-step confirmation of screen 06; (b) moved to the system Trash.
- **Recommended: (a) delete.** Each kept render is made again, bit for bit, from its recipe (rule 2), so the
  Trash would only hold disk space; the engine already removes exactly the confirmed list and nothing else.
- **Paused until answered:** the kept-render cleanup screen (06). It is not built, and nothing in the app deletes a
  kept render. (Deleting is not reversible, so it is not built on a provisional answer.)

## F-2. Can a kept render still used by a pack project be chosen for deletion?

- **Options.** (a) No: it cannot be ticked, and says why; (b) yes, with a warning.
- **Recommended: (a) no**, as drawn. The engine already refuses it.
- **Paused:** with F-1 (screen 06 is not built).

## F-3. Pack-QA content limits

- **Question.** Which limits should the content checks use: true peak (dBTP), DC offset, leading silence (ms),
  loudness spread across a pack (LU)?
- **Options.** (a) None set: the content checks do not run, and pack QA says so; (b) the owner's values;
  (c) the values below.
- **Recommended: (c)** as a starting point for the owner to change: true peak at most -1.0 dBTP; DC offset at most
  0.001 (about -60 dBFS); leading silence at most 5 ms for one-shots; loudness spread at most 6 LU within a pack.
  Why: they catch the usual faults of sample packs (clipping on inter-sample peaks, offset, late starts, uneven
  levels) without flagging normal material. They are engineering suggestions, not measurements of the owner's
  material.
- **Built now: (a), none set.** The checks stay off; the Pack QA screen lists them under "Checks not run: no limit
  set" with this question's number. Missing data is never a pass.
- **Paused:** the content checks (true peak, DC offset, leading silence, loudness spread, and clipping with them).

## F-4. Do pack-QA errors block the export?

- **Options.** (a) Yes, until fixed (warnings do not); (b) no, errors are reported only.
- **Recommended: (a)**, as drawn: an error means a file would be refused or misread (for example two names that
  are one on the card). Pre-flight refusals always block, whatever the answer.
- **Built, provisional:** (a). One switch (`ExportOptions::qaErrorsBlock`) changes it.

## F-5. Manifest placement

- **Options.** (a) Inside the pack for generic and format packs, beside the pack for device profiles (as drawn);
  (b) always inside; (c) always beside.
- **Recommended: (a)**, to keep it out of a device's sample folder (Review 02, E-115).
- **Built, provisional:** (a), from the profiles; the person can change it per export (Inside, Beside, None).

## F-6. Where does the kit builder open?

- **Options.** (a) A sheet over the window, opened from a pack project or collection; (b) a tab of its own.
- **Recommended: (a)**, as drawn: a kit is made from one collection and exported once.
- **Built, provisional:** (a), from File > Kit Builder and from each row of the Pack builder tab.

## F-7. The kit's pad grid

- **Options.** (a) 16 pads, with each target's limits shown as "to verify" until verified; (b) more pages of 16.
- **Recommended: (a).**
- **Built, provisional:** (a): 16 pads from C1 (MIDI 36). MPC programs: 4 layers per pad, "to verify".
- **Built (15 December, F-gui2):** samples dropped from the browser or the Finder onto a pad become its layers;
  files outside every library are refused, and the kit builder says so.

## F-8. Preview A/B comparison level-matched by default?

- **Options.** (a) Yes; (b) no.
- **Recommended: (a)**, so the comparison is about the conversion, not the level.
- **Built, provisional (15 December, F-gui2):** (a). The previews page levels "As exported" to the source by RMS
  (limited to +-24 dB) and shows the gain it applied; a "Level match / Off" switch beside the A/B buttons changes
  it, and the default is one line (`ExportSheet::levelMatch`). Each preview is rendered once into the render cache,
  pinned for the pack project (or, for a selection, while the sheet is open), and the export reuses it.

## F-9. Approval of the export screens, and the six proposals beyond the approved design

- **Question.** Approve, approve with changes, or reject the built screens (previews above) and the six proposals
  of `docs/streams/F-mockup-approval-package.md` §2.
- **Recommended:** approve 01, 02, 03, 04 and 05 as built; 06 when it is built. Proposals: error fill and
  border **yes** (built with the approved danger colours of the organisation screens, `dangerBg`/`dangerBorder`,
  instead of a new coral fill: no new colour was added); "from its recipe" chip **yes** (the approved genre-chip
  violet); velocity map **yes**; destructive button **yes** (unused until screen 06); large sheets **yes**;
  A/B switch **yes** (screen 04).
- **Differences from the mockups, as built** (none of them reverses anything):
  - Screen 01 has a **Programs** row (SFZ, Decent Sampler, MPC .xpm) in the left column, for D-51's program
    generation; the mockup has none.
  - **Mono** is shown but not offered: the renderer's channel conversion (`tg.channels/1`) is a proposed method,
    not validated, so it is not exposed (D-51: no unvalidated processing as production quality).
  - Previews (screen 04) is built (F-gui2): the play buttons, the A/B switch and Make all and Release previews
    work as drawn; added: the "Level match / Off" switch (F-8).
  - Right-click Export... in the sidebar (folders, collections, projects, smart folders, and a library's folders):
    not drawn in any mockup; one menu item in the approved menu style.
  - The progress page and the final report are new pages in the same style (the mockups have none).
  - The Pack builder tab shows the pack projects and collections with Export and Kit builder; the Phase 0 pack
    builder (metadata, naming templates, batch variations) is not built, and the tab says so.
- **Paused:** nothing; the screens can be changed after the decision.

## F-10. The MPC reference programs (.xpm)

- **Question.** Can the owner save the reference programs listed in the MPC profile (an empty drum program, a
  two-pad drum program, velocity layers, a two-zone keygroup program) from MPC software, and later load an export
  on the MPC Live 3?
- **Recommended:** yes, as in `docs/research/export/verification/MPC-LIVE-3-VERIFICATION.md`.
- **Built meanwhile (D-51):** MPC programs are written from public format knowledge only
  (`docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md`), and every one is marked **hardware compatibility
  unverified**: in the file, in the manifest's notes and issues, in the job report and on the screens.
- **Paused:** nothing; the claim of compatibility waits for the files and the owner's test (deferred by D-51).

## F-11. Should the MPC profile write MPC programs by default?

- **Options.** (a) No, the person ticks MPC (.xpm) per export, until the format is verified; (b) yes.
- **Recommended: (a).** An unverified program should be a choice, not a default.
- **Built, provisional:** (a). The profile's `program_formats` stays empty.

## F-12. Where kept renders (D-10, "Rendered Audio") live by default

- **Question.** Doc 10 §3 puts the kept area at `~/Music/Sonic Vault/Rendered/`. The render store refuses any of
  its folders inside a registered library (rule 1), and many people register `~/Music` itself. Keep the default?
- **Options.** (a) Keep `~/Music/Sonic Vault/Rendered/`, and ask for another folder at the first drag-out when a
  library contains it; (b) the app's data folder (`Application Support/SONIC-VAULT/Rendered`), never inside a
  library, not visible in Music; (c) the owner's choice of folder.
- **Recommended: (a).** It keeps the approved default and stays safe.
- **Built, provisional:** the app's data folder (b) holds the store's kept area for now, because nothing writes to
  it yet. Moving the default later moves no file.
- **Paused until answered:** the editor's **Render to store** and its **WAV drag tile** (drag-out). They write
  kept renders that DAW projects then refer to by path, so the folder cannot be changed afterwards without
  breaking those projects: not reversible, so not built on a provisional answer. The hook is ready
  (`ExportHost::service()->renderStore()`, contract C6).

## F-13. The pack builder: pack details, file names and pitched variations

- **Question.** Approve, approve with changes, or reject the two proposed screens below, so Stream F can build
  them.
- **Why it is asked.** The Phase 0 screen `design/mockups/screens/pack-builder.html` shows these in the Foundry
  theme. D-03 approved Concept 2 Modular for the main window only, and F's export screens 01 to 06 do not cover
  them, so no approved design exists. The screens are **not built**. They are drawn in the approved Modular Dark
  colours and fonts, with larger text than screens 01 to 06: nothing is under 16 px, and everything you need to
  read uses the two brightest text colours.

| Proposal | What it shows |
|---|---|
| ![](F/proposal-07-pack-details-names.png) `F/proposal-07-pack-details-names.png` | **07 Pack details and names.** Left: the pack's name, short name, version, maker, genre and description. Middle: the name of each file, built from pieces you add or remove, with the names as the chosen target will write them and a note where something is left out, changed or clashes. Right: the checks, and the "untested on the device" notice for a device target |
| ![](F/proposal-08-variations.png) `F/proposal-08-variations.png` | **08 Pitched variations.** Left: the sound, its note, which notes to make (every note, a scale, or picked notes), the range, the pitch method and the name of each. Middle: what will be made, with each name and length, and three notes to listen to first. Right: the limits, and that no audio file is written: each variation is a virtual sample with its own recipe |

- **Options.**
  - (a) Approve the two screens (with any changes you name); F builds them, opened from the Pack builder tab.
  - (b) Build them from the Phase 0 mockup as it is, in its Foundry theme.
  - (c) Leave them out of 0.2.0.
- **Recommended: (a).** (b) would bring an unapproved theme into the app.
- **Three points to decide with it.**
  - **Artwork.** The Phase 0 screen has a cover image. The manifest has no place for one, so the proposal
    leaves it out. Recommended: leave it out of 0.2.0.
  - **Keep length.** Variations that keep their length need the recipe's pitch-shift method. The proposal shows
    it as not yet available. Recommended: offer it only once Stream C has validated that method (D-51: no
    unvalidated processing as production quality).
  - **Where the details are kept.** Saving the details with the pack project needs a place in the library
    database (a schema change, the lead's). Recommended: with the pack project.
- **Built meanwhile, behind no screen (D-51 §2, authorised):** the model the screens will use
  (`sv/export/PackBuilder.h`), with tests.
  - Pack details: checked, and stored as `pack-details/1.0` JSON. Nothing stores them yet.
  - File names: the list of name pieces and the preview of names for a target.
  - Pitched variations (`pack-variations/1.0`): which notes, each name, and each variation's recipe.
- **Paused until answered:** the two screens. Exports meanwhile use:
  - the pack's name (the project's, the folder's or "Selection");
  - the profile's naming template (`{name}`);
  - the profile's file-system rules (chosen in the export sheet).

## S3-1. Text size across the app (Stream 3, 22 December)

- **Question.** You asked for larger text on the pack-builder proposals. Should the whole app's text be raised
  too?
- **What is there now.** The approved Modular Dark design (D-03) sets body text at 15 px, secondary text at 14 px
  and labels at 13.5 px. The built screens follow it: most text in the organisation dialogues is 14 to 15 px
  (smallest 12.5 px), in the main panels 13.5 to 15 px, and in the export sheets 15 to 15.5 px (smallest 14 px).
  The two F-13 proposals use 16 px or larger.
- **Options.**
  - (a) Keep the approved sizes for this beta, and decide after you have used it.
  - (b) Raise every text below 16 px to 16 px across the app. This is a change to the approved design, moves
    layouts on every screen, and needs new screenshot baselines.
  - (c) Add a "Larger text" setting later, leaving the approved sizes as the default.
- **Recommended: (a) now, then (c).** Changing every screen just before the beta risks clipped text, and you can
  judge the sizes on your own display once you have the build.
- **Paused until answered:** nothing. No size was changed.
- **Pictures for this decision (owner item 43, D-55):** [S3/README.md](S3/README.md): the main window and the
  sample editor as they are, with the whole interface at 115 % and 130 %, and with only the type sizes at 115 %
  and 130 %, each at the same window size, with one labelled side-by-side per window and what each option
  costs. Nothing in them is built into the app.

## S3-2. The label for SFZ and Decent Sampler files (Stream 3, 22 December)

- **Question.** These two formats are for software players, not hardware. They are written from the formats'
  documentation and have not been loaded in a player. Is "Untested in a player" the label you want?
- **Options.** (a) "Untested in a player", shown wherever the format is chosen, and written into the manifest and
  the report; (b) no label for software formats.
- **Recommended: (a).** It is the same honesty as "Untested on the device", and it is one word to change.
- **Built, provisional:** (a).

# Stream F (export): owner questions for the consolidated package (D-51)

**Prepared by** Stream F, 15 December 2026, on `integration-work/F-gui`. **For** the lead's consolidated, numbered
owner package. Decisions already in the register (D-01 to D-51) are not asked again.

**What D-51 changed.** The export GUI is built now, to Stream F's proposed screens of 2 December
(`docs/streams/F-mockup-approval-package.md`), which the owner has not approved. Where a question below is still
open, the screens implement Stream F's recommended answer **only if it is easy to change**, and it is marked
**provisional** here and in the code. Anything that cannot be reversed is paused.

**Previews.** Every built screen is rendered by the app's own self-test (`SonicVault --export-selftest`), on the
generated showcase library, at 1600 x 976 in the Linux GUI build (JUCE's software renderer under Xvfb), at
`c4968baa` on the integrated tree (`origin/integration/2026-12-14` at `bcc68069` merged). They are in
`docs/parallel/owner-questions/F/`. The approved screenshot baselines are not changed.

| Preview | Screen |
|---|---|
| ![](previews/F-export-01-settings.png) `F/export-01-settings.png` | 01 Export settings with the live checks (generic folder, SFZ and MPC programs) |
| ![](previews/F-export-02-refusals.png) `F/export-02-refusals.png` | 02 Refusal: a destination inside the library, refused before anything is written |
| ![](previews/F-export-03-kit-builder.png) `F/export-03-kit-builder.png` | 03 Kit builder, pad 1 with two velocity layers, SFZ |
| ![](previews/F-export-03-kit-builder-mpc-refused.png) `F/export-03-kit-builder-mpc-refused.png` | 03 Kit builder, MPC program: a round robin is refused |
| ![](previews/F-export-04-progress.png) `F/export-04-progress.png` | Progress with Stop (not in the mockups; same style) |
| ![](previews/F-export-05-pack-qa.png) `F/export-05-pack-qa.png` | 05 Pack QA of the plan |
| ![](previews/F-export-06-report.png) `F/export-06-report.png` | The final report: every file read back and checked (not in the mockups) |
| ![](previews/F-export-07-pack-builder-tab.png) `F/export-07-pack-builder-tab.png` | The Pack builder tab (replaces its placeholder message) |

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
- **Not built yet:** dropping samples onto a pad (Add layer chooses from the collection instead).

## F-8. Preview A/B comparison level-matched by default?

- **Options.** (a) Yes; (b) no.
- **Recommended: (a)**, so the comparison is about the conversion, not the level.
- **Not built:** the previews screen (04). Its engine exists (F-22); the screen was not built in this increment
  for lack of time, not because of this question.

## F-9. Approval of the export screens, and the six proposals beyond the approved design

- **Question.** Approve, approve with changes, or reject the built screens (previews above) and the six proposals
  of `docs/streams/F-mockup-approval-package.md` §2.
- **Recommended:** approve 01, 02, 03 and 05 as built; 04 and 06 when they are built. Proposals: error fill and
  border **yes** (built with the approved danger colours of the organisation screens, `dangerBg`/`dangerBorder`,
  instead of a new coral fill: no new colour was added); "from its recipe" chip **yes** (the approved genre-chip
  violet); velocity map **yes**; destructive button **yes** (unused until screen 06); large sheets **yes**;
  A/B switch **yes** (screen 04).
- **Differences from the mockups, as built** (none of them reverses anything):
  - Screen 01 has a **Programs** row (SFZ, Decent Sampler, MPC .xpm) in the left column, for D-51's program
    generation; the mockup has none.
  - **Mono** is shown but not offered: the renderer's channel conversion (`tg.channels/1`) is a proposed method,
    not validated, so it is not exposed (D-51: no unvalidated processing as production quality).
  - Previews... is shown and unavailable (screen 04 not built).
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

# Export: visual approval package (Stream F)

**For:** the owner, to approve the export GUI before it is built. **Prepared by:** Stream F, 2 December
2026.

**Status:** awaiting the owner's decision. Nothing has been built in `app/`, there is no export GUI code,
and the approved screenshot baselines are unchanged.

**How the screens were made.**
- Six screens were made from HTML in `design/export/`. Each is 1600 × 1000 pixels, rendered at 2x with
  headless Chrome.
- They use the approved Concept 2 "Modular Dark" design: colours, fonts and sizes from
  `design/tokens/modular-dark.json`.
- **Text.** All text is 14 px or larger; the render tool measures it on every page. Anything you need to
  read uses the two brightest text colours.
- **Names.** Example names are generic.

**Why now.** The kit builder and previews exist as engines (Stream F's seventh increment), but they need
an approved design before any GUI is built. The other screens show what export already does underneath:
- the pre-flight refusals;
- pack QA;
- the honest status of device profiles;
- kept renders that are never deleted without you.

**How to answer:** for each screen, *approve*, *approve with changes* (say which), or *reject*; then
answer the questions in §3.

## 1. The six screens

### 01 — Export dialog
![Export dialog](../../design/export/png/01-export-dialog.png)

- **Target.** The device profile is shown with its real status: "Untested on the device", "10 facts to
  verify", and a note that Sonic Vault does not claim the export loads. The owner test kit is ready.
- **Format.** Keep every file as it is, or convert only what the target does not take.
  - **Channels are kept by default.** Mono only when you choose it, or a verified profile requires it.
  - **Dither** is added only when reducing bit depth, never to unchanged copies.
- **Manifest.** Beside the pack for device profiles, to keep it out of the device's sample folder.
- **What will be written.** Each file and how it is made: copied, converted, or rendered from its
  recipe.
- **Checks before anything is written.**
  - space;
  - the destination is not inside a library;
  - how the card compares names (tested with a small file, then removed);
  - name clashes and path lengths;
  - a link to pack QA.

**Look at:** whether the untested status is clear without being alarming, and whether the three columns
read in order (target, format, checks).

### 02 — Pre-flight report with refusals
![Pre-flight refusals](../../design/export/png/02-preflight-refusals.png)

Three refusals, found before any file is created, each with the reason and what you can do:
1. **Not enough space.** Choose another destination, or convert to a smaller format.
2. **Names that clash on a case-insensitive card.** `KICK 01` and `Kick 01`, and a `bass/` folder next
   to `Bass/` (its files are refused with it). You can re-plan with the card's rules, which adds `_2`, or
   rename.
3. **A path too long for the target.** You can shorten a name, or use a flatter layout.

The report says that nothing was written, and that the name test file was removed. Export stays off
until every check passes.

### 03 — Kit builder
![Kit builder](../../design/export/png/03-kit-builder.png)

- **Pads.** 16 pads on MIDI notes, with labels and layer counts. Empty pads are dashed. One sample is used
  on two pads and exported once.
- **The selected pad.**
  - a velocity map: soft layer, a three-step round robin, and a rim layer that overlaps it;
  - a layer table;
  - actions: add layer, split velocity evenly, make a round robin, preview the pad.
- **Issues.**
  - errors block the kit, for example overlapping velocity ranges;
  - warnings do not, for example a velocity gap or empty pads.
- **Program.** SFZ or Decent Sampler, written beside the samples.
- **Not available yet.** Device kit formats (MPC programs wait for your reference files). Target limits
  are shown as "to verify".

### 04 — Previews
![Previews](../../design/export/png/04-previews.png)

- **Every file as the export will write it.** A copy plays its source file. A converted or recipe file
  is rendered once, and the export reuses that render.
- **Where previews are kept.** Sonic Vault's render cache, for this pack project. Nothing is written into
  the pack or your library. "Release previews" lets the cache reclaim the space.
- **Comparing.** An A/B switch between the source and the file as exported, level matched.
- **Problems.** An offline source shows its reason.

### 05 — Pack QA results
![Pack QA](../../design/export/png/05-pack-qa.png)

- **Errors and warnings**, each with its check, the target it applies to, and the reason. A limit that
  comes from a fact still to verify gives a warning, not an error. Missing measurements are an error,
  never a pass.
- **Checks that did not run** because their limits are not set yet (question 3 below).
- **The checks that passed.**
- **Read-only.** "Pack QA only reports. It never changes the pack or your files."

### 06 — Kept renders: cleanup with its confirmation (your workflow question)
![Kept-render cleanup](../../design/export/png/06-kept-render-cleanup.png)

This is the proposal for the open question "how is deletion of kept renders confirmed?"
1. **Choose.**
   - Tick the kept renders to delete; sizes, origins and dates are shown.
   - A render still used by a pack project cannot be ticked, and says why.
   - Files in the folder that Sonic Vault did not make are listed and never deleted.
2. **Confirm.**
   - A second dialog lists exactly the files and sizes. It says that your samples, recipes and exports
     are not touched, and that each render can be made again from its recipe.
   - The delete button names the count and size.
   - If any file changed between the two steps, nothing is deleted and the list is shown again. The
     engine already works this way: a confirmed cleanup plan, then removal of exactly that plan.

## 2. Proposals beyond the approved design

These need a yes or no, even if the screens are approved:
1. **Error fill and border.** Derived from the approved coral (`rgba(242,128,111,.14)` and `.55`). They
   are always paired with a word ("Refused", "Error"), so they never rely on colour alone.
2. **A "from its recipe" chip.** In a violet family, built like the approved category and tempo chips.
3. **A velocity map.** Lanes per layer group, and numbered round-robin steps.
4. **A destructive button.** Filled in the approved coral, used only for confirmed deletion.
5. **Export screens as large sheets** over the dimmed app, as in the Phase 0 export screen.
6. **An A/B switch in previews.** It compares the source with the file as exported, at matched level.

## 3. Open questions for the owner

Each has a default, shown in brackets, which stays in place until you decide.
1. **Kept renders: delete or move to the Trash?** The engine deletes exactly the confirmed list. *(delete;
   each can be rendered again from its recipe)*
2. **Kept renders still used by a pack project** cannot be chosen for deletion. *(yes)*
3. **Pack-QA content limits.** The values needed are the true peak in dBTP, the DC offset, the leading
   silence in ms, and the loudness spread in LU. Without them these checks do not run, and the report
   says so. *(none set)*
4. **Do pack-QA errors block the export?** Pre-flight refusals always block. *(as drawn: QA errors block
   until fixed; warnings do not)*
5. **Manifest placement.** Inside the pack for generic packs, beside the pack for device profiles.
   *(as drawn)*
6. **Where the kit builder opens:** a sheet from the pack project, or a tab of its own. *(a sheet from the
   pack project)*
7. **Kit pad grid.** 16 pads, with the target's limits shown as "to verify" until verified. *(16)*
8. **Preview A/B comparison.** Level matched by default. *(yes)*

## 4. What approval starts

The export GUI is built in `app/` one screen at a time. Each built screen is screenshotted next to its
mockup for your review. The screenshot baselines change only when you approve the new set. Until then
the engines (pre-flight, kit builder, previews, pack QA, render store) stay headless and tested on their
own.

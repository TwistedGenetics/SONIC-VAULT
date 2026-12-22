# Export: mockups for owner approval (Stream F)

**Status: proposed, not approved.** Nothing here is built in `app/`, and there is no GUI code for export.

**Design.**
- The screens follow the approved Concept 2 "Modular Dark" design (D-03). Colours, fonts (DM Sans) and
  sizes come from `design/tokens/modular-dark.json`, with the fonts from `design/mockups/shared/`. The few
  values beyond the approved design are listed under "Proposals" below.
- Text is at least 14 px; `tools/render.sh` checks it on every page.
- Anything you need to read uses `ink` or `ink2`.
- Example names are generic; none is a commercial pack.

**Rendering.** The images in [`png/`](png/) are 1600 × 1000 CSS pixels rendered at 2x (3200 × 2000) with
headless Chrome. The app behind each sheet is a dimmed placeholder, not a redesign.

| # | Screen | What it shows |
|---|---|---|
| 01 | [Export dialog](png/01-export-dialog.png) | **Target profile** with its status shown honestly ("Untested on the device", "10 facts to verify", and a note that nothing is claimed). **Destination, package and names** (from the profile). **Manifest placement** (beside the pack for a device). **Audio**: keep, or convert what the target does not take. **Channels** kept by default; mono only when chosen or required by a verified profile. **Dither** only when reducing, never on unchanged copies. **What will be written**, per file. **The pre-flight checks**, including the case test on the card and the path limits. |
| 02 | [Pre-flight report with refusals](png/02-preflight-refusals.png) | Three refusals before anything is written, each with its code, its reason and what to do: not enough space, names that clash on a case-insensitive card (a file pair, and a folder pair with its files refused), and a path too long for the target. "Nothing was written; the test file was removed." Export stays off. |
| 03 | [Kit builder](png/03-kit-builder.png) | **16 pads** with notes, labels and layer counts; empty pads; one sample used on two pads. **The selected pad**: a velocity map, the layer table with round-robin steps, and actions. **Issues**: an overlap (error), a velocity gap and empty pads (warnings). **Program**: SFZ or Decent Sampler. **Device kit formats**: shown as not available. **Target limits**: marked "to verify". |
| 04 | [Previews](png/04-previews.png) | **Every file as the export will write it.** A copy plays its source. A converted or recipe file is rendered once, in the render cache, for this project. **The chosen file**: its waveform, an A/B "Source / As exported" switch, and the steps (resample, dither). It also shows where previews are kept and how to release them. One row shows an offline source. |
| 05 | [Pack QA results](png/05-pack-qa.png) | **Errors and warnings**, each with its check code, the target it applies to, and the reason. A fact still to verify gives a warning, not an error. **Checks not run** because no limit is set (true peak, DC offset, leading silence, loudness spread). **The checks that passed.** "QA only reports; it never changes anything." |
| 06 | [Kept renders: cleanup and confirmation](png/06-kept-render-cleanup.png) | **Step 1**: choose kept renders to delete. A render still used by a pack project cannot be chosen, and says why; files in the folder that Sonic Vault did not make are listed and never deleted. **Step 2**: a confirmation listing exactly the files and sizes, saying what is not touched and that each can be rendered again. If anything changed in between, nothing is deleted. |
| 07 | [Pack details and names](png/07-pack-details-names.png) | **Proposal of 22 December (owner question F-13).** The pack's details, the name of each file built from pieces, the names as the target will write them, and the checks. Text is 16 px or larger. Not built. |
| 08 | [Pitched variations](png/08-variations.png) | **Proposal of 22 December (owner question F-13).** One sound made at other notes: which notes, the pitch method, each name and length, the limits. No audio file is written. Text is 16 px or larger. Not built. |

## Proposals beyond the approved design (owner decision needed)

1. **An error fill and border derived from the approved coral:** `rgba(242,128,111,.14)` and
   `rgba(242,128,111,.55)`. They are used for refusals and errors, always with a word ("Refused",
   "Error") and never with colour alone.
2. **A "from its recipe" chip.** It is built like the approved category and tempo chips, in a violet
   family (`#2E2A45` background, `#DCD5FF` text).
3. **A velocity map.** It has one lane per layer group, with bars in the approved sky, violet and coral,
   and numbered round-robin steps.
4. **A destructive button.** It is filled in the approved coral with the approved `badgeInk` text, and
   is used only in the two-step deletion of kept renders.
5. **Export sheets as large modal dialogs** (1400 × 912) over the dimmed app, as in the Phase 0 export
   screen.
6. **An A/B switch in previews** between the source and the file as exported, level matched. This is a
   behaviour proposal.

## Rebuilding the images

```sh
design/export/tools/render.sh            # all pages -> png/*.png, and the 14 px text check
design/export/tools/render.sh 03 06      # only some pages
```

The pages reuse `design/mockups/shared/` (base CSS and the bundled OFL fonts) without changing it.
Waveforms are seeded, so there is no clock and the renders are stable.

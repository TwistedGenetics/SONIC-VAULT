# 14 — GUI design concepts

Open [`design/mockups/index.html`](../../design/mockups/index.html) in a browser for the gallery (it links to every live mockup). Static renders are in [`design/mockups/screenshots/`](../../design/mockups/screenshots/).

## What was produced
- **Eight main-window concepts** (§12), each a complete 1600 × 1000 screen showing: representative sample names, multiple waveforms, a search with its parsed filters, virtual folders, the metadata inspector with AI evidence, audition controls, a piano keyboard with root note and played note, sample editing controls, audio analysis values, and the draggable virtual-WAV tile.
- **Five further screens** (§12): expanded sample editor, AI analysis view, sample pack builder, export dialogue, similar sounds browser. They share one layout with eight switchable palettes (`?theme=session … spectrum`), so each can be seen in any concept's colours; after approval they are redrawn in the chosen direction's full style.

| # | Concept | Light/dark | Typefaces | Idea in one line |
|---|---|---|---|---|
| 1 | Session | Light | Fira Sans | Flat, calm DAW-like surface; clip-view editor under the browser |
| 2 | Modular | Dark | DM Sans | Docked panels; recipe stages as reorderable coloured modules |
| 3 | Wavetable | Dark | Montserrat, Space Grotesk | Sample as oscillator: glowing display, big knobs, instrument meters |
| 4 | Foundry | Dark | Barlow Condensed, Anton, JetBrains Mono | Twisted Genetics house style: gunmetal plates, command-line search, spec sheet |
| 5 | Rack | Light | Archivo Black, Inter, JetBrains Mono | 19-inch units, green backlit LCDs, VU meters, floppy-disk drag target |
| 6 | Ledger | Light | Source Sans 3 | High-density curation: facets with counts, batch actions, field locks |
| 7 | Obsidian | Dark | Lora, Inter | One sound at a time, record-sleeve presentation, brass accent |
| 8 | Spectrum | Light | Poppins | Waveforms coloured by frequency are the interface; in-place editor with spectrogram |

## Rules every concept follows
- Text 14 px minimum at 1× (body 15–17 px); main text contrast ≥ 9:1 and secondary text ≥ 4.5:1 against its panel in every concept (computed from the token values).
- Nothing conveyed by colour alone: categories have text labels, confidence has a number, review states have words, the spectral waveform colouring is paired with the shape and labels.
- No generic OS file-browser look, no spreadsheet-only layout, no oversized buttons; one coherent token set per concept.
- Inspirations (minimal DAWs, modular DAWs, wavetable synths, hardware samplers) inform layout ideas only. No third-party artwork, logos, icons or names are used; all fonts are SIL OFL and bundled with licences.

## Technical notes
- Mockups are plain HTML/CSS with a small shared script (`shared/sv.js`) that draws deterministic, seeded waveforms, spectra, pitch tracks, knobs and the keyboard — so screenshots are reproducible and can serve as visual-regression baselines.
- Each concept's colours live in CSS custom properties at the top of its file; after approval they move to `design/tokens/*.json`, from which both the mockup CSS and the C++ theme are generated.
- `screens/screens.css` holds the eight palettes as `[data-theme]` token sets.

## Decision needed
Choose one direction, or combine named parts of several. The formal graphical specification (colour palette, typography, panel proportions, button dimensions, iconography, spacing, waveform styles, hover/selected/disabled states, menus, dialogues, scrollbars, keyboard appearance, responsive behaviour, high-contrast theme) is written only after that choice (§12).

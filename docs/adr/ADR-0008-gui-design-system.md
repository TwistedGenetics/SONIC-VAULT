# ADR-0008 — GUI direction and theme architecture

Status: **Accepted** 2026-11-30. The direction is the owner's decision D-03; the architecture below implements the owner's requirement for a centralised theme.

## Context
The owner chose Concept 2, Modular (dark), and asked that the application closely resemble the mockup (`design/mockups/concept-2-modular.html`) in palette, typography, panel layout, sidebar, controls, waveforms, icons, identity and information density; that styling be centralised rather than hard-coded in components; and that alternative themes, accent colours and skins stay possible later without being prioritised.

## Decision
- **Tokens are data.** `design/tokens/modular-dark.json` holds every colour, font role, size, spacing, radius and panel dimension, copied from the mockup's CSS. It is embedded in the app and loaded into one `sv::gui::Theme` object at start-up. Components ask the theme for named tokens; they contain no colour literals, font names or magic sizes. A test fails the build if a colour literal appears in `modules/sv_gui` outside the theme files.
- **Typed access.** Token names map to C++ enums so a misspelt token is a compile error, while the values stay in JSON so another theme is another JSON file.
- **One LookAndFeel.** `sv::gui::ModularLookAndFeel` draws JUCE's stock widgets (scroll bars, text editors, pop-up menus, sliders) from the same tokens so nothing looks like a default JUCE app.
- **Fonts.** DM Sans (SIL OFL 1.1), as in the mockup, embedded as static instances at weights 400, 500, 600 and 700, cut from the variable font at optical size 14 with fontTools. Sizes follow the mockup: 15 px body, 14 px secondary, 17–18 px headings, never below 13.5 px.
- **Icons.** The mockup's line icons (2 px strokes, 24-unit grid) and built-in category and genre icons are SVG files in `design/icons/`, embedded and tinted with theme colours at draw time. Custom folder and group icons are PNG files the user imports; they are copied into the app's data folder, named by their SHA-256 and referenced from the database, so the original file can move or disappear.
- **Waveforms.** Drawn as in the mockup: mirrored vertical bars (tiles) or filled min/max columns (overview), a 1 px centre line, teal for the selected item, light grey otherwise, from precomputed peak data, never from decoding on the message thread.
- **Reference size.** The mockup is 1600 × 1000 logical pixels; panel proportions (58 px rail, 248 px sidebar, 380 px inspector, 56 px top bar, 300 px module rack, 112 px audition strip) are tokens, and the panels are resizable from those defaults.
- **Screenshot regression.** A headless tool renders the main window with a fixed fixture library to PNG at 1600 × 1000. Baselines live in `tests/gui/baselines/` and change only with owner approval. Each phase package also shows the app screenshot beside the mockup.

## Consequences
- + Restyling, accent colours and a high-contrast variant are new token files, not code changes.
- + Visual drift from the approved design is caught by baselines rather than noticed late.
- − Features scheduled for later phases occupy their approved place in the layout but are shown as not yet available until built, rather than faked.
- − Software rendering of many waveforms needs per-row image caching (measured in spike S-1).

## Alternatives
Hard-coding styles per component (rejected by the owner's requirement). Native macOS controls (rejected: would not match the approved design). Web view UI (rejected in ADR-0001).

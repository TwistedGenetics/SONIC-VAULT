# Organisation GUI: implementation against the approved mockups (D-34, D-42)

These are side-by-side comparisons for the owner's final implementation approval. **They are not screenshot baselines.** The approved Phase 1 baselines (`tests/gui/baselines/`) are unchanged. With the organisation GUI built in, the Linux renderings still match them exactly: 7 of 7 PASS, mean difference 0.0, checked locally on 2 December 2026.

- `NN-name-1x.png`: the approved mockup (left) beside the implementation (right), both at 1600 × 1000.
- `NN-name-2x.png`: the implementation rendered at 2x (3200 × 2000, Retina). The mockups exist at 1x only, so the mockup is enlarged smoothly and labelled as such.
- `NN-name-difference.png`: the per-pixel colour difference of the two at 1x, three times brighter. It is a finding aid: it lights up every difference, including example content.

**How they are made** (Linux, Xvfb, from the worktree): `xvfb-run -a design/organisation/compare/make_compare.sh BUILD_DIR WORKDIR`.
- The script generates the showcase audio and the mockup's named breaks (copies of the generated Amen break), plus an "Archive HDD" library that is then taken offline.
- It tops the catalogue up to the mockups' 214,388 samples with synthetic rows (no audio).
- It runs `SonicVault --screenshot … --organisation --seed-organisation` (the example organisation, `seedShowcaseOrganisation`, on that scratch database), then `compose.py`.

**Sandbox build note.** The Linux build that made these captures compiled JUCE with `JUCE_USE_XRANDR=0`, `JUCE_USE_XINERAMA=0`, `JUCE_USE_XCURSOR=0`, `JUCE_ALSA=0` and `JUCE_JACK=0`, because those development headers are not installed in this sandbox. They affect monitor detection, cursors and audio devices, not drawing. CI builds with the headers.

## Screen 01: sidebar overview (`01-sidebar-overview-*.png`, implemented 2 December 2026)

**Built in this step (component 1 and 2 of the GUI plan): the sidebar.**
- Groups are headings, with the "+" (new folder, collection, song or pack project, group) and a fold chevron.
- A group inside a group is a row.
- Nested folders have disclosure chevrons at every level.
- Built-in icons are drawn in the folder's colour. Custom icons come from Sonic Vault's stored canonical PNG.
- Counts include everything inside. Smart folders are counted by their stored rules (All or Any, D-38).
- The Libraries heading folds the physical libraries away.
- Metrics are those of the approved CSS: headings 30 px with 6 px above, rows 28 px, indent 6 + 18 per level, a 14 px disclosure slot, an 18 px icon slot, 7 px gaps, and counts 12 px from the edge.
- Collapse goes through the Organiser and stays out of the undo history (D-39).

**Deviations, each with its reason:**

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Sidebar, smart folders | Breaks 165–180 BPM **655**, Bass in F# **1,384** | 22,606 and 5,136 | The counts come from the generated catalogue's real matches (synthetic rows), not from the mockup's illustrative numbers. The wider count also shortens "Breaks 165–180 BPM" to "Breaks 165–180 B…" | Example content; no code change |
| 2 | Content area: breadcrumb, "Order: Manual", # column and drag handles, the note under the list | Drawn | Phase 1 list ("6 results in Breaks"), no handles | The collection view (component 8 of the plan) is not built yet | To be built |
| 3 | Content area: row order | Folder order (Amen, Rolling, Ghost, Dusty, Think, Tight) | Alphabetical | Same: the Phase 1 browser sorts collections by name; component 8 shows the folder's manual order | To be built |
| 4 | Content area: Archive HDD offline badge | Amber "Archive HDD offline" | Row dimmed, no badge | Same (component 8) | To be built |
| 5 | Content area: categories, lengths and ratings of the breaks | All "Breakbeat", varied lengths, star ratings | Two named "Snare" and "Ride" from their names; all 5.65 s; no ratings | Example content: the extra breaks are copies of one generated break, analysed from their names | Example content |
| 6 | Inspector | Folder tab: Appearance, Contents, Description and the references note | Phase 1 sample inspector (Info tab) | The Folder and Collection inspector tabs (component 9) are not built yet | To be built |
| 7 | Rail | Folder icon highlighted | Libraries icon highlighted | The Phase 1 rail does not follow a selected folder; this is Stream A's component, to be agreed with the lead | Open |
| 8 | Top bar | No scope control | "Collection: Breaks" scope control | Phase 1 shows the browsing scope there (approved Phase 1 element); to be agreed with the owner | Open |
| 9 | Audition bar | C2–C7, no note | C1–C6, "Keyboard and MIDI playback arrive in Phase 3", volume | The approved Phase 1 audition bar differs from the organisation mockups' drawing; not Stream B's component | Open |

The pixel offsets of the sidebar rows themselves are within 1 to 2 px of the mockup at 1x; see the difference image.

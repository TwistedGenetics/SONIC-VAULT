# Acceptance register, 0.2.0 Integrated Beta Test 1

Four states, kept apart: **planned**, **implemented** (code and tests here), **automatically verified** (passes in CI on macOS), **owner-accepted** (the
owner tested it on the reference Mac). Nothing moves to the last state without the owner's own result.

## Owner acceptance of `3e40c8d6`, 23 December 2026 (D-59)

| Test area | Result |
|---|---|
| Search and selection | 8 of 8 |
| Categories, root notes and duplicates | 9 of 9 |
| Sample editor and processing | 13 of 14 |
| Ableton, Finder and MIDI | 8 of 8 |
| Collections, pack builder and interface | 10 of 10 |
| **Total** | **48 of 49** |

**Not confirmed:** stereo width (SV-BETA-002). The owner hears no significant difference between narrow and wide.

**Owner-accepted:** exact filename and tag searches; tempo range searches; Shift and Command selection; multiple sample operations; double-click opens the
editor; generic FX categorisation; searchable category menus; manual root note; accepting a conflicting root note; Analyse Selected Samples; exact
duplicates and their review; editor playback and looping; start and end markers; slices (create, edit, remove, undo); independent Save As variations;
export of unsaved processing; dragging processed audio into Finder and Ableton; Ableton and SONIC-VAULT playing together; MIDI hot-plugging and
velocity; collections kept after a restart; multi-sample pack export; ZIP export; originals protected in the tested workflows; larger interface; the old Phase 3
messages gone; stability during the session.

**Not accepted by this result** (not tested or excluded): short-loop tempo (007, off), length-preserving stretch and formants, mono export, near-duplicate
suggestions (off by default), vintage styles as reviewed models, AI suggestions beyond their stated state, commercial release readiness, the new reference
pictures of two screens (the question is open).

## This cycle (D-59)

| Work | Planned | Implemented | Verified on macOS | Owner-accepted |
|---|---|---|---|---|
| Stereo width through the whole chain | yes | calculation yes; cause of the report open | calculation yes | **no** |
| Finder folders dropped on Libraries | yes | | | |
| Groups workspace, dividers, nesting | yes | data model since schema 2 and 9; workspace no | data model yes | |
| Own PNG icons on every divider and folder | yes | import, store and backup exist; whole workflow no | in part | |
| Save & Add | yes | | | |
| Pack name in the export window | yes | | | |
| Clear way to edit an original (SV-ENG-007) | yes | | | |

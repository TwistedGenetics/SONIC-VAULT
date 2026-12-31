# Review 12: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`5d07aac8`), accepted by the owner in D-73. The review's own text wins. Earlier reviews stay in force except where this one changes them. No Mac build, no merge into `main`, no release.

| # | Requirement | State |
|---|---|---|
| **A, SV-ENG-053** | | |
| R12-A1 | One floating-point rule for every user of r8brain; real compile and link commands of app and tests checked | done, Linux: check fails for any file without the rule |
| R12-A2 | New renderer identity; no new bytes under an old key; old renders kept and marked; recipes and originals untouched | done, Linux: render key 0.3.1 only where the resampler runs |
| R12-A3 | Preview, similarity, export, drag-out, non-WAV, chains; no automatic re-analysis | done, Linux; MP3 and Ogg decoders differ on ARM, reported |
| R12-A4 | 39 golden and 12 near-tie values stay; 72 chain values on the product's link path. K3 stays FAIL until it passes there | done: 39, 12 and 72 equal; **K3 PASS, 0 of 542** in the app's link. K5's hashes met, its wording not: question |
| **B, slices, off by two switches** | | |
| R12-B1 | Own limit for the fade before a gap, written first; refuse where a fade would touch the first 10 ms, name the slice | done; **G4 and G6 FAIL**, reported |
| R12-B2 | No range of 0.5 to 2 is claimed; natural x0.5 has R1 0.936 (target 0.95) | done: tested from x0.8 to x1.25 only |
| R12-B3 | Positions slice by slice in cursor, crop, audition, export, drag | done in the libraries; not usable, as B is off |
| R12-B4 | Two older apps with real `/2` recipes | PASS: 16 steps each, 0 unsafe |
| R12-B5 | Real, annotated breaks | **NOT RUN:** none here; the owner may give some |
| R12-B6 | Repeat: research only, refused. Both stress gates stay **FAIL** | done; both stress gates stay **FAIL** |
| **C, break workflow** | | |
| R12-C1 | Bars to BPM, grid, 1/8 and 1/16, target tempo, no detector | done, engine only |
| R12-C2 | Break Out: SFZ and MIDI at 960, within 1 tick by an independent reader, atomic | done: worst note 0.612 tick; not tried in Ableton |
| R12-C3 | Mock-ups; nothing visible before the owner's yes | sent to the owner 31 December |
| **D, filter and shaper, hidden** | | |
| R12-D1 | Shaper: 32-bit border and +0 confirmed; ARM and Windows still to be checked | done on x86; ARM and Windows not run |
| R12-D2 | Filter: rule below 2^-100 stands, written down as not transparent; 24 hashes stay | done |
| R12-D3 | Redo without a question only for the same confirmed step | done |
| R12-D4 | Unknown stage: name the original when known, never play it from the list | done; one status line changed |
| R12-D5 | Peak before playing and at the output, no limiter; mock-ups with seven decisions | measuring done, not shown; mock-ups sent to the owner |
| **Joint candidate** | | |
| R12-J1 | From `480edb50`; four conflicts; all switches off | done: `0b38ae2c` |
| R12-J2 | Full Linux suite, app self-tests at all sizes, ASan, UBSan, TSan, original bytes, older versions, hidden paths | done, Linux: [package 13](../review-13/README.md) |
| R12-J3 | [Package 13](../review-13/README.md) | [ready](../review-13/README.md) |
| **Records** | | |
| R12-R1 | Checkpoint, status, roadmap, feature status reconciled | done 31 December |
| R12-R2 | Reviews 04 and 05 and the closing of Phase 1 in a queue that blocks nothing | [REVIEW-QUEUE](../REVIEW-QUEUE.md) |

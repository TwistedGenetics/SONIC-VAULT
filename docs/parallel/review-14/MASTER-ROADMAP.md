# Master roadmap: where each phase stands and what is left

31 December 2026, D-74. A summary for the owner and the reviewer. Scope stays as approved in [doc 12](../../phase-0/12-development-roadmap.md) and the [roadmap](../../registers/roadmap.md); features one by one: [feature status](../../registers/feature-status.md). No percentages: they would be guesses.
**Built** = in the app with automatic tests. **Accepted** = the owner said so after his own test. **No phase as a whole is formally accepted yet.**

| Phase | Built | Accepted by the owner | What is left |
|---|---|---|---|
| 1 Library | all of it | search, tags, duplicates, Finder folders (23 and 24 December) | formal closing: evidence to ChatGPT, then the owner |
| 2 Groups, virtual samples | Groups, dividers, folders, edited samples, ZIP and folder export, undo in a session, workspace (without saved layouts, density and movable columns) | Groups, icons, nesting, moving, copying, export | relinking a missing file by hand, safe mode, snapshots, command palette, quick-tag keys, source and licence notes |
| 3a Editor | waveform editing, repitch, equaliser, width, keyboard, MIDI, renderer, drag-out | editing, MIDI, width | filter (in work now), compressor, saturation, transparent stretch (package E, research), project tempo in the whole app |
| 3b Character and breaks | Classic Akai, three of five vintage styles, slicing | slices | **in work now:** Break view, Break Out, Akai listening, slices to tempo, shaper. Later: drum classes, REX2, lineage view, two vintage styles |
| 4 Analysis by learned models | names, folders and measured features | categories | a model chosen by evidence, a labelled reference set (about 500 samples), rapid review, personal learning |
| 5 Similar sounds | similar sounds (experimental), exact duplicates, search in words | duplicates | near duplicates by default, judged relevance sets, reference track |
| 6 Packs and samplers | folder and ZIP packs, naming, quality check, SFZ and Decent Sampler | pack export | metadata and artwork, batch variations, previews in the app, device files tested on real devices |
| 7 Release readiness | crash tests, sanitizers, test DMG | | performance on the reference Mac, manual, licence notices, signing if wanted, release checklist |
| 8 Hardware resampling, Finder tags | nothing | | all of it, optional |

## Milestones, in order
| # | Milestone | Needs |
|---|---|---|
| M1 | Joint candidate of D-74 checked on Linux, package 14 | now |
| M2 | One diagnostic Mac build | ChatGPT's review, **the owner's yes** |
| M3 | Owner's test: Akai sound, Break view, Break Out in Ableton, filter, loudness question | M2 |
| M4 | **0.2.0 Integrated Beta Test 1** | M3, open Mac findings (SV-ENG-045, 053) settled, owner's yes |
| M5 | Slices to tempo as a listening experiment | ChatGPT's ruling on the stress failure, real breaks |
| M6 | Closing Phases 1 to 3a formally | waiting reviews ([queue](../REVIEW-QUEUE.md)), owner |
| M7 | Compressor, saturation, transparent stretch, project tempo | own proposal after M4 |
| M8 | Phase 4: the model question with a labelled set | owner's samples and time |
| M9 | Phases 5 and 6 completed, then release readiness | M6 to M8 |

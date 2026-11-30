# 03 — Recommended additional features

Proposals only — none of these are in scope until approved. Each has a suggested phase and a rough cost (S / M / L). Items marked ★ are the ones I would prioritise because they fit the specification's jungle/DnB/garage focus and reuse existing Twisted Genetics code.

## Workflow

| ID | Feature | Why | Phase | Cost |
|---|---|---|---|---|
| F-01 ★ | **Rapid review mode** — a full-width, keyboard-only queue for the low-confidence review list: audition auto-plays, number keys pick from the top-5 suggested categories, `Enter` confirms, `X` rejects, `L` locks. | Turns the review section (§7) into minutes of work instead of hours; generates labelled data for the personal classifier. | 4 | M |
| F-02 ★ | **Quick-tag keys** — Lightroom-style: `1`–`5` rating, `F` favourite, user-assignable letter keys for tags/collections, while arrow-key auditioning. | Fast curation of large libraries. | 1 | S |
| F-03 | **Sample lineage view** — a small graph in the inspector: original → virtual variations → packs/exports that used them. | Makes §16's "seven variations of one Reese" visible and safe to edit. | 3 | M |
| F-04 | **Global command palette** (`⌘K`) for every command, filter and collection. | Keyboard-driven users; Paula's Revenge already has a command palette concept. | 1 | S |
| F-05 | **"Used in" tracking** — mark samples that went into an export, a pack or a drag-out, with dates. | Avoid reusing the same snare in every pack; licence audits. | 6 | S |
| F-06 | **Undo journal viewer** — browse and revert past bulk edits. | Safety for 10,000-sample bulk edits. | 2 | M |

## Sound design (reusing Twisted Genetics DSP)

| ID | Feature | Why | Phase | Cost |
|---|---|---|---|---|
| F-10 ★ | **Vintage sampler render stage** — S950 / S1000 / SP-1200 / MPC60 / Amiga-style bit-depth, rate and filter character as a recipe stage, using the existing EraCrush DSP (`helix-core/third_party/eracrush`) and Paula's Akai output filter models. | The core 90s jungle sound; already written and owned. Must be ported to float and validated first. | 3 | M |
| F-11 ★ | **Akai cyclic time-stretch modes** (CLASSIC / AKAIZER) alongside a transparent stretcher. | Paula's Revenge has a measured, golden-tested implementation of the "jungle stretch" sound. Offered as named character modes, never as the default. | 3 | S |
| F-12 ★ | **Break slicer → virtual slices** — detect hits (Choppage's SuperFlux detector), create one virtual sample per slice in one action, with KICK/SNARE/HAT badges (Choppage `Analysis::classify`). | Breakbeat workflow; directly feeds kit building. | 3 | M |
| F-13 | **REX2 import** (`.rx2`) via the public-domain velociloops decoder already vendored in Paula's Revenge. | Lots of classic break libraries ship as REX. | 1 | S |
| F-14 | **Spectrum-coloured waveforms** — waveform colour by spectral centroid per column (low = warm, high = bright). | See a kick vs. a hat at a glance; helps colour-independent reading when paired with shape. | 1 | S |
| F-15 | **Resample/re-record**: render a virtual sample through an external hardware loop (audio interface out → in) and capture the result as a new original. | Hardware samplers/synths (S2400, E5000, Bass Station) in the sound-design loop. | later | M |

## Packs and export

| ID | Feature | Why | Phase | Cost |
|---|---|---|---|---|
| F-20 ★ | **Kit builder + sampler export profiles** — assemble 16/64-pad kits and export to MPC `.xpm` programs, SFZ, Decent Sampler, 1010music blackbox presets, and plain folders laid out for the ISLA S2400 / SP-style workflows. Per-device constraints (rate, depth, mono, max length, filename length) checked in the export preview. | §18 asks to investigate SFZ and hardware samplers; these match current Twisted Genetics hardware. Format details need research per device. | 6 | L |
| F-21 | **Pack QA report** — before export: clipping/true-peak, DC offset, loudness spread, leading silence, duplicate audio, missing root notes, mixed rates, name-template collisions. | Professional packs are judged on exactly these. | 6 | M |
| F-22 | **Pack preview/demo render** — auto-assemble a short audition reel of the pack (one bar per sample or per category). | Marketing material for pack releases. | later | M |
| F-23 | **Licence/credit metadata per source** — record where a sample came from and its licence (own recording, CC0, commercial pack + EULA link). Export warns when a pack includes third-party commercial samples. | Prevents accidental redistribution of other companies' samples in a commercial pack. | 2 | S |

## Search and analysis

| ID | Feature | Why | Phase | Cost |
|---|---|---|---|---|
| F-30 | **Search by humming/tapping** — tap a rhythm or hum a pitch into the mic to filter loops by tempo/rhythm or one-shots by pitch. | Natural for musicians; reuses onset/pitch analysis. | later | M |
| F-31 | **"Audition in context"** — play the candidate sample against a short reference loop (the user's current track bounce) at the project tempo/key. | Choosing samples in isolation misleads. | 5 | M |
| F-32 | **Duplicate-aware search results** — collapse exact/audio duplicates into one row with a count. | Libraries with many re-packaged packs. | 5 | S |

## Platform and safety

| ID | Feature | Why | Phase | Cost |
|---|---|---|---|---|
| F-40 ★ | **`svault` command-line tool** — scan, analyse, query, render a recipe, export a collection, all headless. | Batch work, CI, DSP-Lab integration (the render adapter *is* this tool). | 1 | M |
| F-41 | **Read-only "safe mode"** start-up flag — opens the database read-only and disables all file operations. | Confidence when pointing the app at irreplaceable archives. | 1 | S |
| F-42 | **Library snapshots** — named, restorable metadata snapshots before big operations (bulk reclassify, model upgrade). | Rollback for metadata, complementing backups. | 2 | S |
| F-43 | **Optional Finder tag sync** — write Sonic Vault ratings/colours as Finder tags. Off by default because it writes extended attributes to the source files (it does not touch audio data, but it is still a write — see invariant I-1). | Visibility in Finder/other apps. | later | S |

## Explicitly *not* recommended (for now)
- **Hosting third-party AU/VST3 effects inside recipes.** Third-party plug-ins are not guaranteed deterministic, can change with plug-in updates, and break recipe reproducibility. If ever added, such stages must be flagged "non-deterministic" and the recipe must store the plug-in version and full state.
- **Cloud sync of the database.** Conflicts with local-first; portable collection export (§28) covers moving between machines.

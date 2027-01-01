# Features: approved, built, accepted (28 December 2026, D-66; rows 7, 9 and F-11 updated 31 December, D-73)

The [feature register](feature-register.md) holds the approved requirements; its "Planned" column was never updated. This page is the reconciled state. It was made by looking
in the code of `integration-work/d66-lead` and in the [acceptance register](../beta/0.2.0-test-1/ACCEPTANCE-REGISTER.md), not in older status texts.

**Built** = in the app and covered by tests. **Partly** = the missing part is named. **Engine only** = code and tests, nothing in the app uses it.
**Owner** = the owner tested it on his Mac. An empty cell claims nothing.

## The owner's workflows, in his order

| # | Workflow | State | Owner |
|---|---|---|---|
| 1 | Library management | Built. Missing files are listed. Not built: safe mode, snapshots, relinking a missing file by hand | yes, search, tags, duplicates, Finder folders |
| 2 | Searching and auditioning | Built. Not built: quick-tag keys, command palette, tempo-synced audition | yes |
| 3 | Groups and nested folders | Built | yes; opening during a drag since 28 December |
| 4 | Edited samples as recipes | Built | yes |
| 5 | Waveform editing | Built | yes |
| 6 | MIDI keyboard | Built | yes |
| 7 | Audio processing | **Partly:** gain, fades, repitch, equaliser, width, three of five vintage styles (SP-1200, MPC60, S1000; S950 and Amiga refuse). **Built, owner's listening pending: Classic Akai stretch. Built, candidate for the next Mac build: filter and transient shaper, nobody has listened yet. Not built: pitch with the length kept, compressor, saturation, envelope** | yes for what is built; width since 28 December; vintage styles not reviewed |
| 8 | Sample identification | Partly: names, folders, DSP. No learned model in use | categories: yes |
| 9 | Breakbeats | **Partly:** detection, equal slices, editing, slices as samples, slices on keys. **Built, switched off: tempo fit by slices. In the joint candidate: bar grid, groove export (Break Out). Not built: drum classes, harvesting, REX2** | slices: yes |
| 10 | Similar sounds | Built, experimental; near duplicates off by default | duplicates: yes |
| 11 | Packs | Built: folder and ZIP, naming, quality check, kits as SFZ and Decent Sampler. Not built: artwork, metadata editor | export: yes |
| 12 | Hardware samplers | Partly: profiles as data, no device file written, none tried on a device | |

## The 22 approved features

| ID | Feature | State | What is missing |
|---|---|---|---|
| F-01 | Rapid AI review | Not built | needs a model |
| F-02 | Quick-tag keys | Not built | |
| F-03 | Sample lineage | Partly | parents are stored; no view |
| F-04 | Command palette | Not built | |
| F-05 | Usage tracking | Not built | |
| F-06 | Undo | Partly | works in a session; Redo does not outlive the app (see SV-ENG-047) |
| F-10 | Vintage sampler | Partly | three of five styles; review |
| F-11 | Classic Akai stretch | **Built, auto tested**, in the diagnostic build `480edb50`; owner's listening pending | a character effect; A4, A6, L1 and L3 fail, accepted as character, stay failed; SV-ENG-053 after a pitch change |
| F-12 | Breakbeat slicing | Partly | drum classes, harvesting; packages B and C |
| F-13 | REX2 import | Not built | licence not read |
| F-14 | Spectrum-coloured waveforms | Not built | |
| F-15 | Hardware resampling | Not built | Phase 8 |
| F-20 | Kit builder | Partly | SFZ and Decent Sampler; no MPC, M8 or Tracker files |
| F-21 | Pack quality check | Built | owner has not reported on it separately |
| F-22 | Pack previews | Engine only | |
| F-23 | Source and licence of samples | Not built | |
| F-31 | Reference track | Not built | |
| F-32 | Duplicates in search | Partly | exact and same audio built; near duplicates off |
| F-40 | Command line | Partly | `svault` |
| F-41 | Safe mode | Not built | |
| F-42 | Snapshots | Not built | backups exist |
| F-43 | Finder tags | Not built | Phase 8 |

Two approved requirements beside the list: the **project tempo system** (D-18) is only a stored number on a project, and **stretch modes** (D-11) have an evaluation harness and no candidate that passes.

## What this means for the next cycle

Library work, Groups, editing and packs are ahead; **processing, time and breaks are behind the plan** (Phase 3a's transparent processing and all of 3b). That is the gap the
[next package](../parallel/package-d66/README.md) is for.

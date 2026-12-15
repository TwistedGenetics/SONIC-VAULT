# MPC programs (.xpm): what `program-xpm/0.1` writes, and where each element comes from

**Status: HARDWARE COMPATIBILITY UNVERIFIED.** Stream F, 15 December 2026 (D-51). Nothing here has been
compared with a program saved by MPC software, and no MPC has loaded a file written by Sonic Vault. The owner's
reference `.xpm` files (profile `akai-mpc-standalone`, source `owner-reference-xpm`; the MPC Live 3 procedure in
`verification/MPC-LIVE-3-VERIFICATION.md`) have not arrived. Until they have, and the owner has loaded an export
on the device, every XPM output says that its compatibility is unverified:

| Where | What it says |
|---|---|
| The file | an XML comment: `HARDWARE COMPATIBILITY UNVERIFIED. Written from public format knowledge only ...` |
| The job report and the manifest | the program's first note is `xpmUnverifiedNote` (`manifest.programs[].notes[0]`) |
| The plan, the manifest and the report | a warning `hardware-compatibility-unverified` (`manifest.issues[]`) |
| The kit builder | a warning issue with the same code |
| The export screens | "MPC programs: hardware compatibility unverified" under the program choice, and in the final report |

## Why it is written now

D-51 (15 December 2026) directs program generation to be completed on the software side, with physical device
verification deferred and unverified hardware compatibility clearly identified. The MPC profile's verification plan
(0.2, 2 December) said that "no XPM field is written from memory" before the reference files arrive; D-51 supersedes
that for the software side. The reference files remain the verification step: when they arrive, each element below
is compared with them, and the writer's version changes with any correction.

## Sources

1. **mpc_valet** (open-source keygroup program generator, Rust), `src/utils/export.rs` as published on docs.rs
   (crate `mpc_valet` 0.3.8, read 15 December 2026). It fills a reference program saved by MPC software. From its
   code: `Program/ProgramName`; `Program/Instruments/Instrument[@number]` with `LowNote`, `HighNote` and
   `Layers/Layer` (`SampleName` = the file stem, `SampleFile` = the file name, `VelStart`, `VelEnd`, `RootNote`);
   `Program/KeygroupNumKeygroups`; and the comment that `RootNote` is the MIDI note plus one ("off by one in the
   file format"). Its template itself (`Reference.xpm`) was not read.
2. **The author's knowledge** of the format (MPC 2.x software programs): the root element `MPCVObject` with
   `Version/File_Version` 1.7 and `Version/Application` `MPC-V`; `Program[@type]` `Drum` or `Keygroup`; the layer
   elements `Active`, `Volume`, `Pan`, `Pitch`, `TuneCoarse`, `TuneFine`, `KeyTrack`, `Loop`; and the drum
   program's `PadNoteMap/PadNote[@number]/Note`. These are **to verify** against the reference files.
3. **Akai's user guides** (MPC software and MPC X manuals, public) describe drum and keygroup programs, pads,
   four velocity layers per pad and per keygroup, and cycle/random layer modes, but not the file format.

## What 0.1 writes

| Element | Drum program | Keygroup program | Source |
|---|---|---|---|
| `MPCVObject/Version/File_Version` | `1.7` | `1.7` | 2 (to verify) |
| `MPCVObject/Version/Application` | `MPC-V` | `MPC-V` | 2 (to verify) |
| `Program[@type]` | `Drum` | `Keygroup` | 1 (keygroup), 2 (drum) |
| `ProgramName` | the folder's or the kit's name | the folder's name | 1 |
| `KeygroupNumKeygroups` | not written | the number of instruments | 1 |
| `Instrument[@number]` | 1 .. n, one per pad note | 1 .. n, one per key range | 1 |
| `LowNote`, `HighNote` | not written | the key range | 1 |
| `Layer[@number]` | 1 .. 4, by velocity | 1 .. 4, by velocity | 1, 3 (the limit of 4: to verify) |
| `Active` `Volume` `Pan` `Pitch` `TuneCoarse` `TuneFine` | `True` `1.0` `0.5` `0` `0` `0` | the same | 2 (to verify) |
| `VelStart`, `VelEnd` | the layer's range | the layer's range | 1 |
| `SampleName`, `SampleFile` | the file's stem and name, beside the program | the same | 1 |
| `RootNote` | not written | the MIDI root + 1 | 1 (the +1: to verify) |
| `KeyTrack` | `False` (pads play at the sample's pitch) | `True` | 2 (to verify) |
| `Loop` | `False` | `False` | 2 (to verify) |
| `PadNoteMap/PadNote[@number]/Note` | pad i plays the kit pad's MIDI note | not written | 2 (to verify) |

## What 0.1 does not write, and says so

- **Round robins.** The MPC's layer cycle mode is not known from a public description of the file. A pack's
  program keeps round-robin step 1 and names the steps left out in the program's notes; the kit builder refuses
  a round robin in an MPC program (`program-refused`, an error) and suggests SFZ or Decent Sampler.
- **More than four layers** per instrument: left out with a note (packs) or refused (kits).
- **Loop points**: not written; the program's notes say how many loops were left out.
- **Samples in sub-folders** of the program's folder: refused (the MPC looks for samples beside the program;
  to verify). Packs write one program per output folder, so their samples are always beside it.
- Everything else a program saved by MPC software holds (filters, envelopes, effects, pad groups, mute groups,
  expansion metadata): not written. Whether MPC software accepts a program without them is the first thing the
  reference files and the owner's test will show.

## Tests

- `export: MPC XPM programs are written with the export, read back with Python xml.etree, and marked unverified
  everywhere` and `export: MPC XPM writer refuses or leaves out, with a note, what it cannot hold as written`
  (`tests/streams/export/test_programs.cpp`); the read-back is `tests/streams/export/xpm_readback.py`, which uses
  Python's own XML parser, not the writer's code.
- `export: kit builder, MPC XPM (D-51) ...` (`test_kit.cpp`).
- `integration: export in the app: a pack project for an MPC profile with MPC and SFZ programs ...`
  (`tests/integration/export-contracts/test_export_service.cpp`), and the app's `--export-selftest`.

None of these shows that an MPC loads the file. They show that the file is well-formed, holds what is described
above, refers only to samples written beside it, and says that its compatibility is unverified.

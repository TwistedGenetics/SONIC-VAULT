# Export formats: the rules the read-back tests hold a written export to

**Status: nothing here is device-verified.** Every shipped profile is a draft with compatibility "untested", and
every device and format fact in the profiles is still "to-verify". Passing these rules shows that a written export
follows what is written down. It does not show that a player or a device loads it (D-51: physical verification is
deferred, and never reported as done).

**What reads the export.** `tests/streams/export/profile_readback.py`: Python's `json`, `hashlib`, `struct`,
`unicodedata` and `xml.etree`, with an SFZ reader and a RIFF chunk walker written there. It shares no code with
`sv_export`. The integration tests run it on a real export of each shipped profile ("profile read-back, <profile>
...", in `tests/integration/export-contracts/test_export_service.cpp`), made by the app's export service with
Stream C's renderer.

**The three kinds of rule**

| Status | Meaning | A violation is |
|---|---|---|
| specified | Sonic Vault's own format, or the profile's export block: what the export promises to write | a failure |
| unverified | format or file-system knowledge not yet checked against the cited document, a reference file or a device | a failure (the export is still held to what is written down) |
| fact | a device fact of the profile, compared with what was written; the fact's own status is reported | a mismatch: reported, shown to the person as a pack-QA warning, and expected by name in the test |

**The rules.** The table is generated from the reader (`profile_readback.py --list-rules`); a test checks that
every rule the reader uses is listed here with the same status.

| Rule | Status | Source | What is checked |
|---|---|---|---|
| `MAN-PLACE` | specified | profile export.manifest; docs/research/export/ARCHITECTURE.md section 7 | the manifest is where the profile puts it (inside the pack, or beside it), and nowhere else |
| `MAN-FORMAT` | specified | modules/sv_export/schema/export-manifest.schema.json | the manifest is JSON, export-manifest/1.1, and names this profile and its version |
| `MAN-FILES` | specified | modules/sv_export/schema/export-manifest.schema.json | every item the manifest lists as done is in the pack with the recorded size and SHA-256; so is every program; the pack holds no other file |
| `MAN-UNVERIFIED` | specified | owner decision D-51; docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md "Where it says so" | a device profile, and an MPC program, are marked hardware-compatibility-unverified in the manifest |
| `NAME-NFC` | specified | docs/research/export/ARCHITECTURE.md section 5.4 | every file and folder name is Unicode NFC |
| `NAME-CHARSET` | specified | profile export.charset; docs/research/export/ARCHITECTURE.md section 5.2 step 3 | with charset ascii, every name is ASCII |
| `NAME-LENGTH-DEVICE` | specified | profile export.max_name_chars, export.char_limit_includes_extension | with max_name_chars, no name is longer (the extension counted or not, as the profile says) |
| `NAME-FORBIDDEN` | unverified | docs/research/export/ARCHITECTURE.md section 5.3 (table: to verify) | no name holds a character the target file system forbids, a control character, or (FAT family) a trailing dot or space |
| `NAME-LENGTH-FS` | unverified | docs/research/export/ARCHITECTURE.md section 5.3 (table: to verify) | no name is over the file system's limit (255 UTF-16 units; APFS and ext4: 255 UTF-8 bytes) |
| `NAME-CASE` | unverified | docs/research/export/ARCHITECTURE.md section 5.3 (table: to verify) | on a case-insensitive target, no two names in one folder are equal after case folding and NFD |
| `LAYOUT` | specified | profile export.hierarchy; docs/research/export/ARCHITECTURE.md section 3 | the folder depth follows the profile: flat (no folder), sections (one level), tree (any) |
| `AUDIO-RIFF` | specified | profile export.audio.container; RIFF/WAVE (Microsoft/IBM Multimedia Programming Interface and Data Specifications 1.0) | every audio file is a well-formed RIFF/WAVE file: sizes consistent, one fmt and one data chunk, the data a whole number of frames |
| `AUDIO-CONVERT` | specified | profile export.audio | with audio mode convert, every file has the profile's sample rate and word length (0: kept), is PCM unless float is asked for, and keeps its source's channels unless the profile sets them |
| `AUDIO-KEEP` | specified | profile export.audio.mode | with audio mode keep, every copied file has its source's rate, word length and channels |
| `FACT-CONTAINERS` | fact | profile facts["audio.containers"] | each file's container is one the profile's fact lists |
| `FACT-RATES` | fact | profile facts["audio.sample_rates"] | each file's sample rate is one the profile's fact lists |
| `FACT-DEPTHS` | fact | profile facts["audio.bit_depths"] | each file's word length is one the profile's fact lists |
| `FACT-CHANNELS` | fact | profile facts["audio.channels"] | each file's channel count is one the profile's fact lists |
| `FACT-NAME-LENGTH` | fact | profile facts["names.max_length"] | each name is within the profile's fact |
| `FACT-NAME-CHARSET` | fact | profile facts["names.charset"] | with the fact "ascii", each name is ASCII |
| `SFZ-TEXT` | unverified | profile sfz facts["file.encoding"] (to verify against sfzformat.com) | an .sfz program is UTF-8 text |
| `SFZ-HEADERS` | unverified | profile sfz facts["file.headers"] (to verify against sfzformat.com) | it uses only the headers the profile lists |
| `SFZ-OPCODES` | unverified | profile sfz facts["file.opcodes_used"] (to verify against sfzformat.com) | it uses only the opcodes the profile lists |
| `SFZ-RANGES` | unverified | profile sfz facts["file.opcodes_used"] (to verify against sfzformat.com) | keys and velocities are in range and ordered (0..127, lokey <= hikey, 1 <= lovel <= hivel <= 127); seq_position is within seq_length |
| `SFZ-SAMPLES` | unverified | profile sfz facts["file.sample_paths"] (to verify against sfzformat.com) | every region has a sample, relative to the program, with forward slashes, and the file is in the pack |
| `DS-STRUCTURE` | unverified | profile decent-sampler facts["file.structure"] (to verify against the Decent Sampler documentation) | a .dspreset program is well-formed XML: <DecentSampler> root, <groups>, <group>, <sample> |
| `DS-ATTRIBUTES` | unverified | profile decent-sampler facts["file.structure"] (to verify against the Decent Sampler documentation) | every <sample> has path, rootNote, loNote, hiNote, loVel and hiVel, in range and ordered |
| `DS-SAMPLES` | unverified | profile decent-sampler facts["file.sample_paths"] (to verify against the Decent Sampler documentation) | every sample path is relative to the preset and the file is in the pack |
| `XPM-NOTICE` | specified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md "Where it says so" | an .xpm program says in the file that its hardware compatibility is unverified |
| `XPM-ROOT` | unverified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md source 2 (to verify) | root <MPCVObject> with <Version>/<File_Version> and <Application> |
| `XPM-PROGRAM` | unverified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md sources 1 and 2 (to verify) | one <Program> of type Drum or Keygroup with a <ProgramName>; a keygroup program's <KeygroupNumKeygroups> is its number of instruments |
| `XPM-INSTRUMENTS` | unverified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md sources 1 and 2 (to verify) | instruments are numbered 1..n in order; a keygroup has LowNote <= HighNote in 0..127; a drum program maps every pad to a note |
| `XPM-LAYERS` | unverified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md sources 1 and 3 (the limit of 4: to verify) | layers are numbered 1..m, at most 4 per instrument, with VelStart <= VelEnd in 0..127 |
| `XPM-SAMPLES` | unverified | docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md source 1; profile akai-mpc-standalone facts["programs.reference_by"] (to verify) | SampleName is the stem of SampleFile, and SampleFile is beside the program |

**Per profile** (the test's name carries the status)

| Profile | Kind | Programs read back | Known difference from a fact |
|---|---|---|---|
| `generic-folder` | generic | none | none |
| `sfz` | format | `.sfz` (format knowledge unverified) | none |
| `decent-sampler` | format | `.dspreset` (format knowledge unverified) | none |
| `akai-mpc-standalone` | device | `.xpm`, chosen for the test (format knowledge and hardware compatibility unverified; F-10, F-11) | none |
| `polyend-tracker` | device | none | a stereo source is written in stereo, and the fact `audio.channels` (to-verify) lists mono only. Mono conversion waits for Stream C's `tg.channels/1`. Pack QA warns about the file |
| `dirtywave-m8` | device | none | none |
| `roland-mc-707-mc-101` | device | none | none |
| `roland-p-6` | device | none | none |
| `ableton-push-3` | device | none | none |

**Not covered**
- Loading any export in a player or on a device.
- The formats the profiles list but Sonic Vault does not write (`.adg`, `.pti`, `.m8i`, `.dslibrary`).
- AIFF and FLAC output: the profiles all write WAV.
- ZIP packs: read back entry by entry by `export-verify/0.1` and `zip_readback.py`, not by this reader.

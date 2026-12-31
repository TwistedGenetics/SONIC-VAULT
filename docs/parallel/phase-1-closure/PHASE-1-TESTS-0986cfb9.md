# Tests that cover Phase 1, on `0986cfb9`

Extract of the full log of the library suite (Linux x86-64, 31 December 2026, 1,144 tests; [the committed summary](../review-14/raw/library-suite.txt) lists only the failures and skips). The selection was made by hand: library, database, scan, search, audition, waveform, metadata, analysis. 222 tests: 220 passed, 2 skipped, 0 failed. The four intended failures of the suite are numbers 294, 426, 497 and 1126; none is in this list.

| # | Test | Result |
|---|---|---|
| 1 | SHA-256 matches FIPS 180-4 test vectors | Passed |
| 2 | xxh3-128 streaming equals one-shot and separates inputs | Passed |
| 3 | JSON parses, writes and canonicalises | Passed |
| 4 | UUIDs are version 7, unique and time-ordered | Passed |
| 5 | MIDI note names follow the interim D-12 default (C3 = 60) | Passed |
| 6 | SPSC queue transfers every item in order without allocating | Passed |
| 7 | Real-time scope counts allocations | Passed |
| 8 | JSON numbers are written in the shortest round-trip form | Passed |
| 9 | Fresh database migrates to the latest schema and seeds the taxonomy | Passed |
| 10 | Upgrading an existing database takes a backup and keeps collection items (AP-07) | Passed |
| 11 | A database with a tampered migration record is refused | Passed |
| 12 | The pinned SQLite has the WAL-reset fix: 3.51.3 or later (KI-73) | **Skipped** |
| 13 | A database newer than this build is refused | Passed |
| 14 | Triggers protect user values, rejected labels and recipes (I-7) | Passed |
| 15 | Online backup produces an identical, valid copy | Passed |
| 16 | The build contains every migration script in schema/, and its schema version is the latest | Passed |
| 17 | The interface's connection never runs a WAL checkpoint in its commits; a background connection does (D-42, SV-R26) | Passed |
| 18 | WAV decoding is sample-accurate for 16, 24, 32-bit int and 32-bit float | Passed |
| 19 | Embedded root note, loop and tempo are read from smpl and acid chunks | Passed |
| 20 | Encoded fixtures decode on every platform (FLAC, MP3, Ogg, AIFF) | Passed |
| 21 | Supported extensions match the specification's initial list on macOS | Passed |
| 22 | Corrupt and truncated files fail cleanly | Passed |
| 23 | An empty file read into memory is reported as empty, with no undefined behaviour (UBSan) | Passed |
| 24 | Overview peaks follow the envelope and round-trip through encoding | Passed |
| 25 | Peak, RMS and crest factor of a sine match 20 log10(A) and 20 log10(A / sqrt 2) | Passed |
| 26 | Integrated loudness: EBU Tech 3341 case 1 (1 kHz, -23 dBFS stereo, 20 s) is -23.0 LUFS | Passed |
| 27 | Loudness of a signal shorter than one 400 ms block is reported as unknown | Passed |
| 28 | True peak of an inter-sample-peak test tone exceeds its sample peak | Passed |
| 29 | DC offset, clipping runs and silence boundaries | Passed |
| 30 | Pitch of sines and a sawtooth is within 5 cents (incl. off-bin and sub-bass) | Passed |
| 31 | Noise and silence are not given a pitch | Passed |
| 32 | A pitch glide is flagged as unstable | Passed |
| 33 | Tokenizer splits separators, camelCase and digits but keeps notes | Passed |
| 34 | Filename parser: categories, genres, tempo, notes and keys | Passed |
| 35 | Note helpers: octave conventions and octave from measured pitch | Passed |
| 36 | Scanning a library: discovery, analysis, resolution, search text, peaks, and originals untouched (INV-01) | Passed |
| 37 | An offline library keeps its samples and reports why it was not scanned | Passed |
| 38 | Pause, resume and cancel | Passed |
| 39 | Malformed files fail cleanly in every decoder (SV-R02) | Passed |
| 40 | A scan over malformed files records them and keeps the database and collections intact (SV-R02) | Passed |
| 41 | Killing the process mid-scan leaves the database consistent and collections intact (SV-R02) | Passed |
| 42 | Libraries are listed without the disk for the interface; the disk check is separate and may be slow (SV-R26) | Passed |
| 43 | A library whose drive goes away while its folders are being walked: nothing lost or reported missing, offline at the next scan, whole again when it is back (D-53) | Passed |
| 44 | A library whose drive goes away while its files are being analysed: nothing lost or reported missing, offline at the next scan, whole again when it is back (D-53) | Passed |
| 45 | Query text becomes filters and chips | Passed |
| 46 | Search finds scanned samples by text, category, tempo and note | Passed |
| 47 | All libraries: one search over every enabled library, with the same filters and music rule; library and folder scopes narrow it (SV-R43) | Passed |
| 48 | Status and content-type values are bound as data: a quote or SQL in them matches nothing, raises no error and changes nothing | Passed |
| 49 | Interface counts (the Review badge and the sidebar's numbers) are made on a read-only connection, as the Phase 1 sidebar counted them, and stop between queries (SV-R26) | Passed |
| 50 | Engine::rows gives these samples as run() gives them, in the order asked (D-61) | Passed |
| 51 | Audition plays a clip sample-exactly from the start | Passed |
| 52 | The audio thread records when each clip starts sounding (selection-to-sound measurement) | Passed |
| 53 | Switching samples mid-waveform is click-free (equal-power 5 ms fade-out) | Passed |
| 54 | exchange(): the same sound taken over in place keeps its level; play() swells it by 3 dB; from frame 0 too | Passed |
| 55 | exchange(): a tone exchanged every 100 ms, every block, and in the middle of play()'s fade never exceeds its own peak or jumps | Passed |
| 56 | exchange() from another thread: nothing is allocated, freed, locked or waited for on the audio thread (rule 3) | Passed |
| 57 | Stop fades out over 5 ms and then outputs exact silence | Passed |
| 58 | Loop playback wraps with a cross-faded seam | Passed |
| 59 | Volume changes ramp across a block instead of stepping | Passed |
| 60 | process() never allocates, frees or locks, even while commands arrive (rule 3) | Passed |
| 61 | Rapid switching without the UI collecting never frees on the audio thread (SV-R06) | Passed |
| 62 | Device restart, stop-then-play in one block, and loading during playback (SV-R06) | Passed |
| 63 | Resampling 44.1 -> 48 kHz keeps a 1 kHz sine within -100 dB of the analytic signal | Passed |
| 64 | Clip loader decodes, converts and caches | Passed |
| 65 | Long clips start playing before they finish loading, and match a whole-file conversion (SV-R18) | Passed |
| 66 | A newer request abandons the current load (SV-R18) | Passed |
| 67 | The engine holds a clip that is still loading, then continues without allocating (SV-R18) | Passed |
| 68 | Progressive-playback underruns fade down, hold, and fade up without a click (round 4, Q4) | Passed |
| 69 | Audition loading across formats, rapid navigation, cold and warm cache (SV-R18, round 4) | Passed |
| 70 | MP3 length bounds never fall short of the decoded audio (SV-R18) | Passed |
| 71 | A long MP3 starts playing before it finishes decoding, and ends where its audio ends (SV-R18) | Passed |
| 72 | Unwritten frames never reach the output, on slow storage with underruns and recovery (SV-R18, round 6) | Passed |
| 73 | Repeated cancellation and loading, every source rate, and shutdown during a load (SV-R18, round 6) | Passed |
| 82 | ClipLoader: a request still loading when the loader is destroyed calls back inside the destructor, never after it | Passed |
| 83 | ClipLoader: a request not begun when the loader is destroyed is dropped: no callback, its file never opened | Passed |
| 84 | ClipLoader: a newer request makes the older ones obsolete: one still queued never calls back, one stopped at most once; the newest calls back once | Passed |
| 85 | ClipLoader: a cached clip, a missing file and a damaged file each call back exactly once | Passed |
| 86 | ClipLoader: a callback may ask for the next clip (it runs on the loader's thread, outside the loader's lock) | Passed |
| 87 | AuditionEngine: a start frame is clamped to the clip, and playback starts there | Passed |
| 90 | A drive that goes away during an audition: what was read plays, a request meanwhile fails once with a reason, and the whole file loads when it is back (D-53) | Passed |
| 106 | Complete tracks are classified as tracks, not as instruments (SV-R13) | Passed |
| 107 | Release words in folder names are not instruments or loops (SV-R13) | Passed |
| 108 | Tracks get no labels from their titles, are left out of sample searches, and follow the library purpose (SV-R13) | Passed |
| 109 | A mixed collection: tracks, mixes, acapellas, stems, loops, one-shots, field recordings, misleading names and folders (SV-R13, SV-R28, round 6) | Passed |
| 110 | Music is left out of sample searches by default, found with an explicit music search, and owner decisions win (SV-R13, SV-R28, round 6) | Passed |
| 111 | Formats are recognised by content, not extension (SV-R14) | Passed |
| 112 | Decoder failures say exactly what is wrong; valid but truncated audio is still read (SV-R14) | Passed |
| 113 | Long recordings are analysed, not rejected as unsupported (SV-R14) | Passed |
| 114 | Clipping: full-scale peaks, true-peak overs and hard clipping are told apart (SV-R16) | Passed |
| 115 | Libraries can be renamed, disabled, re-pointed and removed without touching audio (SV-R19) | Passed |
| 116 | Filename notes: pitch class, written octave and key are kept apart; sample numbers are never octaves (SV-R34) | Passed |
| 117 | Fm is F minor, never FM synthesis; FM and fm are FM synthesis (SV-R34) | Passed |
| 118 | A bare instrument word is the instrument, not a loop; loops need loop evidence (SV-R33) | Passed |
| 119 | Root note only from sampler metadata, measured pitch, a written octave or you; pitch class kept on its own (SV-R34) | Passed |
| 120 | Explicit octave evidence is recorded and outranks the measured octave; octave conflicts are detected and described (SV-R41) | Passed |
| 121 | Storage kind comes from what the system reports and is never assumed internal (SV-R38) | Passed |
| 122 | Waveform levels match the PCM they come from: impulses, hats, snares, kicks, 808s, Reese, breaks and asymmetric stereo (SV-R32) | Passed |
| 123 | A single-sample impulse keeps its full height and sign at every width (SV-R32) | Passed |
| 124 | Asymmetry, silence, decay and float overs are shown as they are (SV-R32) | Passed |
| 125 | A long recording keeps transients and silence at every width with bounded memory (SV-R32) | Passed |
| 126 | Waveform levels survive encoding and reject damaged data (SV-R32) | Passed |
| 127 | The waveform service makes levels off the interface thread, caches them within bounds and never reads disk in a lookup (SV-R37) | Passed |
| 128 | Rendered sounds: one at a time, dropped when nobody looks, held back for what is urgent, cached by their key (D-61) | Passed |
| 129 | Waveform caches are bounded on disk, invalidated by algorithm version and by a changed file (SV-R37) | Passed |
| 130 | Every column contains its samples exactly and reaches beyond them only within the finest block at its edges (SV-R39) | Passed |
| 131 | A transient on a column boundary is drawn in its own column only, and quantisation never cuts a sample (SV-R39) | Passed |
| 132 | NaN and infinite samples are counted and drawn at full scale, never as numbers (SV-R39) | Passed |
| 133 | Damaged, truncated, altered or inconsistent cache entries are rejected, never drawn (SV-R40) | Passed |
| 134 | The waveform service survives a damaged cache: bad entries are made again, a damaged file is set aside, read errors never stop it (SV-R40) | Passed |
| 135 | Waveform failures are counted by reason; passing ones are tried again; short reads are drawn but not cached (SV-R39 failure investigation) | Passed |
| 136 | Discovery finds audio at every depth, by extension in any case and by content, and names every file it leaves out (SV-R42) | Passed |
| 137 | One folder that cannot be read is reported and never stops the walk (SV-R42) | Passed |
| 138 | A folder without permission is reported with the system's error, not skipped silently (SV-R42) | Passed |
| 139 | Scanning a nested library finds every file; unreadable folders are recorded, warned about and not marked missing (SV-R42) | Passed |
| 140 | A file that could not be read from the disk keeps the system's reason and is tried again by the next scan (SV-R42) | Passed |
| 141 | Storage kind is refreshed from each library's own folder, so no reachable library stays unknown for want of a match (SV-R38) | Passed |
| 142 | An audition is attributed to the volume holding its file, not to its library's folder (SV-R38 closeout) | Passed |
| 143 | Scanning, decoding, audition loading and waveform making leave no file open, also when they fail (SV-R42) | Passed |
| 144 | Files found through a Finder alias are opened by the alias's target: audition, waveform, drag and Reveal get a real path (SV-R44) | Passed |
| 145 | An alias target that is moved or renamed is followed; one that is not found keeps its files as broken, never missing (SV-R44) | Passed |
| 146 | Files behind an alias whose drive is not connected are unavailable, not missing, and come back when it is (SV-R44) | Passed |
| 147 | Finder aliases never make the walk or resolution loop, and no file is reached twice (SV-R44) | Passed |
| 148 | A deleted alias: its files follow the rules for missing files and keep their metadata (SV-R44) | Passed |
| 149 | Alias targets moved on their volume while it stays mounted are found again at use, with no volume change (SV-R44, Review 02) | Passed |
| 150 | Alias targets renamed while their drive stays mounted are found again at use (SV-R44, Review 02) | Passed |
| 151 | Alias targets moved into a subfolder are found again at use; into their own library, they are not used (SV-R44, Review 02) | Passed |
| 152 | An alias target replaced by a different file with the same name: found at the same path and marked changed, or reported broken; never missing (SV-R44, Review 02) | Passed |
| 153 | Alias records are written with no transaction open, and resolution reads only the database (SV-R26, SV-R44) | Passed |
| 154 | KI-72: a failed hdiutil create or attach is tried again only for a transient system error, and its message is kept | Passed |
| 155 | KI-72: a failed disk-image detach is tried again only when system processes hold the volume, never when this process does | Passed |
| 156 | Upgrading a library made by the first test build removes stale classifications and keeps user edits (SV-R13, SV-R22) | Passed |
| 157 | An interrupted reclassification resumes, and measurements are redone only where their version changed (SV-R22, SV-R16, SV-R14) | Passed |
| 158 | A schema 4 library from the round 4 build opens at the current schema, keeps user data and needs no re-analysis (round 5) | Passed |
| 159 | A schema 5 library from the acceptance build opens at the current schema, keeps cleared fields and acknowledgement history, and needs no re-analysis | Passed |
| 160 | A schema 6 library from build 8a1adc45b0ef opens at the current schema, keeps its user data, records the folder walk and identifies its storage (round 10) | Passed |
| 161 | Libraries from every released test build upgrade with all user data kept (SV-R22, round 6) | Passed |
| 162 | A failed upgrade leaves the library as it was; the backup restores; newer libraries are refused unchanged (SV-R22, round 6) | Passed |
| 163 | Migration 0008 adds only its table, with a backup first, from every released schema, and changes nothing that was there (SV-R44) | Passed |
| 164 | A failure inside migration 0008 leaves the library file exactly as it was; the backup restores; a newer library is refused unchanged (SV-R44) | Passed |
| 165 | Every released schema (2 to 7) upgrades through every built-in migration to the newest: backup first, integrity and foreign keys clean, your rows unchanged (SV-R22, SV-R44) | Passed |
| 166 | Migration safety: the process killed inside any migration leaves the schema-7 library byte for byte as it was, with its backup; the next start upgrades it (D-53) | Passed |
| 167 | Migration safety: a disk too full for the backup stops the upgrade before the library is touched; no partial backup is left (D-53) | Passed |
| 168 | Migration safety: when the backup cannot be made, nothing is migrated and the library is byte for byte as it was (D-53) | Passed |
| 169 | Migration safety: the disk full or failing at any write of the library during the upgrade leaves it as it was or fully upgraded, never between (D-53) | Passed |
| 170 | Migration safety: a library on a read-only volume is refused and not changed: every write refused at SQLite's file layer (D-53) | Passed |
| 171 | Migration safety: a library in a folder this user may not write to is refused and not changed: the system's own refusal (D-53) | **Skipped** |
| 172 | Migration safety: a library whose recorded migrations are not this build's is refused and not changed (D-53) | Passed |
| 173 | Migration safety: reading the backup back before migrating writes nothing to it and leaves no file beside it (ADR-0034) | Passed |
| 174 | Migration safety: a backup that does not pass its check stops the upgrade; the library is byte for byte as it was and the backup is removed (ADR-0034) | Passed |
| 175 | Clipping plateaus are same-polarity flat tops, not threshold crossings (round 4, Q1) | Passed |
| 176 | Clipped transients are measured per channel; float overs and lossy sources are not called clipping (round 4, Q1) | Passed |
| 177 | DC offset: per channel, quiet passages, and short low sounds not mistaken for offset (round 4, Q2) | Passed |
| 178 | Loudness, true peak and loudness range are identical measured in parallel and serially (SV-R31) | Passed |
| 179 | Every benchmark query returns exactly the rows the synthetic data says it should (SV-R21) | Passed |
| 180 | Search: phrase plurals and named breaks (SV-R21) | Passed |
| 181 | Bound status and content-type values get the same query plan as the same values written as literals, with STAT4 where it is built in | Passed |
| 182 | Evidence result text never runs under the confidence figure (SV-R17) | Passed |
| 192 | Filesystem notifications that cannot change the catalogue are ignored (SV-R25) | Passed |
| 193 | Notified files are checked against the catalogue before any rescan (SV-R25) | Passed |
| 194 | Notifications are matched to a library however its folder is spelled (SV-R25) | Passed |
| 195 | Files that failed with this build's decoders are not decoded again while unchanged (SV-R25) | Passed |
| 196 | Scan timing adds up over every library; zero-file scans have no throughput (SV-R27) | Passed |
| 197 | A sample's position in the results is found with one query, in every sort order (SV-R26) | Passed |
| 198 | Long interface intervals keep the operations that ran inside them; none are filtered (SV-R26) | Passed |
| 199 | Long intervals record message-thread CPU, page faults, input and system events (SV-R35) | Passed |
| 200 | Every scan records its reason, lifecycle and outcome: completed, cancelled, offline, interrupted (SV-R25, round 6) | Passed |
| 201 | Suggestions: new and changed files as part of their scan, the existing library only when asked (D-11 option b) | Passed |
| 202 | Audio-hash successions: unchanged bytes decoded to a new audio hash are recorded with their evidence (D-46) | Passed |
| 203 | Audio-hash successions: a database without them is scanned as before and records none (D-46) | Passed |
| 204 | A category can be set, cleared to none, and reset to automatic, each with its own provenance (SV-R24) | Passed |
| 205 | Root note, tempo and key can be reset to automatic, not only replaced or emptied (SV-R24) | Passed |
| 206 | Every edit can be undone exactly from its captured state (SV-R24) | Passed |
| 207 | Acknowledging a warning keeps every measurement and its history (SV-R29, D-27) | Passed |
| 208 | Complete music is shown as music, never given instrument categories, and kept out of Review (SV-R28) | Passed |
| 209 | The pitch warning respects your root note and key, and keeps detection and your values apart (SV-R30) | Passed |
| 210 | An explicitly empty category stays empty through restart, rescans, re-analysis, reclassification and backup (SV-R24) | Passed |
| 211 | Edits applied to several samples in one transaction follow the same rules as single edits (SV-R24) | Passed |
| 212 | Batch edits store exactly what editing one sample after another stored: edit, undo and redo, row by row, with your, locked, rejected and cleared values (SV-R26, SV-BETA-022) | Passed |
| 213 | A batch is one transaction: a part that fails takes everything back, statements in use together stay apart, nothing is held afterwards (SV-R26) | Passed |
| 214 | SV-BETA-013: every file is found, first, by typing its name, in both modes | Passed |
| 215 | SV-BETA-013: a number or note inside a longer word is part of the word, never a filter | Passed |
| 216 | SV-BETA-013: explicit tempo, ranges, notes and categories are still filters | Passed |
| 217 | SV-BETA-013: quotes and Text mode search for the words themselves; an open quote does too | Passed |
| 218 | SV-BETA-013: each filter chip is removed on its own and its words become text | Passed |
| 219 | SV-BETA-013: what is browsed still applies to an exact name; offline files can be hidden | Passed |
| 220 | SV-BETA-013: stored smart folders and saved searches read and list exactly as before | Passed |
| 221 | SV-BETA-013: a search saved now lists what the search field listed; older forms stay version 1 | Passed |
| 222 | SV-ENG-009: fx beside a word for a voice means Vocal effect; without one Sound effects, and stored rules keep Vocal effect too | Passed |
| 223 | SV-BETA-009: a generic FX is a sound effect; a vocal effect needs a voice in the name or folder | Passed |
| 224 | SV-BETA-009: existing files classified again keep every value you set | Passed |
| 225 | SV-BETA-008, D-57: values you set survive reclassification, a full rescan, changed audio and new suggestions | Passed |
| 226 | SV-BETA-008: the evidence for a root note is kept apart, and answers to suggestions change no value | Passed |
| 227 | SV-BETA-018: a typed root note is read, or refused with the reason | Passed |
| 228 | SV-BETA-017: typing in a long menu finds the entry, shows it with its parents and children, and highlights it | Passed |
| 229 | SV-BETA-009: against the rules before, only an FX that was a Vocal effect without a voice changes | Passed |
| 230 | SV-BETA-009: the update of names, stopped part-way and started again, ends as an uninterrupted one; offline files are updated and never marked missing | Passed |
| 231 | SV-BETA-009: edits made while names are updated are kept and do not stop the update | Passed |
| 232 | D-57: Analyse Selected Samples measures the chosen files only, names what it leaves out, keeps your values and reads files only | Passed |
| 233 | SV-ENG-010: the derived note never becomes the person's: right after set, change, Clear, Reset, Undo and Redo, with the names read again after each | Passed |
| 234 | SV-ENG-010: the one-time update puts right a derived note frozen by an earlier build; root notes, and a pitch class set or locked by a person, stay | Passed |
| 235 | SV-ENG-010: the one-time update with frozen notes among 3,000 files, its process killed twice and started again, ends as an uninterrupted one | Passed |
| 236 | SV-ENG-010: a file that cannot be updated keeps everything it had; the 15 others of its batch, all later files and the folder scan go on | Passed |
| 237 | SV-ENG-010: trouble of the whole database ends the update of names and is reported; nothing is counted as one file's | Passed |
| 238 | SV-ENG-012: a file whose analysis cannot be stored is left as it was and named; the others are analysed, and a later scan takes it up again | Passed |
| 239 | SV-ENG-012: the disk full, failing or read-only in the middle of a scan ends the scan with a message, not the app, also when it is paused or cancelled; the next scan finishes | Passed |
| 240 | SV-ENG-012: Analyse Selected Samples whose results cannot be stored ends with a message, not the app | Passed |
| 241 | D-59 folders: several at once, each a library, scanned together with their subfolders; the folders are only read | Passed |
| 242 | D-59 folders: a folder given with one that holds it, in either order, or given twice, is added once | Passed |
| 243 | D-59 folders: against registered libraries: the same, inside and around are named with the library; everything the library has stays | Passed |
| 244 | D-59 folders: the same folder through a link is the same folder; one that a library already finds through its own link is not added again | Passed |
| 245 | D-59 folders: a folder that cannot be read is refused with the system's reason, and the others are added | Passed |
| 246 | D-59 folders: another letter case is the same folder exactly where the disk says so | Passed |
| 247 | D-59 folders: Finder aliases: to a folder it is that folder; to a file, or to nothing, it is refused | Passed |
| 248 | D-59 folders: a file among the folders, one that is not there, and a library whose folder is away | Passed |
| 249 | D-59 folders: one scan for all of them says how far it is, can be cancelled, and the next one finishes without a file twice | Passed |
| 250 | D-59 folders, LIMITATION as it is today: a link inside a new folder that leads into a registered library indexes those files a second time, as exact duplicates | Passed |
| 251 | Edits stay responsive while scanning, cancelling and backing up concurrently (SV-R03) | Passed |
| 252 | Volume refresh asks the system about drives with no transaction open (SV-R26, SV-R38) | Passed |
| 253 | Interface writes during a scan wait only for the current short transaction (SV-R26) | Passed |
| 254 | A scan does not compile the same statements again for every file, nor ask the file system, while it holds the write lock (SV-R26, D-74) | Passed |
| 1124 | gui_theme_has_no_literal_colours | Passed |
| 1125 | dsp_validation_report | Passed |

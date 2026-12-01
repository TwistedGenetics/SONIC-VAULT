# Known issues and open questions

| ID | Issue | Status |
|---|---|---|
| KI-01 | ADR-0001 rendering performance not yet measured on Apple Silicon (spike S-1). | Open |
| KI-02 | Model sizes/latencies in doc 07 are approximate until spike S-3 and the Phase 4 evaluation. | Open |
| KI-03 | PANNs and Beat This! weight licences not confirmed for commercial use. | Open |
| KI-04 | Drag-out behaviour per DAW (copy vs reference, file promises) unknown until spike S-4. | Open |
| KI-05 | `check_schemas.py` timings come from a Linux sandbox with synthetic uniform data; not product performance. | Noted |
| KI-06 | Recipe canonical JSON: the C++ implementation must reproduce Python's canonical form byte-for-byte; cross-check test planned in Phase 3. | Open |
| KI-07 | Mockups use web fonts and browser rendering; final metrics come from the formal design specification. | Noted |
| KI-08 | Phase 1 exit measurements on the reference Mac. Search p95 at 100k with correct results: met in round 5 (68.3 ms during a scan), subject to independent review. Interface responsiveness while scanning: **not met** in round 5 (612.1 ms max, 9 intervals over 83 ms; SV-R26, blocker). Audition: one long-MP3 outlier (SV-R18). Completed scan throughput: figures not reliable before SV-R27's correction. See the [acceptance register](phase-1-acceptance.md). | Open (round 6 re-test) |
| KI-09 | AAC, ALAC, M4A and CAF decode only on macOS (Core Audio). Windows needs Media Foundation; Linux is not a product target. | Open (Windows phase) |
| KI-10 | Analysis runs in-process on a worker pool. A decoder crash on a malformed file would end the session (the database and collections survive: tested by killing the process mid-scan). Resource limits and a malformed corpus added (SV-R02); the helper process moves to Phase 2. | Open (Phase 2) |
| KI-11 | Panels resize and collapse and their sizes are saved (SV-R08); named workspace layouts and interface density are not built yet (§11). | Partly resolved; rest in Phase 2 |
| KI-12 | Sidebar items "Recently added", "Recently played", "Unclassified" (§11) are not built; Favourites, Duplicates, Missing and Review are. | Open |
| KI-13 | Drag-out offers the original file URL; DAW behaviour untested (spike S-4). | Open |
| KI-14 | The scanner keeps the list of files to analyse in memory (≈200 bytes each): fine at 100k, to be streamed before the 1M benchmark (Phase 5). | Open |
| KI-15 | Source packs (`packs` table) are not detected yet, so the "pack" search field is empty. | Open |
| KI-16 | The YIN pitch can lock an octave high on detuned sawtooth Reese sounds; filename notes and the octave choice reduce the effect; pYIN arrives in Phase 4. | Open |
| KI-17 | Local development uses the system SQLite (3.45.1) through `SV_USE_SYSTEM_SQLITE`; CI and releases use the pinned 3.50.4 amalgamation. | Noted |
| KI-18 | First-scan throughput on the GitHub macOS VM is 78 files/s (2 threads, short WAVs). YIN runs seven windows per file and true peak oversamples ×4; profile on the reference Mac before optimising. | Open |
| KI-19 | The pitch detector reports a C–E–G chord as C2 (65.5 Hz) with confidence 0.99, so confidence is unreliable on polyphonic material; the 46 Hz detuned Reese and an 808 pitch drop report no pitch (SV-R04). | Open (Phase 4) |
| KI-20 | Under deliberate contention in the 2-vCPU sandbox, a user edit occasionally waits 50–80 ms for the scanner's write transaction; edits run on the message thread (SV-R03). | Open (Phase 2: asynchronous edits) |
| KI-21 | Blocking-call detection in the real-time tests works on Linux only; macOS and Windows count allocations and frees (SV-R06). | Open (Phase 3a: TSan, Instruments) |
| KI-22 | JUCE links WebKit, DiscRecording, Metal and CoreAudioKit into the app although no web, disc or network code is used (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`). | Noted |
| KI-23 | The test DMG is ad-hoc signed, so macOS asks for confirmation once (Privacy & Security › Open Anyway). | Noted (D-06) |
| KI-24 | Searches run on the message thread; each is measured and reported, but a slow query would delay the interface. | Open (measure on the reference Mac first) |
| KI-25 | macOS 13 runtime not tested; static checks only (SV-R01). | Deferred to Phase 7 (D-22) |
| KI-26 | Audition plays at most the first 10 minutes of a file. If a drive delivers audio slower than real time, playback now fades down, waits for 20 ms of audio, and fades back up (round 4, Q4); the gap is still audible. | Open (Phase 3: disk streaming) |
| KI-27 | Soft clipping, limiting below full scale, and clipped-then-attenuated audio are not detected; deliberately clipped sounds are reported as suspected hard clipping (SV-R16). | Noted |
| KI-28 | A long sample named "Artist - Title" in a mixed library is classified as a track. The Type field in the Info tab (D-26) or right-click › Content Type corrects it (SV-R13). | Noted |
| KI-29 | Library Health lists show the first 5,000 entries per section; the search box narrows them (SV-R15). | Noted |
| KI-30 | Pause and resume apply to all libraries, not one; removing a library that collections use is refused rather than converting the references (SV-R19). | Open (Phase 2) |
| KI-31 | The owner's 26 `decode_open` failures are stale results from the first build (SV-R14, round 4). Their real reasons appear after the first scan with the round 4 build, which retries them. | Open (re-test) |
| KI-32 | With correct results, the 100k query "jungle bass & breaks around 170" has a p95 of 81–88 ms in the 2-vCPU sandbox. On the reference Mac (round 5) the worst p95 was 68.3 ms during a scan and 36.1 ms after it (SV-R21). | Resolved on the reference Mac, subject to independent review; no facet optimisation |
| KI-33 | V-5 investigation approved (D-24), not started. | Open |
| KI-34 | The CI screenshot comparison fails by design: the approved refinements (D-24 to D-26) differ from the approved baselines, which stay unchanged until the owner's visual review. | Open (owner review) |
| KI-35 | Clipping (three flat tops) and DC thresholds are provisional heuristics (Q1, Q2), not validated against listening tests. | Open |
| KI-36 | The six pitch explanations (SV-R17) have no automated test; checked in renderings only. | Open |
| KI-37 | The metadata pass's duration on a 10,000-file library has not been measured on the reference Mac; the status bar shows its progress. The round 6 build runs it once on first start (content-type/2.1); no decoding. | Open (re-test) |
| KI-38 | "Top" on DJ Nut Nut – Special Dedication (SV-R13) was not reproduced: the real folder name is not known. Round 5: it was the owner's own category, kept as user data must be; reset and clear now exist (SV-R24). | Resolved (round 5) |
| KI-39 | Round 4 installation blocker: "schema version 4, newer than this build (3)". Only the round 3 build (`d57332e`, migrations 1 to 3) can give that message. The round 4 DMG (`e93a165`) holds one executable, which embeds commit `e93a165e607d` and migrations 1 to 4 (checked by decompressing the image), and a library is only at schema 4 if a round 4 build has opened it. So an older copy of the app was opened after the round 4 app had upgraded the library. The installed copy could not be inspected from here. Added: `--build-info`; `--check-database`; a start-up error that names the app's own build and schema; About shows the schema; a unit test that the build's schema equals the latest migration file; and a CI check that the app taken out of the final DMG is the commit being built, upgrades a schema 2 library with a backup, opens a schema 4 one, and refuses a newer one without changing it. The commit string in local builds could go stale until reconfigured (CI was not affected); the build now reconfigures when HEAD moves. | Corrected in the build; owner to open the round 4 app |
| KI-40 | Six files on the owner's library are unreadable (2) or unsupported (4) by this build. The owner's check with other software (1 December 2026): all six show problems there too. No SONIC-VAULT decoding defect is demonstrated. The files are left untouched; diagnostics and Retry remain. | Resolved for owner acceptance |
| KI-41 | SV-R26: interface responsiveness while scanning is not shown to meet the target. Sandbox stress run (2 vCPU, software rendering): 1 interval over 83 ms. The reference Mac is the judge. | Open (blocker; owner re-test) |
| KI-42 | Edits, undo and redo still run on the message thread. During a scan they wait at most for one short background transaction (13–23 ms in the sandbox test); they took up to 31 ms (edit) and 41 ms (undo) in the sandbox stress run. The asynchronous write queue (Phase 2) is brought forward only if the reference Mac shows them causing intervals over 83 ms. | Open (measure on the reference Mac) |
| KI-43 | libebur128 (third party) rewrites static tables in every `ebur128_init`; ThreadSanitizer reports the read of those tables by one scan worker while another initialises. The values are identical; the initialisations are now serialised. Not modified upstream. | Open (third party; documented) |
| KI-44 | Two timing checks fail under ThreadSanitizer's slowdown (5 to 15 times): the 100 ms write-wait limit and the 30 s long-MP3 wait. They pass in normal builds on every CI platform; no race is reported in SONIC-VAULT's own code. | Noted |
| KI-45 | The clipping class measures waveform shape. Soft saturation is not detected; a full-scale square wave is "suspected"; naive saws, square edges and saturated noise show "true peak over" from reconstruction overshoot. None of these classes means defective (DSP-R16-9, -14, -15, -17, -19). | Noted (limitation) |
| KI-46 | The DC uncertainty is an estimate: exact as a bound only for a pure tone's incomplete cycle, not for arbitrary waveforms. | Noted (limitation) |
| KI-47 | Phase 1 has no seeking in auditions, so "seeking within partially loaded audio" (round 6) does not apply yet; it becomes a test when seeking arrives. | Noted |
| KI-48 | Phase 1 has no multi-sample metadata editing. The library's edit functions compose into one transaction (savepoints), and a two-sample batch is tested; bulk editing with the persistent undo journal (F-06) is Phase 2. | Noted |
| KI-49 | Restoring a backup is done by opening the backup file as the library database (tested); there is no in-app restore command in Phase 1. | Noted |
| KI-50 | The macOS renderings are snapshots of the compiled app's window contents (component rendering, 1× and 2×), not captures of the screen with window chrome. | Noted |

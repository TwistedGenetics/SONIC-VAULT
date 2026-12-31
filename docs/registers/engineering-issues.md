# Engineering issue register: findings SV-R01 to SV-R44

SV-R01 to SV-R12 are findings from the independent engineering review (ChatGPT), restated in the owner's instructions of 30 November 2026 (§18). SV-R13 to SV-R19 come from the owner's real-world testing of the Phase 1 build (commit `85407a4`, 30 November 2026; M2 Max, macOS 26.5.2, 10,255 files). Round 4 (1 December 2026) answers the owner's re-test of `d57332e` (same Mac and library): SV-R13 is reopened, SV-R14 and SV-R16 to SV-R18 are updated, and SV-R20 to SV-R22 are new; each has a "Round 4" part with the eight items again. Round 5 (1 December 2026) answers the owner's re-test of `aa4cf52` (schema 4, same Mac, macOS 26.5.2): SV-R13, SV-R14, SV-R16, SV-R18, SV-R21 and SV-R22 get a "Round 5" part, and SV-R24 to SV-R30 are new. The owner's round 5 instructions number the new findings from SV-R24; no SV-R23 was given in them, and none is used here. The round 4 installation blocker is KI-39 in the [known issues](known-issues.md). The independent engineering answers Q1 to Q4 that these corrections follow are recorded in the [decision register](decision-register.md). Each entry gives the technical response, the corrective work done on branch `phase-1/core-library`, the evidence, and what remains. An entry closes only when the owner or the reviewer accepts the evidence.

**Note of 31 December 2026:** where a row below still says "owner check (section 16, 17 or 18)", the owner completed his final Phase 1 checks on 1 December 2026 ([phase-1 README](../phase-1/README.md)). Still not reported by him: the Finder alias check (section 20) and any word on the visible ••• button.

The final Phase 1 corrective cycle (rounds 7 and 8, 1 December 2026) answers the reviewer's instructions after the owner's acceptance testing of `c7b7b5f7`: SV-R31 to SV-R38 and the metadata menu are in the section [Final corrective cycle](#final-corrective-cycle-rounds-7-and-8-1-december-2026) at the end, and the owner's results for `c7b7b5f7` update SV-R14, SV-R24, SV-R25, SV-R26 and SV-R28 in the summary.

Round 10 (1 December 2026) answers the owner's testing of build `8a1adc45b0ef` (schema 6): SV-R42 (library discovery on an external SSD), SV-R43 (global search) and a follow-up to SV-R38 are in the section [Round 10](#round-10-1-december-2026). The owner has since confirmed that the external-SSD folder holds only three audio files: SV-R42 was an oversight, not a discovery defect, and is closed for owner acceptance (the improved walk, its diagnostics and tests are kept).

The final corrective release (1 December 2026) answers the owner's instructions after that confirmation: SV-R38 (APFS internal storage), SV-R39 (waveform envelope precision), SV-R40 (malformed waveform cache robustness), SV-R41 (explicit octave evidence and conflict detection) and the single waveform generation failure, in the section [Final corrective release](#final-corrective-release-1-december-2026) at the end. SV-R39 to SV-R41 were received as titles; how each was read is stated in its entry, for the reviewer to confirm. In the requirements traceability matrix the metadata menu, previously R-SV39, is now R-MENU, so that R-SV39 to R-SV41 follow SV-R39 to SV-R41.

The Phase 1 engineering closeout (1 December 2026) records the owner's final report (21:06:48 UTC, build `862e9c3d77d9`, schema 7) and decisions, and reconciles the audition storage evidence (all 41 auditions attributed to internal storage although both drives were auditioned): see [Phase 1 engineering closeout](#phase-1-engineering-closeout-1-december-2026). It also records a finding made during that work, SV-R44 (files found through a Finder alias are opened by a path that cannot be opened). By the owner's decision D-30, SV-R44 is corrected in Phase 1 (migration 0008, ADR-0010): see [SV-R44](#sv-r44-files-found-through-a-finder-alias-are-opened-by-a-path-that-cannot-be-opened).

Round 6 (1 December 2026) answers the reviewer's round 6 instructions: every corrected finding gets a "Round 6" part in the section [Round 6 corrections](#round-6-corrections-1-december-2026) at the end of this register, and the summary table below shows the state after round 6. Everything in round 6 is implementation-generated evidence; nothing here is independent verification.

All evidence below was produced by this implementation (its own tests, its own CI runs, its own measurements). **None of it is independent verification.** Where a result was measured only in the Linux sandbox or on a GitHub-hosted macOS virtual machine, the entry says so.

## How entries are classified

| Class | Meaning |
|---|---|
| Confirmed defect | Something that was wrong in the Phase 1 code and has been shown to be wrong. |
| Engineering risk | Something that could go wrong under conditions not yet tested. |
| Unverified | Implemented, but the evidence that matters (usually the reference Mac) is missing. |
| Limitation | A known boundary of what Phase 1 does, documented and scheduled. |
| Proposed improvement | A change suggested to the owner, not yet made. |
| Independently validated | Accepted by the reviewer or the owner. **No entry has this status yet.** |

## Summary

| ID | Finding | Class | Status | Remaining |
|---|---|---|---|---|
| SV-R01 | macOS 13 compatibility not demonstrated | Unverified | Static checks added; runtime on macOS 13 outstanding | A run on macOS 13 (owner decision D-22) |
| SV-R02 | Malformed files decoded in-process | Engineering risk | Mitigated: limits, malformed corpus, kill-mid-scan test | Isolated decoder process, scheduled for Phase 2 |
| SV-R03 | 5 s busy timeout could block the GUI | Engineering risk | Mitigated: 16-file transactions, stress test | Edits still wait up to ~80 ms in the sandbox; asynchronous edit queue in Phase 2 |
| SV-R04 | Pitch validated only on sine waves | Unverified | Characterisation corpus added (11 tonal, 4 non-tonal cases) | Acceptance thresholds (D-16) and pYIN in Phase 4 |
| SV-R05 | Resampler validated at one ratio | Unverified | Seven ratios, nine properties measured: all within provisional limits | Transient test with real material; DSP-Lab profile in Phase 3 |
| SV-R06 | Allocation counting does not prove no blocking | Confirmed defect (one) and risk | Fixed: frees on the audio thread when the UI stopped collecting; blocking calls now detected | macOS has no blocking-call interposition (Linux only); TSan job |
| SV-R07 | Sample packs not identified | Limitation | Scheduled for Phase 2 with a design | Implementation |
| SV-R08 | Fixed panel sizes | Limitation (partly) | Resizable and collapsible panels, saved sizes | Named layouts and density in Phase 2 |
| SV-R09 | Drag-and-drop not tested in DAWs | Unverified | Test matrix written; owner can test originals now | Owner tests; rendered drag-out with D-10 in Phase 3 |
| SV-R10 | No reference-Mac profiling | Unverified | App measures and reports scan throughput, CPU, memory, UI gaps, search and audition latency | Owner runs it on the reference Mac; streaming queue before 1M (Phase 5) |
| SV-R11 | Source protection covers scanning only | Engineering risk | Extended to extended attributes and audition reads | Each later phase adds its operations (editing, rendering, export, Finder tags) |
| SV-R12 | Dual-mono loudness convention undocumented | Limitation (documentation) | Documented below; recorded per sample; short sounds report "unavailable" | Inspector rows await owner decision D-23 |
| SV-R13 | Complete tracks classified as instruments | Confirmed defect | Round 5: verified by the owner for the reported tracks. **Round 6**: reference purpose is evidence, not an override; acapellas and stems are source material; 22-case mixed collection and scanned search tests | Owner, `c7b7b5f7`: music excluded from ordinary sample searches (A-13, passed for owner acceptance) |
| SV-R14 | Decoding failures and unsupported files | Corrected; **passed for owner acceptance** | Round 5 owner results: 2 unreadable, 4 unsupported, 20 Core Audio fallbacks. Reasons state what this build observed. Round 6: owner check with other software, 1 December 2026: all six also show problems elsewhere; no SONIC-VAULT decoding defect demonstrated | Independent review. Diagnostics and Retry kept; files never deleted, modified or repaired |
| SV-R15 | Library Health is a fixed-size dialog | Confirmed defect (usability) | Corrected: resizable Library Health window with nine sections, search, details, Reveal, Retry, privacy-safe export | Owner use on the real library |
| SV-R16 | Clipping methodology | Confirmed defect, corrected | Round 5 owner counts recorded. **Round 6**: twelve corpus rows (kicks, 808s, Reese, saturated and clipped breaks, squares, clean normalised), one checked independently; DC uncertainty labelled an estimate. 64 DSP rows PASS | Thresholds provisional; mechanism validation against references |
| SV-R17 | Result text overlapping the percentage; pitch message | Confirmed defects | Round 4: no overlap; six pitch explanations; D-24 to D-26 implemented | Visual review of the new renderings |
| SV-R18 | Audition latency | **Provisionally improved** | Round 5: long-MP3 outlier root-caused (no length; zero-filled buffers). **Round 6**: boundary test with poisoned buffers on slow storage with underruns; cancellation, 8-192 kHz sources, shutdown mid-load; ThreadSanitizer | One long-MP3 audition on the reference Mac |
| SV-R19 | No library management | Limitation | Corrected: rename, purpose, rescan, re-analyse, reveal, change location, disable, remove with backup and protection; overlap refused | Per-library pause (Phase 2) |
| SV-R20 | MP3 listed as 0.00 s | Confirmed defect (display) | Unknown lengths read "pending", "unreadable", "not analysed" or "missing" | Owner re-test |
| SV-R21 | Benchmark query with zero results counted as a pass | Confirmed defect (method), plus two search defects | **Round 5: met on the reference Mac** (all seven correct; p95 68.3 ms during a scan, 36.1 ms after), subject to independent review. No facet optimisation needed | Independent review of the run |
| SV-R22 | Analysis migration and versioning | Confirmed defect, corrected | Round 5: owner re-test completed. **Round 6**: fixtures for every released schema (2, 3, 4) with collections, favourites, virtual samples; failed upgrade rolls back; backup restores; newer refused unchanged | Independent review |
| SV-R24 | Manual metadata could only be replaced, not reset or cleared | Confirmed defect (usability) | Three-state model approved in principle (round 6). **Round 6**: Clear, Reset, Undo, Redo on every classification field; "none" persists through restart, rescans, re-analysis, reclassification, backup and restore; batches compose | Owner, `c7b7b5f7`: Clear, Reset and Undo work (passed for owner acceptance). Discoverability corrected (visible menu control) |
| SV-R25 | Repeated incremental scans | Confirmed defect, corrected | **Round 6**: every scan stores its reason and how it ended (completed, cancelled, failed, offline, interrupted); tests for cancel, two libraries, unchanged, drive away and back, interrupted | Owner, `c7b7b5f7`: 10,258 indexed, 10,252 analysed, 0 pending, 0 missing, scan records in the report (passed for owner acceptance) |
| SV-R26 | Interface stalls during scanning (max 612.1 ms; 9 intervals over 83 ms) | Corrected; **met on the reference Mac for the owner's session** | **Round 6**: interface writes were starved by the scanner (reproduced: 229-334 ms; Windows CI 892 ms); fair locking both ways; no I/O inside transactions; connection opening fixed; combined stress script. **Owner, `c7b7b5f7`**: 4,688 intervals while scanning, p95 38.0 ms, p99 38.3 ms, max 79.9 ms, 0 over 83 ms; longest edit 4.0 ms. Accepted by the reviewer for that session | Independent review. Foreground pauses outside scanning are SV-R35 |
| SV-R27 | Analysis-stage timer, throughput and zero-file statistics | Confirmed defects, corrected | Round 5 correction; **round 6**: the lifecycle test checks counts over two libraries | The same scan as SV-R26 |
| SV-R28 | Music shown as Unclassified; Review badge | Confirmed defects, corrected | **Round 6**: unidentified reference content shows "Unidentified (reference)", never "Track" | Owner, `c7b7b5f7`: music excluded from ordinary searches (passed for owner acceptance) |
| SV-R29 | No way to accept suspected clipping | Limitation, corrected | **Round 6 (D-27)**: history kept, method version and source fingerprint recorded, "needs review" when the file or finding changes | Owner check |
| SV-R30 | Pitch warning ignored a manual key; warnings cut at narrow widths | Confirmed defects, corrected | Round 5 correction and tests; **round 6**: limitations of the pitch corpus documented | Owner check and visual review |
| SV-R31 | libebur128 data race on shared tables | Confirmed defect (production-reachable), corrected | All libebur128 calls under a reader/writer lock (init exclusive, measuring shared). ThreadSanitizer 2 reports → 0; parallel and serial loudness bit-identical; 64 DSP rows PASS | Independent review |
| SV-R32 | Waveform display inaccurate (fixed chunks, folded channels, mirrored bars) | Confirmed defect, corrected | New multiresolution engine (`waveform/1`, ADR-0009 proposed): signed per-channel min/max, device-pixel columns, samples for short sounds; every column checked against the PCM for nine signal types; before-and-after renderings | Owner approval of the new style (ADR-0009); baselines unchanged until then |
| SV-R33 | "Bass loop" category on a one-shot | Confirmed defect, corrected | The loop sub-categories' slug words matched any instrument word ("Bass" → Bass loop). Category and type now come from the same evidence; length alone gives an uncertain one-shot; overrides kept | Owner check (section 16) |
| SV-R34 | Pitch class shown with an octave the name never gave ("F# (6)" → F#0) | Confirmed defect, corrected | Pitch class separate from root note (migration 0006); octave only from a written octave, measured pitch, sampler data or you; measured roots say "measured" with the frequency; "Fm" is F minor, not FM | Owner check (section 16) |
| SV-R35 | Two foreground intervals over 83 ms outside scanning (474.6 ms, ~441 ms not covered) | Not reproduced; instrumentation added; monitoring | Each long interval now records message-thread CPU, pages read from disk, time since input, system events and states; reported separately from the scanning test. Sandbox self-test: 0 such intervals. Round 10: none. **Closeout** (`862e9c3d77d9`): 0 intervals over 83 ms while scanning; one idle interval of 111.3 ms, coinciding with menu tracking | Monitoring (no change) |
| SV-R36 | Two different audition summaries for the same 45 auditions | Confirmed defect (reporting), corrected | The two started at different points (selection event vs audition request). One authoritative span (selection to first audio block), the other named for what it is; same events in both | None |
| SV-R37 | 58,696 waveform "peak loads" | Confirmed defect (instrumentation and design), corrected | Every paint of every row counted as a "load" and a miss read SQLite on the interface thread. Paint now looks in memory only; a service with bounded caches does the rest; counters in the report; self-test: 0 disk reads or decoding on the interface thread | Owner's report (section 16) |
| SV-R38 | All 45 auditions labelled internal although some were on the external SSD | Confirmed defect, corrected; round 10 follow-up and APFS identification corrected; **classification passed on the reference Mac (closeout)**; **audition attribution corrected (closeout)** | Storage was "internal" unless the volume was flagged removable or network. Now internal, external, network or unknown from what macOS reports (DiskArbitration and URL keys), with the evidence recorded; unknown is never shown as internal. Owner, `8a1adc45b0ef`: 8 external, **44 unknown**. Round 10: a volume row recorded under an identity no mount point reports again was never refreshed and stayed unknown; storage is now also taken from each reachable library's own folder, with any identity mismatch stated. **Closeout** (`862e9c3d77d9`): both volumes identified correctly, but all 41 auditions were attributed to internal storage although both drives were auditioned. An audition took its library folder's volume, so a file reached through a folder link or Finder alias on another drive took the library's drive; and the report neither stated its session period nor counted requests that never played. Each audition is now attributed to its file's own volume, every request is counted, and the session start is stated | Which explanation applied in the 21:06:48 session, from that report's Volumes and Folder walks tables (no new test); independent review |
| SV-R39 | Waveform envelope precision | Confirmed defects (minor), corrected | Quantisation allowed a stored minimum up to 0.001 step above its samples; column edges read whole blocks of up to a quarter column, so a boundary transient showed in two columns; NaN and infinite samples were undefined. Now exact containment, edges refined to the finest block, non-finite samples handled (waveform/2) | Independent review |
| SV-R40 | Malformed waveform cache robustness | Confirmed defects, corrected | A cache entry whose block count overflowed its byte size was accepted and drawing it read past the data (SEGV under ASan); a cache read error had no handler on the worker thread; a damaged cache file disabled the disk cache for good. Now a checksummed, fully validated format; bad entries made again; read and write errors survived; a damaged file set aside and replaced | Independent review |
| SV-R41 | Explicit octave evidence and conflict detection | Confirmed defects, corrected | A written octave was dropped whenever a pitch was measured, and conflicts compared pitch classes only. Now explicit evidence (sampler metadata, a written octave) is always recorded and comes first; names in the other octave convention are recognised by the measurement; octave conflicts are detected and described with each source's value | Owner check (testing guide §18); independent review |
| Waveform failure | One waveform generation failure in the owner's session | Cause not established (no reason was recorded); instrumentation and corrections | The report did not record why. Now failures are counted by reason; files whose analysis already failed are not decoded again to draw them; passing failures are retried; reads that end early are not cached | The owner's next report (by reason) |
| SV-R42 | External SSD library shows 3 of its many files; rescan "0 new, 0 failures, 3 unchanged, about 0 s" | **Closed for owner acceptance**: the owner confirmed the folder holds only three audio files (an oversight, not a discovery defect) | Investigating it found real discovery defects, corrected and kept: the walk ended at the first folder error other than "permission denied" and reported the scan as finished; folders refused with "permission denied" were skipped silently; files with no extension, folder links and Finder aliases were never seen; read errors were never retried. Library Health › Folder walk and the report show every folder not read and every file left out | Independent review of the corrections. No further external-SSD testing unless a regression is introduced |
| SV-R43 | Global search across libraries | Existed but hidden; made explicit | The "all libraries" view was the launch default but reachable only through the Browse tab or by clicking the selected sidebar item again. Now: **All Samples** at the top of the sidebar with the combined count, a scope selector beside the search field (All libraries / This library / This folder), and Library › Show All Samples | Owner check (testing guide §17) |
| SV-R44 | Files found through a Finder alias are opened by a path that cannot be opened | Defect, reproduced by tests; **corrected** (D-30, migration 0008, ADR-0010) | One resolver (`SamplePaths`, database only) opens every file by its real path; aliases and links are recorded per library and re-resolved in the background when volumes change (eject and reconnect need no rescan); unavailable targets keep their files as unavailable, never missing; no file reached twice | Owner check (testing guide §20); independent review |
| Menu | Metadata field menu hard to discover | Usability defect, corrected | A visible ••• control beside each classification field opens the Clear / Reset / Undo / Redo menu; right-click kept | Owner check (section 16) |

---

## SV-R01: minimum macOS compatibility

**Finding.** Building with a macOS 13 deployment target on a newer macOS does not show that the app runs on macOS 13.

**Technical response.** Agreed. Three things can break on an older OS: a call to an API that does not exist there, a library linked from the build machine, and behaviour that differs at runtime. The first two can be checked statically; the third needs a run on macOS 13.

**Corrective actions done.**
- `-Werror=unguarded-availability-new` on every SONIC-VAULT source file on Apple platforms (libraries, tools, tests and the app's own sources; JUCE's module sources are excluded because JUCE guards its own calls). Using an API newer than macOS 13 without an availability check now fails the build (commit `ff39b30`, `634263e`).
- `tools/ci/check_macos_compat.sh` runs in CI on the app, `svault`, `sv_tests` and `sv_dsp_report`: every binary must declare `minos 13.0`, and every linked library must be a system library or bundled. CI run 46489004336: all four PASS, minos 13.0, only system frameworks and `libc++`/`libSystem` linked.
- Earlier Phase 1 fix: `std::from_chars`/`to_chars` for `double`, unavailable before macOS 13.3, was replaced (commit `cfad101`).

**Evidence.** Static only (CI, GitHub `macos-latest`, macOS 26.7, Xcode 26.6).

**Remaining.** A run on macOS 13. GitHub no longer offers macOS 13 runners. Options for the owner (D-22): run the test build on a Mac that still has macOS 13; or a macOS 13 virtual machine on the reference Mac (Apple Silicon Macs can run older macOS guests with UTM or Parallels, from an Apple installer); or accept static evidence until Phase 7. Status: **outstanding**, not claimed.

**Noted while checking.** JUCE links WebKit, DiscRecording, Metal and CoreAudioKit into the app even though the web browser component is disabled (`JUCE_WEB_BROWSER=0`) and no networking code is used. They are system frameworks present on macOS 13. Linking is not use, but it is recorded here for the privacy review.

## SV-R02: malformed audio file isolation

**Finding.** Decoding untrusted files in-process means a decoder crash could take the app down; investigate isolation earlier than Phase 4; resource limits; recovery; no database corruption or collection loss.

**Technical response.** The database cannot be corrupted by a crash because every write is an SQLite transaction in WAL mode, and collections are separate tables the scanner never writes. What a crash can do is end the session. Resource limits stop the predictable failures (absurd headers, huge allocations); only a separate process contains a genuine decoder bug such as a buffer overrun. That process is ADR-0006's analysis worker. It does not depend on machine learning, so it can come before Phase 4.

**Corrective actions done** (commit `d160425`):
- Header plausibility checks before decoding: sample rate 1 kHz to 768 kHz, 1 to 32 channels; files over one hour are not decoded and are marked `unsupported` with the reason `too_long` (not `corrupt`). **Superseded by SV-R14:** the one-hour limit rejected 243 valid long recordings in the owner's library; the limit is now 24 hours plus a check that a decoder cannot produce more audio than the file's size allows (E-24 supersedes E-16).
- A 20-file malformed corpus (empty, header only, zero and huge channel counts, zero and absurd rates, a data chunk claiming 2 GB, 7-bit and 64-bit integer PCM, oversized format chunk, unknown codec, garbage FLAC/Ogg/MP3/AIFF, noise with valid extensions, truncated FLAC/MP3/Ogg) runs through every decoder: none crashes, none hangs, all fail cleanly or decode valid audio.
- A scan over the malformed corpus records each failure and leaves the database and collections intact.
- **Crash test:** a child process is killed with SIGKILL after 40 files have been analysed. The database then passes the integrity check, all 50 collection items are intact, and a rescan completes all 300 files.

**Evidence.** Tests `Malformed files fail cleanly in every decoder (SV-R02)`, `A scan over malformed files records them…`, `Killing the process mid-scan leaves the database consistent and collections intact (SV-R02)` pass on Linux (with AddressSanitizer and UBSan in CI) and macOS. The kill test is POSIX-only and does not run on Windows.

**Remaining (proposed corrective action).** Move decoding and analysis into a helper process in **Phase 2**: the app sends a path, the helper decodes and analyses, and a crash or timeout marks that one file `quarantined` and the scan continues with a new helper. Contract tests: a file that crashes the decoder (a test-only "crash" codec) is quarantined and the scan finishes. Cost: about one week; it also prepares Phase 4 inference.

## SV-R03: database contention

**Finding.** The 5-second SQLite busy timeout could block the interface; show that scans and writes cannot block the GUI for unacceptable periods; stress-test scanning, editing, cancellation and backup together.

**Technical response.** The busy timeout is an upper bound, not a typical wait. An edit waits for the scanner's current write transaction to finish. The risk is therefore long write transactions.

**Corrective actions done** (commit `d160425`):
- The scanner commits at most 16 files per transaction (it was 64), which supersedes E-06's batch size (E-14).
- New stress test: two analysis threads scanning 300 files while another thread edits ratings, tags and user values as fast as it can, while scans are cancelled and restarted and a backup runs. It checks database integrity and the backup's integrity afterwards.

**Evidence.** Linux sandbox (2 vCPU), three runs: about 2,100 edits per run; median wait 0.05 ms; 99th percentile 33.6 to 53.6 ms; worst 58 to 80 ms. Before the change the 99th percentile was 53.5 ms. The test fails if the worst wait exceeds 1 s or the 99th percentile exceeds 250 ms.

**Assessment.** On a 2-vCPU sandbox under deliberately extreme contention, single edits still occasionally wait longer than the 50 ms stall budget. In the app these edits run on the message thread. This is an open **risk**, not yet seen in the app.

**Remaining (proposed corrective action).** In **Phase 2**, user edits go through an asynchronous write queue on its own thread: the interface updates at once and the database write follows, so the message thread never waits on SQLite. This fits the undo journal (F-06), which needs one place where every edit passes. Meanwhile the app's health and engineering report measures message-thread gaps during real scans on the reference Mac.

## SV-R04: pitch detection accuracy

**Finding.** Pitch validation covers sine waves only; add detuned Reese, FM, sub, missing fundamental, distorted, pitch envelopes, saw stacks, vibrato, short samples, chords, noise and percussion; measure octave errors, pitch-class accuracy, confidence reliability and false tonal results.

**Corrective actions done** (commit `7777656`). `sv_dsp_report` now generates each case analytically and reports what the production detector says. These rows are a **characterisation**, not a gate: no acceptance thresholds exist until D-16's targets are reviewed.

**Evidence** (Linux sandbox; the same report runs in CI on macOS, Windows and Linux):

| Case | Reference | Measured | Outcome |
|---|---|---|---|
| Detuned Reese, 2 saws ±10 ct, 46.25 Hz | 46.25 Hz | 46.00 Hz, confidence 0.98, stability gate failed | no pitch reported |
| Detuned Reese, 55 Hz | 55.00 Hz | 54.73 Hz | correct pitch class |
| Detuned Reese, 73.42 Hz | 73.42 Hz | 73.06 Hz | correct |
| FM bass (ratio 1, index 2), 55 Hz | 55.00 Hz | 55.00 Hz | correct |
| Sub bass 41.2 Hz, 0.3 s | 41.20 Hz | 41.20 Hz | correct |
| Missing fundamental (harmonics 2–6 of 110 Hz) | 110 Hz | 110.00 Hz | correct |
| Distorted bass, tanh(4·saw), 55 Hz | 55.00 Hz | 55.00 Hz | correct |
| Supersaw, 7 saws ±20 ct, 110 Hz | 110 Hz | 109.97 Hz | correct |
| Short sine 220 Hz, 60 ms | 220 Hz | none (too short) | no pitch reported |
| 808 drop 150 → 50 Hz | 50 Hz | none (atonal gate) | no pitch reported |
| Vibrato 220 Hz, ±30 ct at 5.5 Hz | 220 Hz | 218.3 Hz (−13 ct), confidence 0.99 | correct pitch class |
| Chord C–E–G | not tonal | 65.5 Hz, confidence 0.99 | **false tonal** |
| Snare, closed hi-hat, white noise | not tonal | none | correctly not tonal |

Summary: pitch class correct 8 of 11 tonal cases; octave errors 0 of 11; false tonal 1 of 4 non-tonal cases. The three misses are refusals (the gates declined to report), not wrong notes.

**Assessment.** The chord result is a confirmed weakness: a C major triad is reported as C2 (65.5 Hz is the common subharmonic), with high confidence, so confidence is not reliable for polyphonic material. The 808 drop and the 46 Hz Reese are reported as "no pitch", which is safe but unhelpful for bass work.

**Remaining.** In **Phase 4**: pYIN with a polyphony check (harmonic-template or spectral-peak count) so chords are labelled "chord / not single pitch"; the settled-pitch estimate for pitch drops (the tail after the envelope) as a separate field; acceptance thresholds agreed under D-16; the same corpus extended with real samples from the D-14 reference set. Until then the inspector shows the gate result, and the filename note keeps precedence when the signal is unreliable (E-07).

## SV-R05: resampling validation

**Finding.** Test several ratios, passband, stopband, near-Nyquist, imaging, aliasing, impulse response, transients and stereo.

**Corrective actions done** (commit `7777656`). For seven ratios (44.1→48, 48→44.1, 96→48, 48→96, 22.05→44.1, 88.2→44.1, 44.1→88.2 kHz) the report measures the production resampler (r8brain, 24-bit profile) against analytic tones.

**Evidence** (Linux sandbox; also run in CI on three platforms):
- Passband ripple 20 Hz to 0.45 × the lower rate: 0.00000 dB at every ratio (limit 0.01 dB).
- Worst residual of distortion, imaging and noise against the analytic tone: −150.4 to −153.8 dB (limit −100 dB).
- Stopband, downsampling only (tones between the new and old Nyquist must vanish): −154.4 to −157.1 dB (limit −100 dB). This is the aliasing test.
- Impulse peak position after latency removal: 0.00 samples (limit 1).
- Step response overshoot: 6.02 % (informative; Gibbs ringing of a band-limited step).
- Stereo: identical channels stay bit-identical.

The limits are provisional (D-16 asks for review against measurements).

**Remaining.** Transient preservation with real drum hits (onset smearing in milliseconds) and the DSP-Lab profile run arrive with the renderer in **Phase 3** (D-16), when the same resampler is used for repitching.

## SV-R06: real-time audio safety

**Finding.** Show safe real-time execution: allocation, blocking operations, ownership, rapid switching, concurrent loading, device changes, cancellation. Counting allocations does not show the absence of blocking locks.

**Technical response.** Agreed, and the review found a real defect: when the interface stopped collecting retired clips (for example while a modal dialog was open), the audio thread's 1,024-slot retire queue could fill and the audio thread would then release the last reference to a clip, freeing memory on the audio thread.

**Corrective actions done** (commit `aec9fc8`):
- **Defect fixed:** clips the audio thread replaces go to the retire queue, then to a 256-slot overflow array the audio thread re-queues from later; only if both are full (more than 1,280 sounds started without the interface collecting once) does the engine keep the old clip referenced instead of freeing it.
- **Blocking detection:** the callback must not touch files or the database. Both go through system calls that block (SQLite takes mutexes and reads and writes files), so in the Linux test build `pthread_mutex_lock`, condition-variable waits (`pthread_cond_wait`, `timedwait`, `clockwait`), `sem_wait`, `nanosleep`, `clock_nanosleep`, `read`, `write`, `open` and `fopen` are interposed. Inside a real-time scope each call is counted, and the tests require zero. A self-test proves the hooks fire.
- New tests: 1,200 rapid switches without the interface collecting (zero frees on the audio thread); device restart (prepare while stopped), stop-then-play in one block, and a clip loading on the loader thread during playback.

**Evidence.** `[rt]` tests pass on Linux (hooks active), and the allocation and free counts pass on macOS and Windows.

**Remaining.**
- On macOS and Windows only allocations and frees are counted, because symbol interposition of system calls is a Linux (ELF) technique. A ThreadSanitizer job and a macOS run under Instruments' "System Trace" are planned for Phase 3, when the engine gains repitching and MIDI.
- Lock-free does not mean bounded time; worst-case callback time is measured in the health and engineering report via the device's CPU figure only. A per-callback timing histogram is a Phase 3 item.

## SV-R07: sample pack identification

**Finding.** Implement or formally schedule pack detection; use contextual metadata; keep uncertain assignments as suggestions.

**Response: scheduled for Phase 2** (roadmap). Design:
- Evidence sources: pack information the user enters or confirms (always strongest), the folder that a vendor's pack usually forms (a top-level folder under a library root, or a folder containing `Drums/`, `Loops/`, `One Shots/`-style children), vendor and pack names in folder names, embedded metadata (`INFO`/`LIST` chunks, ID3 album and artist), a recurring filename prefix (`TGJ_Kick_01`), and shared licence files (`License.pdf`, `EULA.txt`) in a folder.
- Each source becomes an assertion with a confidence, exactly like category evidence (E-07). A pack assignment below the confidence threshold stays a **suggestion** that the user accepts or rejects; accepted and rejected assignments are never overwritten (I-7).
- The `packs` table and `sample_files.pack_id` already exist (schema 0001).
- Tests: generated libraries with known pack layouts, nested packs, packs split across folders, and deliberately misleading names.
- It feeds F-23 (source and licence metadata), genre evidence (D-13) and the "pack:" search field.

## SV-R08: workspace customisation

**Finding.** Keep resizable panels, collapsible panels, saved workspace layouts and adjustable density; do not permanently substitute fixed sizes.

**Corrective actions done** (commit `634263e`):
- The sidebar, inspector and module rack resize by dragging the gaps between panels, and hide or show by double-clicking a gap or from the View menu. Sizes are limited relative to the theme's sizes (sidebar 0.7–1.8×, inspector 0.85–1.7×, rack 0.6–1.6×), and the browser keeps at least 420 × 240 px, so panels give way in small windows.
- Sizes, visibility, window position, browser view, audition volume and note naming are saved in `settings.xml` in the app data folder.
- The screenshot mode renders three non-default layouts (`--layouts`) so the layout code is exercised in CI. These are not baselines.

**Remaining.** Named, saved workspace layouts and interface density (compact, standard, comfortable, scaled through the theme's size tokens) are scheduled for **Phase 2**. Requirement R-11.6 stays Partial until then.

## SV-R09: DAW drag-and-drop

**Finding.** Test external drag-and-drop with real DAWs; distinguish DAWs that copy from those that reference; keep rendered files where needed.

**Response.** Phase 1 drags original files only (a file URL), so nothing is rendered and nothing can be deleted from under a DAW. Rendered drag-out arrives with the renderer and D-10's permanent render store in Phase 3.

**Corrective actions done.** The testing guide ([TESTING-ON-YOUR-MAC.md](../phase-1/TESTING-ON-YOUR-MAC.md)) has a matrix the owner can fill in for the DAWs he uses: does the drop work, does the DAW copy the file into the project or reference it in place, and does a moved original break the project.

**Remaining.** Owner results for originals (optional in Phase 1); the full matrix with rendered files in Phase 3 and again for kits in Phase 6 (F-20).

## SV-R10: library scanning performance

**Finding.** Profile on the reference Mac: throughput, CPU, memory, external SSD, UI responsiveness, search during scanning, audition latency; investigate streaming work queues before 1M.

**Corrective actions done** (commits `b3fdfd1`, `634263e`): the app measures all of these itself during normal use, and **Help › Export Health and Engineering Report** writes them to a Markdown and a JSON file. It covers files/s and MB/s per scan, the app's CPU time and peak memory, message-thread gaps while scanning, every search's latency (idle and during scans), selection-to-first-audio-block latency plus the device's reported output latency, and a search benchmark on the user's own database (**Help › Run Performance Check**). The report contains counts and timings only, no names or paths. CI runs the whole path headlessly (`--evidence-selftest`) on macOS and Linux.

**Evidence so far.** GitHub macOS VM, 5,000 generated short WAV files: 81 files/s, 6.2 MB/s (run 46473694234). Not the reference Mac, not real files, not an external SSD.

**Remaining.** The owner runs the guide on the reference Mac with a real library (ideally once on the internal disk and once on the external SSD). Streaming the scan work list (KI-14) before the 1M benchmark stays in **Phase 5**.

## SV-R11: source file protection

**Finding.** Extend protection tests to every relevant function; non-destructive operations must not write source metadata or extended attributes; Finder tags need their own tests.

**Corrective actions done** (commit `d160425`): the INV-01 fixture now records, for every source file, the SHA-256 of its bytes, its modification time **and every extended attribute (name and value hash)**. A pre-existing extended attribute is seeded on one file to prove it survives. The test covers registration, a first scan, a full rescan, user edits (which live in the database) and **audition loading** (decode and conversion through the clip loader).

**Evidence.** Passes on macOS, Windows (hashes and times; Windows has no extended attributes) and Linux.

**Remaining.** The same fixture is added to each new operation as it is built: virtual sample creation (Phase 2), editing and rendering (Phase 3), batch processing and export (Phases 2 and 6), physical file operations (only through `sv_files`, with their own confirmation tests). Finder tag synchronisation (F-43) gets separate tests that check the audio hash is unchanged and that only the intended tag attribute changed.

## SV-R12: loudness measurement convention

**Finding.** Document the dual-mono convention, distinguish it from single-channel loudness, and report "unavailable" when a sound is too short.

**The convention.** SONIC-VAULT measures loudness with ITU-R BS.1770-4 (via libebur128). A **mono file is measured as dual mono**: the one channel is treated as if it were sent to both left and right, so it is weighted twice. A mono file therefore reads **3.01 dB higher** than a single-channel measurement of the same samples would, and the same sound stored as mono or as identical-channel stereo reads the same. This matches how a mono sample sounds when played centred through a stereo system, which is how producers audition. Stereo files use the standard left/right weights; files with more channels use libebur128's default channel weights. DSP-P1-04 in the DSP report checks the convention: a mono −23 dBFS tone at 1 kHz reads −23.0 LUFS, the same as the stereo reference.

**Short sounds.** Integrated loudness needs at least one 400 ms gating block.
- Under 400 ms: integrated loudness is **not computed** (stored as NULL). The inspector shows "unavailable (under 400 ms)". Max momentary loudness is still reported where measurable, and is the better figure for one-shots.
- 400 ms to 3 s: integrated loudness is reported, with the note "under 3 s: few gating blocks".

**Corrective actions done** (commits `d160425`, `b3fdfd1`): each sample stores its convention (`BS.1770-4, dual mono`, `stereo` or `multichannel`) and the short-sound note in `sample_features.extra_json`; `svault info` prints both; the inspector shows "unavailable" instead of a number for sounds under 400 ms. A test checks both notes and the NULL value.

**Remaining.** Showing the convention as extra rows in the inspector's Analysis tab would change the approved layout, so it is proposed to the owner first (D-23).

---

# Findings from the owner's real-world testing (SV-R13 to SV-R19)

Owner's test of build `85407a4` (30 November 2026): 10,255 files, 9,986 analysed, 26 unreadable, 243 unsupported, 1,790 reported as clipped; selection to first audio block median 8.3 ms, p95 86.4 ms, maximum 1,454 ms. The owner's files were not read or copied for this work: every reproduction below uses generated audio, and where the owner's folder names were needed they are assumed and say so. Each entry gives the eight items the owner asked for.

Corrective commits on `phase-1/core-library`: `913e0f6` (migration 0003, content-type classifier), `b4f7739` (decoding), `95d71c4` (clipping), `582b913` (audition loading), `465e544` (library management, scanner, search), `eafe245` (your content type wins), `c775b33` (Library Health window and interface), `e2bbac8` (backup before removal), `dcb5099` (reproduction scripts).

**Reproduction run** (Linux sandbox, `tools/repro/sv_r13_r16_fixtures.py` then `svault add-library`, `scan`, and `tools/repro/sv_r13_r16_report.py`), the same six generated files scanned by the previous build and by this one:

| File (folder assumed) | `85407a4` | This build |
|---|---|---|
| Jungle / Big Vern - Big Bass EP / Big Vern - Big Bass.wav (330 s) | analysed; categories bass, electric piano, bass loop | analysed; **track**; no categories |
| Hard and Pure - Jungle Fever EP / Hard and Pure - Jungle Fever.wav (360 s) | analysed; electric piano | **track**; no categories |
| Tango / Future Followers EP (1995) / 02 Tango - Future Followers.wav (410 s) | analysed; electric piano | **track**; no categories |
| Vinyl Rips / One_A_One_Sound_-_The_Tip_Off.wav (300 s) | analysed; texture | **track**; no categories |
| Bass / Sub_40Hz_Normalised.wav (1 s, peak at full scale) | 360 "clipped" samples | 0; **full_scale_peak** (not a warning) |
| Field / Field recording 61 min.wav | **unsupported**, `too_long` | analysed; **long_recording** |

## SV-R13: complete tracks classified as instrument samples

1. **Reproduction status.** Reproduced with generated audio under the reported names (table above): the previous build gave exactly the reported results (Bass, Electric piano, Electric piano, Texture). The owner's actual folder names were not seen; release folders such as "… EP" and "Vinyl Rips" are assumed.
2. **Root cause (confirmed).** The name parser treated every word in the file and folder names as sample vocabulary. "EP" (extended play) is a synonym of electric piano, "LP" of loop, "vinyl" of texture (as in "vinyl crackle"), and title words such as "Bass" became categories. Nothing distinguished a complete track from a sample, and duration was not considered.
3. **Source files and functions.** `modules/sv_library/src/NameParser.cpp` (`parseName`: release words from folders); `modules/sv_library/src/ContentType.cpp` (new: `classifyContent`, `looksLikeTrackTitle`, `folderLooksLikeRelease`); `modules/sv_library/src/Resolve.cpp` (`resolveSample`: no labels from titles for music); `modules/sv_library/src/Scanner.cpp` (`analyseOne`, `store`); `modules/sv_library/src/Libraries.cpp` (`setLibraryPurpose`, `reclassifyContent`, `setUserContentType`); `modules/sv_search/src/Search.cpp` (music filter, words "tracks", "mixes", "reference"); `schema/migrations/0003_content_type_and_library_management.sql`; `schema/taxonomy.json` (texture synonyms).
4. **Correction.** Every file gets a content type: one-shot, loop, break, multisample, **track**, **DJ mix**, **long recording** or unknown, with a confidence and a plain reason. Rules, in order (no audio model, nothing from Phase 4):
   - Library purpose, chosen when a folder is added and changeable from the library's right-click menu: *samples*, *reference music* (everything is a track, or a DJ mix from 20 minutes) or *mixed*.
   - 20 minutes or longer: DJ mix when named like a mix or release, otherwise long recording.
   - 90 seconds or longer, with no strong sample cue: track when named "Artist - Title" (underscores count as spaces; a "(… Mix)" or "feat." suffix also counts) and in a release folder, a mixed library, or without tempo or note naming; or in a release folder without sample naming. Release folders: EP, LP, Album, Single, Vinyl, Rips, Tracks, Tunes, Music, Mixes, Tape packs, or a year in brackets.
   - Strong sample cues veto "track": embedded sample metadata (`smpl`, `acid`, `inst`), and loop or one-shot words in the name.
   - Otherwise sample types: break, loop, one-shot (named, or under 3 s), loop (tempo in the name and under 90 s), multisample.
   - Music (track, DJ mix, long recording) gets **no** instrument, character, tempo, key or root-note labels from its title; genres come only from folders. Single "EP", "LP" and "Vinyl" in folder names are release words, not instruments or loops (they still count in file names, for example `Rhodes_EP_C3`). Texture synonyms are now "crackle", "vinyl crackle", "vinyl noise", "vinyl hiss".
   - Searches leave music out unless you browse its library or a collection, or search for "tracks", "mixes" or "reference". Disabled libraries are left out unless browsed.
   - Your own type (right-click a sample › Content Type) wins over the automatic one in search, rescans and reclassification, and re-resolves labels at once.
   - The previous build's files are classified at first start (existing rows have no content type) and when the purpose changes; the next scan re-analyses everything anyway (analysis version `features/1.1.0`).
5. **Regression tests.** `Complete tracks are classified as tracks, not as instruments (SV-R13)` (the four reported names, mixes, long recordings, samples that must stay samples, embedded metadata, reference purpose); `Release words in folder names are not instruments or loops (SV-R13)`; `Tracks get no labels from their titles, are left out of sample searches, and follow the library purpose (SV-R13)` (real scan, search exclusion, "tracks" query, browsing, purpose switching both ways, your type re-labelling at once and surviving a full rescan).
6. **Validation methodology.** Unit tests on the rules; a scan of generated files under the reported names before and after (table above). Acceptance needs the owner's library: rescan, then check the four reported tracks (Info tab Format line shows ", track") and search "bass" and "piano" for music that should not appear. Content-type counts are in Library Health › Overview and in the report. This is implementation evidence, not independent validation.
7. **Phase allocation.** Phase 1 (done). Audio-based content classification may refine this in Phase 4 but nothing here depends on it.
8. **Resolution status.** Corrected; awaiting owner verification on his library. Limitation: a long sample with an "Artist - Title" name in a mixed library is classified as a track; right-click › Content Type corrects it.

### Round 4: reopened (owner re-test of `d57332e`)

The owner's screenshot of `d57332e` showed seven complete tracks still carrying instrument categories, among them Nachtbraker – Woke (307.25 s) with a folder-derived Electric piano at 49 % from a release folder containing "EP", while a scan was still running.

1. **Reproduction status.** **Reproduced**, from a database written by the first test build's own code, not a new one. `tools/repro/legacy_fixture_85407a4.cpp`, compiled against `85407a4`'s libraries (`tools/repro/make_legacy_fixture.sh`), scans generated tones under the seven reported names in release-style folders (folder names assumed, for example "Nachtbraker - Woke EP", "Future Followers EP (1995)", "… (Vinyl)"), three ordinary samples and two broken files. The same generated audio and folders were also taken through `d57332e` (`tools/repro/round4_fixtures.py`, `round4_report.py`). Results:

   | State | Seven tracks: content type | Seven tracks: categories |
   |---|---|---|
   | A. `85407a4` after its scan | (no content type) | Electric piano (folder, 0.49) ×3, Texture (folder, 0.49), Bass and Bass loop, Drum loop |
   | B. `d57332e` at first start, scan not yet run (a partially migrated library) | track ×7 | Unchanged from A |
   | C. `d57332e` after a **completed** full rescan | track ×7 | Unchanged from A; 21 pieces of `name-parser/1.0` evidence still live beside 14 from `name-parser/1.1` |
   | B′, C′. Round 4 build on copies of B and C, metadata pass only (no audio decoded) | track ×7 | **None**; samples keep theirs (Reese, Kick, Rhodes) |
   | B″, C″. Then a full scan | track ×7 | None; every file re-measured with current versions |

   "DJ Nut Nut – Special Dedication: Top" was **not** reproduced: with the assumed folder names that track had no category in state A. The real folder name is not known; any category given by `name-parser/1.0` follows the mechanism below.
2. **Root cause (confirmed by reproduction).** `resolveSample` superseded a file's earlier automatic evidence only where its producer **equalled the current version** (`producer IN (name-parser/1.1, embedded/…, features/1.1.0)` in `d57332e`). When round 3 raised the parser to `name-parser/1.1`, every `name-parser/1.0` assertion stayed live through the reclassification at first start, purpose changes and full rescans. Labels are resolved from all live evidence, so the first build's folder-derived Electric piano (0.49) kept winning on tracks that the new parser correctly gave nothing. Round 3's tests used new databases, which never contain evidence from an older version, so they could not see it. The owner's eight questions:
   1. *Old filename and folder assertions remain*: **yes; this is the cause** (state C).
   2. *Classifications invalidated when the algorithm changes*: **no**. Same cause; there was also no record of which version produced a result (SV-R22).
   3. *Content-type migration applied to existing records*: **yes**, all seven became "track" at first start (state B). Not the cause.
   4. *Changing library purpose re-resolves evidence*: it calls `resolveSample` (`setLibraryPurpose` → `reclassifyContent`), so it ran but **inherited the same defect**. Established from the source; not separately reproduced.
   5. *Stale evidence visible while re-analysis is pending*: **yes**, the build had no way to mark a result as outdated. But it was not the cause here: a completed rescan left the labels in place (state C).
   6. *Display and search follow the content type*: the browser and inspector show the stored labels, so they showed the stale ones. Ordinary searches already excluded files typed "track" in states B and C.
   7. *User edits confused with automatic results*: **no**. The stale labels have source `folder` or `filename` and producer `name-parser/1.0`; your own labels (`user_override`, `user_confirmed`) are never superseded. The regression test carries user edits from the first build and checks they survive.
   8. *Browser showing cached metadata*: **no**. What was shown matched the database rows in states B and C.
3. **Source files and functions.** `modules/sv_library/src/Resolve.cpp` (`resolveSample`, the supersession statement); `modules/sv_library/src/Stages.cpp` (new: `updateMetadata`, `outdatedMetadataCount`, `stageStatuses`); `modules/sv_library/src/Scanner.cpp` (metadata pass before discovery); `modules/sv_library/src/ContentType.cpp` (`classifyContent`, content-type/2.0); `modules/sv_search/src/Search.cpp` (music filter); `app/gui/AppModel.cpp` (status text "Updating classifications N of M"); `schema/migrations/0004_analysis_stages.sql`; `tools/svault/main.cpp` (`reclassify`).
4. **Correction.**
   - Automatic evidence is superseded **by producer family, whatever its version** (`name-parser/*`, `features/*`, `embedded/*`). Your own assertions and any other producer (future models) are not touched (E-31).
   - **Metadata-only reclassification**: names, folders, content types and labels, with **no audio decoded**, 16 files per transaction. The stage versions are written with each file's labels, so a cancelled or interrupted run resumes where it stopped (E-32). It runs automatically at the start of a scan whenever a filename, folder or content-type version is out of date, so the round 4 build does it at first start. Progress shows in the status bar as "Updating classifications N of M". For 10,255 files it is expected to take seconds to a few minutes; that has not been measured on your Mac.
   - Content type follows your Q3 answer (content-type/2.0, E-35). Duration is supporting evidence only. A DJ mix needs mix naming and the length of one: 20 minutes or longer, or in a reference library 10 minutes or longer or not yet known. "(Original Mix)" is a track version, not a mix. Intros and interludes are recognised. Long ambient, drone, field and synthesiser recordings are source material (long recording), not music. Where the evidence is not enough, the type is unknown. In a **reference library**, anything you have not set to a sample type is treated as music for labels and search, even where its automatic type is unknown. Your own type always wins.
5. **Regression tests.** `Upgrading a library made by the first test build removes stale classifications and keeps user edits (SV-R13, SV-R22)` (`tests/unit/test_upgrade.cpp`). It starts from `tests/fixtures/legacy/library-85407a4.sqlite`, written by `85407a4`'s code, and checks:
   - The defect as you saw it is present (folder Electric piano 0.49).
   - Results are reported outdated before anything is redone.
   - The metadata pass alone removes every stale category from the tracks.
   - User edits from the first build survive: a confirmed category on a track, a locked root note, rating, notes, a rejected label.
   - Samples keep their labels.
   - "piano", "bass", "drum", "texture" and "top" return no tracks, and "tracks" returns all seven.

   With the previous supersession rule restored, the test fails at four checks. `An interrupted reclassification resumes …` covers cancellation and resumption. Round 3's content-type tests still pass under the new rules.
6. **Validation methodology.** Reproduction from databases made by both earlier builds (above), and the legacy-fixture tests in CI on macOS, Windows and Linux. Acceptance: the owner's library after the automatic update (testing guide §14). This is implementation evidence, not independent validation.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected and reproduced as corrected on the fixtures; **awaiting owner re-test**. Open: "Top" on DJ Nut Nut was not reproduced; the re-test shows whether it has gone.

### Round 5: verified by the owner (re-test of `aa4cf52`)

The owner reports six of the complete tracks reading "Automatic: Track". "Top" on DJ Nut Nut – Special Dedication was a category stored as **his own assignment** (`user_override`), so it was kept, as it must be (user data wins, rule 4). It was not left over from automatic analysis. **Recorded as verified for the reported examples.** This is owner verification on his library, not implementation evidence.

- Removing his own "Top" needs reset or clear, which this build did not have; that is SV-R24.
- Search exclusion stays a **separate acceptance item**: that ordinary sample searches ("bass", "piano", "drum", "top") return no complete music on his library has not been reported yet. The fixture tests from round 4 still pass; SV-R28's test adds the Review list. Acceptance register, item A-13.

## SV-R14: decoding failures and unsupported files

1. **Reproduction status.** The 243 "unsupported": reproduced (a 61-minute generated recording is `unsupported`, `too_long` in the previous build, table above). The 26 "unreadable": **not reproduced**, because their files and reasons are not available; the previous build stored only generic codes (`decode_open`, `bad_format`, `empty`).
2. **Root cause.** 243: **confirmed** from the code at `85407a4`: the only path that set `unsupported` was the one-hour limit added for SV-R02 (E-16), so all 243 had error `too_long`. They are files longer than an hour, or (not distinguishable then) streams that decoded past an hour. The 26: **suspected**: formats chosen by extension (a different format inside a `.wav`), compressed WAV or AIFC codecs the portable decoders lack, cloud placeholders, truncated or damaged headers.
3. **Source files and functions.** `modules/sv_audio_io/src/Readers.cpp` (`sniffContainer`, `isCloudPlaceholder`, `diagnoseHeader`, `openRobust`, `openFile`, `WavReader::open`); `modules/sv_audio_io/include/sv/audio_io/AudioReader.h` (`OpenFailure`); `modules/sv_library/src/Scanner.cpp` (`analyseOne`: placeholder check, plausibility limit, status mapping, truncation warning); `modules/sv_library/include/sv/library/Library.h` (`ScanOptions::maxDurationSeconds`); migration 0003 (resets `too_long` rows).
4. **Correction.**
   - Long files: the limit is 24 hours, plus a check that a decoder cannot produce more than 256 samples per byte of file (a malformed stream that would decode forever is stopped as `decode_error`, not reported as long). Migration 0003 sets the 243 back to "discovered" so the next scan analyses them; most become long recordings or DJ mixes (SV-R13).
   - The format is recognised from the file's first bytes (RIFF/RF64/W64, AIFF/AIFC, FLAC, Ogg, MP3, MP4/M4A, CAF), not the extension.
   - Cloud placeholders (online-only iCloud Drive, Dropbox, OneDrive files) are detected (`SF_DATALESS`) and never read, so a scan does not download them: `unsupported`, "In the cloud, not downloaded to this Mac".
   - On macOS, a WAV or AIFF file the portable decoders refuse is tried again through Core Audio (for example IMA ADPCM AIFC). The decoder used is stored and shown in the Analysis tab ("(fallback)"). The fallback is offered only files whose first bytes show a recognised container (WAV, RF64, W64, AIFF/AIFC, CAF, MP4) and Core Audio's own formats: Core Audio reads almost any bytes as MP3, so offering it everything turned junk into "audio". The first CI run of this round caught that (the SV-R02 malformed-corpus scan test failed on macOS at `c775b33`); corrected in the following commit. That test now also names every malformed file that may be analysed (the truncated streams, a data chunk shorter than declared, and legal but unusual 7-bit and 64-bit integer PCM) and fails if anything else becomes "audio" on any platform; its count threshold was relaxed from 17 to 15 of 20 because the list check is the stricter test.
   - `WavReader` refuses compressed format tags it cannot decode (it used to return silence for MP3-in-WAV).
   - Each failure has a specific reason and detail: cloud placeholder, read error, empty, damaged header, compression not supported (with the codec's name), audio data not decodable, not audio, cut short, impossible format, over 24 hours. `unsupported` = over 24 hours, codec not supported, cloud placeholder, not audio; `corrupt` (shown as decode failures) = the rest.
   - A file shorter than its header says is analysed with the audio it has, and warned about (Library Health › Audio quality warnings).
   - Nothing is converted, repaired or written; only generated fixtures are used in tests.
5. **Regression tests.** `Formats are recognised by content, not extension (SV-R14)`; `Decoder failures say exactly what is wrong; valid but truncated audio is still read (SV-R14)` (MP3 inside `.wav`, truncated, not audio, empty, IMA4 AIFC diagnosis); `Core Audio decodes what the portable decoders cannot (SV-R14, macOS)` (IMA4 AIFC made with `afconvert`; macOS CI only); `Long recordings are analysed, not rejected as unsupported (SV-R14)` (61-minute file). The malformed corpus from SV-R02 still passes.
6. **Validation methodology.** Generated fixtures for each failure class; macOS CI for the Core Audio path. Acceptance: the owner rescans; Library Health › Decode failures and › Unsupported then list every file with its reason, and the privacy-safe export gives counts by reason and extension.
7. **Phase allocation.** Phase 1 (done). Decoding in a separate helper process stays in Phase 2 (SV-R02).
8. **Resolution status.** 243: corrected, awaiting the owner's rescan. 26: diagnosis in place; the cause of each is unknown until the owner's rescan reports it. Formats nothing on macOS can decode remain unsupported.

### Round 4: 26 `decode_open` failures (owner re-test of `d57332e`)

The re-test reported 26 unreadable files (22 WAV, 2 MP3, 2 AIF), all with the generic reason `decode_open`, no Core Audio fallback successes and 0 unsupported (243 corrected).

1. **Reproduction status.** **Reproduced as stale.** In states B and C of SV-R13 (above), the broken files still carried the first build's `decode_open`: `d57332e` kept a failed file's old error until a scan retried it. A completed rescan by `d57332e` did retry them (the MP3 inside a `.wav` then decoded; the cut-short MP3 became `decode_error`). The owner's scan was still running. Neither earlier build recorded which decoder had produced a failure, so a failure from `85407a4` could not be told apart from a new one.
2. **Root cause.** **Confirmed for the mechanism**: `decode_open` is a code only `85407a4` wrote. `d57332e` writes precise codes (`not_audio`, `unsupported_codec`, `truncated`, `decode_error` and others), so all 26 are failures from the first build that had not yet been retried. **Not established for the 26 files themselves**: their real reasons appear only when the round 4 build retries them on your Mac. No Core Audio successes were reported because none of the 26 had been retried with a build that has the fallback.
3. **Source files and functions.** `modules/sv_library/src/Stages.cpp` (decode stage, backfill in `0004_analysis_stages.sql`: a `decode_open` failure is recorded as `decode/1.0`, therefore outdated); `modules/sv_library/src/Scanner.cpp` (outdated failures are retried; failure detail "code: detail; tried: …"); `modules/sv_audio_io/src/Readers.cpp` (`openRobust` records each decoder attempted); `app/gui/AppModel.cpp` (`retryAllFailed`); `app/gui/HealthWindow.cpp` and `app/Main.cpp` (Retry All Failed).
4. **Correction.**
   - Each failure records the decode version that produced it and the decoders tried ("tried: portable wav decoder, then Core Audio"). Failures from an older decode version show as **outdated**, not current, and every scan retries them.
   - **Retry All Failed Files**: in the Library menu and in Library Health. It re-queues every unreadable and unsupported file, now or when the running scan ends. The previous failure stays visible until the retry replaces it.
   - Nothing is converted, repaired, moved or deleted.
5. **Regression tests.** `An interrupted reclassification resumes, and measurements are redone only where their version changed …` (`test_upgrade.cpp`). From the legacy fixture it checks:
   - No `decode_open` remains after a scan.
   - The MP3 inside a `.wav` decodes.
   - The cut-short MP3 fails with a precise reason and a "tried:" list.
   - Its decode and clipping stages read "failed".

   The round 3 SV-R14 tests still pass.
6. **Validation methodology.** Legacy-fixture tests; the owner's Library Health › Decode failures after the automatic update.
7. **Phase allocation.** Phase 1. Decoding in a separate helper process stays in Phase 2 (SV-R02).
8. **Resolution status.** Stale reason corrected and retry added; **the 26 files' real reasons are not yet known**. They come from the re-test, with no extra steps: the first scan retries them.

### Round 5: the remaining six files (owner re-test of `aa4cf52`)

The owner's re-test reports 10,255 indexed, 10,249 analysed, 0 pending, 0 outdated, 0 missing; **2 unreadable** (empty 1, decode error 1) and **4 unsupported** (not audio 4); **20 files decoded by the Core Audio fallback**. The 26 stale `decode_open` failures are gone, with precise reasons for what remains. Recorded as the owner's results.

1. **Reproduction status.** Not applicable: the six files are the owner's and were not seen. The reasons were produced by this build's decoders.
2. **Root cause.** **Not established for any of the six**, and they are **not assumed corrupt**. Each reason records what this build observed:
   - "empty": the decoders found no audio frames (a 0-byte file, or a header with no audio);
   - "decode error": the container was recognised but its audio data could not be decoded by the portable decoders or Core Audio;
   - "not audio": the first bytes match no audio format this build recognises, which is also what an unusual but valid format would look like.
3. **Source files and functions.** `modules/sv_audio_io/src/Readers.cpp` (`diagnoseHeader`, `openRobust`); `modules/sv_library/src/Scanner.cpp` (`analyseOne`); `app/gui/LibraryHealth.cpp` (`reasonFor`).
4. **Correction.**
   - The reason texts no longer give a verdict: "Not recognised as audio by this build", "Audio data not decodable by this build", "No audio frames found (0 bytes, or a header with no audio)". `corrupt` remains only the internal status name and a JSON key in the report; the interface says "unreadable".
   - SV-R25: an unchanged file that failed with this build's decoders is no longer decoded again on every scan. It is retried when the file changes, when the decoders change, on Re-analyse or on Retry.
5. **Regression tests.** `Files that failed with this build's decoders are not decoded again while unchanged (SV-R25)` (`test_scanning.cpp`). The reason texts have no test.
6. **Validation methodology.** **Independent check, by the owner, of each of the six**, with software other than SONIC-VAULT: Library Health › Decode failures and › Unsupported, Reveal in Finder, then Quick Look (Space) and Get Info for the size (testing guide §15). A file that plays in Quick Look but not here is a decoder gap in this build and becomes a defect.
7. **Phase allocation.** Phase 1. Decoding in a separate helper process stays in Phase 2 (SV-R02).
8. **Resolution status.** Diagnosis complete for this build; **independent verification of the six files outstanding**.

## SV-R15: Library Health window

1. **Reproduction status.** Reproduced: the Phase 1 Library Health Report was a fixed-size message box with counts and the 50 most recent errors.
2. **Root cause (confirmed).** Phase 1 shipped the report as a text dialog; there was no list of the files behind the counts and no actions.
3. **Source files and functions.** `app/gui/HealthWindow.h/.cpp` (new: `HealthWindow`, section list, table, details, buttons, export); `app/gui/LibraryHealth.cpp` (new: `AppModel::healthCounts`, `healthEntries`, `healthSummary`, `healthExport`); `app/Main.cpp` (Library menu, self-test checks); `modules/sv_library/src/Health.cpp` (clipping count, SV-R16).
4. **Correction.** Library › Library Health… opens a resizable window. Sections: Overview, Analysis status, Decode failures, Unsupported, Missing, Offline drives, Duplicates, Audio quality warnings, Performance, each with its count. List sections have a summary by reason and extension, a search box (file, folder, library, reason, detail), a table with resizable columns (File, Folder, Library, Reason, Detail; multiple selection; full text in tooltips), a details box with the full path, **Reveal in Finder** (the nearest existing folder if the file or drive is gone), **Retry Analysis** (marks files for the scanner and starts a scan), **Refresh**, and **Export Report…**. The export has counts and reasons only by default; "Include file names and paths" adds library-relative paths after a confirmation. Lists show the first 5,000 entries; the search narrows them. Audio quality warnings: suspected hard clipping, floating-point samples above full scale, files shorter than their header, and a DC offset of at least 0.02 on sounds of one second or longer (shorter sounds such as decaying 808s are not flagged). Performance shows the session's measurements as in the Health and Engineering Report.
5. **Regression tests.** The evidence self-test (`--evidence-selftest`, run by CI on macOS from the build and from the DMG, and on Linux; on Linux it was skipped from round 5 until the closeout, see [CI: the Linux report self-test](#ci-the-linux-report-self-test-had-not-run-since-round-5)) now writes the default health export and fails if it or the evidence report contains any file name, relative path or library name of six characters or more (26 names checked on the showcase library), or if the duplicate list and its count disagree. Review screenshots of the window (`layouts/health-*.png`, not baselines) are produced by the screenshot job. The section queries have no unit tests of their own.
6. **Validation methodology.** Self-test in CI; rendering checked from screenshots; owner use on the real library.
7. **Phase allocation.** Phase 1 (done). Acting on duplicates (keep, hide) belongs with collections in Phase 2; nothing is deleted.
8. **Resolution status.** Implemented; awaiting owner review.

## SV-R16: clipping methodology

1. **Reproduction status.** Reproduced: a generated 40 Hz sine normalised to full scale (an ordinary mastered sub) reported 360 "clipped" samples in the previous build (table above).
2. **Root cause (confirmed).** The previous rule counted every run of two or more samples at or above 0.9999 of full scale. A low-frequency sound normalised to 0 dBFS has several consecutive samples at its crest, so normalised bass, kicks and subs were reported as clipped. The 1,790 count is explained by this rule; how many of them are really clipped is not known.
3. **Source files and functions.** `modules/sv_analysis/src/Analyser.cpp` (`Analyser::add`, `finish`); `modules/sv_analysis/include/sv/analysis/Features.h` (`SourceFormat`, constants, `clipStatus`); `modules/sv_library/src/Scanner.cpp` (source format, clip columns); `modules/sv_library/src/Health.cpp`; `tests/dsp/dsp_report.cpp` (DSP-R16 rows).
4. **Correction.** Documented thresholds (E-25):
   - Full scale: for integer PCM, within 1.5 LSB of the largest code (16-bit: 0.99995); for unknown bit depth, 0.9999.
   - A **flat top** is a run of at least 3 full-scale samples on one channel that is entered or left abruptly: the neighbouring sample is at least max(0.002, 2 LSB) below full scale. A smooth crest that touches full scale is not a flat top.
   - Classes: `none`; `full_scale_peak` (reaches full scale, fewer than 3 flat tops: normal for normalised material, not a warning); `true_peak_over` (true peak above 0 dBTP between samples, not a warning); `suspected_hard_clipping` (3 or more flat tops); `over_full_scale_float` (a floating-point file with samples above 1.0: not clipped in the file, would clip in fixed point); `inconclusive` (a lossy source reaching full scale, where the decoder's output cannot show clipping reliably).
   - Stored per file: class, full-scale sample count, longest run, flat-top count. "Clipped samples" in the Analysis tab now means samples inside flat tops. Health counts only suspected hard clipping and float overs.
   - Warnings only: nothing is normalised or repaired.
5. **Regression tests.** `Clipping: full-scale peaks, true-peak overs and hard clipping are told apart (SV-R16)`; validation signals DSP-R16-1 to DSP-R16-7 in `sv_dsp_report` (all PASS: −0.1 dBFS sine → none; normalised 40 Hz sub → full_scale_peak, longest run 4; sine driven 3× → suspected, 200 flat tops; tanh saturation → none; fs/4 sine at 45° → true_peak_over; float at 1.5 → over_full_scale_float; lossy at full scale → inconclusive).
6. **Validation methodology.** Synthetic signals with a known answer (above); owner listening check of files still flagged after rescanning. DSP-Lab is not used as a reference here because it is read-only and has no clipping profile.
7. **Phase allocation.** Phase 1 (done).
8. **Resolution status.** Corrected; awaiting owner verification. Known limits: soft clipping and limiting below full scale are not detected (DSP-R16-4); audio clipped and then turned down (flat tops below full scale) is not detected; deliberately clipped sounds (hardcore kicks, distorted 808s) are reported as suspected because they are.

### Round 4: 9,009 analysed records with no clipping class (owner re-test of `d57332e`)

The re-test counted Not set 9,009, Full-scale peak 665, Inconclusive 145, True-peak over 101, None 82, Suspected hard clipping 53 (10,055 analysed records; 174 pending).

1. **Reproduction status.** **Reproduced.** In state B of SV-R13, every file analysed by `85407a4` was "analysed" with features `1.0.0` and no clipping class. `d57332e` re-measured such a file only when the scan reached it (it compared `features/1.1.0` with the stored version), and the owner's scan was still running. A completed scan left none unset (state C). So 9,009 is the number of files the running scan had not yet re-measured.
2. **Root cause (confirmed).** Whether a file was "analysed" was one flag on the file. A result from an older method was shown, and counted, exactly as a current one. Nothing said "outdated" or "queued".
3. **Source files and functions.** `modules/sv_library/src/Stages.cpp` (`StageState`, `stageStatuses`, `stageStateLabel`, `outdatedMeasurementCount`); `schema/migrations/0004_analysis_stages.sql` (backfill from what each file was actually measured with); `modules/sv_library/src/Scanner.cpp` (skip only when unchanged **and** every decode stage is current); `modules/sv_analysis/src/Analyser.cpp` (clipping/2.0, dc/2.0); `app/gui/AppModel.cpp` and `app/gui/Inspector.cpp` (Analysis › Measured with); `app/gui/LibraryHealth.cpp` (Analysis status counts by state).
4. **Correction.**
   - **Per-stage states** (SV-R22): not analysed, outdated (shown with the old and the current version), queued (a scan of that library is running), complete, failed, unavailable. The Analysis tab lists each measurement under "Measured with". Outdated, queued and failed are shown in amber. Library Health › Analysis status lists every file not yet analysed or with an outdated result, naming the outdated stages and their versions. Audio quality warnings count only results from this build's methods. A generic "analysed" no longer makes an old result look current.
   - **Clipping (Q1, clipping/2.0, E-33).**
     - A plateau is consecutive samples on one channel at the same value **and the same polarity**: within 1.5 LSB for integer PCM, 1e-6 for float.
     - A **flat top** is a plateau of 3 or more samples entered or left abruptly, or from the opposite polarity. Alternating full-scale samples never form one. At the end of the file, a plateau is judged by how it was entered.
     - Three or more flat tops give **suspected** hard clipping. This is a provisional heuristic: the text says "suspected", never "clipped".
     - Each file also stores the event density per second, the percentage of samples affected, the longest plateau in ms, per-channel counts, sample peak and true peak.
   - **DC offset (Q2, dc/2.0, E-34).**
     - Measured per channel, from quiet passages where there are any. Otherwise the whole-file mean is used, minus an uncertainty for incomplete low-frequency cycles, so short asymmetric sounds (808 tails) and half cycles are not called offset.
     - Thresholds are configurable in Preferences and **provisional**: 0.001 informational, 0.005 potential, 0.010 warning, 0.020 significant.
     - Audio is never modified.
5. **Regression tests.** In `tests/unit/test_measurements.cpp`:
   - `Clipping plateaus are same-polarity flat tops, not threshold crossings (round 4, Q1)`: alternating full-scale samples, square waves, normalised subs, saturation, threshold crossings without plateaus; 44.1, 48 and 96 kHz; 16-bit, 24-bit and float.
   - `Clipped transients are measured per channel; float overs and lossy sources are not called clipping (round 4, Q1)`.
   - `DC offset: per channel, quiet passages, and short low sounds not mistaken for offset (round 4, Q2)`.

   DSP report rows DSP-R16-8 to -10 and DSP-DC-1 to -5 (DSP-DC-1b documents the threshold boundary). The migration from the previous clipping method on an existing database is in `test_upgrade.cpp`: after the scan, no analysed file has an unset clipping class, and the clipping stage reads complete.
6. **Validation methodology.** Synthetic signals with known answers; legacy-fixture upgrade test; the owner's listening check of files still flagged "suspected". DSP-Lab is not used as a reference (read-only; no clipping or DC profile).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; awaiting owner re-test. The thresholds stay provisional until validated (Q1, Q2). Soft clipping, limiting below full scale, and audio clipped then turned down are still not detected.

### Round 5: owner's counts and listening (re-test of `aa4cf52`)

The owner's re-test reports **834 suspected hard clipping, 1,960 full-scale peaks, 2,457 true-peak overs, 39 floating-point overs, 450 inconclusive and 1,015 quality warnings**, with no analysed record left without a class. Recorded as the owner's results.

Listening agrees that many of the flagged files are clipped or distorted. Per the owner's instruction, that is **perception, not validation of the mechanism**. A file can sound distorted without flat tops (soft clipping, saturation), and flat tops can be inaudible. The register keeps the measured waveform characteristic ("suspected hard clipping": three or more same-polarity flat tops at full scale) apart from perceived quality. The thresholds stay **provisional**.

- **Correction this round.** Acknowledgements (SV-R29): files whose clipping is intentional or acceptable can be marked so, and filtered. The measurements are not touched.
- **Validation still owed.** The mechanism is to be validated against references with known answers (Q1). The synthetic DSP-R16 rows cover what this build can generate. DSP-Lab is read-only and has no clipping profile.
- **Status.** Corrected. Mechanism validation outstanding; thresholds provisional.

## SV-R17: interface usability

1. **Reproduction status.** Reproduced from screenshots: names truncated in the sidebar, list and inspector; fixed list columns; waveform rows of one size; an empty module rack in Phase 1.
2. **Root cause (confirmed).** The approved layout at 1600 × 1000 has fixed column proportions and no way to see full names; the rack area is reserved for Phase 3 modules.
3. **Source files and functions.** `app/gui/Panels.cpp` (`Sidebar::getTooltip`, `Browser::getTooltip`, `listColumns`, `Browser::paintItem`, `Browser::itemHeight`, `Rack::paint`); `app/gui/AppModel.h` (`BrowserPrefs`); `app/gui/Settings.cpp` (saved choices); `app/Main.cpp` (View menu, `applyInterfaceScale`).
4. **Correction.** Without redesigning: tooltips with full names (sidebar: name, location, purpose, state; browser: file name, library and folder path, type); View › List Columns (Type, Format, Sample rate / bits, Library, Folder), fitted to the available width; View › Waveform Row Height (Standard, Tall, Extra Tall); View › Large Waveform in Module Rack (proposed V-6, until Phase 3 modules use the space); View › Interface Size 100, 115, 130, 150%. Choices are saved. **Defaults are the approved design**: the seven screenshot baselines pass unchanged (the Analysis tab differs only in the version text `features/1.1.0`). Drag the gaps between panels to widen the sidebar or inspector (Phase 1, SV-R08).
5. **Regression tests.** Screenshot comparison (7/7 PASS on Linux locally; CI runs Linux and macOS); review renderings `layouts/option-list-all-columns.png` and `layouts/option-waveforms-extra-tall-rack-waveform.png` (not baselines); theme literal check passes.
6. **Validation methodology.** Owner use at his normal viewing distance; screenshots.
7. **Phase allocation.** Phase 1: the items above. Phase 2: column reordering and resizing, named layouts, interface density (§11), a Type row in the inspector (D-26). Phase 3: modules in the rack.
8. **Resolution status.** Partly corrected. Owner decisions proposed: D-25 (large rack waveform by default until Phase 3; changes baselines), D-26 (Type row in the Info tab; changes the layout).

### Round 4: result text overlap and the pitch message (owner re-test of `d57332e`)

1. **Reproduction status.** **Reproduced.** At the approved inspector width, "Instrument > Electric piano" ran under "49 %" in the evidence box. The message "Root note and key not assigned: material is percussive (atonal)" appeared for complete music tracks.
2. **Root cause (confirmed).**
   - *Overlap*: `Inspector.cpp` drew the result text and the right-aligned figure into the **same rectangle**, so a long result ran underneath the figure.
   - *Message*: any file whose pitch gate said "atonal" got "percussive (atonal)". The gate means only that no single stable pitch was found. That is also true of polyphonic material and complete music.
3. **Source files and functions.** `app/gui/LayoutMath.h` (new: `layout::resultRow`); `app/gui/Inspector.cpp` (evidence box, Type field, Measured with); `app/gui/AppModel.cpp` (pitch explanation); `app/gui/Theme.cpp`, `app/gui/LookAndFeel.cpp`, `app/gui/MacSystem.mm` (D-24 refinements, scroll bars following the macOS setting).
4. **Correction.**
   - The result row reserves the figure's width plus a 10-point gap. A long result first narrows (down to 80 % of its size), then is cut with an ellipsis.
   - The pitch explanation distinguishes six cases:
     - percussive material (a drum category, or short and peaky with low pitch confidence);
     - polyphonic or inharmonic material;
     - complete music ("single-sound pitch detection does not apply"; key detection for music is Phase 4);
     - unstable pitch;
     - not enough evidence (too short or too quiet);
     - not analysed yet, or could not be decoded.
   - D-24 (V-1 to V-4, scroll bars configurable and following the macOS setting by default), D-25 (rack waveform on by default) and D-26 (editable **Type** field in the Info tab) are implemented. The design stays Concept 2 Modular Dark.
5. **Regression tests.** `Evidence result text never runs under the confidence figure (SV-R17)` (`tests/unit/test_layout.cpp`). It checks 100 combinations of inspector width, result width (including the longest taxonomy names and longer user names) and figure width, and the owner's case. The pitch messages have **no automated test**; they were checked in the renderings.
6. **Validation methodology.** Layout test; renderings for the owner's visual review. The screenshot baselines are unchanged until that review (D-24), so the CI screenshot comparison fails by design.
7. **Phase allocation.** Phase 1: the above. Phase 2: column reordering and resizing, named layouts, density. V-5: investigation approved, not started.
8. **Resolution status.** Corrected; awaiting visual review of the renderings and owner re-test.

## SV-R18: audition latency

1. **Reproduction status.** Not reproduced as a number: the 1,454 ms maximum came from the owner's library and drives. The mechanism was reproduced in tests (a long file must be fully converted before it plays; a prefetch could delay a selection).
2. **Root cause (suspected, from the design).** The previous loader decoded and resampled a whole file before playback could start, so a long track or a file on a slow drive delayed the first block by the full decode time; a selection could also wait behind a background prefetch of a neighbouring long file. The p95 of 86 ms is consistent with typical one-shots; the maximum with a long file. Which files caused the owner's tail is not known (the previous report did not record format, length or storage per audition).
3. **Source files and functions.** `modules/sv_engine/src/ClipLoader.cpp` (`ClipLoader::load`, worker, cache); `modules/sv_engine/include/sv/engine/Audition.h` (`AudioClip::available`, `LoadTiming`, limits); `modules/sv_engine/src/Audition.cpp` (render: hold while loading); `app/gui/AppModel.cpp` (`auditionSelected`, `poll`: stage records); `app/gui/Evidence.cpp` (report).
4. **Correction.**
   - **Progressive loading:** the clip is handed to the engine once 0.25 s is converted; conversion continues block by block (the same r8brain conversion, identical output); the audio thread plays what is ready and holds position if it catches up.
   - **Pre-emption:** a newer selection abandons an older load at the next block; prefetch never runs while a selection is waiting.
   - **Bounded memory:** prefetch only for files up to 30 s; cache 512 MB; clips over 64 MB are not cached; audition plays at most the first 10 minutes of a file.
   - No change to quality or to the real-time rules: no locks or allocations on the audio thread (tested).
   - **Instrumentation:** each audition records selection handling, loader queue, open and decoder start, decode until playable, handoff, play command to first block, and total, plus format, length band and storage (internal or external/network from the volume table). The Health and Engineering Report and Library Health › Performance show stages and groups (p50, p95, max) and counts of cache hits, progressive starts and length-limited clips.
5. **Regression tests.** `Long clips start playing before they finish loading, and match a whole-file conversion (SV-R18)` (difference < 1e-6); `A newer request abandons the current load (SV-R18)`; `The engine holds a clip that is still loading, then continues without allocating (SV-R18)`; existing real-time and resampler tests.
6. **Validation methodology.** Owner auditions on his library, then exports the report; the stage table shows where any slow case spends its time and on which format, length and drive.
7. **Phase allocation.** Phase 1: the above. Phase 3: streaming from disk for audition beyond 10 minutes and for the editor.
8. **Resolution status.** Corrected in design; not yet measured on the owner's Mac. Known limits: if a drive delivers audio slower than real time, playback goes silent until data arrives (no fade at that point yet); files over 10 minutes audition their first 10 minutes only.

### Round 4: provisionally improved (owner re-test of `d57332e`)

The re-test measured selection to first audio block at median 23.8 ms, p95 29.9 ms, max 30.4 ms, from **eight auditions**. As the owner instructed, the finding stays **provisionally improved**, not resolved.

1. **Reproduction status.** Not applicable as a defect. The owner's numbers are within target; the sample is too small to cover formats, lengths and drives.
2. **Root cause.** No new defect found. The design review (Q4) identified a remaining weakness: when progressive playback caught up with loading, the output went from audio to silence in one sample, which can click.
3. **Source files and functions.** `modules/sv_engine/src/Audition.cpp` (render: underrun state machine); `modules/sv_engine/include/sv/engine/Audition.h` (`underruns`, `lowWatermarkEvents`, ramp constants); `app/gui/Evidence.cpp` (counts in the report).
4. **Correction (Q4, E-36).**
   - A low watermark (3 ms of audio left) starts a **fade-down** that reaches zero where the ready audio ends.
   - Playback holds its position silently until **20 ms** is buffered ahead, then **fades up** over 3 ms from where it stopped.
   - If audio arrives during the fade-down, it fades back up without going silent.
   - Underruns and low-watermark fades are counted with atomics on the audio thread and appear in the Health and Engineering Report.
   - No locks, allocations, frees, blocking calls or file access on the audio thread, checked by the real-time hooks in the test.
5. **Regression tests.** In `tests/unit/test_engine.cpp`:
   - `Progressive-playback underruns fade down, hold, and fade up without a click (round 4, Q4)`: step size never above the sine's own steepest step, silence while held, continuity after recovery, a recovery during the fade-down, zero real-time violations.
   - `Audition loading across formats, rapid navigation, cold and warm cache (SV-R18, round 4)`: WAV, AIFF, FLAC, MP3, Ogg; a 4-minute track playable before it is fully loaded; 20 rapid requests where the last wins; warm cache hits.

   The Linux CI job runs these tests under AddressSanitizer and UBSan. ThreadSanitizer is scheduled for Phase 3a (KI-21), so the thread hand-off was reviewed by reading the code: the loader publishes `readyFrames` with release ordering after writing the samples, and the audio thread reads it with acquire ordering before reading them. That is a review by the implementer, not an independent one.
6. **Validation methodology.** Tests above. On your Mac, the report groups every audition by format, length and storage, so normal use covers internal storage, external SSDs, tracks and mixes **without extra steps**.
7. **Phase allocation.** Phase 1. Phase 3: streaming from disk for audition beyond 10 minutes.
8. **Resolution status.** **Provisionally improved.** External SSD, long tracks and DJ mixes on your Mac are not yet measured; they appear in the report as you use the app.

### Round 5: the long-MP3 outlier (owner re-test of `aa4cf52`)

The owner's report has one audition whose "decode and convert until playable" stage took **575.5 ms**: a long MP3. All others were within target.

1. **Reproduction status.** **Reproduced** with a generated 13-minute MP3 with no Xing/Info or VBRI tag: in `aa4cf52` it became playable only after it was fully decoded (1.9 s in the sandbox).
2. **Root cause (confirmed in the source and by reproduction).** Two causes.
   - `Mp3Reader` never reported a frame count. dr_mp3 knows the length only after decoding the whole stream, so `ClipLoader` took its "length unknown" path: decode and resample everything, up to the 10-minute audition limit, before handing over a single block. The round 3 progressive loader never applied to MP3.
   - Found this round on the hosted Mac: `ClipLoader` sized every clip's buffer with `std::vector::resize`, which **zero-fills** it before the first block can play. A 10-minute stereo clip is 230 MB: 104-126 ms in the sandbox, 214 ms on the hosted macOS runner. This applied to every long file, WAV included.
3. **Source files and functions.**
   - `modules/sv_audio_io` (`AudioReader::framesUpperBound`, `mpegFramesUpperBound`, `Mp3Reader`);
   - `modules/sv_engine/src/ClipLoader.cpp` (`load`: buffer sized from the bound, `fullyLoaded`);
   - `modules/sv_engine/include/sv/engine/Audition.h` (`ClipSamples`, `DefaultInitAllocator`, `LoadTiming::lengthFromBound`, `AudioClip::fullyLoaded`).
4. **Correction.**
   - **Length bound.** A reader can give an **upper bound** on its length. The analysed length is unchanged, and the scanner still compares the header length for truncation warnings. For MPEG audio the bound reads at most 256 KiB:
     - the Xing/Info or VBRI frame count, scaled up if the file holds more data than the tag says;
     - otherwise the file size at the first frame's size, for constant bit rate;
     - otherwise the file size at the lowest bit rate.
   - **Progressive load.** The loader sizes the buffer from the bound and loads progressively. Playback ends where the decoded audio ends. Short MP3s can now be prefetched.
   - **No zero-fill.** The clip buffer uses an allocator that leaves new elements uninitialised. Pages are touched only as the loader writes them.
   - **Audio-thread safety unchanged.** The audio thread reads only below `readyFrames`/`endFrames`, which the loader publishes (release) after writing the frames. It never sees an unwritten frame, a reallocation or a page the loader has not touched. No locks, allocations or frees were added to it.
   - **Caching.** A clip is cached when it was loaded to its end (`fullyLoaded`), not when it has no early end. Without that, MP3s sized from a bound were never cached; the round 4 cache test caught it.
5. **Regression tests.** In `tests/unit/test_engine.cpp`:
   - `MP3 length bounds never fall short of the decoded audio (SV-R18)`: Info tag, joined streams, constant bit rate without a tag, variable bit rate without a tag, not MPEG. The VBRI path has no test.
   - `A long MP3 starts playing before it finishes decoding, and ends where its audio ends (SV-R18)`: progressive, bound used, exact end, and playable within **4 %** of the full load time. The zero-filled buffer took 5-11 %, so it fails this check; the first version of the check (10 %) failed on the hosted Mac and exposed it.
   - The round 4 engine tests (real-time hooks, underruns, formats, cache) still pass.
6. **Validation methodology.** Sandbox, same 13-minute MP3: playable after **2.1-2.3 ms** (three runs; 104-126 ms with the zero-filled buffer; about 1.9 s in `aa4cf52`), fully loaded after 1.9-2.1 s. On the reference Mac: one audition of a long MP3, then the report's audition table (testing guide §15). Implementation evidence only.
7. **Phase allocation.** Phase 1. Streaming from disk beyond 10 minutes stays in Phase 3.
8. **Resolution status.** Root cause corrected; **SV-R18 stays provisionally improved** until the owner's report shows long MP3s within target. Limit: a VBR MP3 without a tag is sized from the lowest bit rate, so its buffer can be several times the audio. The pages beyond the audio are never touched, so they use address space, not memory.

## SV-R19: library management

1. **Reproduction status.** Reproduced: the previous build could only add libraries and rescan everything.
2. **Root cause (confirmed).** Not built in Phase 1.
3. **Source files and functions.** `modules/sv_library/src/Libraries.cpp` (`registerLibrary`, `checkNoOverlap`, `renameLibrary`, `setLibraryEnabled`, `setLibraryPurpose`, `libraryImpact`, `removeLibrary`, `relocateLibrary`); `modules/sv_library/src/Scanner.cpp` (disabled libraries skipped, per-library scan); `app/gui/Panels.cpp` (`Sidebar::showLibraryMenu`); `app/gui/AppModel.cpp` (wrappers, `cancelScan`, `rescanLibrary`); `app/Main.cpp` (purpose question, Library menu).
4. **Correction.** Right-click a library in the sidebar: Rename… (the folder on disk keeps its name), Purpose ▸, Rescan New and Changed Files, Re-analyse Every File, Reveal in Finder, Change Location… (samples up to 200 of its files in the new folder and refuses unless at least half are there; then rescans), Disable/Enable (kept, not scanned or searched; shown "(disabled)"), Remove from SONIC-VAULT… The removal dialogue states how many files are forgotten and how many edited files lose their edits; removal is **refused** while collection items, virtual samples (recipes) or export records refer to the library; the catalogue is **backed up first** (app data folder › backups) and nothing is removed if the backup fails; **no audio file is touched**. Library menu: Pause/Resume Analysis, **Cancel Scan**. Adding a folder that is inside, contains, or is the same as an existing library (including through a symbolic link) is refused.
5. **Regression tests.** `Libraries can be renamed, disabled, re-pointed and removed without touching audio (SV-R19)`: overlap (nested, parent, symlink), rename, disable (not scanned, not searched), relocation (wrong folder refused, right folder keeps sample IDs, nothing missing after rescan), removal refused while a collection refers to it, backup contains the library, index removed, audio hashes unchanged in both locations.
6. **Validation methodology.** Tests above; owner use. INV-01 (source files unchanged) covers the operations through the hash checks.
7. **Phase allocation.** Phase 1 (done). Phase 2: pause and resume per library, converting references when removing a library that collections use, moving a library's records between libraries.
8. **Resolution status.** Implemented; awaiting owner review.

## SV-R20: zero-duration display

1. **Reproduction status.** **Reproduced.** A file whose duration is not known (never analysed, or unreadable) was listed as "0.00 s". In the SV-R13 fixtures, "Artist - Cut Short.mp3" (unreadable) showed 0.00 s.
2. **Root cause (confirmed).** The browser query used `COALESCE(duration_ms, 0)`, so an unknown duration became zero. Of the six possibilities the owner listed, this was a pending or unreadable file; the record and the decoder were not at fault. A genuinely empty file is reported "empty" by the decoder and is unreadable, not 0.00 s. A cloud placeholder is never read and is listed as not analysed.
3. **Source files and functions.** `modules/sv_search/src/Search.cpp` (unknown duration is -1); `app/gui/Panels.cpp` (`durationText`); `app/gui/AppModel.cpp` (Info tab).
4. **Correction.** Unknown durations read "pending", "unreadable", "not analysed" or "missing". A measured length is shown only once it is known.
5. **Regression tests.** `Upgrading a library made by the first test build …` (`test_upgrade.cpp`) browses the upgraded library and checks that the unreadable file reports -1 (not established), never 0, and that every analysed file reports a length. The display text itself (`durationText`) has no separate test.
6. **Validation methodology.** Fixtures; owner re-test.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; awaiting owner re-test.

## SV-R21: search benchmark correctness

1. **Reproduction status.** **Reproduced.** With `d57332e`'s generator and parser on the same 100,000 generated rows (seed 1):
   - "jungle bass & breaks around 170" returned 0 rows.
   - "drum loops 165-180" returned 15,772 instead of 5,237.
   - "amen" returned 14,267 instead of 7,150.

   The benchmark checked only timing, so all three counted as passes. The other four queries were correct.
2. **Root cause (confirmed; three defects).**
   - The generator gave the rows no genre labels, so a genre query could only return nothing.
   - The parser did not reduce the plural in the phrase "drum loops", so the query fell back to separate words.
   - "amen" matched through its synonym group (all breaks) instead of the named break.
3. **Source files and functions.** `tools/svault/Synthetic.cpp` (genres from pack folders, `packGenreSlugs`, the truth vector); `tools/svault/main.cpp` (`bench-search` checks the counts); `modules/sv_search/src/Search.cpp` (`parseQueryText`: phrase plurals and named synonyms `=amen`, `=think`; `Engine::estimate` orders filters by size); `schema/taxonomy.json` (named synonyms); `app/gui/Evidence.cpp` (the in-app benchmark).
4. **Correction.**
   - The generator records its ground truth: every row's labels, tempo, key and genre.
   - Each benchmark query has a deterministic expected count computed from that truth. A wrong count is a **failure**, whatever the time, in `svault bench-search`, in the self-test and in Help › Run 100,000-Sample Search Benchmark.
   - The plural and "amen" defects are corrected (E-37, E-38).
5. **Regression tests.** `Every benchmark query returns exactly the rows the synthetic data says it should (SV-R21)` (`tests/unit/test_benchmark.cpp`). It checks all seven queries against the truth, including non-zero results for the genre query. `Search: phrase plurals and named breaks (SV-R21)`.
6. **Validation methodology.**
   - Deterministic fixtures; the self-test with `--with-100k` in the sandbox: all seven correct, worst p95 88.2 ms (the corrected jungle query, 2 vCPU).
   - The reference-Mac latency criterion was met numerically by the owner's run, but three of its seven result sets were wrong. One run of the corrected benchmark on the reference Mac is needed to show correctness and latency together (acceptance register).
7. **Phase allocation.** Phase 1. If the corrected jungle query is near 100 ms on the reference Mac, facet storage for genre and tempo moves forward from Phase 2.
8. **Resolution status.** Corrected; one confirming run on the reference Mac outstanding.

### Round 5: met on the reference Mac (owner re-test of `aa4cf52`)

The owner ran the corrected benchmark: all seven queries returned their expected counts, with a worst p95 of **68.3 ms during a scan** and **36.1 ms after it**, against the 100 ms target. **Recorded as met on the reference Mac, subject to independent review** of the run. The facet-storage optimisation conditioned on the jungle query nearing 100 ms is **not needed** and stays in Phase 2 as planned. No change this round.

## SV-R22: analysis migration and versioning

1. **Reproduction status.** **Reproduced** as SV-R13 (stale evidence) and SV-R16 (old results shown as current), from databases made by both earlier builds.
2. **Root cause (confirmed).** Two gaps:
   - There was one analysis version for the whole feature set and none for the classification steps.
   - An unchanged file was skipped by a rescan if it was "analysed" with the current feature version.

   So changing one algorithm either did nothing to old results (classification) or required decoding the whole library again (any feature).
3. **Source files and functions.** `schema/migrations/0004_analysis_stages.sql`; `modules/sv_library/include/sv/library/Stages.h` and `src/Stages.cpp`; `modules/sv_library/src/Scanner.cpp`; `modules/sv_library/src/Resolve.cpp`; `modules/sv_audio_io` (`decodeStageVersion`); `modules/sv_analysis` (`pitchVersion`, `clippingVersion`, `dcVersion`, `loudnessVersion`); `app/gui/AppModel.cpp` (progress, Measured with).
4. **Correction (E-30 to E-32).**
   - An `analysis_stages` table records each file's version and state for each stage. Current versions:
     - decode `decode/1.2`, filename `filename/1.2`, folder `folder/1.2`, content type `content-type/2.0`;
     - pitch `pitch/1.0`, clipping `clipping/2.0`, DC `dc/2.0`, loudness `loudness/1.0`, waveform `peaks/1`;
     - future AI classification has a reserved stage, empty in this build.
   - Migration 0004 backfills each file from what it was actually measured with. It does not assume the current versions.
   - A version change invalidates only its stage:
     - classification stages are redone by the metadata pass, with no decoding;
     - measurement stages by re-decoding only the files whose versions are old;
     - a file whose stages are all current is skipped.
   - Preserved throughout: manual metadata, locked values, rejected labels, user types, collections and recipes. The migration only adds a table; sources are never opened for writing.
   - Interrupted or cancelled runs resume. The metadata pass writes versions with each file's labels. The scan writes each file's stages with its measurements, in the same transaction.
5. **Regression tests.** `test_upgrade.cpp`: both tests above, covering:
   - migration from the first build's database, and the states before and after;
   - a partial run, a cancelled run, then resumption;
   - a second scan that redoes nothing;
   - a scan cancelled part-way, then completed, with an integrity check.

   The upgrade of databases made by `d57332e` (states B and C) was reproduced with the tools above, not as a unit test.
6. **Validation methodology.** Tests above; the owner's first start of the round 4 build is the real migration (status bar progress, then Library Health › Analysis status).
7. **Phase allocation.** Phase 1. Later phases add their versions to the same table (AI classification in Phase 4).
8. **Resolution status.** Implemented; awaiting owner re-test.

### Round 5: owner migration re-test completed (re-test of `aa4cf52`)

The owner's library migrated on first start: 0 pending, 0 outdated, 0 missing (SV-R14 counts). The re-test exposed the round 4 installation blocker (KI-39, an older app copy), which was corrected before the re-test was repeated. **Recorded as completed**, subject to independent review. Round 5 adds migration 0005 (SV-R24, SV-R29), which only adds a table and a marker; `test_upgrade.cpp` and `test_db.cpp` cover it, and the packaged-app check opens schema 2 and current databases with the app taken out of the final DMG.

---

## SV-R24: reset, clear and set for manual metadata

**Finding (owner, round 5).** A category, content type, root note, tempo or key that the owner had set could only be replaced with another value. It could not be returned to the automatic value, or set to "none" deliberately. DJ Nut Nut's "Top" was such a value.

1. **Reproduction status.** **Reproduced** from the source and in tests: `aa4cf52` had set operations only.
2. **Root cause (confirmed).** Two gaps.
   - Phase 1 built "set by you" (`user_override`) but no inverse operation.
   - Clearing a field removed the value without a marker. Automation then filled it in again on the next resolution, so "none" could not be kept.
3. **Source files and functions.**
   - `modules/sv_library/include/sv/library/Edits.h`, `src/Edits.cpp` (new): `UserFieldState`, `captureUserField`, `restoreUserField`, `resetUserCategory`, `clearUserCategory`, `categoryClearedByUser`, `resetUserAttribute`, `clearUserAttribute`, `automaticAttribute`.
   - `modules/sv_library/src/Resolve.cpp`: the "none" marker suppresses automatic categories.
   - `schema/migrations/0005_user_resets_and_acknowledgements.sql`.
   - `modules/sv_search/src/Search.cpp`: `Row.categoryCleared`; Review leaves the marker out.
   - `app/gui/AppModel.cpp`: `resetField`, `clearField`, `recordEdit`, `undo`, `redo`, `Detail.fieldMode`, `automaticText`.
   - `app/gui/Inspector.cpp`: provenance lines and Reset links; category list starting "Automatic: …", "No category".
   - `app/Main.cpp`: Edit menu, Cmd-Z, Shift-Cmd-Z.
4. **Correction.**
   - **Three states per field**, each shown under the field name: **automatic** ("from name", "from folder", "automatic", or the measurement), **set by you**, and **none, set by you**. This covers category, type, root note, tempo and key.
     - Category "none" is a `sample_attributes` row (`attr_key` 'category', `not_applicable`, `user_override`). While it stands, automation adds no category labels, chooses no primary category, and keeps the file out of Review.
     - "None" for a root note, tempo or key is the same kind of row for that attribute.
   - **Reset** removes your value or your "none" and resolves the automatic value again. The Reset link's tooltip says what the automatic value will be.
     - Your earlier assertion is retired as evidence too; otherwise it would win again.
     - Labels you rejected stay rejected.
   - **Only the named field changes.** Rating, favourite, notes, tags and the other fields are untouched.
   - **Session undo and redo** of every metadata edit (Edit menu, Cmd-Z, Shift-Cmd-Z). Each edit captures the field's exact state before and after, so undo restores provenance as well as value.
     - Kept for the session, at most 200 steps.
     - The persistent undo journal remains F-06 in Phase 2, as the roadmap has it. Recipes are not involved: metadata is not audio.
   - Rating, favourite, notes and tags have no automatic value; they are set or emptied, with undo.
5. **Regression tests.**
   - Database and resolver, in `tests/unit/test_edits.cpp`:
     - `A category can be set, cleared to none, and reset to automatic, each with its own provenance (SV-R24)`: the DJ Nut Nut case; "none" survives a full rescan and stays out of Review; reset restores the automatic category; a rejected label stays rejected; unrelated fields unchanged.
     - `Root note, tempo and key can be reset to automatic, not only replaced or emptied (SV-R24)`.
     - `Every edit can be undone exactly from its captured state (SV-R24)`: 13 edits across every field, undone and redone.
   - Interface model: the evidence self-test sets, clears, resets, undoes and redoes a root note and a key through `AppModel`, checking each state's provenance. It runs in CI on the DMG's app on macOS, and on Linux (skipped there from round 5 until the closeout; see [CI: the Linux report self-test](#ci-the-linux-report-self-test-had-not-run-since-round-5)).
   - Interface rendering: `layouts/info-set-by-you-with-reset.png` (for review, not a baseline). There is no automated click test of the Reset links.
6. **Validation methodology.** Tests above; owner check on his library (testing guide §15: reset DJ Nut Nut's Top).
7. **Phase allocation.** Phase 1. Persistent undo journal F-06: Phase 2.
8. **Resolution status.** Corrected; awaiting the owner's check.

## SV-R25: repeated incremental scans

**Finding (owner, round 5).** The owner's report listed a run of incremental scans that he had not started, each with the same counts.

1. **Reproduction status.** **Reproduced** in the sandbox with the interaction self-test and in the evidence self-test, before any cause was assumed. There were two mechanisms; a third was suspected and checked.
2. **Root cause (confirmed for two; one checked).**
   - **Repeated records (confirmed).** `AppModel::poll` decided that a scan had finished by comparing a marker with the progress count. The results-refresh branch overwrote that marker (`lastAnalysedSeen = -1`) with the current count. So, 1.5 s after a scan ended, the finished branch ran again: it recorded the last scan again and refreshed the results, and it did so every 1.5 s. These were not new scans. This explains a run of identical rows.
   - **Known failures re-read (confirmed).** The scanner skipped an unchanged file only when its status was "analysed". Every scan therefore re-decoded the files that had already failed with the current decoders (the owner's 6, 20.1 MB). The start-up check already counted them as current.
   - **File notifications (checked).** Any notification set a "files changed" flag, which started a scan. Hidden files, non-audio files and attribute-only changes were included. The owner's report did not record why a scan started, so it is not known whether this happened on his Mac. The one real incremental scan in his report is most likely Retry All Failed, step 2 of the re-test; that is not proven.
3. **Source files and functions.**
   - `app/gui/AppModel.cpp`: `poll`, `rescan(full, libraryId, reason)`, `handleFileChanges`, `pendingScanReason`.
   - `modules/sv_library/src/Scanner.cpp`: the `knownFailure` skip; `ScanOptions.reason`.
   - `modules/sv_library/src/Changes.cpp` (new): `classifyEvent`, `verifyChanges`, `fileModificationTicks`.
   - `modules/sv_platform`: `FileEvent` with kinds; `mac/PlatformMac.cpp` maps the FSEvents flags.
   - `app/gui/Evidence.cpp`: scans table with the reason; file-notification section.
4. **Correction.**
   - **One record per scan.** The finished state is a single transition, recorded once.
   - **Known failures are not retried** while the file and the decoders are unchanged. They are retried when the file changes, when a decoder version changes, on Re-analyse Every File, and on Retry (one file or all). Cloud placeholders are always rechecked.
   - **Notifications are filtered** on the watcher thread. Hidden paths, non-audio files and attribute-only changes are ignored.
   - **Notifications are checked against the catalogue before any scan.** This runs on a worker with its own read-only connection: size, modification time and status, for at most 500 paths. A scan starts only if a file was added, changed or removed, and at most once every 5 s.
   - Notifications are matched to a library by file identity as well as by spelling. This handles macOS firmlinks and `/private`, Windows short names and drive-letter case; CI on macOS and Windows found the case.
   - **Every scan records why it started**: library added, start-up update (with counts), menu command, Retry, purpose or location changed, files changed on disk (with the counts checked), self-tests.
   - The report lists scans with their reason, the known failures not retried, and the notification counts (received, ignored, checked, checks finding no change, scans started).
5. **Regression tests.** In `tests/unit/test_scanning.cpp`:
   - `Filesystem notifications that cannot change the catalogue are ignored (SV-R25)`;
   - `Notified files are checked against the catalogue before any rescan (SV-R25)`;
   - `Notifications are matched to a library however its folder is spelled (SV-R25)`;
   - `Files that failed with this build's decoders are not decoded again while unchanged (SV-R25)`.

   The evidence self-test fails if one scan is recorded more than once.
6. **Validation methodology.** Tests and self-tests above. On the owner's Mac, the report from the SV-R26 scan shows every scan with its reason; repeated scans without a reason should no longer occur (testing guide §15).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; awaiting the owner's report.

## SV-R26: interface responsiveness during scanning

**Finding (owner, round 5).** While scanning, the message thread's longest interval was **612.1 ms**, with **9 intervals over 83 ms**, against the Phase 1 target of none over 83 ms. A **blocker** for Phase 1.

1. **Reproduction status.** **Partly reproduced.** The interaction self-test (`--interaction-selftest`) runs the real window during a full rescan of 3,000 generated files, with scripted use: selections deep in the list, searches, view changes, Library Health, building the report. It reproduced long intervals and, with attribution, found three message-thread causes. The 612 ms on the reference Mac has **not** been reproduced or explained interval by interval. The round 4 build did not record which operations ran inside a long interval.
2. **Root cause.** Three message-thread causes **confirmed by attribution**:
   - the top bar ran the Review count query on every 30 Hz tick;
   - keeping the selection after a refresh paged through up to 4,000 rows to find it again;
   - Library Health and the report ran their queries on the message thread.

   Also, scan workers defaulted to every core at normal priority. That competes with the interface on a busy machine. It is a **likely** contributor, not proven on the reference Mac.
3. **Source files and functions.**
   - `app/gui/StallMonitor.h/.cpp` (new).
   - `app/gui/AppModel.cpp`: `poll` (single tick), `updateReviewCount`, `refresh` (uses `indexOf`), `healthAsync`, `healthExportAsync`, `reportAsync`, `background` futures, adaptive worker limit.
   - `app/gui/LibraryHealth.cpp`: `HealthContext`; queries on their own connections.
   - `app/gui/HealthWindow.cpp`: asynchronous requests with generations, `SafePointer`.
   - `app/gui/Panels.cpp`: `TopBar::updateFromModel` without database work.
   - `modules/sv_search/src/Search.cpp`: `Engine::indexOf` (`row_number()`); Review with per-row `NOT EXISTS`.
   - `modules/sv_core/src/ThreadPool.cpp`: bounded count, utility QoS.
   - `modules/sv_library/src/Scanner.cpp`: worker gate, `setWorkerLimit`.
   - `app/gui/MainComponent.cpp`: paint timing.
   - `app/Main.cpp`: `InteractionSelfTest`.
4. **Correction.**
   - **Attribution, without filtering.** Every 30 Hz interval is kept: none is reset, trimmed or filtered. Intervals of 60 ms or more are listed with the timed message-thread operations inside them (search, refresh, inspector, paint, Library Health, report and others), nested, plus the time not covered by them. The report gives p50, p95, p99, max, and the counts over 50 and over 83 ms, separately while scanning and not scanning. Paint time is measured.
   - **Message-thread work removed or moved.**
     - The Review count runs only when data changes, using per-row lookups.
     - Re-finding the selection is one `row_number()` query in every sort order.
     - Library Health counts, lists, summaries and export, and the report, run on worker threads with their own connections. Late results are ignored.
   - **Bounded, background-priority, adaptive workers.**
     - Default worker count: cores − 2, between 1 and 10. On the M2 Max (12 cores), 10.
     - Workers run at utility QoS on macOS (nice 10 on Linux).
     - After an interval over 83 ms, the app halves the scan's worker limit for 10 s and then restores it. The report counts these reductions.
     - This changes how much work competes with the interface, not what is measured.
5. **Regression tests.**
   - `Long interface intervals keep the operations that ran inside them; none are filtered (SV-R26)`.
   - `A sample's position in the results is found with one query, in every sort order (SV-R26)`.
   - The interaction self-test runs in CI on macOS. It reports and never fails on timing: hosted virtual machines cannot test a timing target.
6. **Validation methodology and current figures (implementation evidence only).**
   - **Sandbox** (Linux, 2 vCPU, Xvfb software rendering, 1 worker; 3,000 files, full rescan with scripted use; `bd0c099`'s code): while scanning, 1,185 intervals, p95 42.8 ms, max 100.3 ms, 40 over 50 ms, **3 over 83 ms**; not scanning, max 95.1 ms, 1 over 83 ms.
     - The three over 83 ms while scanning: 100.3 ms (paint 25 ms, selection 8 ms, 32 ms uncovered), 93.0 ms (paint 29 ms, search 5 ms, 23 ms uncovered), 85.4 ms (51 ms uncovered).
     - The remaining long intervals are software painting and time not covered by any app operation (scheduling on two shared cores). No database query on the message thread now appears in them.
   - **Hosted Mac:** the figures from the CI run are in the review package (review-5-package.md).
   - **The target is not shown to be met** by either.
   - **Acceptance needs one scan on the reference Mac with the app open**, then the report (testing guide §15). If long intervals remain there, the report names what ran inside each one.
7. **Phase allocation.** Phase 1 blocker.
8. **Resolution status.** **Open (blocker).** Causes found by attribution are corrected. Not shown on the reference Mac. Phase 1 is not signed off.

## SV-R27: scan timing and statistics

**Finding (owner, round 5).** The analysis-stage time looked too short for the work done. Scans that decoded no files showed throughput figures. CPU and memory were not labelled.

1. **Reproduction status.** **Reproduced** by arithmetic from the owner's report and in a test with two libraries.
2. **Root cause (confirmed).**
   - The analysis-stage timer was restarted for each library, so the stage time, and the throughput computed from it, covered only the last library.
   - Throughput was computed whether or not anything was decoded, so a zero-file scan reported a rate.
   - CPU time and peak memory are process-wide (interface, audio, everything since start) but were shown beside the scan as if they were its own.
3. **Source files and functions.** `modules/sv_library/src/Scanner.cpp` (timing accumulation); `modules/sv_library/include/sv/library/Library.h` (`ScanProgress.metadataSeconds`, `discoverySeconds`, `analysisSeconds`, `analysisElapsed()`); `app/gui/AppModel.h` (`ScanRecord`); `app/gui/Evidence.cpp` (`recordFinishedScan`, scans tables).
4. **Correction.**
   - Times are summed per part over all libraries: metadata pass, folder walk, analysis stage (decode, measure, write; it overlaps reading the drive).
   - The report separates **end to end** (wall clock from start to finish) from **analysis-stage** throughput, in files/s and MB/s.
   - A scan that decoded nothing shows "none", not a rate.
   - CPU time and peak memory are labelled as **the whole app's** (peak since the app started).
   - The report shows the worker count actually used and how often it was reduced (SV-R26).
5. **Regression tests.** `Scan timing adds up over every library; zero-file scans have no throughput (SV-R27)` (`test_scanning.cpp`).
6. **Validation methodology.** Test above; the owner's report from the SV-R26 scan.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; awaiting the owner's report.

## SV-R28: music shown as Unclassified; Review queue

**Finding (owner, round 5).** Complete tracks with no instrument category (correct after SV-R13) were shown as "Unclassified" in the browser. The Review badge counted files that the Review list did not show.

1. **Reproduction status.** **Reproduced** with the round 5 fixtures and from the source.
2. **Root cause (confirmed).**
   - The browser showed "Unclassified" whenever there was no primary category; it did not look at the content type.
   - The badge came from a separate query that did not apply the music exclusion. The Review list uses the ordinary search filter, which leaves music out.
3. **Source files and functions.** `modules/sv_search/src/Search.cpp` (`Row.isMusic`, `Row.categoryCleared`, same music definition as the search filter); `modules/sv_search/include/sv/search/Search.h`; `app/gui/Panels.cpp` (`Browser::paintItem`); `app/gui/AppModel.cpp` (`updateReviewCount`).
4. **Correction.**
   - What a file is, when it has no instrument category: Track, DJ mix or Long recording from its content type; "No category" when you cleared it (SV-R24); "Unclassified" only otherwise.
   - Music is decided as searches decide it: track or DJ mix, or anything in a reference library that you have not typed as a sample.
   - Content type and category stay separate fields; the Info tab shows both (Type and Category).
   - Music is **never** given an instrument category automatically. A category you set on a track yourself is kept.
   - The Review badge counts exactly what the Review list shows, and is recounted when data changes.
5. **Regression tests.** `Complete music is shown as music, never given instrument categories, and kept out of Review (SV-R28)` (`test_edits.cpp`). It covers:
   - your track type;
   - a full rescan;
   - browsing;
   - the Review list and its count agreeing;
   - the reference purpose;
   - a category you set on a track surviving a rescan.

   The browser text itself has no automated test; it is in the renderings.
6. **Validation methodology.** Test above; owner check (testing guide §15).
7. **Phase allocation.** Phase 1. Audio-based music recognition remains Phase 4.
8. **Resolution status.** Corrected; awaiting the owner's check.

## SV-R29: acknowledging suspected clipping

**Finding (owner, round 5).** Many flagged files are clipped on purpose (hardcore kicks, distorted 808s) or acceptably. There was no way to record that, so the warnings could not be worked through.

1. **Reproduction status.** Not a defect: a missing function.
2. **Root cause.** Phase 1 reported warnings with no state of their own.
3. **Source files and functions.**
   - `schema/migrations/0005_user_resets_and_acknowledgements.sql`: `warning_acknowledgements` (sample, warning `clipping`, `float_over`, `dc_offset` or `truncated`, verdict `acceptable` or `intentional`, `measured_with`, time).
   - `modules/sv_library/src/Edits.cpp`: `acknowledgeWarning`, `acknowledgement`, `removeAcknowledgement`.
   - `app/gui/LibraryHealth.cpp`: quality list filter and counts.
   - `app/gui/HealthWindow.cpp`: Acknowledge…, Withdraw Acknowledgement, the filter.
   - `app/gui/AppModel.cpp`: `acknowledgeWarnings`, `Detail.acknowledged`.
   - `app/gui/Inspector.cpp`: Analysis tab.
4. **Correction.**
   - In Library Health › Audio quality warnings, select files and choose **Acknowledge…**: "intentional processing" or "acceptable".
     - A confirmation states how many files it applies to; batches are one transaction.
     - **Withdraw Acknowledgement** reverses it.
   - A filter shows warnings not acknowledged (the default), acknowledged, or all.
   - The summary counts acknowledgements by verdict. The Analysis tab shows yours beside the measurement.
   - **Measurements are never changed** and stay visible. The acknowledgement records the method version it was made against (`clipping/2.0`).
   - **Samples are never modified**: nothing is normalised, repaired or rewritten.
   - Acknowledgement is not deletion and not a change of class: the file is still "suspected hard clipping".
5. **Regression tests.** `Acknowledging a warning keeps every measurement (SV-R29)` (`test_edits.cpp`): measurements unchanged; the acknowledgement survives a full re-measurement; withdrawal. The Library Health filter has no automated test; it is in the rendering `layouts/health-audio-quality-warnings.png`.
6. **Validation methodology.** Test above; owner check (testing guide §15).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Implemented; awaiting the owner's check. Open question for the owner: whether an acknowledgement should lapse when the clipping method changes. At present it stays, and records the version it was made against.

## SV-R30: pitch warning and manual key; warning wrapping

**Finding (owner, round 5).** The Info tab warned "Root note and key not assigned" on a file whose key the owner had typed. Long warnings were cut off at narrow inspector widths.

1. **Reproduction status.** **Reproduced** from the source and in the renderings.
2. **Root cause (confirmed).**
   - The warning was built from the automatic pitch result alone. It never looked at the values you had set or cleared.
   - It merged three different things into one message: single-sound pitch detection (Phase 1, gives a root note), musical key detection (Phase 4, not in this build) and your own values.
   - The warning box had a fixed height of two lines.
3. **Source files and functions.** `app/gui/PitchWarning.h` (new: `PitchFacts`, `pitchWarningText`); `app/gui/AppModel.cpp` (`pitchWarning`); `app/gui/Inspector.cpp` (`layout`: `warningHeight` from the wrapped text).
4. **Correction.**
   - A root note or key that you set, or cleared to "none", is **never reported as missing**.
   - For a sample, the warning names what is missing ("No root note") and why, and attributes it to automatic single-sound pitch detection. A key you set is shown as "set by you".
   - For complete music, there is no root-note warning. Without a key, it says that single-sound pitch detection does not apply and that key detection for music arrives in Phase 4. With a key, there is no warning.
   - The box grows to the full wrapped height of its text at any inspector width.
5. **Regression tests.** `The pitch warning respects your root note and key, and keeps detection and your values apart (SV-R30)` (`test_edits.cpp`); the evidence self-test checks that a cleared root note is not reported missing. The wrapping is in the renderings (`main-grid.png` at the approved width, `layouts/rack-hidden-sidebar-narrow.png` at 330 points); it has no automated test.
6. **Validation methodology.** Tests above; renderings; owner check (testing guide §15).
7. **Phase allocation.** Phase 1. Key detection for music: Phase 4.
8. **Resolution status.** Corrected; awaiting the owner's check and visual review.

---

## Round 6 corrections (1 December 2026)

The reviewer's round 6 instructions withheld Phase 1 acceptance and asked for the work below. Each part follows the eight headings used above. All evidence is implementation-generated: SONIC-VAULT's own tests, CI runs, sandbox runs and an independent computation for one DSP expectation. **Phase 1 is not signed off; Phase 2 has not started.**

### SV-R26, round 6: message-thread audit and fair database locking (blocker)

1. **Reproduction status.** **Reproduced**, with a new test, before any change was made: a write from another connection, made every 5 ms during a scan, waited **229 to 334 ms** in the sandbox. Windows CI then showed the existing SV-R03 contention test with interface edits at **p99 489 ms, max 892 ms**. The owner's 612.1 ms interval itself is still not reproduced interval by interval.
2. **Root causes (confirmed).**
   - **Writer starvation.** The analysis writer started its next transaction straight after each commit. SQLite's busy handler retries with back-off up to 100 ms, so an interface write (edit, rating, undo, all on the message thread) kept missing the lock for as long as analysis ran, up to the 5 s timeout.
   - **I/O inside a transaction.** The folder walk held one write transaction open across the reads of up to 500 files, so a write could wait for a slow or sleeping drive.
   - **The reverse, found by repeated runs.** A scanner with the default back-off could lose every race to an interface polling every 1 ms, and the scan failed.
   - **Pre-existing.** Every connection set `journal_mode = WAL` before any busy handler, so opening a connection while another was busy failed at once (`SQLITE_BUSY_RECOVERY`, code 261).
   - **Checkpoints.** WAL checkpoints could run on the message thread when an interface commit crossed the threshold. Not measured as a stall; removed as a risk.
3. **Source files and functions.**
   - `modules/sv_db/src/Database.cpp`: `applyPragmas`, `Database::setInteractive`, `interactiveBusyHandler`, `backgroundBusyHandler`, `yieldToInteractiveWriters`, `Transaction`.
   - `modules/sv_library/src/Scanner.cpp`: discovery `flush`/`maybeFlush`; missing files marked in batches.
   - `app/gui/AppModel.cpp`: `setInteractive`, `wal_autocheckpoint = 0`, background checkpoint, `recordEdit`/`undo`/`redo` error handling, "free finished sounds" timing, App Nap activity, simulated audio output.
   - `app/gui/MacSystem.mm`: `appInFrontAndVisible`, `beginUserInitiatedActivity`.
   - `app/gui/StallMonitor.*`: per-interval foreground state.
   - `app/gui/Evidence.cpp`: foreground split, background yield counts.
   - `app/Main.cpp`: `InteractionSelfTest` stress script.
4. **Correction.**
   - **No filesystem calls inside transactions.** Discovery writes in short transactions of 200 changes or 50 ms.
   - **The interface goes first.** The interface's connection is interactive: when one of its writes waits for the lock, background transactions hold back (at most 250 ms) before starting their next one.
   - **Neither side can starve the other.** Background connections poll every 1 ms for up to 30 s instead of backing off.
   - **Opening a connection.** The busy timeout is set before the journal mode.
   - **No checkpoints on the interface's connection.** An idle app checkpoints on a worker every 30 s.
   - **Failed edits.** A failed edit, undo or redo shows in the status line; it used to throw out of the message thread and end the app (found by the stress script).
   - **App Nap.** A scan holds a macOS user-initiated activity, so the app is not napped. Every interval records whether the app was active with a visible window. The report splits the counts by that state without removing anything from the totals.
   - **Threshold.** Unchanged: no interval over 83 ms while scanning.
5. **Regression tests.**
   - `Interface writes during a scan wait only for the current short transaction (SV-R26)`: a slow drive (5 ms per file); now 13 to 23 ms in the sandbox and up to 111 ms on hosted Windows; limit 250 ms.
   - `Edits stay responsive while scanning, cancelling and backing up concurrently (SV-R03)`: now with an interactive connection, as the app has. p99 14 to 16 ms, max 40 ms in the sandbox. Before the busy-timeout fix, 4 of 6 combined runs failed with code 261; after it, 8 of 8 passed.
   - **Stress script** (`--interaction-selftest`, CI on macOS): a full scan of 3,000 files combined with:
     - auditions through a simulated real-time output (512 frames at 44.1 kHz);
     - ratings, clearing, tempo edits and undo;
     - searches and view changes;
     - window resizing;
     - arrow and page navigation deep in the list;
     - Library Health and the report.
6. **Validation methodology and figures** (median, p95, p99, maximum and violations, never averaged):

   | Where | When | Intervals | p50 | p95 | p99 | max | over 50 ms | over 83 ms |
   |---|---|---|---|---|---|---|---|---|
   | Sandbox (2 vCPU, Xvfb software rendering), 178 actions, 44 edits or undos, 34 auditions | scanning | 952 | 33.1 ms | 43.8 ms | 68.5 ms | 99.6 ms | 35 | **1** |
   | Sandbox | not scanning | 351 | 33.2 ms | 40.3 ms | 53.6 ms | 59.6 ms | 8 | 0 |
   | Hosted Mac (CI, `92f707e`), 289 actions, 72 edits or undos | scanning | 701 | 103.4 ms | 180.9 ms | 184.4 ms | 680.5 ms | 572 | 437 |
   | Hosted Mac | not scanning | 132 | 121.6 ms | 178.8 ms | 210.7 ms | 286.2 ms | 104 | 88 |

   - **Sandbox attribution.**
     - The interval over 83 ms (99.6 ms): painting 34 ms, 31 ms not covered by any operation.
     - Longest operations: edit 31.4 ms, undo 40.9 ms, painting 39.2 ms, refresh during scan 18.3 ms.
     - Background transactions held back 5 times, 77 ms in total.
   - **Hosted-Mac attribution.**
     - Intervals sit at about 180 ms whether or not a scan runs, idle included. About 150 ms of each is covered by no app operation.
     - The app was never the active app with a visible window there, and preventing App Nap did not change the cadence. So App Nap is **not confirmed** as the cause. The hosted runner's environment is the likely cause (a virtual machine, no active session); that is not proven.
     - Longest operations there: inspector update after a selection 62.8 ms (candidate; first selection), painting 29.5 ms, undo 13.9 ms, edit 10.9 ms.
   - **Not shown to be met.** The target is not shown to be met by either environment. The reference Mac decides: one scan with the app in use (testing guide), with the report attributing any long interval.
7. **Phase allocation.** Phase 1 blocker. The asynchronous write queue (Phase 2) is **not** brought forward yet: after these corrections, edits and undo are not the main operation in any interval over 83 ms in either environment. It is brought forward if the reference-Mac report shows them causing one (KI-42).
8. **Resolution status.** **Open (blocker).** Causes found are corrected and tested; acceptance needs the reference-Mac measurement and independent review.

**Message-thread audit (round 6 list).** Each item from the reviewer's list, where it runs and how it is bounded. "Timed" means it appears by name in the report's operation table and in long-interval attribution.

| Operation | Where it runs | Bound and evidence |
|---|---|---|
| SQLite queries for display (search, page of rows, details, provenance, sidebar, Review count, peaks) | Message thread, read-only in WAL (never blocked by writers) | Timed; sandbox longest: search 7.2 ms, select 11.8 ms, details 2.1 ms, sidebar 3.8 ms, Review count 7.5 ms |
| SQLite writes and transactions (edits, ratings, favourites, undo, redo, acknowledgements) | Message thread, interactive connection | Wait at most for one short background transaction (test above); timed: edit 31.4 ms, undo 40.9 ms (sandbox); edit 10.9 ms, undo 13.9 ms (hosted Mac) |
| Lock contention | Interface first; background yields; both poll at 1 ms | Tests above |
| Library enumeration (folder walk) | Scanner thread | No transaction held across it |
| Waveform generation | Scanner workers | Not on the message thread |
| Waveform rendering | Message thread (paint) | Timed: painting 39.2 ms sandbox (software), 29.5 ms hosted Mac |
| Thumbnails and image decoding | None in Phase 1 | Not applicable |
| Inspector refreshes | Message thread | Timed: 11.7 ms sandbox, 62.8 ms hosted Mac (candidate) |
| Sorting and filtering | SQL on the message thread; re-finding the selection is one `row_number()` query | Timed as search and refresh |
| Table model updates | Message thread, paged rows (no full reload) | Timed: "update browser" under 8 ms |
| Scan progress notifications | Atomics read by the 30 Hz tick; status line only when its text changes | Timed: under 1 ms |
| Filesystem notifications | Watcher thread; catalogue check on a worker | Not on the message thread |
| Audition requests | Message thread posts; decoding on the loader thread | Timed: "start audition" under 0.2 ms |
| Allocation and destruction of large objects | Clip buffers freed on the message thread from the retire queue, never on the audio thread; no longer zero-filled | Timed: "free finished sounds" under 0.1 ms |
| Logging | Calling thread, a short write under a mutex; the message thread logs only scan start and end | Not timed separately; inside "scan finished" |
| Report and Library Health generation | Worker threads with their own connections | Timed: "report: request" and "library health: request" under 1.2 ms |

### SV-R24, round 6: three-state metadata (approved in principle)

1. **Reproduction status.** Two new defects reproduced by tests:
   - edit functions could not be combined into one transaction ("cannot start a transaction within a transaction");
   - "Clear" existed only implicitly (choosing "No category", or emptying a field).
2. **Root cause.** Each library edit function opened its own transaction. The inspector offered Reset as a link but no explicit Clear.
3. **Source files and functions.** `modules/sv_db/src/Database.cpp` (`Transaction` as a savepoint when nested); `app/gui/Inspector.cpp` (`showFieldMenu`, `fieldRows`); `tests/unit/test_edits.cpp`.
4. **Correction.**
   - **Explicit actions.** Right-clicking a field's name (category, type, root note, tempo, key) offers:
     - **Clear: set to none**;
     - **Reset to automatic (value)**;
     - **Undo (edit)** and **Redo (edit)**, both named.
   - The Reset link and the Edit menu stay.
   - **Batches.** Edit functions compose into one transaction as savepoints.
   - **Audio.** No source file is touched by any metadata change (INV-01).
5. **Regression tests.**
   - `An explicitly empty category stays empty through restart, rescans, re-analysis, reclassification and backup (SV-R24)`: the DJ Nut Nut case, reopening the database, incremental and full rescans, the metadata pass after a rules version change, backup and opening the backup.
   - `Edits applied to several samples in one transaction follow the same rules as single edits (SV-R24)`.
   - Migration: "none" made after upgrading survives a restart (`[migration]`).
   - Interface model: the evidence self-test.
6. **Validation methodology.** Tests; owner check (testing guide).
7. **Phase allocation.** Phase 1. Bulk editing across many samples, with the persistent journal (F-06), is Phase 2 (KI-48).
8. **Resolution status.** Corrected; awaiting the owner's check.

### SV-R29 and D-27, round 6: acknowledgement history

1. **Reproduction status.** Not a defect. Round 5's table kept only the latest acknowledgement, and withdrawal deleted it.
2. **Root cause.** One row per sample and warning; no fingerprint.
3. **Source files and functions.** `schema/migrations/0005_user_resets_and_acknowledgements.sql` (table, view `warning_acknowledgement_state`); `modules/sv_library/src/Edits.cpp` (`acknowledgeWarning`, `removeAcknowledgement`, `acknowledgement`, `acknowledgementHistory`); `app/gui/LibraryHealth.cpp`, `HealthWindow.cpp` (filter "Acknowledged, needs review"), `AppModel.cpp` (Analysis tab text).
4. **Correction (D-27).**
   - **What each acknowledgement records:** your verdict, the method version, the finding acknowledged, and a fingerprint of the source (its content hash, or else size and modification time).
   - **History.** Withdrawing or changing the verdict ends the row ("withdrawn" or "replaced"); nothing is deleted.
   - **Needs review.** An acknowledgement needs review when the file has changed, or when the current finding differs from the one acknowledged. A newer method that reaches the same finding leaves it current.
   - **Display.** Needs-review warnings are listed again under "Not acknowledged" and under their own filter. Measurements are never changed.
   - **Schema.** Migration 0005 was changed before any release; no owner database contains it.
5. **Regression tests.** `Acknowledging a warning keeps every measurement and its history (SV-R29, D-27)`: measurements unchanged; re-measurement; replacement; withdrawal; history of two; finding changed (needs review); method changed with the same finding (current); source file changed (needs review); history of three.
6. **Validation methodology.** Tests; owner check.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Implemented; awaiting the owner's check.

### SV-R13 and SV-R28, round 6: reference purpose as evidence

1. **Reproduction status.** Reproduced from the source.
   - In a reference library every file not typed by you as a sample was treated as music. A 1 s kick there was hidden from sample searches.
   - Unidentified reference content was shown as "Track".
   - Acapellas named like releases became tracks.
2. **Root cause.** Round 4's Q3 rule (reference purpose overrides the type), and a browser label that used the music flag as "Track".
3. **Source files and functions.** `modules/sv_library/src/ContentType.cpp` (`classifyContent`, content-type/2.1), `Resolve.cpp`, `modules/sv_search/src/Search.cpp` (music definition), `app/gui/Panels.cpp` (label).
4. **Correction.**
   - **Strong sample evidence wins in a reference library.** Loop or one-shot naming, sampler metadata, a sound under 10 s that is not an album piece, or acapella/stem naming: the file is classified by the sample rules.
   - **What counts as music there.** Music in a reference library is anything whose type, yours or automatic, is not a sample type.
   - **Acapellas and stems** are source material: a long recording when 60 s or longer. An instrumental version stays a track.
   - **Unidentified reference content** shows "Unidentified (reference)", never "Track".
   - **Your decisions win** (`content_type_user`).
   - The version change runs the classification-only pass once on upgrade, with no decoding.
5. **Regression tests.**
   - `A mixed collection: tracks, mixes, acapellas, stems, loops, one-shots, field recordings, misleading names and folders`: 22 cases.
   - `Music is left out of sample searches by default, found with an explicit music search, and owner decisions win`: two scanned libraries, a full rescan.
   - The round 4 reference test is updated: its 1 s sample is now a one-shot.
6. **Validation methodology.** Tests; owner check that ordinary sample searches return no complete music (A-13).
7. **Phase allocation.** Phase 1. Audio-based music recognition remains Phase 4.
8. **Resolution status.** Corrected; owner check outstanding.

### SV-R18, round 6: validating progressive loading

1. **Reproduction status.** Validation work; no new defect in the loader. ThreadSanitizer found a race in a dependency (see SV-R16).
2. **Root cause.** Not applicable.
3. **Source files and functions.** `modules/sv_engine/include/sv/engine/Audition.h`, `src/ClipLoader.cpp` (test hooks `poisonUnwrittenForTests`, `readDelayMicrosForTests`, off by default); `tests/unit/test_engine.cpp`.
4. **Correction.** Test hooks only. Underrun recovery stays as built, with internal constants (3 ms ramps, 20 ms recovery); no adaptive buffering is added.
5. **Regression tests.**
   - `Unwritten frames never reach the output, on slow storage with underruns and recovery`:
     - every new buffer is filled with NaN before loading;
     - a 20 s clip loads slower than real time while a real-time render loop plays it, at 44.1 and 48 kHz;
     - no NaN reaches the output, and playback catches up (5 underruns at 44.1 kHz) and resumes.
   - `Repeated cancellation and loading, every source rate, and shutdown during a load`:
     - 60 requests, each abandoning the last;
     - sources from 8 kHz to 192 kHz converted with correct length and pitch;
     - destroying the loader mid-load returns in about 60 ms.
   - Simultaneous scanning and auditioning: the stress script (SV-R26).
   - Seeking: Phase 1 has none (KI-47).
6. **Validation methodology.**
   - **Sanitizers.** ASan and UBSan run all tests on Linux CI.
   - **ThreadSanitizer**, local run of the engine, scanning, edits, upgrade, lifecycle and stress tests (48 cases): no race in SONIC-VAULT's code. The only reports are in libebur128 (KI-43). Two timing checks fail under TSan's slowdown (KI-44).
   - **Real-time hooks.** No allocation, free, lock or I/O on the audio thread (`[rt]` tests).
   - **On the owner's Mac.** One long-MP3 audition and an external SSD (testing guide).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** **Provisionally improved**, pending the reference-Mac audition figures.

### SV-R16, round 6: wider corpus and DC wording

1. **Reproduction status.** Validation work. Three of my own expected values were wrong (see 6); the detector was right.
2. **Root cause.** Not applicable.
3. **Source files and functions.**
   - `tests/dsp/dsp_report.cpp` (DSP-R16-11 to -20);
   - `tests/dsp/independent/true_peak_saturated_break.py`;
   - `modules/sv_analysis/src/Analyser.cpp` (DC comment; `ebur128_init` serialised);
   - `app/gui/AppModel.cpp` (DC text).
4. **Correction.**
   - **Corpus.** Asymmetric kick, normalised and hard-clipped; 808 with pitch glide, normalised and tanh-saturated; Reese from naive saws at −0.3 and −3 dBFS, and hard-clipped; a jungle break saturated at −0.5, −3 and −8 dBFS, and hard-clipped; square waves at −1 and −3 dBFS; a clean sine normalised in 24-bit.
   - **DC wording.** The uncertainty is shown as "estimated uncertainty". It is a guaranteed bound only for a pure tone's incomplete cycle (KI-46).
   - **Measured, not judged.** Classes describe the waveform: a normalised sample, a distorted bass or a clipped break is not "defective" because of its class (KI-45).
5. **Regression tests.** DSP report: 64 rows, all PASS.
6. **Validation methodology.**
   - Expected classes come from the signals, not the detector. Naive saw and square edges and saturated noise overshoot when reconstructed (Gibbs), so "true peak over" is correct for the Reese at −0.3 dBFS, the square at −1 dBFS and the saturated break at −0.5 and −3 dBFS.
   - The break at −3 dBFS was checked **independently** with scipy's 8× polyphase resampling: +2.61 dBTP (and −2.39 dBTP at −8 dBFS, where "none" is expected and measured).
   - Soft saturation is not detected (DSP-R16-14).
7. **Phase allocation.** Phase 1; validation against reference material with known answers continues.
8. **Resolution status.** Measured; thresholds provisional; mechanism validation outstanding.

### SV-R25 and SV-R27, round 6: scan lifecycle

1. **Reproduction status.** Reproduced from the source.
   - The reason of a scan was kept only in memory.
   - A scan interrupted by the app stopping stayed "running" in the database.
   - An offline library's job was "failed" with no cause.
2. **Root cause.** `scan_jobs` had no reason or outcome detail.
3. **Source files and functions.** Migration 0005 (`scan_jobs.reason`, `ended_by`); `modules/sv_library/src/Scanner.cpp` (`run`, `markInterruptedScans`); `app/gui/AppModel.cpp` (start-up).
4. **Correction.**
   - Every scan job stores its reason and how it ended: completed, cancelled, failed, offline or interrupted.
   - A scan left running by a previous session is marked interrupted at start-up.
   - A scan that fails records it.
   - Round 5's corrections stand: one record per scan, no automatic re-decoding of unchanged failures, notifications filtered and checked, throughput separated and summed over libraries, no rate for zero-file scans.
5. **Regression tests.** `Every scan records its reason, lifecycle and outcome: completed, cancelled, offline, interrupted (SV-R25, round 6)`:
   - cancelled part-way, then completed without re-analysing;
   - two libraries, one job each, counts added up;
   - unchanged files skipped;
   - an external drive away (offline; data kept, nothing marked missing) and back (nothing re-analysed);
   - an interrupted job;
   - the app's own database, journal and log inside a library never starting a scan.

   Round 5's watcher, verification, known-failure and timing tests remain.
6. **Validation methodology.** Tests; the owner's report.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; awaiting the owner's report.

### SV-R22, round 6: every released schema

1. **Reproduction status.** Coverage gap. Only schemas 2 and 4 had fixtures, without collections or favourites.
2. **Root cause.** Fixtures were made for the findings of the time.
3. **Source files and functions.**
   - `tests/fixtures/legacy/library-d57332e-schema3.sqlite` (new) and `library-aa4cf52-schema4.sqlite` (rebuilt);
   - `tools/repro/fixture_user_data.sql`, `make_schema_fixtures.sh`;
   - `tests/unit/test_upgrade.cpp`;
   - `tools/package/check_packaged_app.sh`.
4. **Correction.**
   - **Released test builds:** `85407a4` (schema 2), `d57332e` (schema 3), `e93a165` and `aa4cf52` (schema 4).
   - **How the fixtures are made.** Each starts from the first build's fixture plus the same user data (favourites, tags, a song project with two originals and a virtual sample, its recipe). It is then migrated and fully scanned by that build's own code.
5. **Regression tests.**
   - `Libraries from every released test build upgrade with all user data kept (SV-R22, round 6)`, for schemas 2, 3 and 4:
     - a backup named for the old version;
     - locked root note, rating, notes, favourites, tags, rejected and confirmed labels, collections, virtual sample and recipe kept;
     - nothing outdated after one scan;
     - "none" and an acknowledgement made after upgrading survive a restart.
   - `A failed upgrade leaves the library as it was; the backup restores; newer libraries are refused unchanged`:
     - an object in the way of migration 0005 makes the whole upgrade fail, leaving schema 4 and all data, with nothing half-applied;
     - the upgrade succeeds once the object is removed;
     - the pre-upgrade backup restores and upgrades again;
     - a newer library is refused byte-identical, with no backup.
   - **Packaged-app check.** The app taken out of the final DMG upgrades schemas 2, 3 and 4.
6. **Validation methodology.** Tests; the packaged-app check on CI; the owner's first start of this build (schema 4 to 5).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; independent review outstanding. The owner is never asked to delete or recreate a library as a workaround.

### SV-R14, round 6: owner verification of the six files

1. **Reproduction status.** The files are the owner's; not seen.
2. **Root cause.** Not established, and not assumed to be corruption.
3. **Source files and functions.** `app/gui/LibraryHealth.cpp` (reasons and the "tried" decoders per file); `docs/phase-1/TESTING-ON-YOUR-MAC.md`.
4. **Correction.**
   - **What is recorded.** Each failure records the decoder version, every decoder tried and its reason, as listed in Library Health › Decode failures and › Unsupported.
   - **Owner procedure (testing guide).** Using software other than SONIC-VAULT:
     - Reveal in Finder;
     - Quick Look;
     - Get Info for the size;
     - optionally QuickTime Player or another audio editor.
5. **Regression tests.** Round 5's (known failures not re-decoded). The procedure is manual.
6. **Validation methodology.** The owner's check with independent software.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** **Passed for owner acceptance (1 December 2026).** The owner verified the six files with independent software: all six show problems in other applications as well. No SONIC-VAULT decoding defect is currently demonstrated.
   - **Kept:** failure reasons and decoder attempts in Library Health, and Retry / Retry All Failed.
   - **Never done to the files:** no deletion, modification or repair.
   - **Outstanding:** independent engineering review. A file that later plays elsewhere but not in SONIC-VAULT would reopen the finding as a decoder defect.

### SV-R30, round 6: pitch corpus limitations

The pitch characterisation corpus (SV-R04) is retained in the DSP report: detuned Reese, FM bass, sub bass, missing fundamental, distorted bass, supersaw, a 60 ms sine, an 808 pitch drop, vibrato, a C major chord, snare, closed hi-hat and white noise. Its limits:
- it is synthetic;
- the detector estimates a single fundamental (monophonic) and is not a key detector;
- chords and polyphonic material are expected to give no root note;
- the confidence threshold is provisional.

Manual notes and keys are stored apart from detector output and are never reported as missing (round 5 tests). No change in round 6.

## Final corrective cycle (rounds 7 and 8, 1 December 2026)

The reviewer's instructions after the owner's acceptance testing of `c7b7b5f7` asked for SV-R31 to SV-R38 and the metadata menu. Each part follows the eight headings above. All evidence is implementation-generated: this implementation's own tests, CI runs, sandbox runs and renderings. **Phase 1 is not signed off; Phase 2 has not started.**

The commits:
- `b39ca1d`: SV-R31.
- `bf3eff6`: SV-R33, SV-R34, SV-R36, SV-R38 and migration 0006.
- `64d9d1e`: SV-R32, SV-R35, SV-R37 and the menu.

### SV-R31: libebur128 thread safety

1. **Reproduction status.** **Reproduced** in the sandbox with ThreadSanitizer, by the test "Loudness, true peak and loudness range are identical measured in parallel and serially (SV-R31)": 27 analyses on 8 threads, three rounds.
   - With round 6's mutex around `ebur128_init` only: 2 reports remained.
   - After the correction: 0. Broad TSan run of 51 test cases (engine, scan, responsiveness, edits, upgrade, lifecycle, stress, persistence, threads, contention): 14,627 assertions, 0 reports.
2. **Root cause.** libebur128 1.2.6 (commit `67b33abe`, MIT) keeps four file-scope tables: `relative_gate_factor`, `minus_twenty_decibels`, `histogram_energies[1000]` and `histogram_energy_boundaries[1001]`.
   - **Written** by every `ebur128_init` (`ebur128.c` lines 513-523).
   - **Read** while measuring: in `calc_gating_block` during `ebur128_add_frames_*` (lines 698, 757), in `ebur128_gated_loudness` (1006, 1072, 1112) and in `ebur128_loudness_range` (1168, 1309-1389).
   - **Reachable in production: yes.** The scanner analyses files on several worker threads, so one file's `init` runs while another file's measurement reads the tables. The values written are the same constants every time, which is why no wrong measurement was ever seen, but it is a data race and undefined behaviour.
   - **Serialising `init` alone does not fix it:** it does not stop `init` writing while another thread reads.
3. **Source files and functions.** `modules/sv_analysis/src/Analyser.cpp`: `ebur128Tables()`, the `ebur128_init` call, `ebur128_add_frames_float`, the momentary loudness reads and `finish()`.
4. **Correction.** One process-wide `std::shared_mutex`:
   - `ebur128_init` holds it **exclusively**;
   - every other libebur128 call (adding frames, momentary, integrated, range, true peak) holds it **shared**.

   Measurements therefore still run in parallel and only wait while a new file's state is being created. libebur128 itself is not modified. No suppression file is used.
5. **Regression tests.** The parallel-versus-serial test above, tagged `[threads]` so the TSan job runs it.
6. **Validation methodology.**
   - Bit-identical integrated loudness, loudness range and true peak, serial versus parallel.
   - The DSP report: 64 rows PASS on `64d9d1e`, including the loudness and true-peak references.
   - ThreadSanitizer before and after.
   - Scan throughput in the sandbox did not change beyond run-to-run variation (81-86 versus 84-94 files/s, measured while TSan ran at the same time). Not measured on the reference Mac.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected. The acceptance blocker (a production-reachable race) is removed, subject to independent review.

### SV-R32: waveform accuracy

1. **Reproduction status.** **Reproduced** with the released build `c7b7b5f7` (built from that commit in the sandbox) on nine generated reference signals (`svault gen-waveform-set`). The renderings are in [`docs/reviews/round-7-8/waveforms/`](../reviews/round-7-8/waveforms/):
   - a 0.12 s hi-hat drawn as about 21 blocks;
   - single-sample impulses drawn as wide bars;
   - an asymmetric stereo file drawn as one solid symmetric block.
2. **Root cause.** The overview peaks (`peaks/1`, made during scanning):
   - min/max over fixed 256-frame chunks, resampled to 1,024 columns, so short sounds had very few chunks;
   - all channels folded into one;
   - 8-bit;
   - drawn in tiles as mirrored bars at a 4 px pitch, which removed sign and asymmetry.
3. **Source files and functions.**
   - New module `modules/sv_waveform`: `Levels.h/.cpp` (`LevelBuilder`, `Levels::envelope`, `levelFor`, `detailAvailable`, `encode`, `decode`) and `Service.h/.cpp`.
   - `app/gui/Widgets.cpp` (`drawWaveform`), `app/gui/Panels.cpp` (tiles, rows, large display), `app/gui/AppModel.cpp` (`waveform`).
   - `tools/svault/Synthetic.cpp` (`generateWaveformSet`), `app/Main.cpp` (renderings wait for levels).
4. **Correction.** See [ADR-0009](../adr/ADR-0009-multiresolution-waveforms.md) (proposed):
   - signed min/max per block and channel, 16-bit, relative to the file's full scale; minima round down and maxima up;
   - every sample kept below 16,384 frames; otherwise 8,192 to 16,383 base blocks, with coarser levels by four;
   - each column uses blocks of at most a quarter column;
   - one column per device pixel (2 per point on Retina); samples joined by lines when a sound has fewer samples than columns;
   - levels of detail: thumbnails fold channels; browser rows and cards show one lane per channel when there is room; the large display shows labelled L and R lanes.

   Levels are made on demand (SV-R37): no re-analysis of the library. Groundwork for zoom and editing: `envelope` takes any frame range, and `detailAvailable` tells a future zoomed view when it must read the source.
5. **Regression tests.** `tests/unit/test_waveform.cpp`. Every column at widths from 1 to 6,000 columns is checked against the min/max computed directly from the PCM, for every channel and folded:
   - an impulse; a closed hat (stereo); a snare; a kick with an asymmetric first cycle; an 808;
   - a stereo Reese; a 16-hit break; asymmetric stereo; a 10-minute recording with silences and a one-sample click.

   A column must hold everything its samples reach, and nothing beyond one block on either side. Further tests: impulse height and sign at every width; silence; decay; float overs; encoding and damaged data.
6. **Validation methodology.**
   - The PCM reference is computed in the test from the samples, never from the engine.
   - Visual before-and-after renderings at 1× and 2×, made by the released build and this build from the same files.
   - Screenshot baselines are **not** changed (rule 8): CI's comparison fails by design (KI-34) until the owner approves.
7. **Phase allocation.** Phase 1. Zoom, sample-level editing views, ruler, cursor and transient markers come with the sample editor (Phase 3).
8. **Resolution status.** Corrected; **the tile style is a design change awaiting owner approval** (ADR-0009, decision D-28 pending).

### SV-R33: loop and one-shot classification

1. **Reproduction status.** **Reproduced** with the parser on the reviewer's example `AKOV_Bass_F# (6)`. Its categories were `bass` (0.60) and `loop.bass` (0.65), so the primary category was "Bass loop". The content type was One-shot (shorter than 3 s).
2. **Root cause.**
   - The vocabulary added each depth-1 category's slug word. For the `loop` children that word is the instrument: `bass`, `drum`, `vocal`, `percussion`, `melodic`. So any "Bass" or "Vocal" matched "Bass loop" or "Vocal loop", with a higher confidence than the instrument.
   - The type used separate rules. Length alone (< 3 s) set "one-shot" at 0.65, ahead of a tempo in the name.
3. **Source files and functions.**
   - `NameParser.cpp`: `Vocabulary::load` (loop children no longer add their slug word; "drum" alone means drums).
   - `ContentType.cpp`: `classifyContent` (loop categories as loop evidence; tempo weighed against length in beats; length alone gives 0.5, "uncertain").
   - `Resolve.cpp`: a loop category becomes its instrument when the type, yours or automatic, is one-shot or multisample.
   - `Inspector.cpp` and `Panels.cpp`: "uncertain" and "One-shot?".
4. **Correction.**
   - Category and type now come from the same evidence.
   - A loop category from a synonym ("beat", "top") counts as loop evidence, but never vetoes a track title ("Soul Beat Runna").
   - A tempo in the name makes a loop when the length is a whole number of beats (a bar at 174 BPM lasts 1.38 s), or when the file is 3 to 90 s long.
   - A short file with no other evidence is a one-shot at 0.5, shown as **uncertain**. A type you set counts as confirmed, and a category you set or cleared is never touched.
   - Rule versions: `name-parser/1.3`, `filename/1.3`, `folder/1.3`, `content-type/2.2`. One classification pass runs on upgrade; nothing is decoded.
5. **Regression tests.**
   - `test_pitch_and_type.cpp`: "A bare instrument word is the instrument, not a loop", and the scanned test, where a type you set changes the automatic category, and a category you cleared stays cleared.
   - `test_findings.cpp`: the track tests are unchanged and still pass, including the reviewer's 22-case collection.
6. **Validation methodology.** Tests; the owner's check in testing guide §16.
7. **Phase allocation.** Phase 1. Audio-based loop detection (onsets, periodicity) is Phase 4 with the classifier.
8. **Resolution status.** Corrected, subject to owner check.

### SV-R34: pitch class and octave

1. **Reproduction status.** The parser was already correct: it read `F# (6)` as pitch class F# with no octave, and 6 as a sample number.
   - The reported "F#0" came from the root-note evidence that combined the name's F# with the **measured** pitch's octave. It was recorded with source "filename", so the inspector said "F#0, from the name".
   - With the default naming (C3 = MIDI 60, as in Ableton), a bass measured near 46 Hz is MIDI 30, which is F#0.

   Without a measured pitch, no root note was given. Separately, "Fm" matched the FM-bass category as well as F minor, and a mode written as a separate word ("Eb minor") was ignored.
2. **Root cause.**
   - The pitch class and the octave were not stored apart, and the combined evidence was attributed to the name.
   - FM was matched case-insensitively.
3. **Source files and functions.**
   - `Resolve.cpp`: new `pitch_class` evidence; root note only with octave evidence; the combined root has source `dsp`; conflicts are flagged.
   - `NameParser.cpp`: `isKeyToken`, mode words.
   - Migration `0006_pitch_class_and_storage_kind.sql`.
   - `Search.cpp`: note search uses the pitch class when there is no root note.
   - `AppModel.cpp`, `Inspector.cpp` and `Panels.cpp` show "F#, octave not known", or a measured root with its frequency.
4. **Correction.** Kept apart:
   - **pitch class** (attribute `pitch_class`, from every pitch evidence);
   - **octave and absolute root note** (`root_note`: from sampler metadata, measured pitch, an octave written with the note such as "F#1", or you);
   - **key** (`key`);
   - **measured frequency** (features);
   - **name evidence** (assertions with source `filename` and the matched text);
   - **your values** (user rows; never changed by automation).

   An unspecified octave stays unspecified. When the name's pitch class disagrees with the measured pitch, no root is built from the name and both fields are flagged as conflicting.
5. **Regression tests.** `test_pitch_and_type.cpp`:
   - a 16-case table: sharps, flats, keys, modes as words, punctuation, sample numbers "(6)", "_6", " 1", "-2", "(12)", and written octaves;
   - "Fm" versus "FM" and "fm";
   - a scanned test: name and measurement agree; no measurable pitch; written octave; disagreement; note search; cleared and set roots through a full rescan;
   - the upgrade test: the schema 5 fixture's F# Reese gets pitch class 6 and keeps your locked root.
6. **Validation methodology.** Tests; the owner's check in §16.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected, subject to owner check.

### SV-R35: foreground intervals outside scanning

1. **Reproduction status.** **Not reproduced.** The interaction self-test in the sandbox recorded 0 foreground intervals over 83 ms outside scanning. The owner's two intervals (longest 474.6 ms, about 441 ms not covered by timed operations) cannot be attributed from the earlier report: it recorded only timed operations.
2. **Root cause.** Not established. It is **not** assumed to be macOS scheduling.
3. **Source files and functions.**
   - `app/gui/StallMonitor.h/.cpp`: `noteEvent`, `noteState`, `noteInput`, thread CPU and page faults per interval.
   - `app/gui/MacSystem.mm`: `installSystemEventObservers`.
   - `app/gui/MainComponent.cpp`: input notes.
   - `app/gui/AppModel.cpp`: modal and pop-up state.
   - `app/gui/Evidence.cpp`: the new table.
4. **Correction (instrumentation).** Each interval of 60 ms or more now records:
   - the **message thread's CPU time** in the interval. Near the interval means the thread was busy, in timed or untimed code (drawing, layout, AppKit); near zero means it waited or was not scheduled;
   - **pages read from disk** by the process (major faults);
   - **time since the last mouse or key input**;
   - **system events**: app activated or resigned, system sleep or wake, displays sleep, wake or change, window visibility change, thermal state change, user session change;
   - **states active during it**: menu tracking, window live resize, a JUCE pop-up menu or modal window.

   The report lists every foreground interval over 83 ms outside scanning in its own table, apart from the scanning test.
5. **Regression tests.** "Long intervals record message-thread CPU, page faults, input and system events (SV-R35)" (`test_scanning.cpp`, tag `[ui]`). The interaction self-test produces the new table.
6. **Validation methodology.** The owner's next report (testing guide §16). A long interval will show which of the above applied.
7. **Phase allocation.** Phase 1 instrumentation. Any cause found is corrected in the phase it belongs to.
8. **Resolution status.** **Open, pending data.** It is kept apart from the passed scanning test (A-02).

### SV-R36: audition measurement consistency

1. **Reproduction status.** **Explained** from the code and the owner's figures.
   - The primary summary (median 6.8, p95 13.1, max 23.4 ms) started at the **audition request**, after the interface had handled the new selection.
   - The stage table's total (7.7 / 14.7 / 26.3 ms) started at the **selection input event**.
   - Both ended when the audio thread started the sound, and both covered the same 45 auditions. The differences (0.9 / 1.6 / 2.9 ms) are the selection handling.
2. **Root cause.** Two spans with the same name ("selection to first block") and different start points.
3. **Source files and functions.** `AppModel.cpp` (`tick`, `auditionSelected`, `performanceSummary`), `AppModel.h` (`AuditionRecord::requestToBlockMs`), `Evidence.cpp`.
4. **Correction.** One authoritative metric, recorded for every audition:
   - **selection to first audio block**: from the key press or click (or the audition request when there was none, such as Space) to the audio thread starting the sound;
   - **audition request to first audio block**: the same auditions and end point, named for what it is;
   - **audition request to play command**: decoding and conversion, or a cache hit.

   The report states the boundaries and which metric is authoritative. For the owner's session the authoritative figures are therefore **p50 7.7, p95 14.7, max 26.3 ms**. The earlier "p95 13.1 ms" was the request-based span.
5. **Regression tests.** The interaction self-test produces both spans from the same auditions.
6. **Validation methodology.** Code inspection; the owner's next report.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected.

### SV-R37: waveform peak loads

1. **Reproduction status.** **Explained** from the code. `AppModel::peaks()` opened a timed "load waveform peaks" scope on every call. Paint called it once for every visible row on every repaint, so the 58,696 were mostly lookups in a memory map, not loads. A miss read the peaks SQLite database **on the interface thread, during paint**. The map was cleared all at once above 4,000 entries.
2. **Root cause.** Lookup and load were not separated, and the disk read happened in paint.
3. **Source files and functions.** `modules/sv_waveform/src/Service.cpp`, `AppModel::waveform`, `Panels.cpp` (paint), `MainComponent.cpp` (`onWaveforms`), `Evidence.cpp`, `Main.cpp` (self-test check).
4. **Correction.**
   - **`find()`** looks in memory only: a short lock, no disk, no decoding.
   - **`request()`** queues. Requests for the same key are merged; the highest priority and newest go first, with the large display ahead of rows.
   - **Two workers** read the disk cache or decode the source read-only, then trigger one coalesced repaint.
   - **Bounds:** memory LRU 96 MiB; disk LRU 1 GiB, trimmed to 90 %.
   - **Invalidation:** by fingerprint (audio hash, size, modification time) and by algorithm version. Old versions are removed at start; a file changed since its scan is drawn but not cached.
   - **Never downloaded:** cloud placeholders.
   - **Counters**, in the report: lookups, memory hits and misses, requests and merges, disk reads, hits and writes, generations and failures, evictions, time, memory and disk use, and disk or decoding on the interface thread.
5. **Regression tests.** `test_waveform.cpp`, service tests:
   - made off the interface thread;
   - memory bounded by bytes;
   - lookups never read the disk;
   - a new session served from disk with no decoding;
   - disk bounded with eviction;
   - algorithm-version removal; stale sources; failures not retried in a loop;
   - sources unchanged (SHA-256).

   The interaction self-test fails if any disk read or decoding happens on the interface thread. Sandbox run: 712 lookups, 700 memory hits, 12 generations, 0 on the interface thread.
6. **Validation methodology.** Tests, the self-test and ThreadSanitizer (`[waveform][threads]`, 0 reports).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected; the owner's report will show the counters on the real library.

### SV-R38: storage location of auditions

1. **Reproduction status.** **Explained** from the code. The owner's external-SSD hardware cannot be examined from here.
2. **Root cause.** The label was `is_removable OR is_network ? "external" : "internal"`. `is_removable` came from the volume's removable and ejectable flags, recorded once at registration. Any volume not flagged removable or ejectable became "internal": **unknown defaulted to internal**. Some external drives, notably Thunderbolt NVMe enclosures, report themselves as fixed, internal or not ejectable. The volume record was also never refreshed.
3. **Source files and functions.**
   - `modules/sv_platform`: `StorageFacts` and `classifyStorage` (portable), `volumeForPath` (macOS: DiskArbitration device internal, protocol, removable and ejectable; URL keys for internal, local, removable and ejectable; startup-device comparison).
   - `Libraries.cpp`: `upsertVolume` and `refreshVolumeStates` refresh it.
   - Migration 0006: `volumes.storage_kind`, `storage_evidence`.
   - `AppModel::auditionSelected` and `Evidence.cpp`.
4. **Correction.**
   - **network**: not a local file system.
   - **internal**: only on the startup disk's device or APFS container.
   - **external**: removable, ejectable, reported as not internal, or on USB, Thunderbolt, FireWire or SD.
   - **unknown**: anything else, including a device that reports itself as internal but is not the startup disk.

   The facts are stored as evidence ("bus: USB; ejectable: yes") and refreshed every time the volume is seen. Auditions are grouped by storage and separately by "decoded sound in memory" versus "read from storage".
5. **Regression tests.** "Storage kind comes from what the system reports and is never assumed internal (SV-R38)": every rule, the evidence text, the real volume, and the startup disk on macOS (run on the CI Mac).
6. **Validation methodology.** Tests; the owner's report after auditions from both drives.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected. If the owner's SSD reports itself as internal, it will now show as "unknown" with the reason, never as internal.

### Metadata menu discoverability

1. **Reproduction status.** The owner found the menu only by being told to right-click.
2. **Root cause.** The only way in was a right-click on the field name, with a tooltip.
3. **Source files and functions.** `app/gui/Inspector.cpp`: `FieldMenuButton`, `placeWithMenu`, `showFieldMenu (field, target)`.
4. **Correction.** A visible control (three dots, 32 × 32 px, with focus ring and tooltip) beside Category, Type, Root note, Tempo and Key. It opens the same menu (Clear: set to none, Reset to automatic, Undo, Redo) anchored to the control. Right-click is kept, and Clear, Reset, Undo and Redo stay distinct.
5. **Regression tests.** The existing edit tests (SV-R24). The renderings show the controls.
6. **Validation methodology.** The owner's check in §16.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected, subject to owner check.

### Testing guide correction

The guide said "the status bar" for re-analysis progress. That status is in the **top bar, at the top right of the window**, and every mention is corrected. Section 15 is marked as completed and not to be repeated. Section 16 is the targeted check list for this build.

## Round 10 (1 December 2026)

The owner tested build `8a1adc45b0ef` (schema 6) and reported a library on an external SSD that shows only three of its files (SV-R42), asked for global search to be made explicit (SV-R43), and reported 44 auditions with storage "unknown" (SV-R38 follow-up). Each part follows the eight headings above. All evidence is implementation-generated: this implementation's own tests, CI runs and sandbox runs. **Phase 1 remains on hold** pending the owner's confirmation of SV-R42 and independent engineering acceptance.

The commits:
- `9500c16`: discovery (SV-R42), migration 0007, the SV-R38 refresh.
- `3203f1c`: All Samples and the scope selector (SV-R43); Folder walk in Library Health and the report.
- `ec2386d`: the schema 6 upgrade fixture.
- `0d70fb3`: the reproduction against `8a1adc45b0ef`; files that cannot be opened to check are reported; the open-file test.
- `24744b6`: library names kept out of the privacy-safe Library Health export (found by the CI evidence self-test).
- `d49f97d`: the disk-image test fails instead of skipping.
- `7cc090b`: files that could not be read from the disk keep the system's reason and are retried by every scan.

### SV-R42: external SSD library discovery

1. **Reproduction status.** The mechanism is **reproduced** in the sandbox against the owner's build: `tools/repro/sv_r42_discovery_repro.py` generates a library with audio at depths 0 to 5, scans it twice (a first scan and an incremental rescan) with the svault of `8a1adc45b0ef` and with this branch's. Results: [sv-r42-reproduction.json](../reviews/round-10/sv-r42-reproduction.json).

   | Scenario (13 visible audio files) | `8a1adc45b0ef` | This branch |
   |---|---|---|
   | A. Every folder readable | 8 indexed; rescan 0 new, 8 unchanged; no warning | 13 indexed; walk complete; 3 recognised by content, 1 folder link followed |
   | B. One folder without permission (run as a non-root user) | 8 indexed; the folder skipped **without any message** | 13 indexed; warning "1 folder in "Samples SSD" could not be read (Permission denied)"; recorded with the error |
   | C. One folder that cannot be opened for another reason (open-file limit 12, so "Too many open files") | **2 indexed in every scan**; first scan "finished, found 2, failed 0"; rescan "found 2, analysed 0, skipped 2, failed 0"; the only trace is a log line "stopped early" | 13 indexed; walk complete |

   Scenario C is the owner's pattern: a few files, a rescan with 0 new, 0 failures and the rest unchanged, in about no time, the same in every scan. **The owner's folder itself has not been examined** (the collection stays on the owner's Mac), so which error stops the walk there is **not established**. The new build names it: after one rescan, Library Health › Folder walk shows each folder that could not be read with the system's message, and the report's `folder_walks` gives the counts and error codes without paths.

2. **Root cause.** The walk in `Scanner::run` (`8a1adc45b0ef`, lines 447-492) was one `std::filesystem::recursive_directory_iterator` with `skip_permission_denied`, sharing one error code with the file checks:
   - **Any error other than "permission denied" while opening or reading a folder ended the whole walk** (EPERM "Operation not permitted", EIO, EMFILE "Too many open files", ENAMETOOLONG for paths over macOS's 1,024 bytes, a drive going away). The files already passed, in the file system's listing order, were kept; the rest were never seen. One line went to the log, the scan was reported as finished, and the missing-file step was skipped, so nothing was marked missing either. A rescan stops at the same folder, so it finds the same few files, all unchanged: **0 new, 0 failures, N unchanged, in about no time**.
   - **Folders refused with "permission denied" were skipped silently**, everywhere in the tree.
   - **One open folder per level**: the iterator held every folder open down the current path, so a deep tree used one file descriptor per level.
   - **Extension only**: a file was taken only if its extension was supported. Classic Mac AIFF and WAV files often have none, and were never seen.
   - **Links and aliases**: symbolic links to folders were not followed, and Finder aliases (files, not audio by extension) were ignored.

   A related defect found while reproducing: a file that could not be **opened** during analysis (no permission, too many open files, an I/O error, a drive going away) was recorded as "cannot open for reading" without the reason and, being unchanged, was then treated as a known failure that rescans do not retry (E-39), until Retry All Failed. It did not cause the owner's numbers (they show 0 failures), but it would have hidden files after a drive problem.

   Checked and **not** a cause: extension case (already compared in lower case: `.WAV`, `.Aif` were found); hidden files (only names starting with a dot, which includes macOS's `._` AppleDouble files on exFAT); incremental filtering (unchanged files skip analysis, never discovery); overlap detection (applies when a library is added, not to files); volume identity and remount (a library whose volume is not mounted is reported offline, not "finished"). The library's root folder: the walk starts at the folder registered for the library; if that is a subfolder of the one the owner looks at, only its files appear. Library › Manage Libraries shows the folder.

3. **Source files and functions.**
   - `modules/sv_library/include/sv/library/Discovery.h`, `src/Discovery.cpp`: `discover`, `Walker::walk`, `Walker::file`, `strongContainer`, `DiscoveryReport` (`toJson`, `complete`, `underUnreadable`), `exclusionReasonText`.
   - `modules/sv_library/src/Scanner.cpp`: `Scanner::run`, stage 1; `Scanner::warnings`.
   - `schema/migrations/0007_discovery_record.sql`: `scan_jobs.discovery_json`.
   - `modules/sv_platform`: `isFinderAlias`, `resolveFinderAlias` (macOS: CFURL bookmark data; elsewhere: none).
   - `app/gui/LibraryHealth.cpp` (Folder walk section), `app/gui/Evidence.cpp` (`folder_walks`), `AppModel::statusText`, `tools/svault` (`scan` prints warnings).

4. **Correction.**
   - **Every folder is read on its own** with `directory_iterator` and error codes. A folder that cannot be opened, or is read only part-way, is recorded with the system's error code and message, and the walk continues with the rest. One folder is open at a time.
   - **Nothing is skipped silently.** Every file not taken is counted under a reason, with up to ten examples each: hidden, not an audio file (by extension), an audio or sampler format this build does not read (REX, SD2, sampler programs), no audio extension and not audio content, empty, an online-only file with no audio extension, a broken link, a link loop, a link into the same library, an unresolved Finder alias, a device or pipe, an entry that could not be examined, more than 128 folders deep.
   - **Files with no or an unknown extension** are taken when their first 64 bytes are an unambiguous container (RIFF/WAVE, RF64, Wave64, FORM/AIFF, fLaC, OggS, caff, ftyp, ID3). A file that cannot be opened to look is reported as "could not be examined", never as "not audio".
   - **Folder links** outside the library are followed (once each; loops and links back into the library are not). **Finder aliases** to folders and files are resolved on macOS without showing any interface or mounting anything.
   - **Missing files**: nothing under a folder that could not be read, and nothing behind a link or alias whose target could not be checked, is marked missing. Files are marked missing only where the walk read everything.
   - **Reporting**: each scan stores its walk (`discovery/2`) in `scan_jobs.discovery_json` (migration 0007). The status line says "N folders in "Library" could not be read: see Library Health › Folder walk" instead of "Library up to date"; while finding samples it shows files and folders so far. Library Health › Folder walk lists, per library, folders read and not readable, files seen, audio files (and how many by content), links and aliases followed, what was left out and why, and every folder that could not be read. The report's `folder_walks` has the same counts and the error codes, without paths or names.
   - **Read errors**: a file that could not be read from the disk keeps the system's reason ("cannot open for reading: Permission denied") and is tried again by every scan, as a cloud placeholder is; it is never a known failure.
   - The owner does not need to delete or rebuild anything: the next rescan (Library › Rescan New and Changed Files, or the library's own Rescan) finds the files the earlier walks did not reach.

5. **Regression tests** (`tests/unit/test_discovery.cpp`, `[discovery]`):
   - "Discovery finds audio at every depth, by extension in any case and by content, and names every file it leaves out (SV-R42)".
   - "One folder that cannot be read is reported and never stops the walk (SV-R42)": an injected error at three depths, and at the root.
   - "A folder without permission is reported with the system's error, not skipped silently (SV-R42)": chmod 000 on a folder and on a file with no extension. Skipped as root; run as a non-root user in the sandbox (7 assertions pass) and on the CI machines.
   - "Scanning a nested library finds every file; unreadable folders are recorded, warned about and not marked missing (SV-R42)": the record, the warning, nothing marked missing, an unreachable link target, sources unchanged.
   - "A library on a separately mounted volume (disk image) is found at every depth (SV-R42, macOS)": an exFAT disk image made with `hdiutil`, at every depth.
   - "Finder aliases to folders are followed and their files found (SV-R42, macOS)".
   - "Scanning, decoding, audition loading and waveform making leave no file open, also when they fail (SV-R42)": the number of open files is unchanged after three rounds of scans, decodes, audition loads and waveform requests, including an MP3 cut short, an MP3 named `.wav`, an empty file and text named `.aif` (POSIX).
   - "A file that could not be read from the disk keeps the system's reason and is tried again by the next scan (SV-R42)" (non-root).
   - The schema 6 upgrade test checks that the first scan after the upgrade records a complete walk with every file.

6. **Validation methodology.**
   - The reproduction above, before (`8a1adc45b0ef`) and after, on Linux (libstdc++). The macOS standard library (libc++) behaves the same way for these errors; the macOS-only tests run on the CI Mac.
   - Tests in the sandbox (as root and, for permissions, as a non-root user) and under ThreadSanitizer: 0 reports.
   - Each new test was checked to fail without its correction where that applies: the unreachable-link check (two files marked missing), the read-error retry (four assertions), the two storage tests.
   - The disk-image test fails instead of skipping if `hdiutil` cannot make or mount the image, so a green macOS run means it really ran.
   - The CI evidence self-test caught the library name in the privacy-safe Library Health export (the new Folder walk summary); corrected before this package.
   - **What would confirm it on the owner's library**: one rescan of the affected library with this build; Library Health › Folder walk then shows the files found and, for any folder still not read, the error.

7. **Phase allocation.** Phase 1.

8. **Resolution status.** **Closed for owner acceptance (1 December 2026).** The owner confirmed that Reveal in Finder opens the registered external-SSD folder and that it holds only three audio files: the reported discrepancy was an oversight, not a SONIC-VAULT discovery defect, and the investigation of the owner's folder is cancelled. The discovery defects found while investigating are real and stay corrected: the per-folder walk, the diagnostics (Library Health › Folder walk, `folder_walks`), Finder alias handling, enumeration error reporting, the read-error retry and all the regression tests are kept. No further external-SSD discovery testing is requested unless a relevant regression is introduced.

### SV-R43: global search across libraries

1. **Reproduction status.** **Established from the code.** Global search already existed: the source "all" searches every enabled library at once and is the launch default. It was reachable only by choosing the Browse tab or by clicking the already selected sidebar item again, neither of them documented, and nothing named the active scope except the results line ("from Library A and Library B").
2. **Root cause.** No visible entry point and no scope indicator.
3. **Source files and functions.**
   - `app/gui/AppModel.cpp`: `tree` (the All Samples item), `allSamplesCount`, `scopeLabel`, `scopeChoices`, `resultSummary`.
   - `app/gui/Panels.cpp`: `Sidebar` (selection, click, tooltip), `TopBar` (`scopeBox`, `showScopeMenu`, `onScopeChanged`).
   - `app/Main.cpp`: Library › Show All Samples. `modules/sv_search`: `Row.libraryId`.
4. **Correction.**
   - **All Samples** is the first sidebar entry, above the collection groups and libraries, with the combined indexed count of every enabled library (the same count rule as each library's). Selecting it searches every library on every drive.
   - A **scope selector** sits immediately left of the search field and always names the active scope: "All libraries", "Library: …", "Folder: …", or the collection or smart folder. Its menu offers **All libraries**, **This library** and **This folder**, taken from the sidebar selection or, when the sidebar shows All Samples, from the selected sample. A choice that needs a library or folder says so when none is in context.
   - The results line starts with the scope ("in all libraries: …").
   - **Library › Show All Samples (search every library)**. No keyboard shortcut was added.
   - Filters (type, category, BPM, key, tags, favourites), the music rule, sorting, auditioning and metadata editing are the same code for every scope: the scope only sets which libraries and folders the search covers.
   - Palette, fonts, spacing and layout are those of Concept 2 Modular Dark; the pill uses the existing control style. The screenshot baselines are unchanged (KI-34, KI-54); renderings of the new elements are in the review package.
5. **Regression tests.** "All libraries: one search over every enabled library, with the same filters and music rule; library and folder scopes narrow it (SV-R43)" (`[search][scope]`): two libraries in different folders, the same query in all three scopes, a music file excluded in every scope, a disabled library excluded.
6. **Validation methodology.** The test; renderings by the Linux development build (`scope-this-folder.png`, the sidebar in every layout rendering). Auditioning and editing across libraries use the same sample-id code path as every source; they are not separately tested with two physical drives here.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Implemented, subject to the owner's check (testing guide §17).

### SV-R38 follow-up: 44 auditions with storage "unknown"

1. **Reproduction status.** **Explained from the code; reproduced in tests.** The owner's report: 8 external, 44 unknown, 0 internal. The owner's drives cannot be examined from here.
2. **Root cause.** `refreshVolumeStates` refreshed a volume's storage only when one of the mount points it checks (each volume's last mount path and, on macOS, everything in /Volumes) reported the same identity as recorded. A volume row recorded under an identity that no such mount point reports again was never refreshed: it kept the "unknown" that migration 0006 gives existing rows, and could be marked offline while its library was reachable. On macOS this is the likely case for a library in the home folder: the folder is on the Data volume, whose identity differs from that of "/". The 8 external auditions came from the SSD library, whose volume is found under /Volumes. This is the most likely explanation of the 44; the report's new `volumes` table will confirm or refute it.
3. **Source files and functions.** `modules/sv_library/src/Libraries.cpp`: `refreshVolumeStates`.
4. **Correction.** After matching mount points as before, each reachable library's volume is refreshed from `volumeForPath` on the library's own folder: storage kind, evidence, removable and network flags, online. If the folder now reports a different identity from the one recorded, the evidence says so. The classification rules (E-68) are unchanged: **unknown is never shown as internal**, and a volume that the system cannot place stays unknown with the facts that were reported.
5. **Regression tests.** "Storage kind is refreshed from each library's own folder, so no reachable library stays unknown for want of a match (SV-R38)"; the schema 6 upgrade test (a volume row recorded under an identity no mount point reports). Both fail on `8a1adc45b0ef`'s code and pass on this branch.
6. **Validation methodology.** The tests; the engineering report's new `volumes` table (storage kind, evidence, file system and state per volume, no paths or names).
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected in the code; the owner's next report shows the storage of each audition.

### SV-R39 to SV-R41

At the time of round 10 these were named as outstanding without definitions. The owner's instructions after round 10 gave their titles; they are answered in the [Final corrective release](#final-corrective-release-1-december-2026) section below.

### Owner results for `8a1adc45b0ef` (report of 1 December 2026, 14:52:33 UTC)

Recorded in the [acceptance register](phase-1-acceptance.md): 52 auditions with 0 underruns; 0 interface intervals over 83 ms; 327 waveform generations with 0 failures; 0 waveform disk reads or decodes on the message thread; waveform memory cache 43.8 MB. They bear on SV-R35 (no long foreground interval in this session), SV-R36 and SV-R37 (the waveform service as designed), and were produced by the app's own instrumentation on the reference Mac.

## Final corrective release (1 December 2026)

After the owner's SV-R42 confirmation the instructions were: close SV-R42 and A-18, keep the discovery work, continue SV-R38 (APFS internal storage identification), SV-R39 (waveform envelope precision), SV-R40 (malformed waveform cache robustness) and SV-R41 (explicit octave evidence and conflict detection), investigate the single waveform generation failure, keep SV-R35 under monitoring, and prepare the final corrective release for independent engineering acceptance. SV-R39 to SV-R41 were received as titles only: **how each title was read is stated under "Reading" in its entry**, so the reviewer can confirm or correct it. All evidence is implementation-generated. **Phase 2 remains on hold.**

The commits:
- `31e9c86`: SV-R38 (APFS).
- `a5dc172`: SV-R39, SV-R40 and the waveform failure work.
- `7076f92`: SV-R41.
- `0bad1ab`: the reproduction of SV-R39 and SV-R40 against `cd65325d`.
- `514280b`: the waveform failure test's short-read part on macOS and Linux only (Windows cannot cut an open file).
- `7335dd1`: the volume refresh's system queries moved out of its transaction (a round 10 regression of the SV-R26 rule, found while checking a Windows CI failure).
- `8f3998b`: the interface-wait timing checks run alone in ctest (limits unchanged).

### SV-R38: APFS internal storage identification

1. **Reproduction status.** **Explained from the code; reproduced in tests** for the rule cases. The owner's Mac cannot be examined from here.
2. **Root cause.** The startup-device test compared the *container* a volume is on ("disk3" for an APFS volume) with the container of "/". That made every volume of the startup container internal, but:
   - a volume in **another APFS container on the internal disk** (a second container, or a separate partition) was "unknown": its container differs, and a device that reports itself as internal is not trusted alone (Thunderbolt enclosures do too);
   - a Mac **started from an external drive** called that drive internal, because "on the startup device" came before every external sign.
3. **Source files and functions.** `modules/sv_platform/mac/PlatformMac.cpp`: `physicalWholeDisks` (new), `volumeForPath`; `modules/sv_platform/src/PlatformPortable.cpp`: `classifyStorage`; `Platform.h`: `StorageFacts`.
4. **Correction.**
   - Volumes are compared by the **physical disk** under them: for an APFS container, its physical store (found by walking the I/O Registry up from the container's IOMedia to the whole media above it; a Fusion drive has two). Every volume of every container on the startup disk is on the startup device; a container on another disk, or a disk image, is not.
   - **"Apple Fabric"** (the built-in storage of Apple silicon Macs; no external device uses it) is internal, whatever the container or volume.
   - **External signs win**: a removable, ejectable, reported-external or external-bus device is external even when the Mac was started from it.
   - The evidence names the container and the physical disk ("APFS container: disk3; physical disk: disk0 (the startup disk)"). Unknown is still never shown as internal (E-68).
5. **Regression tests.** The storage rules test gains the new cases (Apple Fabric in a second container, startup disk on USB or Thunderbolt or reported external). On macOS: the Data volume (the temporary folder) is internal with the physical disk in its evidence; "An APFS volume in a container on another device is not internal (SV-R38, macOS)" (an APFS disk image).
6. **Validation methodology.** Tests on the hosted Mac (CI); the owner's next report, whose `volumes` table shows each volume's storage kind with what macOS reported.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected, subject to the owner's report and independent review.

### SV-R39: waveform envelope precision

**Reading.** The drawn envelope must represent the PCM exactly to a stated bound: every column must contain every sample it covers, and reach beyond them by a stated, small amount in amplitude and in time; values that are not numbers must not reach the screen as numbers.

1. **Reproduction status.** **Reproduced** against `cd65325d`'s level code (`tools/repro/sv_r39_r40_previous_build.sh`):
   - 1,365 of 1,999 samples just under a quantisation step lay outside their own column (by under 0.001 step);
   - single-sample impulses on the first frame of column 41 and the last frame of column 58 (10,000 frames, 100 columns) were also drawn in columns 40 and 59.
2. **Root cause.**
   - Quantisation to 16 bits rounded minima down and maxima up after adding a 0.001-step allowance, so a value just under a step boundary could be rounded the wrong way.
   - A column used whole blocks of the level chosen for its width (blocks up to a quarter column), including the partial blocks at its edges: a column could include up to a quarter column of its neighbours' samples.
   - NaN and infinite samples (float files) entered the min/max and the full scale; an infinity made the full scale infinite and every level NaN.
3. **Source files and functions.** `modules/sv_waveform/src/Levels.cpp`: `LevelBuilder::add`, `LevelBuilder::finish`, `Levels::envelope`, `Levels::accumulate` (new).
4. **Correction** (`waveform/2`).
   - Quantisation in double precision with no allowance: a stored minimum is never above its samples, a maximum never below, and each exceeds them by less than one step (full scale / 32,767).
   - Columns use whole blocks of the chosen level inside them and **finer levels at their edges**, down to the finest: a column reaches outside its frames only within the finest block at each edge, which is a single sample for sounds up to 16,384 frames.
   - The result is rounded outwards to float, so the bound survives the conversion.
   - NaN and infinite samples are counted (`nonFinite`) and drawn at full scale (infinities with their sign, NaN over the full height); the full scale comes from the finite samples.
   - The cost is a few more block reads per column at the edges; the interaction self-test still reports no foreground interval over 83 ms.
5. **Regression tests.** "Every column contains its samples exactly and reaches beyond them only within the finest block at its edges (SV-R39)": nine signals (impulses, hat, snare, kick, 808, Reese, break, asymmetric stereo, a two-minute recording with six levels) at eight widths and random zoomed views, each column against the PCM. "A transient on a column boundary is drawn in its own column only, and quantisation never cuts a sample". "NaN and infinite samples are counted and drawn at full scale, never as numbers". The boundary and quantisation checks fail on `cd65325d`'s code.
6. **Validation methodology.** Exact per-column reference from the PCM in the test (the engine is never its own reference); ThreadSanitizer; the earlier `[waveform]` tests still pass.
7. **Phase allocation.** Phase 1. Zoomed views finer than the finest block (the editor, Phase 3) read the source, as ADR-0009 states.
8. **Resolution status.** Corrected, subject to independent review. The waveform cache is regenerated as files are viewed (the algorithm version changed); nothing library-wide.

### SV-R40: malformed waveform cache robustness

**Reading.** Anything in the waveform disk cache (a damaged, truncated, altered, foreign or hostile entry, or a damaged cache file) must never crash the app, never be drawn, and must be made again from the source.

1. **Reproduction status.** **Reproduced** against `cd65325d`'s decoder: an entry claiming 2^62 blocks of two channels passes its size check (the byte count overflows to 0) and is accepted; drawing it reads past the data (SEGV under AddressSanitizer). The missing handler around cache reads is established from the code.
2. **Root cause.**
   - `Levels::decode` multiplied the block count before checking it, checked nothing that ties the counts to the frame count, and had no checksum.
   - `Service::readDisk` had no exception handler: an SQLite error (a damaged page) on a worker thread would end the process.
   - A cache file that failed to open left the disk cache off for good; a table of another layout made it fail every start.
3. **Source files and functions.** `modules/sv_waveform/src/Levels.cpp`: `encode`, `decode`; `modules/sv_waveform/src/Service.cpp`: `Service::Service`, `openDisk`, `diskFailed`, `readDisk`, `writeDisk`, `worker`.
4. **Correction.**
   - **Format 2**, checksummed with xxh3-128, checked before anything is read from the entry.
   - **Validation** of everything the envelope relies on: channel and source counts, sample rate, a finite full scale of at least 1, a power-of-two finest block, levels four times coarser each, block counts that follow exactly from the frame count, no byte-size overflow, every block's minimum at most its maximum, no -32,768, every coarse block the exact merge of the four below, the coarsest level as the builder makes it, no extra bytes.
   - A rejected entry is deleted and made again (counted as `disk_entries_rejected`).
   - Read and write errors are caught: the session continues from memory (`disk_errors`, `disk_cache_disabled`). A generation that throws is a failure, never the end of the worker.
   - A cache file that cannot be used, or has another table layout, is set aside as `waveforms.sqlite.damaged` and a new one started (`disk_cache_rebuilt`). The cache is rebuildable; no user data is in it.
   - Sizes come from the stored bytes (`length(data)`), not a column that could disagree.
5. **Regression tests.** "Damaged, truncated, altered or inconsistent cache entries are rejected, never drawn (SV-R40)": every truncation (sampled for long entries), extra bytes, 3,000 single-byte changes per signal, 500 random blobs, and ten re-signed hostile headers (overflowing block count, non-power-of-two block, no frames, no rate, too many or no channels, fewer source channels, NaN, infinite or sub-unity full scale), a block with min above max, a -32,768 value, a coarse block that does not merge; decoded entries draw exactly as the originals. "The waveform service survives a damaged cache: bad entries are made again, a damaged file is set aside, read errors never stop it (SV-R40)". The Linux CI job runs them under AddressSanitizer and UndefinedBehaviorSanitizer.
6. **Validation methodology.** The tests; the reproduction against `cd65325d`.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected, subject to independent review.

### SV-R41: explicit octave evidence and conflict detection

**Reading.** A root note's octave may come only from explicit evidence (sampler metadata in the file, an octave written with the note) or a measurement; explicit evidence must be recorded and respected; and any disagreement between sources, including an octave, must be detected and shown.

1. **Reproduction status.** **Established from the code; reproduced in tests** ("Bass_F#3" at 46.25 Hz: the name's octave was not recorded and no conflict was raised).
2. **Root cause.**
   - When a pitch was measured, the name's written octave was never recorded: the root note came from the name's pitch class with the measured octave, so the written octave was never compared with anything.
   - Conflict detection compared pitch classes only (`% 12`): an octave disagreement, between the name, sampler metadata or the measurement, was never a conflict.
   - The name's pitch class with the measured octave was recorded beside the same measurement rounded, which could disagree by a semitone and raise a false conflict.
   - Written octaves depend on a convention (C3 or C4 = MIDI 60) that names do not state.
3. **Source files and functions.** `modules/sv_library/src/Resolve.cpp` (root note evidence and resolution); `modules/sv_library/src/Edits.cpp`: `rootNoteEvidenceOrder`, `rootNoteEvidence`, `rootNoteConflicts`, `rootNoteConflictText`, `automaticAttribute`; `app/gui/AppModel.cpp` (the inspector's warning and the "Reset to automatic" text).
4. **Correction.**
   - **Explicit evidence is always recorded**: sampler metadata, and a written octave, whatever the measurement says; the measurement is recorded beside it.
   - **Order**: sampler metadata, then a written octave, then the measured pitch; "Reset to automatic" offers the same value.
   - **Conventions**: a written octave is read in your convention. When the measured pitch matches the other convention's reading within half a semitone, that reading is used and noted ("written in the other octave convention; the measured pitch agrees"): an explained difference, not a conflict.
   - **Conflicts**: an explicit value that differs by any number of semitones (octaves included), a measurement more than half a semitone away, or the name's pitch class. Flagged (and so in Review), and described in the inspector with each source and its value, for example "Root note evidence disagrees: the name says F#3 (octave written) and the measured pitch is F#0 (46.3 Hz). Shown: F#3, from the name." Nothing is said once the root note is yours.
   - The name's pitch class with the measured octave is recorded once.
   - `name-parser/1.4`, `filename/1.4`: one classification pass on upgrade (names and stored measurements, nothing decoded).
5. **Regression tests.** "Explicit octave evidence is recorded and outranks the measured octave; octave conflicts are detected and described (SV-R41)": agreement; the other convention, both ways (with the preference changed and a full rescan); a three-octave conflict; no octave; another pitch class; nothing measurable; sampler metadata agreeing and disagreeing; your value. The SV-R34 test still passes.
6. **Validation methodology.** The tests; the showcase library (names written in C4 = MIDI 60, generated at those pitches) now resolves every bass to its generated note with no conflict (`cd65325d` showed them from the measurement; the first version of this correction, which ignored conventions, raised five false conflicts there and was revised).
7. **Phase allocation.** Phase 1. Measured octave errors (harmonics) are not corrected: a measured octave that happens to match the other convention's reading is taken as that reading (KI-64).
8. **Resolution status.** Corrected, subject to the owner's check (testing guide §18) and independent review.

### The single waveform generation failure

1. **Reproduction status.** **Not reproduced; cause not established.** The report counted generation failures but recorded no reason, and the owner's files cannot be examined from here.
2. **Root cause (candidates, from the code).** A generation fails when the file is not reachable (moved or renamed since the scan, its drive asleep or away), is online-only, cannot be opened or decoded, or holds no audio. The browser also asked for waveforms of files whose analysis had already failed (the owner's library has two unreadable and four unsupported files), which fail the same way: the most likely single cause, not established.
3. **Source files and functions.** `modules/sv_waveform/src/Service.cpp`: `generate`, `worker`, `request`, `reasonCode`; `app/gui/AppModel.cpp`: `waveform`, `waveformFailure`; `app/gui/Evidence.cpp` (the Waveforms section).
4. **Correction.**
   - Failures are counted **by reason code** (no file names) and shown in the report.
   - Files whose analysis failed are **not decoded again** to draw them; the display says "No waveform: the file could not be decoded when it was analysed (see Library Health › Decode failures)".
   - Failures that may pass (not reachable, read error, could not be opened) are **tried again** after 20 s when the waveform is asked for again; the others are not, while the app runs.
   - A decode that ends before the frames its header declared (a read failing part-way) is drawn but **not written to the disk cache**, so a passing read error is never kept.
   - `waitIdle` waits for the ready callbacks too (a test under load saw five of six).
5. **Regression tests.** "Waveform failures are counted by reason; passing ones are tried again; short reads are drawn but not cached": an MP3 cut short, text named `.wav`, an empty file, a missing file that appears later, and a WAV that loses its second half after it is opened.
6. **Validation methodology.** The owner's next report lists the reason for any failure.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Instrumented and corrected for the known causes; the owner's next report names any further one.

### Round 10 regression of the SV-R26 rule: system queries inside the volume refresh transaction

1. **Reproduction status.** **Established from the code and reproduced by a test**, while checking a Windows CI failure (below).
2. **Root cause.** Round 10's SV-R38 refresh called `volumeForPath` for each reachable library, and listed the libraries (one folder check each), inside the write transaction of `refreshVolumeStates`. Round 6 established that nothing waits on the file system or the operating system while the write lock is held (SV-R26): an interface edit could wait for a slow or sleeping drive's answer, and, with the APFS change, for an I/O Registry walk on macOS.
3. **Source files and functions.** `modules/sv_library/src/Libraries.cpp`: `refreshVolumeStates`.
4. **Correction.** Every question to the file system and the operating system is asked first; the transaction only writes.
5. **Regression tests.** "Volume refresh asks the system about drives with no transaction open (SV-R26, SV-R38)": a test hook counts the system queries and whether a transaction is open at each. It fails with the round 10 structure (one query inside the transaction).
6. **Validation methodology.** The test; the existing storage and contention tests; ThreadSanitizer.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Corrected.

**The Windows CI failure that prompted the check** was the SV-R03 edit-latency test ("Edits stay responsive while scanning, cancelling and backing up concurrently"). It exceeded its limits (p99 250 ms, max 1,000 ms) on the hosted Windows machine in two runs of this cycle: p99 383 ms, max 1,240 ms; then p99 487 ms, max 698 ms. That is **not** a regression of this cycle:
- the same commit (`35c9e30`) passed the same test in its other run (pull request, 128 of 128 on Windows);
- the test also failed on Windows at earlier commits (`92f707e`, `7341194`, `ec2386d`: p99 505, 310 and 44 ms);
- in the sandbox it measures p99 6 to 19 ms, before and after this cycle's changes, also with four copies running at once.

A **controlled comparison** settled it. Temporary branches ran the Windows job only, for the round 10 code (`c098cd8`) and this release (`d9fe9e4`), side by side. Each ran the full suite once in parallel, then the two timing tests alone, eight times each:

| | Round 10 (`c098cd8`) | This release (`d9fe9e4`) |
|---|---|---|
| SV-R03 alone, 8 runs: p99 / max | 48 to 100 ms / 140 to 208 ms in 7 runs; **388 / 513 ms in 1 run** | 32 to 105 ms / 143 to 207 ms in all 8 runs |
| SV-R26 alone, 8 runs: longest wait | not printed by that version of the test | 16 to 32 ms |
| Full suite, in parallel | passed | SV-R03 failed (p99 257 ms) |

Alone, this release is within the limits in every run, and no worse than round 10. Beside other tests, both versions sometimes fail. The checks therefore measured the CI machine's load as much as the code. They now **run alone** (`RUN_SERIAL` for tests tagged `[contention]` or `[responsiveness]`), with their limits unchanged (E-88, KI-66). The temporary branches `ci-compare/round10-c098cd8` and `ci-compare/final-d9fe9e4` could not be deleted from here and are for the owner to delete. The reference-Mac measurement of responsiveness is separate (A-02).

### SV-R35: monitoring

No change. The owner's round 10 session had 0 foreground intervals over 83 ms; the attribution stays in the report, and SV-R35 stays open under monitoring.

## Phase 1 engineering closeout (1 December 2026)

The owner completed the final manual acceptance checks and supplied the report generated at 21:06:48 UTC on 1 December 2026 by build `862e9c3d77d9` (schema 7). The figures are the owner's, from the app's own instrumentation on the reference Mac: implementation-generated, not independent verification. The report file itself was not available here; the figures below are as the owner gave them.

### Owner results for `862e9c3d77d9` (report of 1 December 2026, 21:06:48 UTC)

| Area | Result |
|---|---|
| Library | 10,264 indexed; 10,258 analysed; seven online libraries; 0 missing, pending or offline; 103.63 GB; 681.4 hours |
| Discovery | All seven folder walks complete; 0 unreadable folders; six newly discovered samples analysed |
| Storage | The internal APFS volume and the external USB exFAT volume both identified correctly |
| Search | p95 9.1 ms across six queries |
| Audition | 41 auditions; selection to first audio block p95 18.9 ms; 0 underruns; all 41 attributed to internal storage |
| Waveforms | 180 generations, 0 failures; 0 disk reads or decodes on the message thread; 0 rejected cache entries; 0 cache-file errors |
| Responsiveness | 0 intervals over 83 ms while scanning; one idle interval of 111.3 ms, coinciding with menu tracking |

### Decisions recorded

- The owner testing and the final waveform appearance are accepted.
- **D-28 approved** (waveform style, ADR-0009 now Accepted). The closeout build's renderings were shown to the owner side by side with the previous baselines, because they also carry D-24's refinements V-1 to V-4. **The owner approved them as baselines** later the same day, and they were replaced (KI-34, KI-54 closed).
- **SV-R38's physical-volume detection passed on the reference Mac.**
- SV-R35: no change; it stays under monitoring. The 111.3 ms interval was outside scanning and coincided with menu tracking, as the report recorded.

### SV-R38 closeout: all 41 auditions attributed to internal storage

1. **Reproduction status.** **Explained from the code; the defect's mechanism reproduced in tests** (a file on another file system reached through a folder link from a library: Linux with a RAM disk, macOS with an exFAT disk image beside a library on the startup disk). The owner's Mac cannot be examined from here, and the report file was not available, so which explanation applied to the owner's session is **not established** (see step 6).
2. **Root cause.** The report attributed each audition to the storage recorded for **its library folder's volume**, read when the audition was requested. The 21:06:48 report shows the exFAT volume identified as external, so an audition of a file on that drive could be counted internal only if the file belonged to a library whose folder is on the internal disk, or if no audition of such a file was in the report. Three explanations fit the report:
   - **(a) A file reached through a folder link or Finder alias.** Discovery follows both since SV-R42. A file on the external drive found from a library on the internal disk was attributed to the internal disk. **Defect, corrected.**
   - **(b) Auditions from an earlier session.** Auditions are kept in memory and start again when the app starts; the report did not say so. External-drive auditions made before the app was last started are not in the report. **Reporting gap, corrected** (the report states when its session began; KI-68).
   - **(c) Auditions that never played.** A request that never reached an audio block (another sample selected first, a newer request, a failed load) left no record. The owner heard both drives, which makes this unlikely. **Reporting gap, corrected** (every request is counted, with its reason).

   Also found and corrected: an audition whose first audio block was rendered between two 30 Hz polls was dropped when the next request replaced it (fast browsing). It does not favour either drive.

   Not causes: the classification of the volumes (both correct in the owner's report) and their refresh (at launch and before every report).
3. **Source files and functions.**
   - `modules/sv_library/src/Libraries.cpp`: `locateSampleFiles` (new).
   - `modules/sv_platform/src/PlatformPortable.cpp`: `deviceOf` (new).
   - `app/gui/AppModel.cpp`: `auditionSelected`, `completeAuditionIfStarted` (the poll's completion step, now also run before a new request), `auditionNotPlayed`, `auditionedSampleIds`.
   - `app/gui/Evidence.cpp`: `evidenceJson`, `evidenceMarkdown`, `reportAsync`.
   - `app/Main.cpp`: the interaction self-test's check.
4. **Correction** (E-89, E-90).
   - Each audition keeps its sample, library and volume numbers, and the library volume's storage at the time.
   - When a report is made, each auditioned file's own volume is found off the interface thread: the file's device is compared with its library folder's. On the same volume, the library volume's storage is used; otherwise the other volume is asked what it is (once per volume).
   - The report groups auditions by the file's storage and by library and volume (numbers only). It counts files on another volume than their library and files not at their path.
   - Every request is counted: reached an audio block, or not played with the reason, by reason and by storage.
   - The report states when its session began, in its header and in the audition method.
   - The Folder walks table shows the folder links and Finder aliases each library's walk followed (they were in the JSON only).
5. **Regression tests.**
   - "An audition is attributed to the volume holding its file, not to its library's folder (SV-R38 closeout)": a library with a folder link to a folder on another file system (`/dev/shm` on Linux). The file's library volume says internal, and the old attribution gives internal; the new one gives the other volume's storage, flags it as on another volume, and gives a file no longer at its path no storage. It runs where the system has a second file system; otherwise it says so.
   - "An audition of a file on an external drive reached from an internal library is attributed to the drive (SV-R38 closeout, macOS)": the same, with an exFAT disk image mounted beside a library on the startup disk. It fails if the image cannot be made or mounted.
   - The interaction self-test (CI, macOS) fails if any audition is not attributed to its file's own volume, or if the report does not account for audition requests.
6. **Validation methodology.**
   - CI on macOS, Windows and Linux (with ASan and UBSan).
   - **The owner's existing 21:06:48 report decides which explanation applied; no new test is needed.** In its *Volumes* table, the exFAT volume's *Libraries* column; in *Folder walks*, that library's *Storage* row; and in the matching .json, `folder_links_followed` and `finder_aliases_followed` for each library:
     - The exFAT volume has a library, and that library's storage is external: (b) or (c).
     - A library on the internal disk followed folder links or Finder aliases: (a) is possible.
     - The exFAT volume has no library: its files could only have been reached through a link or alias, so (a), or no file on that drive was auditioned in that session.
   - Optional, only if the owner wants the corrected report confirmed on the reference Mac: in one session of this build, audition two or three files from each drive, then export the report. The storage rows should show both drives, and the library rows and "Auditions requested in this session" should account for every audition.
7. **Phase allocation.** Phase 1.
8. **Resolution status.** Classification **passed on the reference Mac**; audition attribution and reporting **corrected**, subject to independent review. The cause in the owner's 21:06:48 session is to be read from that report.

### SV-R44: files found through a Finder alias are opened by a path that cannot be opened

**Owner decision D-30 (1 December 2026): corrected now, with migration 0008.** The entry below records the correction on `phase-1/final-closeout` (ADR-0010). All evidence is implementation-generated.

1. **Reproduction status.** **Reproduced by tests** (it had been established from the code while reconciling SV-R38):
   - "Files found through a Finder alias are opened by the alias's target…" checks, for each file found through an alias, that the old path (*library folder / recorded path*) yields no audio. For an alias to a folder that path runs through the alias file; for an alias to one file it is the alias file itself.
   - With the path rewriting disabled in the resolver (a temporary mutation, not committed), 5 of the 15 `[aliases]` and `[upgrade]` test cases fail. These are the audition loader, the waveform service, the storage attribution and the schema 7 upgrade's alias file. With it, they pass.

   The owner's library has not been examined (it stays on the owner's Mac): whether it holds Finder aliases is not established. The closeout report's `finder_aliases_followed` per library answers that.

2. **Root cause.**
   - Discovery records a file found through an alias under the alias's name. The scan analyses it through the resolved path, so it shows as analysed.
   - Every later use rebuilt the path itself, as *volume mount path / library root / relative path*, in about a dozen places. Nothing recorded where an alias led, so no use could do otherwise.
   - A second, related defect: a Finder alias to a **file** inside the library, or a second alias to a file already reached, was catalogued again under the alias's name (a duplicate row of the same file). Only aliases to folders had the loop and inside-the-library guards.

3. **Source files and functions.**
   - `modules/sv_library/include/sv/library/SamplePaths.h`, `src/SamplePaths.cpp` (new):
     - `SamplePaths` (`sample`, `samples`, `file`), `SamplePath::revealPath`, `resolveSamplePath`;
     - `updateLibraryLinks`, `refreshLibraryLinks`, `setLinkQueryHookForTests`.
   - `schema/migrations/0008_library_links.sql` (new). Registered in `modules/sv_db/src/Migrations.cpp` and `modules/CMakeLists.txt`. `sv::db::setMigrationHookForTests` is a test-only fault-injection hook.
   - `modules/sv_library/src/Discovery.cpp` (`discovery/3`):
     - `Walker::walk` records each alias and link (`DiscoveryReport::links`) and carries the alias's bookmark;
     - `Walker::takeFileAliases` is new.
   - `modules/sv_library/src/Scanner.cpp`: `Scanner::run` calls `updateLibraryLinks` after the walk.
   - `modules/sv_library/src/Libraries.cpp`: `locateSampleFiles` (the SV-R38 attribution helper) and `relocateLibrary`.
   - `modules/sv_library/src/Health.cpp`: `behindUnavailableLinks`.
   - `modules/sv_search/src/Search.cpp`: `Row::linkAvailable`.
   - `modules/sv_platform`:
     - `finderAliasBookmark` and `resolveBookmark` (the existing resolution split in two);
     - `setFinderAliasHooksForTests`;
     - `mountedVolumesSignature`.
   - `app/gui/AppModel.cpp`: `samplePath`, `absolutePath`, `detail`, `waveform`, `select` (prefetch), `auditionSelected`, `handleVolumeChanges` (new).
   - `app/gui/Panels.cpp`: Reveal in Finder, drag-and-drop, the not-available display.
   - `app/gui/LibraryHealth.cpp`: every path, and the Offline drives section.
   - `app/gui/Evidence.cpp`: link refresh before the report; `behind_unavailable_links`.

4. **Correction** (ADR-0010).
   - **One resolver, from the database only.** `library::SamplePaths` gives the path to open, the access state (available, library offline, target unavailable, target broken) and the reason. Every place that built a path uses it:
     - audition and prefetch;
     - waveform requests;
     - the inspector's path;
     - drag-and-drop;
     - Reveal in Finder;
     - Library Health;
     - the report's storage attribution;
     - Change Location.

     Its header is the interface for the renderer (Stream C) and the exporter (Stream F). It makes no file-system or system call, so it is safe on the interface thread (SV-R26). Change verification keeps its own join, because an event's path is always a real path inside the library folder.
   - **Migration 0008** adds `library_links`. For each Finder alias (and folder link) a library's walk followed, it holds:
     - the alias's or link's library-relative path;
     - its kind, and the target's kind (folder or file);
     - the alias's bookmark data;
     - the target's absolute path and volume;
     - a state and reason;
     - timestamps.

     Nothing existing is changed. The migration runner backs the library up first, as for every upgrade.
   - **Opening.** The part of a path reached through the innermost alias is replaced by that alias's recorded target. Folder links stay in the path, so nothing changes for them. Each record holds an absolute target and a path is rewritten once, so resolution cannot loop.
   - **Moves, renames, unavailable targets, remounts.** Each scan records what it followed. On a worker, never in a transaction, the app resolves each alias's bookmark again, without interface and without mounting:
     - at launch;
     - whenever the list of mounted volumes changes (checked every 2 s, not during a scan);
     - before each report.

     A target moved or renamed on its volume is followed. A drive that is ejected makes its files **unavailable**, with the drive's name, like an offline library and never missing. When it is reconnected or remounted elsewhere, they are available again **with no rescan**. A target not found while its drive is connected is **broken**, with the reason, and its files are still not missing. A deleted alias's files follow the normal missing rules at the next scan, with their metadata kept.
   - **No loops, no duplicate traversal.** Folders were already walked once each. Finder aliases to files are now taken after every folder has been read, and only when the target:
     - is not inside the library;
     - is not in a folder the walk read;
     - was not reached through another alias.

     The background refresh does not use a target that now leads into the library or to a place another of the library's aliases already reaches; its state is broken, with the reason.
   - **In the interface.** A file behind an alias or link whose target is away is shown as not available:
     - no waveform is requested;
     - no load is attempted (the report counts it with the reason, no names);
     - it is not offered for dragging;
     - Reveal shows the alias.

     Library Health lists such aliases under *Offline drives*, with the number of files and what to do. The report counts them (`behind_unavailable_links`).
   - **Owner data.** No row is renamed or renumbered: files keep their ids, `rel_path` and all your metadata. A library at schema 7 gets its records at its next ordinary rescan (no full rescan); until then its alias-reached files behave as in schema 7.

5. **Regression tests.**
   - `tests/unit/test_discovery.cpp`, `[aliases]`. Real aliases on macOS; on Linux and Windows the platform's test hook resolves them as the system would.
     - "Files found through a Finder alias are opened by the alias's target: audition, waveform, drag and Reveal get a real path (SV-R44)":
       - aliases to a folder and to a file;
       - the resolver, the audition loader, the waveform service, Reveal and drag paths, `locateSampleFiles`;
       - Change Location counting alias-reached files;
       - every source file hashed before and after.
     - "An alias target that is moved or renamed is followed; one that is not found keeps its files as broken, never missing (SV-R44)": a rescan keeps the same ids with nothing re-analysed (`remeasured` 0), and your rating and tag are kept.
     - "Files behind an alias whose drive is not connected are unavailable, not missing, and come back when it is (SV-R44)" (Linux, a second file system): unavailable, then a rescan with nothing missing, then available again with no rescan. The search row, the health count and the sources are checked.
     - "Finder aliases never make the walk or resolution loop, and no file is reached twice (SV-R44)". The cases:
       - aliases into the library, to a file in it, to the folder holding the library, and to themselves;
       - two aliases to one folder and two to one file;
       - an alias to a file in a walked folder;
       - re-pointing an alias into the library.

       Each file is catalogued once, and every row opens a different file.
     - "A deleted alias: its files follow the rules for missing files and keep their metadata (SV-R44)": missing with rating and notes kept; the same row comes back when the alias is put back.
     - "Alias records are written with no transaction open, and resolution reads only the database (SV-R26, SV-R44)": a hook counts every file-system and system query with the transaction state; resolution gives the same answers with the folders moved away.
     - macOS, with disk images made by `hdiutil`:
       - "A Finder alias to a folder on an external drive: unavailable when ejected, available again when attached": exFAT, detached and attached again;
       - "A Finder alias follows its target's drive when it is remounted elsewhere": APFS, attached at another mount point.
   - `tests/unit/test_upgrade.cpp`:
     - **schema 7 fixture** `library-532f7f9-schema7.sqlite`:
       - written by `532f7f9`, whose schema scripts and `sv_db` are byte-identical to the owner's `862e9c3d77d9`;
       - made from the schema 6 fixture, so it carries all earlier user data, and with a scanned folder-walk record;
       - `fixture_user_data_schema7.sql` adds a file found through an alias (`Breaks alias/Apache.wav`, id 13) with a rating, notes, a tag of yours, a locked tempo and a type set by you;
       - generated by `tools/repro/make_schema_fixtures.sh` (6th argument).
     - "Libraries from every released test build upgrade with all user data kept" now covers schemas 2 to 7. For schema 7 it checks that the alias-reached file keeps its id and all its data and, after the first scan, opens by the alias's target.
     - "Migration 0008 adds only its table, with a backup first, from every released schema, and changes nothing that was there". For each fixture 2 to 7:
       - upgrade to 7, then 0008 alone;
       - the backup (`-v7-`) is the library as it was;
       - every row of every table and every schema object is unchanged, with only 0008's two objects new;
       - foreign-key and integrity checks pass;
       - no trigger or view, and no reference to the organisation tables (Stream B's 0009).
     - "A failure inside migration 0008 leaves the library file exactly as it was; the backup restores; a newer library is refused unchanged":
       - an object in the way of 0008's second statement (its table already made);
       - a failure injected after all of 0008 ran, from schema 7 and from schema 2 through 3 to 8 in one upgrade;
       - in each case the library file is **byte-for-byte** unchanged, and the backup restores and upgrades;
       - after a successful upgrade, the backup restores schema 7 exactly;
       - a schema 9 library is refused unchanged, with no backup written.
   - `tools/package/check_packaged_app.sh`: the app taken out of the DMG upgrades the schema 7 fixture with a backup and keeps the alias-reached file's data (CI, macOS).

6. **Validation methodology.**
   - The tests above, in the sandbox (Linux; simulated aliases; the second file system is `/dev/shm`). Real aliases, disk images and the packaged app are tested in CI on the hosted Mac. Results: [SV-R44 results](#sv-r44-results).
   - Mutation checks in the sandbox (temporary, not committed):
     - disabling the alias path rewriting fails 5 test cases;
     - disabling the new file-alias guards fails the loop test (two rows for one file, and 3 instead of 4 links into the library left out).
   - Stream B's proposed migration (`schema/proposed/B-organisation.sql` at `b4bcd2a`, read from its worktree, not copied) was applied the runner's way on top of a schema 8 library. All 16 statements ran, with 0 foreign-key problems, integrity ok and `library_links` unchanged.
   - **What would confirm it on the owner's Mac**: testing guide §20 (one alias to a folder on the external drive: audition, waveform, drag, Reveal; eject and reconnect).

7. **Phase allocation.** Phase 1 (D-30).

8. **Resolution status.** **Corrected**, subject to the owner's check (testing guide §20) and independent review (KI-67 closed when accepted). Limitations: KI-69 (changes inside an alias's target folder, and adding or removing an alias, are noticed by a rescan, not by the file watcher).

#### SV-R44 results

All implementation-generated. Sandbox: Linux 6.18, GCC 13.3, CMake 3.28, system SQLite. Every build and test command went through `tools/dev/locked-build.sh`. That script is on `develop`, not on this branch, so the lead's copy was used.

| Run | Command | Result |
|---|---|---|
| Baseline, `532f7f9` | `cmake --preset local`; `cmake --build build/local --target svault sv_tests`; `sv_tests "~[contention]~[responsiveness]~[benchmark]"` | 127 of 128 test cases pass. The one failure (`test_db.cpp:145`, built migrations against `schema/migrations`) was caused by this work's new 0008 file already in the folder; that test passes once 0008 is registered |
| This branch, full suite | `build/local/tests/sv_tests` (every tag) | **140 of 140 test cases, 46,576 assertions pass**. The two permission tests are skipped when run as root (as before) |
| This branch, SV-R44 and upgrades | `sv_tests "[aliases],[upgrade],[discovery],[migration],[db]"` | 28 of 28 test cases, 826 assertions pass. The `/dev/shm` "drive not connected" test ran in full (20 assertions) |
| ctest, `efaaf74` | `ctest --test-dir build/local -j2 --output-on-failure` | **142 of 142 pass** (the Catch2 cases, the theme-literal check and the DSP report; the timing checks run alone) |
| ASan and UBSan, `efaaf74` | `cmake --preset local -B build/asan -DSV_SANITIZE=ON`; `cmake --build build/asan --target sv_tests`; `build/asan/tests/sv_tests` | **140 of 140 test cases, 46,576 assertions pass**; no AddressSanitizer report. UBSan printed one report, from code this work does not touch: `modules/sv_audio_io/src/Readers.cpp:594`, `memcpy` from an empty in-memory file (null source, length 0), during the `[discovery]` tests. That line is unchanged since `7cc090b`. It is not suppressed, and not corrected here: it is outside SV-R44, and `Readers.cpp` is being changed on `lead/contracts-1`. Reported to the lead. The `[aliases]` tests alone print nothing |
| GUI, Linux (`local-gui`) | configured with the optional X11 extensions off (`CXXFLAGS=-DJUCE_USE_XRANDR=0 …`; this sandbox has no Xrandr headers); `cmake --build … --target SonicVaultApp svault`; under Xvfb `tools/gui/make_screenshots.sh`, `--evidence-selftest`, `tools/gui/compare_screenshots.py tests/gui/baselines/linux` | Builds; **7 of 7 views identical to the approved baselines (mean difference 0.0)**; the evidence self-test passes (26 names checked by its privacy check; the report has `behind_unavailable_links`) |
| Packaged-app schema 7 section, Linux app | the schema 7 part of `check_packaged_app.sh`, run by hand with the Linux build's `--check-database` (no DMG off macOS) | `schema 7 -> 8`, a `-v7-` backup, 13 samples kept; the alias-reached file's rating, notes and locked tempo, the acknowledgement history, the collection items and `library_links` all present |
| Mutation checks | described in step 6 | caught, as stated there |
| Stream B's 0009 on schema 8 | described in step 6 | applies cleanly |

**CI** (GitHub-hosted runners; the macOS runner is a virtual machine, not the reference Mac):

| Run | Commit | Result |
|---|---|---|
| 46782496413 | `e037e13` | Linux with ASan and UBSan, and the Linux GUI with screenshot comparison: pass. macOS 148 of 150 and Windows 135 of 136. Every SV-R44 test with real aliases passed on the hosted Mac, including the exFAT disk image ejected and attached again (4.7 s) and the APFS image remounted elsewhere (8.1 s); migration 0008's tests passed on all three systems. Two test assumptions failed: (1) the loop test expected a particular one of two aliases to the same file to be taken, but which is taken follows the file system's listing order; (2) the SV-R38 closeout test read "the" volume row, and link targets' volumes are now recorded too. Both corrected in `efaaf74` (the test's expectations, not the product). The later macOS steps (screenshots, self-tests, DMG, packaged-app check) did not run, because the test step failed |
| 46786009958 | `efaaf74` | Linux with sanitizers and Linux GUI pass; macOS 149 of 150, Windows 135 of 136. The one failure on both was the same check in the loop test. Its "sources unchanged" check left out only alias files whose name contains "alias", but the test re-points one of its own alias files, which on APFS and NTFS is "Lone again". The check now leaves out exactly the file the test rewrites (stricter: every other alias file and all audio are compared). The later macOS steps did not run |
| 46788238474 | `67f5412` | **Every job passes.** macOS 150 of 150, Windows 136 of 136, Linux with ASan and UBSan 142 of 142; both screenshot comparisons 7 of 7 (mean 0.0); macOS evidence and interaction self-tests pass (55 of 56 auditions played, the one not played for an existing reason); DMG built; packaged-app check passes for schema 8 with upgrades from schemas 2 to 7. Recorded by the lead from the run's logs. |

### CI: KI-66 recurred once

On the push run of `561c659` (run 46708578413), the Windows test "Edits stay responsive while scanning, cancelling and backing up concurrently (SV-R03)" ran alone (`RUN_SERIAL`) and measured p99 435 ms against its 250 ms limit. The pull-request run of the same commit passed.

Since the checks were made to run alone, three of the four completed runs passed on Windows. The failure is recorded, not suppressed, and the limit is unchanged. KI-66 is open again for the hosted Windows machine only. Responsiveness is measured on the reference Mac (A-02).

### CI: the Linux report self-test had not run since round 5

Found while checking this closeout's CI run.
- **What happened.** In the Linux GUI job the evidence self-test came after the screenshot comparison, so it was skipped whenever the comparison failed. The comparison has failed by design since round 5 (KI-34, then KI-54). The Linux self-test last ran on `d57332e` (30 November 2026, success) and was skipped on the 33 push runs from `c17fb7d` to `d922c5b`.
- **What still ran.** The macOS evidence self-test, from the build and from the DMG, ran on every run, before the comparison: privacy check, interface-model checks and the report itself.
- **What was inaccurate.** Two entries above said the self-test runs on Linux, and the CI summaries did not say it was skipped. Those entries are corrected.
- **Correction** (`af03754`). The Linux self-test runs before the comparison, which is unchanged. Linux renderings that differ from the baselines are now printed to the log for review, as on macOS.
- **Evidence.** The self-test passed locally on Linux under Xvfb with the closeout build, and in CI on `af03754` (runs 46753462771 and 46753474988; its privacy check found none of the 26 names in the reports).

# Engineering issue register: findings SV-R01 to SV-R19

SV-R01 to SV-R12 are findings from the independent engineering review (ChatGPT), restated in the owner's instructions of 30 November 2026 (§18). SV-R13 to SV-R19 come from the owner's real-world testing of the Phase 1 build (commit `85407a4`, 30 November 2026; M2 Max, macOS 26.5.2, 10,255 files). Each entry gives the technical response, the corrective work done on branch `phase-1/core-library`, the evidence, and what remains. An entry closes only when the owner or the reviewer accepts the evidence.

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
| SV-R13 | Complete tracks classified as instruments | Confirmed defect | Corrected: content type (track, DJ mix, long recording, sample types), library purpose, music left out of sample searches, your type wins | Owner re-scan of the four reported tracks and his reference folders |
| SV-R14 | 26 unreadable and 243 unsupported files without precise reasons | Confirmed defect (243) and engineering risk (26) | Corrected: 243 were the one-hour limit; limit now 24 h with a size check; specific reasons, content sniffing, Core Audio fallback | Owner re-scan; the 26 need their reasons from the new build |
| SV-R15 | Library Health is a fixed-size dialog | Confirmed defect (usability) | Corrected: resizable Library Health window with nine sections, search, details, Reveal, Retry, privacy-safe export | Owner use on the real library |
| SV-R16 | 1,790 files reported as clipped | Confirmed defect | Corrected: flat-top method replaces the sample-count rule; seven validation signals pass | Owner listening check of files still flagged |
| SV-R17 | Truncation, readability, columns, waveform size, unused rack space | Limitation (usability) | Partly corrected: tooltips, optional columns, waveform row height, rack waveform option, interface size | Column reordering and resizing, named layouts and density (Phase 2); owner decisions D-25, D-26 |
| SV-R18 | Audition worst case 1,454 ms | Engineering risk | Corrected in design: progressive loading, pre-emption, short-only prefetch; stages measured per format, length and storage | Owner measurement on the new build; disk streaming for audition beyond 10 minutes (Phase 3) |
| SV-R19 | No library management | Limitation | Corrected: rename, purpose, rescan, re-analyse, reveal, change location, disable, remove with backup and protection; overlap refused | Per-library pause (Phase 2) |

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

## SV-R15: Library Health window

1. **Reproduction status.** Reproduced: the Phase 1 Library Health Report was a fixed-size message box with counts and the 50 most recent errors.
2. **Root cause (confirmed).** Phase 1 shipped the report as a text dialog; there was no list of the files behind the counts and no actions.
3. **Source files and functions.** `app/gui/HealthWindow.h/.cpp` (new: `HealthWindow`, section list, table, details, buttons, export); `app/gui/LibraryHealth.cpp` (new: `AppModel::healthCounts`, `healthEntries`, `healthSummary`, `healthExport`); `app/Main.cpp` (Library menu, self-test checks); `modules/sv_library/src/Health.cpp` (clipping count, SV-R16).
4. **Correction.** Library › Library Health… opens a resizable window. Sections: Overview, Analysis status, Decode failures, Unsupported, Missing, Offline drives, Duplicates, Audio quality warnings, Performance, each with its count. List sections have a summary by reason and extension, a search box (file, folder, library, reason, detail), a table with resizable columns (File, Folder, Library, Reason, Detail; multiple selection; full text in tooltips), a details box with the full path, **Reveal in Finder** (the nearest existing folder if the file or drive is gone), **Retry Analysis** (marks files for the scanner and starts a scan), **Refresh**, and **Export Report…**. The export has counts and reasons only by default; "Include file names and paths" adds library-relative paths after a confirmation. Lists show the first 5,000 entries; the search narrows them. Audio quality warnings: suspected hard clipping, floating-point samples above full scale, files shorter than their header, and a DC offset of at least 0.02 on sounds of one second or longer (shorter sounds such as decaying 808s are not flagged). Performance shows the session's measurements as in the Health and Engineering Report.
5. **Regression tests.** The evidence self-test (`--evidence-selftest`, run by CI on Linux and on the DMG on macOS) now writes the default health export and fails if it or the evidence report contains any file name, relative path or library name of six characters or more (26 names checked on the showcase library), or if the duplicate list and its count disagree. Review screenshots of the window (`layouts/health-*.png`, not baselines) are produced by the screenshot job. The section queries have no unit tests of their own.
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

## SV-R17: interface usability

1. **Reproduction status.** Reproduced from screenshots: names truncated in the sidebar, list and inspector; fixed list columns; waveform rows of one size; an empty module rack in Phase 1.
2. **Root cause (confirmed).** The approved layout at 1600 × 1000 has fixed column proportions and no way to see full names; the rack area is reserved for Phase 3 modules.
3. **Source files and functions.** `app/gui/Panels.cpp` (`Sidebar::getTooltip`, `Browser::getTooltip`, `listColumns`, `Browser::paintItem`, `Browser::itemHeight`, `Rack::paint`); `app/gui/AppModel.h` (`BrowserPrefs`); `app/gui/Settings.cpp` (saved choices); `app/Main.cpp` (View menu, `applyInterfaceScale`).
4. **Correction.** Without redesigning: tooltips with full names (sidebar: name, location, purpose, state; browser: file name, library and folder path, type); View › List Columns (Type, Format, Sample rate / bits, Library, Folder), fitted to the available width; View › Waveform Row Height (Standard, Tall, Extra Tall); View › Large Waveform in Module Rack (proposed V-6, until Phase 3 modules use the space); View › Interface Size 100, 115, 130, 150%. Choices are saved. **Defaults are the approved design**: the seven screenshot baselines pass unchanged (the Analysis tab differs only in the version text `features/1.1.0`). Drag the gaps between panels to widen the sidebar or inspector (Phase 1, SV-R08).
5. **Regression tests.** Screenshot comparison (7/7 PASS on Linux locally; CI runs Linux and macOS); review renderings `layouts/option-list-all-columns.png` and `layouts/option-waveforms-extra-tall-rack-waveform.png` (not baselines); theme literal check passes.
6. **Validation methodology.** Owner use at his normal viewing distance; screenshots.
7. **Phase allocation.** Phase 1: the items above. Phase 2: column reordering and resizing, named layouts, interface density (§11), a Type row in the inspector (D-26). Phase 3: modules in the rack.
8. **Resolution status.** Partly corrected. Owner decisions proposed: D-25 (large rack waveform by default until Phase 3; changes baselines), D-26 (Type row in the Info tab; changes the layout).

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

## SV-R19: library management

1. **Reproduction status.** Reproduced: the previous build could only add libraries and rescan everything.
2. **Root cause (confirmed).** Not built in Phase 1.
3. **Source files and functions.** `modules/sv_library/src/Libraries.cpp` (`registerLibrary`, `checkNoOverlap`, `renameLibrary`, `setLibraryEnabled`, `setLibraryPurpose`, `libraryImpact`, `removeLibrary`, `relocateLibrary`); `modules/sv_library/src/Scanner.cpp` (disabled libraries skipped, per-library scan); `app/gui/Panels.cpp` (`Sidebar::showLibraryMenu`); `app/gui/AppModel.cpp` (wrappers, `cancelScan`, `rescanLibrary`); `app/Main.cpp` (purpose question, Library menu).
4. **Correction.** Right-click a library in the sidebar: Rename… (the folder on disk keeps its name), Purpose ▸, Rescan New and Changed Files, Re-analyse Every File, Reveal in Finder, Change Location… (samples up to 200 of its files in the new folder and refuses unless at least half are there; then rescans), Disable/Enable (kept, not scanned or searched; shown "(disabled)"), Remove from SONIC-VAULT… The removal dialogue states how many files are forgotten and how many edited files lose their edits; removal is **refused** while collection items, virtual samples (recipes) or export records refer to the library; the catalogue is **backed up first** (app data folder › backups) and nothing is removed if the backup fails; **no audio file is touched**. Library menu: Pause/Resume Analysis, **Cancel Scan**. Adding a folder that is inside, contains, or is the same as an existing library (including through a symbolic link) is refused.
5. **Regression tests.** `Libraries can be renamed, disabled, re-pointed and removed without touching audio (SV-R19)`: overlap (nested, parent, symlink), rename, disable (not scanned, not searched), relocation (wrong folder refused, right folder keeps sample IDs, nothing missing after rescan), removal refused while a collection refers to it, backup contains the library, index removed, audio hashes unchanged in both locations.
6. **Validation methodology.** Tests above; owner use. INV-01 (source files unchanged) covers the operations through the hash checks.
7. **Phase allocation.** Phase 1 (done). Phase 2: pause and resume per library, converting references when removing a library that collections use, moving a library's records between libraries.
8. **Resolution status.** Implemented; awaiting owner review.

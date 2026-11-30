# Engineering issue register: independent review findings SV-R01 to SV-R12

Findings from the independent engineering review (ChatGPT), restated in the owner's instructions of 30 November 2026 (§18), with the technical response, the corrective work done on branch `phase-1/core-library`, the evidence, and what remains. An entry closes only when the owner or the reviewer accepts the evidence.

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
- Header plausibility checks before decoding: sample rate 1 kHz to 768 kHz, 1 to 32 channels; files over one hour are not decoded and are marked `unsupported` with the reason `too_long` (not `corrupt`).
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

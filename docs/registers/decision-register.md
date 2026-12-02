# Engineering decision register

The single list of decisions that shape SONIC-VAULT: owner decisions (D-), confirmations (C-), engineering decisions made during implementation (E-) and the ADRs that record the larger ones. An entry changes only by a new dated row or a superseding ADR; earlier wording is never silently edited.

Status key: **Approved** (owner said yes), **Open** (needs an owner answer before the phase that uses it), **Interim** (unanswered but needed now, so the reversible recommended default is applied and flagged), **Engineering** (implementation choice within approved architecture, reviewable in the phase package).

## Owner decisions

| ID | Decision | Status | Date | Source | Conditions and notes |
|---|---|---|---|---|---|
| D-01 | Framework: C++20, JUCE 8, CMake | Approved | 2026-11-30 | Owner approvals | Pinned dependency versions; modular separation of GUI, audio engine, DSP, AI analysis, database, search, virtual collections and export. ADR-0001 Accepted. |
| D-02 | JUCE licence: Starter | Approved | 2026-11-30 | Owner approvals | Subject to Starter eligibility. Personal use only; no commercial licensing infrastructure. Review if commercialised. ADR-0007. |
| D-03 | GUI direction: Concept 2, Modular (dark) | Approved | 2026-11-30 | Owner approvals | App must closely resemble `design/mockups/concept-2-modular.html` in palette, typography, panel layout, sidebar, controls, waveforms, icons, identity and density. Centralised theme architecture; future themes, accents and skins allowed but not prioritised. Mockup is the reference for screenshot regression. Substantial deviations discussed with the owner first. |
| D-04 | Product licence: private, closed-source, personal use | Approved | 2026-11-30 | Owner approvals | None of: activation, licence keys, subscriptions, payments, accounts, online authentication, trials, commercial analytics, telemetry, mandatory cloud, DRM, tiered features. Architecture stays professional so commercialisation remains possible. ADR-0007. |
| D-05 | Minimum macOS 13 Ventura | Approved | 2026-11-30 | Owner approvals | Apple Silicon first; Intel where practical without hurting performance or schedule; every dependency checked against macOS 13; never raised silently. |
| D-06 | Distribution: standalone app, local builds, optional DMG | Approved | 2026-11-30 | Owner approvals | No App Store. Signing, notarisation and update servers deferred unless needed for reliable personal use. Updates must preserve database, analysis, groups, folders, custom PNG icons, genre icons, classifications, recipes, pack projects and preferences. |
| D-07 | Working name SONIC-VAULT; developer Twisted Genetics | Approved | 2026-11-30 | Owner approvals | Branding configurable for a later rename. Repository `TwistedGenetics/SONIC-VAULT`. |
| D-08 | Windows: core libraries tested on CI from Phase 1 | Approved | 2026-11-30 | Owner approvals | No Windows app yet. Platform code behind abstractions. macOS remains primary and is never delayed by Windows. |
| D-09 | Copying a virtual sample between collections | Open | | | Needed before Phase 2. |
| D-10 | Drag-out render lifetime | Open | | | Needed before Phase 6. |
| D-11 | Default transparent time-stretcher | Open | | | Decided by spike S-5 measurements and listening in Phase 3. |
| D-12 | Note naming in the UI | Interim | 2026-11-30 | Recommendation | Needed in Phase 1 but not answered. Interim: display C3 = MIDI 60 (Ableton convention) with a preference to switch to C4 = 60. Data is stored as MIDI numbers, so the choice never changes stored values. Owner to confirm. |
| D-13 | Embedding model shortlist | Open | | | Phase 4. |
| D-14 | Labelled reference set | Open | | | Phase 4. |
| D-15 | Training data for shipped classifier heads | Open | | | Phase 4. |
| D-16 | Draft quality targets | Open | | | Phase 3. Phase 1 measurement tests state their own analytic tolerances per test. |
| D-17 | Bundled vs downloaded ML models | Open | | | Phase 4. |
| D-18 | Ableton Link | Interim | 2026-11-30 | Recommendation | Not answered. Interim: not included (no code added); nothing to undo if the owner later approves a licence route. |
| D-19 | Paula's Revenge reuse by copying with provenance | Approved | 2026-11-30 | Owner approvals, "Paula's Revenge integration" | Reuse suitable editor components; strip tracker, sequencer and DAW dependencies; never modify the Paula's Revenge repository without authorisation. Copies carry a header naming repository, path and commit. |
| D-20 | Optional features F-01…F-43 | Open | | | The owner's workflow priorities overlap F-10, F-11, F-12 (breakbeat slicing) and F-20 (hardware sampler export); none is in scope until approved. |

## Owner decisions: second approval set (30 November 2026)

The owner approved D-09 to D-20 in "Final Owner Decision Approvals and Independent Engineering Review Instructions" (30 November 2026), and re-issued the same approvals in "Final Owner Approvals and Engineering Instructions" later that day. The re-issue changes nothing below in substance; it adds vibrato to SV-R04, user-defined pack information to SV-R07, editing recipes to the F-42 snapshots, and makes a working, installable Phase 1 app the immediate priority (P-03). These rows supersede the Open and Interim rows for D-09 to D-20 above, which are kept as they were recorded.

| ID | Decision | Status | Date | Conditions (summary; the owner's text is authoritative) | Phase |
|---|---|---|---|---|---|
| D-09 | Copying a virtual sample creates an **independent copy** by default | Approved | 2026-11-30 | Three operations: Copy (new identity and recipe), Move (same identity), Create linked reference (shared identity, link indicator, warning before editing, convert to independent). All reference the same original; no audio duplicated; deleting a sample, folder or group never deletes audio; isolation tests. | 2 |
| D-10 | Drag-out renders are **kept until the user deletes them** | Approved | 2026-11-30 | Configurable location; Rendered Audio collection; Reveal in Finder; storage use; dates; source and recipe references; export history; cleanup; duplicate and missing reports; reuse by recipe and source hash where safe; warn before deleting; never delete automatically; separate from disposable caches. | 3a |
| D-11 | **Evaluate stretchers before choosing**; include classic Akai modes | Approved | 2026-11-30 | Spike S-5: Signalsmith Stretch, Bungee, Rubber Band (licence and cost), others; objective measures and listening tests on the listed material; modes transparent, percussive, tonal, Classic Akai, repitch; separate acceptance for character modes; evidence-based choice. | 3a (S-5), 3b (modes) |
| D-12 | **C3 = MIDI 60** by default, switchable to C4 | Approved | 2026-11-30 | Confirms the interim default. MIDI numbers and frequencies internally; the display choice never changes pitch, root notes, MIDI maps, recipes, zones or exports; keep filename evidence; never invent an octave without evidence. | 1 (display), 3a (keyboard) |
| D-13 | **Evaluate LAION-CLAP and Microsoft CLAP** head to head | Approved | 2026-11-30 | Production-sample categories; precision, recall, F1, confusion, calibration, similarity relevance, latency, Apple Silicon performance, memory, size, offline; filename-removed and randomised runs; combined evidence; modular inference; no choice by convenience. | 4 |
| D-14 | Reference set of **about 500 samples**, expanded only if justified | Approved | 2026-11-30 | Built with the rapid review interface (F-01); separate train, validation and test sets; no duplicate or near-duplicate leakage; group by source pack or synthesis family; evaluation of the listed aspects. | 4 |
| D-15 | **Optional local learning** from appropriately licensed material | Approved | 2026-11-30 | Explicitly enabled; review, reject, reset, backup, export, remove, revert; nothing uploaded; no commercial packs in the repository; buying a pack does not imply training rights. | 4 |
| D-16 | Adopt **DSP-Lab's provisional standards** with independent validation | Approved | 2026-11-30 | Provisional targets reviewed against measurements; listed processes and metrics; independent references; production code never its own sole reference; transparent and character processing separated; no hardware-accuracy claims without evidence. | 1 → |
| D-17 | **Optional, user-initiated model download**, then offline operation | Approved | 2026-11-30 | Model manager with the listed fields; checksums (signed manifests where available); manual offline installation; app usable without models; no automatic updates or replacements; manual classifications preserved. | 4 |
| D-18 | **Defer Ableton Link**; build a local project tempo system | Approved | 2026-11-30 | Confirms the interim (no Link code). Tempo system: original, detected, manual and project tempo; half and double time; synced loops; repitch; pitch-preserving stretch; metronome; reference sync. | 3a |
| D-19 | **Reuse validated Paula's Revenge components** with provenance | Approved | 2026-11-30 | Listed component areas; no wholesale copying; review for DSP correctness, thread safety, RT performance, memory, precision, licensing, dependencies; strip tracker, sequencer and DAW dependencies; provenance (repository, file, commit, changes, reason, tests); Paula's Revenge and DSP-Lab stay read-only. Extends the earlier D-19 row. | 1 (pitch), 3a, 3b |
| D-20 | **22 additional features approved** for phased implementation | Approved | 2026-11-30 | F-01 to F-06, F-10 to F-15, F-20 to F-23, F-31, F-32, F-40 to F-43. F-30 deferred. AU/VST hosting and cloud sync out of scope. Phases in the [feature register](feature-register.md). | 2 → 8 |

## Owner decisions approved on 30 November 2026 (round 4)

| ID | Decision | Owner's ruling | Implementation |
|---|---|---|---|
| D-21 | Repository visibility | **Approved: make the repository private** after checking the GitHub Actions allowance. Visibility stays under the owner's control. | Not changed by this work (§19); the owner switches it in GitHub settings. |
| D-22 | macOS 13 runtime evidence (SV-R01) | **Approved: defer to Phase 7.** macOS 13 stays the intended minimum deployment target. | Static checks continue in CI; runtime pass in Phase 7 release testing. |
| D-23 | Loudness method in the Analysis inspector (SV-R12) | **Approved.** | "Loudness method" and, for short sounds, "Loudness note" rows (round 4). |
| D-24 | Visual refinements V-1 to V-4; V-5 | **Approved V-1 to V-4.** Scroll-bar behaviour configurable, respecting macOS preferences where practical. **Investigation V-5 approved.** Updated screenshot baselines are **not** approved until visually reviewed. | V-1 to V-4 on by default; Preferences › Scroll bars: follow macOS (default), always, under the pointer. Baselines unchanged; new renderings sent for review. V-5: investigation, results to follow. |
| D-25 | Large waveform in the module rack | **Approved as the default**; keep it selectable when processing modules arrive. | On by default; View › Large Waveform in Module Rack. |
| D-26 | Editable content type in the Info inspector | **Approved, preferably during Phase 1 corrective work.** | "Type" field in the Info tab (round 4). |

## Independent engineering answers recorded (round 4)

| Q | Answer | Implementation |
|---|---|---|
| Q1 Clipping | Keep three suspected events as a **provisional warning heuristic only**. Also measure event density, % affected samples, longest plateau, per-channel values, sample peak and true peak. Detect **same-polarity plateaus** and distinguish flat tops from threshold crossings (the reviewer found that absolute magnitudes could join opposite polarities). Tests: alternating full-scale samples, square waves, normalised sub, clipped transients, intentional saturation, float overs, several rates and bit depths. Never claim definitive detection. | E-33; `clipping/2.0`; tests `[round4]`; DSP-R16-8 to -10 |
| Q2 DC offset | Configurable **provisional** thresholds 0.001 informational, 0.005 potential, 0.010 warning, 0.020 significant, to be validated before they are final. Each channel independently. Account for short asymmetric samples and incomplete low cycles. Never modify audio. | E-34; `dc/2.0`; Preferences; DSP-DC-1 to -5 |
| Q3 Content type | Duration is **supporting evidence, not a boundary**. Recognise short album intros and interludes, extended ambient samples, long synthesiser recordings and complete tracks. Do not make every reference recording over 20 minutes a DJ mix. Keep user overrides; use unknown when evidence is insufficient. | E-35; `content-type/2.0` |
| Q4 Underruns | Implement real-time-safe **underrun fade-down and recovery now** (2–5 ms ramps, low-watermark detection, smooth recovery); record underrun counts; no locks, allocations or file access on the audio thread. | E-36 |

## Owner results and instructions recorded (round 5, 1 December 2026)

| Item | Owner's ruling | Where |
|---|---|---|
| SV-R13 | Verified for the reported tracks; ordinary sample-search exclusion kept as a separate acceptance item. | Acceptance A-13 |
| SV-R14 | Results recorded (10,255 indexed, 10,249 analysed, 2 unreadable, 4 unsupported, 20 Core Audio fallbacks). The six files are not to be assumed corrupt without independent verification. | E-53; testing guide §15 |
| SV-R16 | Counts recorded. Listening evidence is not validation of the mechanism; measured waveform characteristics and perceived quality stay distinct. | SV-R16 round 5 |
| SV-R21 | Met on the reference Mac, subject to independent review; no facet optimisation needed. | Acceptance A-01 |
| SV-R22 | Owner migration re-test completed. | Acceptance A-12 |
| SV-R26 | Responsiveness is a Phase 1 blocker; stalls are not to be concealed by resetting or filtering. | E-42 to E-44 |
| Phase 1 | Not signed off. | Acceptance register |

## Reviewer's rulings, round 6 (1 December 2026)

| ID | Ruling | Implemented by |
|---|---|---|
| D-27 | Acknowledgement history is preserved when the analysis method changes. Acknowledgements are associated with the algorithm version and a source fingerprint. If the source changes, or a materially different method produces a new finding, the acknowledgement is marked as requiring review. The owner's acknowledgement history is never silently deleted. | E-54 |
| R6-1 | The three-state metadata model (automatic, manual override, explicitly empty) is approved in principle, with distinct Clear, Reset, Undo and Redo actions; "empty" must persist through restart, rescan, re-analysis, migration, backup and restore; batch edits follow the same rules. | E-48, E-55 |
| R6-2 | The SV-R26 acceptance threshold is unchanged. Blocking database writes must not run synchronously on the message thread where they cause stalls; the asynchronous write queue is brought forward if synchronous edits remain a measurable cause. | E-56 to E-59; KI-42 |
| R6-3 | Reference-library purpose influences automatic classification without overriding stronger evidence or owner classifications; unknown content is not presented as an identified track. | E-60 |
| R6-4 | SV-R21 met subject to verification of the evidence; no premature search optimisation. | KI-32 |
| R6-5 | Phase 2 remains on hold pending formal Phase 1 acceptance. | Roadmap |

Round 5's proposal for D-27 (keep, show the version, flag for re-confirmation) is superseded by the ruling above.

## Owner results, 1 December 2026 (after round 6)

| Item | Owner's ruling |
|---|---|
| SV-R14 / A-09 | Passed for owner acceptance. All six unreadable or unsupported files also show problems in other applications; no SONIC-VAULT decoding defect is currently demonstrated. Keep accurate failure diagnostics and retry; never delete, modify or attempt to repair the original files. |
| Phase 1 owner tests | All outstanding Phase 1 owner acceptance tests are complete for build `c7b7b5f7`. |
| Next | Engineering corrections SV-R31 to SV-R38 and metadata menu discoverability. Phase 2 remains on hold pending independent engineering acceptance of the corrective release. |

## Engineering decisions, round 6

| ID | Decision | Date | Phase | Why |
|---|---|---|---|---|
| E-54 | `warning_acknowledgements` keeps every acknowledgement with verdict, method version, finding and source fingerprint; withdrawal or a new verdict ends a row (`withdrawn`, `replaced`) instead of deleting it. The view `warning_acknowledgement_state` derives "needs review" (source changed; finding differs). A newer method reaching the same finding leaves it current. Done in migration 0005, which no released build contains. | 2026-12-01 | 1 | D-27 |
| E-55 | `Transaction` nests as a savepoint inside an open transaction, so single-field edit functions compose into one batch. | 2026-12-01 | 1 | R6-1: batch edits follow the same rules |
| E-56 | The scanner holds no write transaction across filesystem calls: discovery buffers its changes and writes them in short transactions (200 changes or 50 ms). | 2026-12-01 | 1 | SV-R26: an interface write waited for the drive |
| E-57 | The interface's connection is interactive: when its write waits for the lock it signals background writers, whose next transaction holds back (at most 250 ms) until the interface has written. | 2026-12-01 | 1 | SV-R26: SQLite's busy handler starved interface writes during analysis |
| E-58 | The interface's connection does not run WAL checkpoints on commit; an idle app checkpoints on a worker every 30 s. | 2026-12-01 | 1 | SV-R26: a checkpoint on the message thread can take tens of milliseconds |
| E-59 | A scan holds a macOS user-initiated activity (no App Nap); each timer interval records whether the app was active with a visible window, and the report splits counts by it without removing any interval from the totals. | 2026-12-01 | 1 | SV-R26: hosted-Mac intervals matched App Nap throttling |
| E-60 | In a reference library, strong sample evidence, sounds shorter than 10 s and acapella or stem naming are classified by the sample rules; music there is any type not a sample type (yours or automatic); unidentified reference content shows "Unidentified (reference)". Acapellas and stems are source material. content-type/2.1. | 2026-12-01 | 1 | R6-3 |
| E-61 | `scan_jobs` stores each scan's reason and how it ended (completed, cancelled, failed, offline, interrupted); scans left running by a previous session are marked interrupted at start-up. | 2026-12-01 | 1 | SV-R25: reason, lifecycle and outcome |
| E-62 | Edit, undo and redo failures are reported in the status line and logged; they never end the app. | 2026-12-01 | 1 | Found by the round 6 stress script |
| E-63 | libebur128 initialisations are serialised (ThreadSanitizer finding); the dependency is not modified. | 2026-12-01 | 1 | KI-43 |
| E-64 | Upgrade fixtures exist for every released test-build schema (2, 3, 4), made by each build's own code from one base plus `fixture_user_data.sql`. | 2026-12-01 | 1 | SV-R22: migration tests from all released schemas |

## Parallel development (1 December 2026)

| ID | Decision | Date | Source |
|---|---|---|---|
| D-29 | **Parallel development authorised.** Coordinated, dependency-aware parallel engineering replaces the strictly sequential model. Streams: A core stability and Phase 1 closeout; B library organisation; C non-destructive sample editor; D advanced AI and DSP; E similarity and large-scale indexing; F sample-pack creation and export. A–D begin now; E and F begin with architecture and isolated prototypes. One shared architecture specification, one schema and migration owner, registers for modules, dependencies, migrations and method versions. Nothing reaches a stable beta or `main` without owner approval; Paula's Revenge and DSP-Lab are not modified; the project stays private, personal-use, local-first and non-commercial. | 2026-12-01 | Owner, "Authorisation for Parallel Development"; [plan](../parallel/PLAN.md) |
| D-33 | **"Parallel Development Independent Review 01" adopted** (the reviewer's consolidated instructions, sent by the owner on 2 December 2026; it supersedes the earlier Review 01 prompt and its owner-authorisation and editor-mockup supplements). The parallel structure is approved in principle; all six streams continue with **equal priority**; SV-R44 and migration 0008 authorised; Concept 2 Modular Dark stays the design language; D-28 approved; the stable beta stays protected; the editor GUI needs the owner's visual approval. Next deliverables: SV-R44 with schema 8 evidence; organisation GUI approval package; three editor mockups; editor DSP validation; AI/DSP findings report; similarity progress; export and MPC progress; shared contracts; the dashboard; individual stream review packages. | 2026-12-02 | Owner, with the independent reviewer's Review 01 |

## Owner decisions of 1 December 2026, 23:52

Recorded as given by the owner, under parallel development (D-29, recorded on `develop`).

| ID | Decision | Date | Source |
|---|---|---|---|
| D-30 | **SV-R44 to be corrected now, with database migration 0008.** Required: centralised file-path resolution; correct auditioning, waveform generation, rendering, drag-and-drop and Reveal in Finder for files found through a Finder alias; alias targets that move, are renamed, are unavailable or whose volume is remounted handled; circular references and duplicate traversal prevented; original audio files and all existing user metadata preserved; automatic database backup before the migration; migration rollback and recovery tests; complete regression testing. Migration 0008 is coordinated by the shared migration owner (the lead), and Stream B's proposed migration (0009) must stay compatible with it. | 2026-12-01 | Owner authorisation |
| D-31 | **Three visually distinct, high-resolution mockups of the pop-up sample editor window**, all in the Concept 2 Modular Dark design language, each showing the complete editor: waveform editing, processing rack, transport, pitch, time stretching, breakbeat slicing, MIDI keyboard, processing history and virtual sample creation. Inspired by professional sample editors and Paula's Revenge's sample editor, without tracker functionality. Realistic, populated mockups, not wireframes. The owner selects one before the editor GUI is implemented; DSP, rendering, recipe and other work continues meanwhile. | 2026-12-01 | Owner authorisation |
| D-32 | **All six streams (A to F) continue concurrently**, without waiting for unrelated streams; shared integration contracts are resolved through the lead; the organisation and editor mockups are prepared for owner approval; the dashboard, registers and acceptance criteria are maintained. Unapproved functionality is not integrated into the stable beta; nothing is merged into `main` without owner authorisation; Paula's Revenge and DSP-Lab are not modified. The owner also asked to continue the outstanding instructions of "Parallel Development Independent Review 01"; that document has not been received here (requested). | 2026-12-01 | Owner authorisation |

## Decisions of the Phase 1 engineering closeout (1 December 2026)

| ID | Decision | Date | Source |
|---|---|---|---|
| D-28 | **Approved.** Waveform style (ADR-0009): the signed envelope at device resolution in the tiles' colours, one lane per channel where there is room, L and R labelled in the large display. The owner also accepted the final waveform appearance and the owner testing. | 2026-12-01 | Owner, Phase 1 engineering closeout (report 21:06:48 UTC, `862e9c3d77d9`) |

The owner reviewed the closeout build's renderings side by side with the previous baselines and **approved them as the new baselines** (1 December 2026). This also completes D-24's visual review of V-1 to V-4. The baselines were replaced (KI-34 and KI-54 closed).

## Engineering decisions, final corrective cycle (rounds 7 and 8)

| ID | Decision | Date | Phase | Why |
|---|---|---|---|---|
| E-65 | Every libebur128 call holds one process-wide reader/writer lock: `ebur128_init` exclusive, every measurement shared. The dependency is not modified. Supersedes E-63. | 2026-12-01 | 1 | SV-R31: `init` rewrites file-scope tables that other threads read while measuring |
| E-66 | A note in a name is pitch-class evidence (`pitch_class`, migration 0006). The absolute root note comes only from sampler metadata, measured pitch, an octave written with the note, or you. A root combining the name's pitch class with the measured octave has source `dsp`. "Fm", "Ebm" and "F#maj" are keys, never FM synthesis. | 2026-12-01 | 1 | SV-R34 |
| E-67 | Loop sub-categories match only by name or listed synonym, never by their bare instrument word. Loop evidence in the name feeds the type. With a one-shot or multisample type, a loop category gives its instrument. A tempo in the name is weighed with the length in beats. Length alone gives a one-shot at 0.5, shown as uncertain (below 0.55). `content-type/2.2`. | 2026-12-01 | 1 | SV-R33 |
| E-68 | Storage kind is internal (startup device only), external, network or unknown, from what the system reports, with the facts stored as evidence and refreshed whenever the volume is seen. Unknown is never reported as internal. | 2026-12-01 | 1 | SV-R38 |
| E-69 | "Selection to first audio block" (from the selection input event) is the authoritative audition metric. The request-based span is reported under its own name, for the same auditions. | 2026-12-01 | 1 | SV-R36 |
| E-70 | Waveforms come from `sv_waveform` (ADR-0009). Paint only looks in memory; workers read a bounded disk cache or decode the source read-only. Caches are bounded by bytes and keyed by fingerprint and algorithm version. Generated on demand; no library-wide re-analysis. | 2026-12-01 | 1 | SV-R32, SV-R37 |
| E-71 | Each long interface interval records message-thread CPU time, pages read from disk, time since input, system events and states (menu tracking, live resize, modal). Foreground intervals over 83 ms outside scanning are reported apart from the scanning test. | 2026-12-01 | 1 | SV-R35 |
| E-72 | Upgrade fixtures include schema 5 (`c7b7b5f7`), with cleared fields, acknowledgement history and a type set by you (`fixture_user_data_schema5.sql`). | 2026-12-01 | 1 | Final cycle: preserve owner data across 0006 |

## Engineering decisions, round 10

| ID | Decision | Date | Phase | Reason |
|---|---|---|---|---|
| E-73 | Discovery (`discovery/2`) reads each folder on its own with error codes; one folder open at a time. A folder that cannot be opened or read to its end is recorded with the system's error and the walk continues. Every file not taken is counted under a reason with up to ten examples. A file with no or an unknown extension is taken when its first 64 bytes are an unambiguous audio container; one that cannot be opened to look is "could not be examined", never "not audio". | 2026-12-01 | 1 | SV-R42: the earlier walk ended at the first folder error (other than permission denied) and reported the scan as finished |
| E-74 | Symbolic links to folders outside the library are followed once each; loops and links back into the library are not (their files are found at their own place). Finder aliases to folders and files are resolved on macOS without interface or mounting. | 2026-12-01 | 1 | SV-R42: linked and aliased folders were never seen |
| E-75 | Files are marked missing only where the walk read everything: never under a folder that could not be read, never behind a link or alias whose target could not be checked, never for an entry that could not be examined. | 2026-12-01 | 1 | SV-R42; §23: absence must be established, not assumed |
| E-76 | Each scan stores its walk record in `scan_jobs.discovery_json` (migration 0007). Library Health › Folder walk shows it; the report's `folder_walks` and the privacy-safe Library Health export give counts and error codes with libraries as "library #id", no names or paths. | 2026-12-01 | 1 | SV-R42 diagnostics; E-29 privacy |
| E-77 | The storage of each reachable library's volume is also refreshed from the library's own folder after mount points are matched; an identity mismatch is stated in the evidence. Unknown is still never shown as internal (E-68). | 2026-12-01 | 1 | SV-R38 follow-up: a row recorded under an identity no mount point reports stayed "unknown" |
| E-78 | Global search is explicit: **All Samples** is the first sidebar entry, with the combined count of every enabled library; a scope selector left of the search field names the active scope and offers All libraries / This library / This folder; Library › Show All Samples. No keyboard shortcut. Built in the Concept 2 Modular Dark style; screenshot baselines unchanged until the owner approves (KI-34, KI-54). | 2026-12-01 | 1 | SV-R43, requested by the owner |
| E-79 | Upgrade fixtures include schema 6 (`8a1adc45b0ef`), built from the schema 5 fixture so it carries that user data, with the SV-R38 volume state (`fixture_user_data_schema6.sql`, a constructed state). | 2026-12-01 | 1 | Preserve owner data across 0007 |
| E-80 | A file that could not be read from the disk (`read_error`) is never a known failure: every scan tries it again, and its record keeps the system's reason. Supplements E-39. | 2026-12-01 | 1 | SV-R42: a drive problem must not hide files until Retry All Failed |

## Engineering decisions, final corrective release

| ID | Decision | Date | Phase | Reason |
|---|---|---|---|---|
| E-81 | Storage: volumes are compared by the physical disk under them (for APFS, the container's physical store from the I/O Registry); "Apple Fabric" is internal; removable, ejectable, reported-external and external-bus devices are external even when the Mac started from them; then the startup disk is internal; otherwise unknown. Refines E-68. | 2026-12-01 | 1 | SV-R38 (APFS) |
| E-82 | Waveform levels `waveform/2`: quantisation without allowance (exact containment, under one step over); columns refined at their edges through the finer levels (overreach at most the finest block); results rounded outwards to float; NaN and infinite samples counted and drawn at full scale. | 2026-12-01 | 1 | SV-R39 |
| E-83 | Waveform cache format 2: xxh3-128 checksum and full structural validation before use; rejected entries deleted and made again; read and write errors leave the session on memory; an unusable cache file set aside once as `.damaged` and replaced. The cache holds no user data. | 2026-12-01 | 1 | SV-R40 |
| E-84 | Root note: explicit evidence (sampler metadata, then an octave written with the note) is always recorded and comes before the measured pitch; a written octave is read in your convention unless the measurement matches the other convention's reading within half a semitone; a conflict is any explicit value that differs (octaves included), a measurement more than half a semitone away, or the name's pitch class; conflicts are described in the inspector with each source's value. `name-parser/1.4`, `filename/1.4`. | 2026-12-01 | 1 | SV-R41 |
| E-85 | Waveform generation failures are counted by reason code; files whose analysis failed are not decoded again to draw them; failures that may pass are retried after 20 s when asked for; a decode that ends before its declared length is not written to the disk cache. | 2026-12-01 | 1 | The single waveform failure (no reason recorded) |
| E-86 | SV-R42 closed for owner acceptance on the owner's confirmation (an oversight); the discovery corrections, diagnostics and tests stay. | 2026-12-01 | 1 | Owner instruction |
| E-87 | `refreshVolumeStates` makes every file-system and operating-system query before its transaction; a test hook checks it. Restates the round 6 rule (no I/O inside transactions) for the storage refresh. | 2026-12-01 | 1 | Round 10 regression of SV-R26 |
| E-88 | Tests tagged `[contention]` or `[responsiveness]` (the interface-wait timing checks) run alone in ctest (`RUN_SERIAL`); their limits are unchanged. | 2026-12-01 | 1 | Controlled comparison on the hosted Windows machine: within the limits alone, failing beside other tests |
| E-89 | An audition is attributed to the storage of the volume that holds its file, checked when the report is made (off the interface thread): the file's device is compared with its library folder's; another volume is asked what it is. The library and volume numbers, and the library volume's storage at the time, are kept with each audition. | 2026-12-01 | 1 | SV-R38 closeout: a file reached through a folder link or Finder alias took its library's drive |
| E-90 | The report states when the session began; its measurements cover that session only. Every audition request is accounted for: reached an audio block, or not played with the reason (replaced by a newer request, another sample selected first, could not be loaded). An audition whose first block was rendered between two polls is recorded before a newer request replaces it. | 2026-12-01 | 1 | SV-R38 closeout |
| E-91 | Files found through a Finder alias (SV-R42) are opened by a path through the alias file, which the system cannot open: recorded as SV-R44 and KI-67, with a correction proposed (keep the resolved path) for the owner's decision, because it needs a schema change at closeout. | 2026-12-01 | 1 | Found while reconciling SV-R38 |
| E-92 | Branch model for parallel development: `main` (owner-approved), `develop` (integration, started at `5676219` so it contains PRs #1 and #2 commit for commit), `beta/*` (owner-testing builds, Stream A only), one branch and worktree per stream; Stream A reaches PR #2 through `phase-1/final-closeout`. No rebase or squash of existing history. | 2026-12-01 | 1 | D-29 |
| E-93 | The lead is the single schema and migration owner: streams propose under `schema/proposed/`, numbers are allocated in the migration register and final once shipped in a beta. | 2026-12-01 | 1 | D-29 §4 |
| E-94 | CI: full matrix on pushes to `main`, `develop`, `beta/*`, `phase-1/*` and on pull requests into `develop` or `main`; stream branches run Linux (sanitizers) and their Python prototypes on push. No commit runs the full matrix twice. | 2026-12-01 | 1 | D-29 §6; private repository minutes |
| E-95 | Streams never edit shared build files: modules build from their own `modules/<name>/module.cmake`, tests from `tests/streams/<stream>.cmake`. C++ builds in the shared sandbox take one lock (`tools/dev/locked-build.sh`). | 2026-12-01 | 1 | D-29 |
| E-96 | Integration contracts: a contract published in the docs but never implemented or stored gets a minor version bump at first publication where its header differs from the text (C1, C2, C4 → 1.1); major bumps apply from then on. Contracts return `sv::Result`; error codes are lower_snake_case. | 2026-12-02 | 2+ | PR #3; for owner and independent review |
| E-97 | Embedding identity (C2 `embedding/1.1`) uses the PCM hash (`sv-pcm-f32le/1`, `xxh3-128:<32 hex>`), not the file hash: tag-only edits keep embeddings, decoder changes recompute them. `inputHash` is `<pcmHash>/<preprocessing>`, split at the first `/`. Streams D and E agree (conditions in their review packages). | 2026-12-02 | 4, 5 | PR #3; Review 01 packages D and E |
| E-98 | Stream E's vector index holds one row per distinct PCM hash (`sample_files.audio_hash`); results are expanded to the samples sharing that audio when shown, so audio-identical copies never fill "Find Similar". | 2026-12-02 | 5 | Stream E's second report |
| E-99 | ADR numbers: 0010 is SV-R44 (written by Stream A); the stream reservations moved up by one before any was used: B 0011–0015, C 0016–0020, D 0021, E 0022–0023, F 0024–0027. | 2026-12-02 | all | ADR index |
| E-100 | C3 `collections/1.1` (Stream B): `count()` and paged `items()` with default implementations over `items(node)`, so 1.0 providers still compile. `resources/icons/builtin/` is Stream B's. | 2026-12-02 | 2 | Stream B's third report |
| E-101 | C1 on Windows: the decoders open files with `_wfopen_s` (no sharing), so a file held by a reader cannot be written by other programs and `source_changed` cannot occur there; the contract and its test pin both platform behaviours. | 2026-12-02 | all | PR #3, first Windows CI run |
| E-102 | Stream PRs into `develop` are opened as drafts (#4 to #8) with a source-review package each (`docs/parallel/review-01/`); the lead merges a stream PR only after the independent review. | 2026-12-02 | all | D-29, D-33 (Review 01 deliverable 10) |

## Confirmations

| ID | Confirmation | Status | Notes |
|---|---|---|---|
| C-01 | Paula's Revenge and DSP-Lab stay read-only | Approved for Paula's Revenge; applied to DSP-Lab | The approvals restate it for Paula's Revenge. DSP-Lab is "utilised where appropriate"; its own rules forbid changes without authorisation, so it is treated as read-only. |
| C-02 | Commercial sample packs never committed or used to train shipped models | Applied, not yet confirmed | Applied as a rule regardless: `.gitignore` excludes audio, and test fixtures are generated. |
| C-03 | No telemetry or network use by default | Approved | D-04 and "Do not upload my sample collection, filenames or library metadata to external services without explicit permission". |
| C-01 | Paula's Revenge and DSP-Lab read-only (second approval set) | Confirmed 2026-11-30 | Both repositories stay read-only for this project unless separately authorised. Supersedes the partial status above. |
| C-02 | Sample protection and training material (second approval set) | Confirmed 2026-11-30 | No commercial packs committed; no third-party samples for unauthorised training; no audio, embeddings, filenames or private metadata uploaded without explicit approval. |
| C-03 | Network access (second approval set) | Confirmed 2026-11-30 | No telemetry; no mandatory cloud; no background network communication by default; model downloads user-initiated; the app works offline. |

## Process decisions

| ID | Decision | Date | Source |
|---|---|---|---|
| P-01 | At the end of each phase, provide a review package for the independent reviewer (ChatGPT): implementation summary, commits, architectural decisions, files added or modified, dependencies, automated test results, DSP validation results, performance measurements, GUI screenshots, known limitations, outstanding issues, deviations from the specification, acceptance criteria with evidence. Nothing fabricated; incomplete work is reported as incomplete. | 2026-11-30 | Owner approvals |
| P-02 | Phase 1 is authorised. Phase 2 starts only after the owner reviews the Phase 1 exit evidence. | 2026-11-30 | Owner approvals, roadmap rule |
| P-03 | Immediate priority: a working, directly installable Phase 1 app on the owner's Mac (DMG preferred), with version, commit, supported macOS, functions, limitations and placeholders stated, and an exportable health and engineering report that collects the reference-Mac evidence. | 2026-11-30 | "Final Owner Approvals and Engineering Instructions" §11 |
| P-04 | Each round of corrective work ends with a package for the independent reviewer ([docs/reviews/](../reviews/)) in addition to the phase-end package. | 2026-11-30 | Same, §14 item 18 |

## Engineering decisions (Phase 1 onwards)

Added as they are made; each is reviewable in the phase package and reversible unless an ADR says otherwise.

| ID | Decision | Date | Phase | Reason |
|---|---|---|---|---|
| E-01 | Decode with portable C decoders (dr_libs, stb_vorbis) everywhere and Core Audio for AAC/ALAC/M4A/CAF on macOS, instead of JUCE's audio formats. | 2026-11-30 | 1 | Keeps every headless library free of JUCE (I-12, D-08) so tests and the CLI build on Windows without the GUI. |
| E-02 | Loudness, true peak and LRA via libebur128 (MIT); mono files measured as dual mono. | 2026-11-30 | 1 | Validated implementation; mono and stereo versions of a sound then measure alike. |
| E-03 | Identity hashes: xxh3-128 of the file bytes, and xxh3-128 of a header plus the decoded float32 samples. The decoder name and version are stored with the features. | 2026-11-30 | 1 | Detects byte-identical and audio-identical files; lossy formats depend on the decoder, so it is recorded. |
| E-04 | Overview peaks (1024 min/max columns, int8) live in a separate, rebuildable `peaks.sqlite` in the cache folder, keyed by audio hash. | 2026-11-30 | 1 | One small file instead of 100k cache files; identical audio shares peaks. |
| E-05 | Phase 1 scanning decodes in-process on a worker pool; files are read once into memory (up to 256 MB) so the same bytes are hashed and decoded. | 2026-11-30 | 1 | ADR-0006 helper process arrives with inference in Phase 4 (KI-10). |
| E-06 | Interface edits use their own SQLite connection (WAL, 5 s busy timeout) rather than the scanner's writer; scanner transactions are kept short (64 results). | 2026-11-30 | 1 | Simpler than routing edits through the scan thread; edits never wait more than one short batch. |
| E-07 | Pitch: YIN ported from Paula's Revenge with confidence (≥ 0.75) and stability (≤ 50 cents across six windows) gates; a note in the name plus the measured pitch decides the octave. | 2026-11-30 | 1 | Octave digits in names are ambiguous between conventions (D-12); the signal settles them. |
| E-08 | Search filters are IN-subqueries on covering indexes (pitch class as a list of MIDI notes); the count runs first, and with 2,000 or more matches the first page walks the name index (`idx_samples_name`, migration 0002) and stops after 200 rows; one page of ids is fetched, then its details. | 2026-11-30 | 1 | Brought the worst 100k query from 230 ms to 49 ms p95 on the Linux sandbox; the first macOS CI run (before the last two changes) had 118 ms. |
| E-09 | Audition clips are converted to the device rate with r8brain (24-bit profile) on a loader thread; the engine plays them 1:1 with a 5 ms equal-power fade-out on switch and stop, untouched attacks, and a 64-frame cross-fade at loop seams. The real-time sinc interpolator (ADR-0004) comes with keyboard repitching in Phase 3. | 2026-11-30 | 1 | Highest quality for Phase 1 audition without real-time interpolation. |
| E-10 | Features of later phases keep their approved place in the layout and say which phase brings them, instead of being simulated. | 2026-11-30 | 1 | AP-15: no claims of unbuilt functionality. |
| E-11 | DM Sans as static cuts at optical size 14 (fontTools) embedded in the app. | 2026-11-30 | 1 | JUCE cannot select variable-font instances; the mockup used DM Sans at 13.5–18 px. |
| E-12 | Screenshot baselines use a generated showcase library with the mockup's sample names and demo collections (`svault gen-showcase`, `seed-showcase`). | 2026-11-30 | 1 | Deterministic, contains no third-party audio, and comparable with the mockup. |
| E-13 | Linux builds of the GUI exist only for screenshot regression in CI and development; Linux is not a product platform. | 2026-11-30 | 1 | Fast feedback on layout changes; the macOS baselines remain the reference. |
| E-14 | Scanner write transactions hold at most 16 files (supersedes E-06's 64). | 2026-11-30 | 1 | SV-R03: shorter waits for interface edits; stress test in `[contention]`. |
| E-15 | Clips the audio thread replaces go to a 1,024-slot retire queue, then a 256-slot overflow array; if both are full the old clip stays referenced rather than being freed on the audio thread. | 2026-11-30 | 1 | SV-R06 defect: frees on the audio thread when the interface stopped collecting. |
| E-16 | Scan resource limits: sample rate 1 kHz to 768 kHz, 1 to 32 channels, at most one hour per file (longer files `unsupported`, reason `too_long`). | 2026-11-30 | 1 | SV-R02: reject absurd headers before large allocations. |
| E-17 | Linux test builds interpose blocking system calls (mutexes, condition variables, semaphores, sleeps, file I/O) and count them inside real-time scopes. | 2026-11-30 | 1 | SV-R06: allocation counts alone do not show the absence of locks. ELF interposition is Linux-only. |
| E-18 | Each sample stores its loudness convention and short-sound note in `sample_features.extra_json`; integrated loudness under 400 ms stays NULL. | 2026-11-30 | 1 | SV-R12. |
| E-19 | The app measures its own exit-criteria evidence and writes it on request as Markdown and JSON with counts and timings only (no names or paths); the search benchmark is shared with `svault`. | 2026-11-30 | 1 | §21: no command-line work where the app can collect the evidence; privacy (C-02). |
| E-20 | Panel sizes are bounded relative to the theme tokens; the browser keeps at least 420 × 240 px; preferences live in `settings.xml` in the app data folder. | 2026-11-30 | 1 | SV-R08; theme-relative limits keep future themes consistent. |
| E-21 | Test builds are ad-hoc signed DMGs produced by CI (artifact `SONIC-VAULT-macOS-test-build`); CI mounts the image and runs the app from it. | 2026-11-30 | 1 | D-06 and §21; Developer ID signing stays deferred. |
| E-22 | `-Werror=unguarded-availability-new` on SONIC-VAULT sources on Apple platforms; CI checks `minos 13.0` and system-only linkage. | 2026-11-30 | 1 | SV-R01 static evidence. |
| E-23 | Visual refinements proposed after the mockup comparison are implemented behind a screenshot-only switch until the owner decides (D-24); baselines are never changed without approval. | 2026-11-30 | 1 | Rule 8 and §17. |
| E-24 | Scan limits: at most 24 hours per file, and a decoder may not produce more than 256 samples per byte of file (malformed stream → `decode_error`). Supersedes E-16's one-hour limit. | 2026-11-30 | 1 | SV-R14: the one-hour limit rejected 243 valid long recordings. |
| E-25 | Clipping: full scale within 1.5 LSB (integer PCM) or 0.9999; a flat top is ≥ 3 full-scale samples entered or left from ≥ max(0.002, 2 LSB) below; ≥ 3 flat tops = suspected hard clipping; classes none, full_scale_peak, true_peak_over, suspected_hard_clipping, over_full_scale_float, inconclusive (lossy). Analysis version features/1.1.0. | 2026-11-30 | 1 | SV-R16: the run-of-two rule flagged normalised low-frequency samples. |
| E-26 | Content type by rules (library purpose, duration, "Artist - Title" naming, release folders, sample cues), no audio model; music gets no labels from its title and is left out of sample searches unless asked for; the user's type wins. | 2026-11-30 | 1 | SV-R13; no Phase 4 dependency. |
| E-27 | Audition loads progressively (start after 0.25 s converted), newer selections pre-empt older loads, prefetch only files up to 30 s, cache 512 MB, clips over 64 MB not cached, audition limited to the first 10 minutes. | 2026-11-30 | 1 | SV-R18; same conversion, no real-time compromises. |
| E-28 | Library removal deletes index rows only, is refused while collections, virtual samples or export records refer to the library, and backs up the catalogue first; overlapping libraries are refused; relocation requires at least half of up to 200 sampled files in the new folder. | 2026-11-30 | 1 | SV-R19; I-1 (audio never touched). |
| E-29 | The Library Health export and the engineering report contain counts and reasons only by default; file names (library-relative) only when the user ticks the option and confirms. CI checks the default exports against the library's names. | 2026-11-30 | 1 | SV-R15; C-02 privacy. |
| E-30 | Every derived result records the version of the algorithm that produced it, per stage (decode, filename, folder, content type, pitch, clipping, DC, loudness, waveform; AI reserved), in `analysis_stages` (migration 0004), backfilled from what each file was actually measured with. States shown: not yet analysed, outdated, queued, complete, failed, unavailable. | 2026-12-01 | 1 | SV-R22, SV-R16: an older result must never be presented as current. |
| E-31 | Re-resolution supersedes automatic evidence by producer family (`name-parser/*`, `features/*`, `embedded/*`), whatever its version; user assertions and other producers are never touched. | 2026-12-01 | 1 | SV-R13 root cause: only the current version was superseded, so name-parser/1.0 labels survived every upgrade. |
| E-32 | Scans begin with a metadata pass (names, folders, content types, labels; no decoding; 16 files per transaction; resumable). Only files whose decode-pass stage versions changed are decoded again; the decode-pass stages share one decode, so a change to any of them redoes that file's pass. The app starts this scan at launch when anything is outdated. | 2026-12-01 | 1 | SV-R13, SV-R22: metadata-only reclassification; migration progress in the status area. |
| E-33 | Clipping `clipping/2.0`: a plateau is consecutive samples on one channel of the same polarity and value (1.5 LSB integer, exact float) at full scale; a flat top is a plateau of 3 or more entered or left abruptly (including from the opposite polarity); 3 or more flat tops = "suspected" (provisional). Reported: flat tops per second, % affected, longest plateau, per channel. Supersedes E-25. | 2026-12-01 | 1 | Q1. |
| E-34 | DC `dc/2.0`: per channel; quiet-passage mean (10 ms blocks with AC below -60 dBFS, at least 100 ms) or whole-file mean with uncertainty peak / (pi x cycles observed, counting the fraction). Levels use the lower bound |dc| - uncertainty, so a value exactly at a threshold reads one level lower. Thresholds provisional and set in Preferences. | 2026-12-01 | 1 | Q2. |
| E-35 | Content type `content-type/2.0`: music = track and DJ mix (long recordings are source material); reference libraries are treated as music unless the user set a sample type; mix naming with a mix's length; "(Original Mix)" is a track version; intros and interludes in releases; long ambient, drone, field and synthesiser recordings; unknown otherwise. Supersedes E-26. | 2026-12-01 | 1 | Q3. |
| E-36 | Audition underruns: low watermark at a 3 ms ramp ahead, fade-down adapting to reach zero where ready audio ends, silent hold, fade-up after 20 ms is buffered; counts via atomics. | 2026-12-01 | 1 | Q4. |
| E-37 | The 100,000-row benchmark has genres from pack folders and returns its ground truth; each query's expected count comes from the generator's record; a wrong count fails the query whatever its speed. Search index filters are ordered by estimated size. | 2026-12-01 | 1 | SV-R21. |
| E-38 | Named synonyms (`=amen`, `=think` in the taxonomy) classify like any synonym but, in a search, also require the word; phrase plurals ("drum loops") are tried before splitting into words. | 2026-12-01 | 1 | SV-R21: the correctness check found both defects. |
| E-39 | An unchanged file whose failure was produced by the current decoders is not decoded again by a scan. It is retried when the file changes, when a decoder version changes, on Re-analyse Every File and on Retry; cloud placeholders are always rechecked. | 2026-12-01 | 1 | SV-R25: every scan re-read the same 6 failed files (20.1 MB). |
| E-40 | File notifications carry their kind and are filtered on the watcher thread (hidden paths, non-audio files and attribute-only changes ignored). The rest are checked against the catalogue (size, modification time, status; at most 500 paths) on a worker before a scan starts; at most one automatic scan every 5 s. Libraries are matched by path prefix, then by file identity. | 2026-12-01 | 1 | SV-R25. |
| E-41 | Every scan records why it started (menu command, library added or changed, start-up update with counts, Retry, files changed on disk with the counts checked, self-test), and a scan is recorded exactly once. | 2026-12-01 | 1 | SV-R25: a scan's cause must be visible in the report. |
| E-42 | Interface responsiveness is measured without filtering: every 30 Hz interval is kept, and intervals of 60 ms or more are listed with the timed message-thread operations inside them and the time not covered by them. Timing targets are judged only on the reference Mac; hosted machines report. | 2026-12-01 | 1 | SV-R26: do not conceal stalls; attribute them. |
| E-43 | No database query runs on the message thread for Library Health, its export or the report: they run on worker threads with their own connections and deliver results through the message queue, discarding results no longer wanted. The Review count runs only when data changes. | 2026-12-01 | 1 | SV-R26 causes found by attribution. |
| E-44 | Scan workers: default count cores - 2, between 1 and 10; utility QoS on macOS (nice 10 elsewhere); after an interval over 83 ms the app halves the worker limit for 10 s, then restores it. Reductions are reported. | 2026-12-01 | 1 | SV-R26: bounded and adaptive concurrency. |
| E-45 | Scan statistics: times summed per part over all libraries; end-to-end and analysis-stage throughput reported separately; no throughput for scans that decoded nothing; CPU time and peak memory labelled as the whole app's. | 2026-12-01 | 1 | SV-R27. |
| E-46 | Readers may give an upper bound on their length (`framesUpperBound`). For MPEG audio: Xing/Info or VBRI count (scaled to the data size), else the first frame's size for constant bit rate, else the lowest bit rate; at most 256 KiB read. The loader sizes the buffer from it and loads progressively; playback ends where decoded audio ends. Analysed lengths are unaffected. | 2026-12-01 | 1 | SV-R18 outlier (575.5 ms on a long MP3). |
| E-47 | Clip buffers are allocated without zero-filling (`DefaultInitAllocator`). The loader writes every frame before publishing it; the audio thread reads only below the published mark. | 2026-12-01 | 1 | SV-R18: zero-filling a 10-minute stereo buffer took 0.1-0.2 s before the first block. |
| E-48 | Each user-editable field has three states with distinct provenance: automatic, set by you, none set by you. "None" is a `user_override` row with value state `not_applicable` (category: `attr_key` 'category', migration 0005); while it stands automation fills nothing in and the file is not in Review. Reset retires your assertion and resolves the automatic value; rejected labels stay rejected; only the named field changes. | 2026-12-01 | 1 | SV-R24. |
| E-49 | Session undo and redo of metadata edits capture and restore each field's exact state (value and provenance), at most 200 steps. It is a precursor of the persistent undo journal (F-06, Phase 2), not a replacement. | 2026-12-01 | 1 | SV-R24: undo consistent with the roadmap. |
| E-50 | Audio-quality warnings can be acknowledged per file as "intentional processing" or "acceptable" (`warning_acknowledgements`, recording the method version). Acknowledgement changes neither the measurement nor the class, never modifies the sample, and is filtered in Library Health (not acknowledged by default). | 2026-12-01 | 1 | SV-R29. |
| E-51 | Without an instrument category, the browser shows what the file is: Track, DJ mix or Long recording from its content type, "No category" when cleared by you, otherwise "Unclassified". Music is decided as search decides it. The Review badge counts the Review list exactly. | 2026-12-01 | 1 | SV-R28. |
| E-52 | Missing pitch information is explained per source: automatic single-sound pitch detection (root note, Phase 1), key detection for music (Phase 4), and your own values, which are never reported as missing. | 2026-12-01 | 1 | SV-R30. |
| E-53 | Failure reasons state what the build observed ("not recognised as audio by this build"), not a verdict on the file. A file is not called corrupt without verification by other software. | 2026-12-01 | 1 | SV-R14: owner instruction, round 5. |

## ADR index

See [docs/adr/README.md](../adr/README.md).

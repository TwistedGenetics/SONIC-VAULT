# Owner direction, 22 December 2026, 18:25 (D-57)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---


# SONIC-VAULT
## Owner acceptance testing and corrective engineering directive
### 22 December 2026 — Beta stabilisation

Repository: TwistedGenetics/SONIC-VAULT

Owner-tested baseline: SONIC-VAULT 0.2.0, commit 36039673.

## 1. Development authority

- Jamie Hanslip remains product owner and final approval authority.
- Claude remains primary software developer.
- ChatGPT remains independent engineering reviewer and technical authority.
- DSP-Lab remains the preferred framework for deterministic DSP verification.

Extensive manual acceptance testing has been completed using a real-world library exceeding 10,000 samples, a MacBook Pro M2 Max, Ableton Live, Launchkey Mini MK3 and external sample libraries.

This directive authorises scoped corrective development and the requested workflow improvements. It does not constitute blanket approval of outstanding architectural decisions, experimental algorithms or unrelated feature expansion.

Reconcile this directive against the latest integration branch, checkpoint, owner decision register and Independent Review 04 before modifying production code.

## 2. Mandatory protection of existing functionality

Do not unnecessarily rewrite working subsystems.

Do not redesign the approved GUI.

Preserve:

- Approved Dark 2 Modular design.
- Existing library database and migration compatibility.
- All original audio files.
- User categories, ratings, tags, favourites and notes.
- Manual pitch and category overrides.
- Existing virtual samples and recipe history.
- Existing DSP processing and validated algorithms.
- Current export compatibility.

Use feature branches, isolated commits and regression tests.

Never reset the owner's database or require rebuilding the library as a workaround for a migration or UI defect.

## 3. Confirmed working functionality

The following functionality has passed owner testing, within the scope of the individual tests performed:

### Library

- Installation and version verification.
- Visibility and playback of existing libraries.
- Automatic discovery of newly added audio files.
- WAV and MP3 decoding.
- Offline drive reconnection.
- Restoration of sample playback after reconnection.
- Retention of metadata and ratings.
- Reconnection without duplicate library entries or application restart.
- Exact byte-identical duplicate detection across libraries.

### Browser

- List, Compact, Waveforms, Grid and Cards views.
- Playback across display modes.
- Selection retention when changing display modes.
- Smooth scrolling.
- Basic filename searches.
- All-library and selected-library search scopes.
- Basic musical note filtering.
- Recognition of BPM range queries, subject to filtering accuracy.
- Ratings, favourites, tags and notes.
- Notes searching.
- Metadata persistence after restart.
- Original sample drag and drop to Ableton and Finder.

### Sample editor

- Reverse processing.
- Repitch processing.
- Normalisation.
- EQ.
- Fades.
- Gain parameter adjustment.
- Waveform zoom.
- Spectrogram.
- Undo and redo.
- Recipe save and recall.
- Independent variation creation.
- Region adjustment, subject to marker usability.
- Transient and equal slicing, subject to registered defects.
- Individual slice playback.
- Slice insertion and removal, subject to usability improvements.
- Computer and on-screen keyboard playback.
- Polyphony.
- External MIDI after restart.
- Velocity response.
- Loop boundary adjustment.
- Playback within adjusted loop boundaries.
- Stop response.
- Loop settings persistence.

### Export

- Original WAV export.
- Manifest creation.
- Exported WAV playback.
- Separate processed variation export.
- Correct audible reverse and octave-up repitch in exported audio.

### Audio analysis

Controlled tests successfully identified:

- A3 at nominally 440 Hz.
- A0 at nominally 55 Hz.
- Sawtooth bass.
- Square wave bass.
- Distorted sawtooth bass.
- Detuned bass variations.
- A minor chord progression.
- C major chord progression.
- A 22.07-second breakbeat at 174 BPM from the audio measurement.

WAV and MP3 pitch tests both passed.

These results establish functioning analysis algorithms on specific controlled examples. They do not constitute comprehensive algorithm certification.

Protect these behaviours with regression tests before correcting adjacent functionality.

## 4. Corrective defect register

### SV-BETA-001 — Collection groups missing

The existing migrated library shows physical libraries but no accessible root collection groups or group creation controls.

Consequently, the owner cannot create collections, virtual folders, pack projects or kits through the documented workflow.

Investigate migration and initialisation.

Requirements:

- Provide an accessible root group creation action.
- Support existing and clean installations.
- Preserve existing organisation data.
- Do not create duplicate groups during subsequent launches.
- Restore collection creation, drag and drop and slice-to-collection workflows.
- Test migration against representative previously populated databases.

### SV-BETA-002 — Stereo width effect

The control can be added and adjusted, but the owner hears no difference between processed and original stereo audio.

Investigate parameter routing, DSP implementation, bypass state, preview signal path and exported rendering.

Mandatory quantitative tests:

- Zero width removes the side component.
- Unity width reproduces the expected input.
- Wider settings alter side energy appropriately.
- Mono input behaves predictably.
- Parameter changes affect both preview and offline rendering.

Do not claim an objectively unchanged signal based solely on the owner's listening report.

### SV-BETA-003 — Region marker usability

Start and End markers can move, but the draggable area is difficult to locate.

The owner explicitly requires the visible white Start and End tabs themselves to be draggable.

Provide:

- Entire label as a drag target.
- Larger hit areas.
- Appropriate resize cursor and hover feedback.
- Accessible markers at waveform boundaries.
- Sample-accurate movement.
- Preservation of zero-crossing snapping and undo history.

### SV-BETA-004 — Slice marker editing

The owner could not move existing slice markers.

Implement consistent direct manipulation:

- Double-click waveform to add a marker.
- Drag an existing marker or its handle to move it.
- Right-click marker to remove it or invoke an appropriate removal action.
- Clear numbered markers.
- Selected-slice highlighting.
- Undo and redo.
- Predictable zoom and zero-crossing interaction.

### SV-BETA-005 — MIDI switching

Launchkey Mini MK3 ports were enabled in Preferences while the editor continued to display the previously selected IAC MIDI input.

External MIDI became functional after restart.

Correct live MIDI device changes, status display and callback registration.

Test selecting, disabling, reconnecting and changing MIDI devices without restarting.

Preserve velocity response and polyphony.

### SV-BETA-006 — Equal slicing initialisation

Equal slicing does not initially generate the expected slices until another slicing mode has been selected.

Provide an explicit slice-count control.

Include presets:

- 4
- 8
- 16
- 32
- 64
- Custom count

Equal slicing must work independently of transient or beat-grid detection.

Sensitivity changes must provide clearly visible marker updates and predictable results.

### SV-BETA-007 — Short-loop BPM detection

A typical one-bar 172 BPM jungle break approximately 1.39 seconds long was refused as too short.

A 22.07-second 174 BPM break was correctly measured at 174.0 BPM.

Preserve the working longer-loop algorithm.

Investigate short-loop measurement using rhythmic evidence, transient spacing and plausible loop duration.

Cover one-, two-, four-, eight- and sixteen-bar loops, including jungle, DnB, garage and other common electronic music tempos.

Handle half-time and double-time ambiguity honestly.

Do not fabricate BPM results where evidence is insufficient.

### SV-BETA-008 — Root note evidence conflicts

Example:

808_Bass_01_F.wav and other samples from the ACID LAB bass library.

The application can report differing:

- Embedded WAV sampler root note.
- Filename note.
- Folder note or octave.
- Measured fundamental.
- Suggested root note.

The application currently often displays embedded C3 despite conflicting musical evidence.

Preserve distinction between sample tuning, sampler mapping root and measured acoustic pitch.

Embedded unity-note metadata is not necessarily proof of acoustic fundamental pitch.

Implement a clear evidence presentation and review workflow.

Protect manual overrides.

Use MIDI note numbers and frequency internally to avoid octave naming ambiguity.

Provide actionable Accept Suggestion controls where appropriate, without silently replacing user metadata.

Do not rewrite the pitch engine without evidence of algorithmic failure.

### SV-BETA-009 — Generic FX categorised as vocals

Numerous samples within ACID_LAB_VOL_2_SAMPLE_PACK/09 FX are classified as Vocal effect.

Examples include:

- Amun Re FX_01.wav
- Ancient Tribes FX_01.wav
- Creation Dub FX_01.wav

Investigate filename and folder classification rules.

Generic FX must not imply vocals.

Use a broader Sound effects category unless evidence supports a more specific subtype.

Vocal effect requires genuine vocal evidence or an explicitly vocal-related name.

Audit classification rules for other generic token collisions.

Preserve manual classifications when automatically reclassifying existing samples.

The currently unavailable full AI classifier must not be represented as operational.

### SV-BETA-010 — Duplicate and similarity workflow

Exact byte-identical duplicate detection passed.

Do not replace or regress the working exact duplicate mechanism.

The owner initially struggled to locate duplicate results within the Similar inspector.

Improve result visibility and provide a practical library-wide duplicate review workflow.

Investigate high similarity scores between apparently unrelated short samples and much longer recordings.

Separate:

- Identical files.
- Identical decoded audio.
- Near duplicates.
- Repitched variants.
- Other notes of the same instrument.
- General sonic similarity.

Experimental near-duplicate detection must be subject to the outstanding owner decisions and independent validation.

Never automatically delete, move or replace source files.

### SV-BETA-011 — Pack builder selection

Pack builder repeatedly presented 002_FOUND_SOUND_CRACKLE when the owner had selected a different sample, including 26.E.wav.

Investigate selection identity and state transfer between Browse and Pack builder.

Requirements:

- Preserve selected sample IDs.
- Display the actual selected filenames.
- Display the correct sample count.
- Support multiple selected samples.
- Allow additions and removals from the intended pack.
- Prevent stale-selection exports.
- Clearly confirm what will be exported.

The successful single-sample WAV export path must remain intact.

### SV-BETA-012 — Save As and non-destructive export

The owner explicitly requires a conventional Save As workflow.

Implement clear distinctions:

- Save: save the current virtual recipe.
- Save As: create a separately named virtual sample.
- Save as new variation: preserve independent and linked variation options.
- Export Audio: render current edits to a new audio file.

Export must not require saving the virtual recipe first.

Allow filename, destination and supported audio format selection.

Never overwrite an original source file.

Never silently overwrite existing exported files.

Preserve version history and source verification.

### SV-BETA-013 — Intelligent search parser

Confirmed reproduction cases:

Test123 automatically activates Tempo 118–128 and returns no results.

808_Bass_01_F activates an automatic Note F filter and returns no results despite the exact sample existing.

808_Bass returns the expected sample.

The smart search parser must not prevent literal filename or tag searches.

Provide Smart and Exact/Text search modes.

Requirements:

- Exact filename matches take priority.
- Alphanumeric identifiers remain searchable.
- Explicit BPM queries and ranges work.
- Quoted text supports literal searches.
- Automatically applied filter chips can be removed individually.
- Notes, tags and filenames remain searchable.
- Strict category-plus-tempo filtering behaves predictably.
- Clearly indicate offline search results.
- Provide a hide-offline filter.

Regression fixtures must include Test123, TR909, Juno106, 808_Bass_01_F, note names with sharps and flats, octave suffixes and tempo ranges.

### SV-BETA-014 — Editor access

Double-clicking a sample did not open the Sample Editor.

Provide consistent behaviour across all browser views.

Recommended:

- Single-click selects.
- Double-click opens the non-destructive editor.
- Spacebar auditions.
- Right-click opens contextual actions.
- Drag transfers the intended sample.

Preserve keyboard focus and existing audition behaviour.

### SV-BETA-015 — Audio device coexistence

The owner initially reported difficulty hearing Ableton while SONIC-VAULT was open.

Ableton subsequently played imported audio successfully.

Whether playback required SONIC-VAULT to close was not conclusively established.

Treat this as an investigation, not a confirmed exclusive-device defect.

Test simultaneous application playback, sample-rate changes, audio device changes and CoreAudio coexistence.

Do not introduce exclusive audio device ownership unless explicitly required and approved.

### SV-BETA-016 — Processed audio drag and drop

Browser-to-Ableton and Browser-to-Finder drag and drop passed.

Editor-to-Ableton and Editor-to-Finder drag and drop failed or were unavailable.

Provide direct processed WAV drag and drop from the editor.

Requirements:

- Apply all active processing.
- Permit unsaved recipe state.
- Use safe temporary render storage.
- Preserve original audio.
- Generate intelligible filenames.
- Support Finder and compatible DAWs.
- Do not delete temporary audio while a receiving application still requires it.
- Avoid UI blocking during rendering.

Validate Ableton specifically. Do not claim Renoise or other DAW compatibility without testing.

### SV-BETA-017 — Searchable dropdowns

The owner finds category dropdown scrolling excessively time-consuming.

Implement type-to-search throughout long selection menus.

Typing sound should immediately highlight or filter Sound effects and relevant subcategories.

Provide:

- Case-insensitive search.
- Keyboard navigation.
- Enter to confirm.
- Escape to cancel.
- Clearly visible selected item.
- Support for recent categories where appropriate.

Preserve hierarchical taxonomy.

### SV-BETA-018 — Missing root note assignment

Changing an existing root note from C3 to F1 worked.

The owner could not manually assign a root note to an FX sample with an initially empty root note field.

Investigate empty-value handling, validation and commit behaviour.

Manual root note assignment must work independently of whether automatic pitch detection succeeds.

Include reset and clear actions.

### SV-BETA-019 — Initial play button state

Opening the editor can display an active Play button before audible playback.

The owner must toggle playback off and on before it works.

Ensure the displayed state matches the actual transport state.

Test first click after opening, reopening, changing samples and loading recipes.

### SV-BETA-020 — Fit and inaccessible markers

Fit does not reliably display the End marker.

Show the complete sample with accessible start and end handles.

Ensure marker labels remain within visible and draggable bounds at every zoom level.

Fit must not modify actual region parameters.

### SV-BETA-021 — Loop initialisation

Continuous looping does not work until the Loop control is toggled off and on.

Once initialised, loop adjustment, bounded playback, stop and persistence passed.

Preserve the working loop engine while correcting UI and transport state initialisation.

Distinguish transport repeat from the sample's editable loop processing.

### SV-BETA-022 — Multiple sample selection

Shift-click and Command-click selection failed.

Consequently, multi-sample context actions and selection counts could not be tested.

Implement standard macOS selection behaviour:

- Click selects one.
- Shift-click selects a range.
- Command-click toggles individual selections.
- Command+A selects all results in the focused browser.
- Escape clears the selection.

Provide the visible selected count.

Use stable sample identities, not row indices.

Integrate selection with batch metadata changes, collection actions, analysis and export.

Ensure search or sorting cannot result in unintended operations on different samples.

## 5. Additional workflow requirements

Investigate:

- Analyse Selected Samples rather than requiring the owner to re-analyse the entire library.
- Clear progress and cancellation for long-running analysis.
- More legible inspector text and reduced truncation.
- Visible measured BPM, pitch and key suggestions.
- Explicit acceptance and rejection of analysis suggestions.
- Preservation of manual metadata during rescan and re-analysis.
- Clear UI differentiation between unavailable, experimental and validated features.

Do not enable unvalidated time stretch, mono conversion or formant-preserving processing merely to satisfy visual completeness.

## 6. DSP-Lab regression requirements

Create deterministic reference fixtures covering:

- 55 Hz and 440 Hz sine signals.
- Low-frequency sawtooth and square waves.
- Distorted and detuned bass signals.
- Major and minor chord progressions.
- Unpitched percussion.
- Short and long drum loops.
- Conflicting filename, folder and embedded WAV root metadata.
- Exact file duplicates and renamed copies.
- Audio-equivalent copies with differing metadata.
- Distinct notes of the same instrument.
- Unrelated recordings.
- Stereo width processing.
- Region and loop boundaries.
- Preview-to-export processing equivalence.

Where appropriate, measure:

- Frequency error in cents.
- Octave error.
- Tempo error.
- Major/minor recognition.
- False positives and abstention rates.
- Mid/side energy.
- Sample-accurate region boundaries.
- Bit-exact unchanged copies.
- Source file checksums before and after operations.

Document algorithm limitations and test tolerances.

The owner's listening tests complement automated DSP verification; they do not replace it.

## 7. Tests not yet completed

The following must remain unverified or blocked until actually tested:

- Backup and restore.
- Collection creation and membership.
- Kit builder.
- Multi-sample pack export.
- ZIP exports.
- Selected-sample sample-rate and bit-depth conversion.
- Processed audio DAW drag and drop.
- Near-duplicate accuracy.
- Physical MPC and other hardware compatibility.
- Complete source-file integrity verification.
- Seamless loop-boundary audio verification.
- Manual override survival during subsequent re-analysis.

Do not report these as passed based on unrelated successful tests.

## 8. Execution strategy

Use controlled parallel development where workstreams are genuinely independent.

Recommended workstreams:

A. Library, collections, selection and pack builder.

B. Sample editor, markers, slicing, transport and drag and drop.

C. Search, taxonomy, category dropdowns and metadata.

D. DSP verification, MIDI routing, audio device coexistence and short-loop analysis.

Use an integration owner to coordinate shared code and prevent conflicting modifications.

Before integration:

1. Reproduce each defect where possible.
2. Identify its actual cause.
3. Implement the smallest appropriate correction.
4. Add regression coverage.
5. Run targeted tests.
6. Record changes and evidence.
7. Integrate only after review.

Avoid six continuously active streams if fewer workstreams can operate efficiently without contention.

## 9. Build and release gates

Before publishing another owner test candidate:

- Reconcile all 22 defect-register entries.
- Distinguish fixed, verified, unresolved, blocked and investigated issues.
- Pass relevant automated regression suites.
- Verify existing database migration.
- Verify original source-file integrity.
- Preserve all previously passed owner functionality.
- Resolve new unexpected CI failures.
- Explicitly document known baseline failures.
- Validate all new controls and state transitions on macOS.
- Obtain independent engineering review.

Use one consolidated macOS corrective test build after integration rather than building separate DMGs for every minor correction.

Do not publish an official release or promote the build as final beta without owner approval.

## 10. Required delivery

Provide:

1. Updated defect register.
2. Root-cause report.
3. Commit references for corrections.
4. Regression test results.
5. DSP-Lab verification report.
6. Database migration and recovery evidence.
7. Updated roadmap and checkpoint.
8. Mac DMG build reference and SHA-256 checksum.
9. Focused owner retest checklist.
10. Explicit list of unresolved decisions and limitations.

Prepare the owner retest checklist around the actual corrections. Do not require the owner to repeat every previously successful manual test.

Retain all owner test results as engineering evidence.

Begin by reconciling the current repository state and publishing the corrective implementation plan. Proceed with the authorised, clearly scoped corrections. Escalate decisions that conflict with existing specifications or require further owner approval.

Do not perform unrelated redesigns or feature expansion.

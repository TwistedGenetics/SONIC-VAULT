# Owner instruction, 15 December 2026, 00:39 (London): feature completion and parallel development direction

Recorded verbatim as given by the owner (attached to the session; decision register D-51).

> # SONIC-VAULT — Feature Completion and Parallel Development Direction
>
> ## 1. Owner development priority
>
> Complete Stage 1 (integrated application) and Stage 2 (remaining software functionality) concurrently.
>
> Defer Stage 3 physical hardware compatibility testing and Stage 4 commercial release preparation.
>
> The objective is a substantially feature-complete integrated SONIC-VAULT beta, rather than a succession of incomplete feature builds.
>
> Do not defer core software functionality simply because physical hardware verification remains outstanding.
>
> ## 2. Resume all six parallel development streams
>
> A — Core library:
> - Complete database integrity fixes, migrations, virtual sample discoverability, stability and performance.
> - Prioritise the SQLite corruption fix for independent acceptance.
>
> B — Organisation:
> - Complete all authorised organisation, collection, smart-folder, virtual-folder, backup, restore and metadata functionality.
>
> C — Sample editor:
> - Complete all authorised editing functionality.
> - Complete spectrogram, slicing, keyboard auditioning, gain, fades, EQ, stereo width, resampling and non-destructive editing.
> - Continue time-stretch research and validation.
> - Complete authorised vintage sampler processing research and implementation.
> - Preserve original audio and existing slice information.
>
> D — AI and DSP:
> - Complete BPM, pitch, root note, octave, key and genre analysis.
> - Continue real-world musical accuracy improvements.
> - Complete authorised opt-in personal learning functionality.
> - Preserve user metadata overrides.
> - Complete model selection proposals and validation.
> - Do not disguise incorrect predictions by weakening tests or selectively excluding difficult samples.
>
> E — Similarity:
> - Complete duplicate detection and similar-sound functionality.
> - Complete embedding integration and search indexing.
> - Continue performance and accuracy validation.
> - Preserve previously approved similarity classifications and user decisions.
>
> F — Export:
> - Complete the export GUI and sample-pack creation.
> - Complete software-side export profiles and program generation.
> - Complete automated export validation.
> - Physical device verification is deferred.
> - Clearly identify unverified hardware compatibility.
>
> ## 3. Integration
>
> - Integrate completed features into the dedicated integration branch.
> - Complete MIDI auditioning and authorised Paula's Revenge interoperability work without modifying Paula's Revenge.
> - Maintain shared contracts and database migration ownership.
> - Complete DSP-Lab validation where applicable without modifying DSP-Lab.
> - Continue independent engineering reviews alongside development.
> - Maintain existing numerical acceptance criteria and regression tests.
> - Do not consider an implemented feature accepted merely because it compiles.
>
> ## 4. Development continuity
>
> - Keep all six streams active wherever authorised work remains.
> - Recover interrupted agents and resume from checkpoints.
> - Do not stop unrelated development while awaiting owner decisions.
> - Consolidate outstanding owner questions into one numbered package.
> - Include design previews and recommended answers.
> - Do not request approval for previously approved decisions.
> - Pause only the specific feature that genuinely requires an unresolved decision.
> - Maintain the master development dashboard and outstanding-feature register.
>
> ## 5. Deferred work
>
> Defer:
>
> - Physical MPC Live 3 compatibility testing.
> - Physical Polyend Tracker compatibility testing.
> - Physical Dirtywave M8 compatibility testing.
> - Physical Ableton Push 3 compatibility testing.
> - Physical Roland hardware compatibility testing.
> - Commercial release preparation.
> - Final illustrated user manual.
> - Commercial installer, distribution and marketing preparation.
>
> Retain these items in the roadmap. Do not remove them or falsely report them as completed.
>
> ## 6. Beta delivery
>
> The next major milestone is SONIC-VAULT 0.2.0 Integrated Beta Test 1, with all authorised Stage 1 and Stage 2 functionality implemented wherever engineering validation permits.
>
> Provide:
>
> - Integrated macOS DMG.
> - Exact commit and SHA-256 checksum.
> - Feature completion matrix.
> - Known limitations.
> - Outstanding engineering failures.
> - Independent review evidence.
> - Consolidated owner testing guide focused on new functionality.
>
> Do not expose unvalidated processing as production-quality functionality.
>
> Preserve the existing stable Phase 1 build and protect existing sample libraries.
>
> ## 7. Standing restrictions
>
> - No weakening of tests.
> - No modification of original sample files.
> - No unauthorised changes to Paula's Revenge, DSP-Lab or TG-Development.
> - No unauthorised execution on the owner's Mac.
> - Respect Music Production Protection and CI budgets.
> - No merge into main or production release without owner approval.
>
> Continue authorised parallel development immediately. Do not stop after producing a plan or status report.

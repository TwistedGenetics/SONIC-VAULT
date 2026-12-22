# Owner direction, 22 December 2026, 08:55 (D-53)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---

SONIC-VAULT — Adaptive Parallel Development and Beta Stabilisation

1. Immediate owner decision

Replace the existing fixed six-stream development model with an adaptive parallel development model.

The objective is to reduce unnecessary token consumption, compilation, GitHub Actions usage and coordination overhead without compromising development quality or progress.

The immediate priority remains SONIC-VAULT 0.2.0 Integrated Beta Test 1.

This instruction supersedes the previous requirement to keep all six streams continuously active. All other approved product requirements, engineering standards and owner decisions remain unchanged.

2. Preserve existing development

Before reorganising:

* Preserve all six streams’ branches, worktrees and checkpoints.
* Record outstanding tasks, uncommitted changes and dependencies.
* Preserve all engineering evidence, test results and approval requests.
* Do not discard, reset or overwrite existing work.
* Update the handover documents and development dashboard.

There is no requirement to rewrite or restart completed work.

3. New development structure

Operate with three primary development streams and one lead coordinator.

Stream 1 — Core, Organisation and Stability

Consolidate responsibilities previously assigned to Streams A and B.

Responsibilities:

* Core application and library management.
* SQLite and database integrity.
* Database migrations, backup and recovery.
* Virtual folders, collections and sample organisation.
* macOS ClipLoader regression.
* Thread safety and application stability.
* Search performance and interface responsiveness.
* External storage reliability.
* Data protection and regression testing.

Priority: eliminate stability and data-integrity risks before beta approval.

Stream 2 — DSP, Sample Editor and Intelligence

Consolidate responsibilities previously assigned to Streams C, D and E.

Responsibilities:

* Sample editor and non-destructive processing.
* DSP algorithms and DSP-Lab validation.
* Mono conversion and channel processing.
* Time-stretch and pitch-shifting research.
* Vintage sampler processing.
* BPM, root note and key detection.
* AI analysis and classification.
* Duplicate detection and similarity.
* Performance, accuracy and memory consumption.

Priority: resolve engineering blockers and clearly isolate experimental or unvalidated features.

Do not delay the entire beta for advanced functionality that can safely be disabled and deferred with owner approval.

Stream 3 — Product, Export and Beta Integration

Consolidate Stream F and authorised product-facing work.

Responsibilities:

* Application GUI and workflow consistency.
* Integration of approved designs.
* Export and sample pack creation.
* Export format verification.
* Destination filesystem compatibility.
* Cross-stream integration testing.
* macOS beta packaging.
* Owner testing instructions.
* Documentation and known limitations.

Priority: deliver a stable, usable and downloadable integrated beta.

Lead coordinator

The lead coordinates the three streams and maintains:

* Master roadmap.
* Task dependencies.
* Integration checkpoints.
* Owner decision register.
* Engineering review register.
* CI budget.
* Release readiness.
* Handover documentation.

The lead must avoid duplicating implementation work already assigned to a stream.

4. Adaptive parallel development rules

Three active streams are the normal operating configuration, not a mandatory minimum or permanent maximum.

Adjust concurrency according to available independent work:

* One stream for a small correction or isolated task.
* Two streams for focused stabilisation.
* Three streams for normal integrated development.
* Four to six streams only when substantial independent work justifies expansion.

Additional streams may be temporarily activated when they have:

* A clearly defined deliverable.
* Independent source-file ownership.
* Minimal dependency on other active work.
* Defined acceptance criteria.
* A credible benefit from parallel execution.

Record the justification for increasing concurrency.

Return to the smaller configuration once the additional work is complete.

Never create or maintain agents simply to keep them occupied.

5. Cost and build optimisation

Implement the following operational rules:

* Share compilation caches where technically appropriate.
* Reuse existing build artefacts where valid.
* Avoid duplicate builds of identical source trees.
* Run targeted regression tests during development.
* Run the full CI matrix at meaningful integration checkpoints.
* Prevent duplicate push and pull-request workflows where appropriate.
* Batch related corrections before expensive cross-platform builds.
* Avoid repeatedly downloading unchanged dependencies.
* Avoid unnecessary agent-to-agent review of unchanged code.
* Escalate genuine technical blockers rather than repeatedly attempting the same unsuccessful approach.

Do not reduce required engineering test coverage, weaken acceptance criteria or conceal failures to save money.

Respect Music Production Protection and do not use my personal computers without explicit permission.

Do not incur additional paid expenditure without authorisation.

6. Beta scope control

The immediate objective is to deliver a stable, useful integrated beta rather than complete every outstanding roadmap feature.

Classify all remaining tasks as:

* P0 — Beta blocker: crashes, corruption, data loss, severe regressions or incorrect core behaviour.
* P1 — Required for integrated beta: essential approved functionality.
* P2 — Desirable improvement: useful but not essential for initial testing.
* P3 — Future development: advanced or experimental functionality.

Prioritise P0 and P1.

Prepare recommendations for deferring P2 and P3 items where appropriate. Do not permanently remove approved functionality from the roadmap.

Any changes to the approved beta scope require my approval.

7. Independent engineering authority

ChatGPT remains the independent engineering authority and technical reviewer.

Claude remains the primary developer.

I retain final product, design, spending and release authority.

Continue consolidating the 76 outstanding questions into:

1. Independent engineering review decisions.
2. Genuine owner decisions.
3. Previously approved or redundant questions.
4. Non-blocking future improvements.

Do not assume any outstanding question has been approved.

Prepare one consolidated package rather than repeatedly interrupting development with individual questions.

8. Immediate engineering priorities

Proceed with:

1. Investigating and verifying the ClipLoader regression.
2. Resolving outstanding integration and platform-specific failures.
3. Validating database integrity and migration safety.
4. Preparing independent review evidence for SQLite, mono conversion and DSP measurement issues.
5. Addressing inaccurate duplicate detection or proposing that experimental near-duplicate features remain disabled during the beta.
6. Completing essential approved GUI and export functionality.
7. Producing the next integrated macOS beta candidate.

Do not restart completed development or introduce unnecessary new features.

9. Reporting requirements

After restructuring, report:

* Active streams and their assigned responsibilities.
* Preserved inactive stream checkpoints.
* Outstanding beta blockers.
* Current test results.
* Tasks awaiting owner approval.
* Tasks awaiting independent engineering review.
* Estimated time to the next downloadable beta candidate.
* Any measurable reduction in build or CI usage.

Update all relevant project documentation to reflect the adaptive development model.

10. Release protection

Do not merge into main, replace the previous Phase 1 beta or publish an approved release without my permission.

Preserve original audio files and existing library databases.

The final beta candidate must include a downloadable DMG, commit reference, checksum, migration and recovery instructions, known limitations and owner testing checklist.

Proceed immediately with the restructuring and continue all authorised development using the adaptive parallel development model.
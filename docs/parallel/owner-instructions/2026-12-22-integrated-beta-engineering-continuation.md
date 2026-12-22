# Owner direction, 22 December 2026, 08:53 (D-52)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---

SONIC-VAULT — Integrated Beta Engineering Continuation

1. Development objective

Continue parallel development of SONIC-VAULT towards 0.2.0 Integrated Beta Test 1.

Do not restart development, discard existing work or recreate completed functionality. Resume from the latest validated integration checkpoint.

ChatGPT remains the independent engineering authority and technical reviewer. Claude remains the primary developer and lead coordinator. I retain final product, design and release approval.

2. Latest independent health check

ChatGPT checked GitHub Actions run 50972931882 and confirmed the following:

* macOS Apple Silicon: 710/714 passed.
* Windows: 693/697 passed.
* Linux ASan/UBSan: 705/709 passed.
* macOS ThreadSanitizer: 707/711 passed.
* Linux GUI and screenshot regression: passed.

The four outstanding validation failures remain visible. Do not suppress, weaken or reclassify them to achieve green CI.

The intermittent macOS ClipLoader regression did not recur in this run, but it must not yet be considered resolved.

Update the development dashboard, status report and engineering registers accordingly.

3. Parallel development instructions

Continue using all six development streams wherever independent work is available.

Stream A — Core library

* Investigate the intermittent ClipLoader callback regression.
* Establish whether the failure originates in the application or test harness.
* Conduct deterministic lifetime, cancellation and thread-safety testing.
* Review SQLite migration and database protection evidence.
* Continue investigating macOS interface latency and external-drive reliability.
* Ensure existing user libraries cannot be damaged during migration.

Stream B — Library organisation

* Complete all authorised outstanding work.
* Prepare a proposal for comprehensive virtual sample backup and restoration.
* Include recipes, versions, metadata and slice markers.
* Verify undo/redo integrity and preservation of original source audio.
* Identify remaining interface decisions requiring my approval.

Stream C — Sample editor and DSP

* Investigate the S-5 measurement harness finding H1.
* Preserve the original acceptance criteria and measurements.
* Submit any proposed measurement corrections to ChatGPT for independent review.
* Continue mono conversion validation.
* Prepare a comparison of suitable time-stretch algorithms, including quality, performance and licensing.
* Review vintage sampler DSP measurements against their original specifications.
* Do not expose unvalidated processing as production-ready functionality.

Stream D — AI and audio analysis

* Investigate the remaining key detection and DSP port validation failures.
* Quantify the accuracy versus coverage trade-off between available key detection methods.
* Distinguish incorrect results from deliberately undetermined results.
* Prepare the real-world reference dataset testing procedure.
* Preserve all untouched validation datasets and prevent test-data leakage.
* Include specific Jungle and Drum & Bass tempo analysis considerations.

Stream E — Similarity and duplicate detection

Treat the current near-duplicate detection accuracy as a significant engineering concern.

The recorded precision of approximately 7.1% on the generated 10,000-sample tonal dataset is not acceptable for a production sample manager.

* Investigate why neighbouring musical notes produce false duplicate matches.
* Distinguish identical files, identical audio, repitched copies, same sound at a different note, near duplicates and similar sounds.
* Preserve the distinction between duplicate detection and creative sound discovery.
* Investigate memory consumption above the existing 1 GB budget.
* Evaluate precision, recall, false positives and performance using deterministic datasets.
* Do not perform automatic deletion or destructive actions.
* Submit a proposed improvement and validation specification to ChatGPT before changing acceptance thresholds.

Stream F — Export and sample pack creation

* Verify Windows Unicode paths and destination filesystem restrictions.
* Review macOS, FAT32 and exFAT compatibility.
* Complete authorised sample pack builder functionality.
* Ensure export failures never leave incomplete or misleadingly successful packs.
* Verify source files remain unchanged.
* Clearly label every hardware export format that has not been tested on a physical device.
* Prepare hardware acceptance procedures for MPC Live 3, Polyend Tracker, Ableton Push 3 and Dirtywave M8.
* Do not claim mono export compatibility until the channel processing validation is accepted.

4. Consolidate the 76 outstanding owner questions

Review the complete owner approval package.

Separate every outstanding question into:

Category A — Engineering decisions

Questions involving DSP mathematics, measurement methodology, algorithms, software architecture, reliability, testing and technical acceptance.

Prepare recommendations and supporting evidence for ChatGPT’s independent review.

Category B — Owner decisions

Questions involving:

* Appearance and interface design.
* Workflow and usability preferences.
* Product functionality and scope.
* Paid licences or additional expenditure.
* Repository visibility.
* Hardware testing and release approval.

Present these to me in one concise, numbered approval package with recommended answers and visual previews where appropriate.

Category C — Already approved or redundant

Cross-reference the decision register and earlier owner approvals. Do not ask me to approve the same decision again.

Category D — Non-blocking improvements

Move these into the appropriate roadmap stage, with reasons and dependencies.

Do not interpret this prompt as blanket approval of all 76 questions.

5. Independent engineering review package

Create a consolidated review package for ChatGPT containing:

* Latest branch and commit references.
* Outstanding defects, ranked by severity.
* Relevant source-file references.
* Original and proposed DSP specifications.
* Raw test measurements and reproducible test commands.
* All acceptance criteria changed after measurements.
* SQLite 3.55.0 acceptance evidence.
* ClipLoader lifetime and thread-safety investigation.
* S-5 and H1 measurement evidence.
* Mono conversion validation.
* Key detection accuracy and coverage results.
* Near-duplicate precision and recall results.
* Remaining DSP-Lab validation requirements.

Clearly distinguish implementation-reported results from independently accepted results.

6. Development continuity

Development must continue in parallel while independent work remains available.

Do not pause an entire development stream because one feature requires approval. Move to other authorised work.

If a stream genuinely has no remaining authorised work, record its blocked status, exact dependencies and what is required to resume.

7. Protect computing resources

* Respect Music Production Protection.
* Do not run builds or benchmarks on my computers without explicit permission.
* Avoid duplicate GitHub Actions runs.
* Batch changes into meaningful integration checkpoints.
* Do not consume additional paid resources without authorisation.
* Preserve all checkpoints and work if the account spending limit is reached.

8. Beta release gate

The next milestone remains SONIC-VAULT 0.2.0 Integrated Beta Test 1.

Before requesting release approval, provide:

* Validated integration commit.
* Complete test report.
* Independent engineering findings.
* Owner decision status.
* Known limitations.
* Database migration and recovery procedures.
* macOS Apple Silicon DMG.
* SHA-256 checksum.
* Comprehensive owner testing checklist.

A clearly limited beta may be proposed with unavailable features disabled, provided those limitations are documented and explicitly approved.

Do not merge into main, replace the existing Phase 1 beta or publish an approved beta without my permission.

9. Reporting

Update the master roadmap, dashboard, decision register, known-issues register and integration evidence after each meaningful checkpoint.

Report:

1. What has been completed.
2. What is currently running.
3. What remains outstanding.
4. What requires ChatGPT’s review.
5. What requires my approval.
6. Estimated time to the next downloadable test build.

Proceed immediately with all existing authorised work in parallel.
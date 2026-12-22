# Owner direction, 22 December 2026, 10:20 (D-54)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---

SONIC-VAULT — Beta Stabilisation and Engineering Review 04

1. Owner direction

Continue development under the adaptive parallel development model, D-53.

The restructuring has been reviewed by ChatGPT and is satisfactory. Maintain two or three active development streams according to the available workload. Do not reactivate additional agents without a justified engineering benefit.

The immediate priority remains SONIC-VAULT 0.2.0 Integrated Beta Test 1.

2. Immediate engineering priorities

Concentrate resources on resolving the three remaining P0 beta blockers:

* ClipLoader lifetime, callback and thread-safety verification.
* Database migration failure handling, recovery and data integrity.
* Independent engineering acceptance of SQLite 3.55.0.

Complete deterministic regression tests covering these issues.

Do not classify an intermittent failure as resolved simply because it has not occurred again.

3. Independent Engineering Review 04

Complete the consolidated independent engineering review package for ChatGPT.

Include all 13 engineering decisions, supported by:

* Exact source-code and commit references.
* Reproducible test procedures.
* Raw measurements.
* Original acceptance criteria.
* Proposed corrections and technical justifications.
* Cross-platform validation results.
* Known limitations and outstanding risks.

Include evidence covering SQLite, ClipLoader, mono conversion, time-stretch measurement, vintage sampler DSP, key detection, similarity and export integrity.

Once complete, notify me that Independent Engineering Review 04 is ready.

ChatGPT will independently assess these decisions. Claude must not assume acceptance.

4. Owner approval package

Retain the consolidated 41 owner approval items.

Where appropriate, include:

* Recommended answers.
* A concise explanation of each choice.
* Visual previews for GUI decisions.
* Consequences of accepting or rejecting the recommendation.
* Whether the decision blocks the beta.

Separate essential beta decisions from decisions that can wait until later development stages.

Do not repeatedly request previously granted approvals.

5. Continue authorised development

While awaiting independent review or owner decisions:

* Continue resolving authorised stability and reliability issues.
* Complete essential approved GUI and export functionality.
* Prepare migration and recovery instructions.
* Complete the owner testing checklist.
* Preserve all existing development checkpoints.
* Suspend individual workers when no meaningful authorised work remains.

Do not introduce unnecessary new functionality simply to keep development streams occupied.

6. Integrated beta candidate

Once the outstanding essential corrections are ready, consolidate them into one meaningful integration checkpoint and run the full cross-platform CI matrix.

Report:

* macOS test results.
* Windows test results.
* Linux test results.
* ASan, UBSan and ThreadSanitizer results.
* GUI and screenshot regression results.
* Database migration and recovery test results.
* All outstanding validation failures.

Do not conceal or weaken any test.

Prepare the next downloadable macOS Apple Silicon DMG with its commit reference and SHA-256 checksum.

Clearly distinguish an engineering test build from an approved beta release.

7. Resource protection

Continue enforcing the adaptive development cost controls:

* Targeted testing during development.
* Shared compilation caches.
* No unnecessary duplicate builds.
* Full CI only at meaningful integration checkpoints.
* No additional paid expenditure without approval.
* No builds or benchmarks on my personal computers without permission.

Maintain all original engineering standards.

8. Reporting

At the next checkpoint, provide:

1. Completed development work.
2. Active development streams.
3. Remaining P0 and P1 issues.
4. Independent Engineering Review 04 status.
5. Owner decisions required before beta delivery.
6. Latest build and test results.
7. Estimated time to the next downloadable beta candidate.

Do not merge into main, replace the previous Phase 1 beta or formally release Beta Test 1 without my approval.

Proceed with all authorised work. Prioritise beta stability, independent engineering evidence and efficient resource usage.
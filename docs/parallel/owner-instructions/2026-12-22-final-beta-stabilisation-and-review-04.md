# Owner direction, 22 December 2026, 10:41 (D-55)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---

SONIC-VAULT — Final Beta Stabilisation and Review 04

1. Development direction

Continue under the adaptive parallel development model D-53.

The reduction to two active development streams is satisfactory. Keep Stream 3 suspended until meaningful export or integration work requires its attention.

Do not restart completed work or reactivate idle agents unnecessarily.

2. Latest engineering review

ChatGPT has reviewed the latest development records and noted:

* ClipLoader repeated stability tests: 1,000/1,000 passed.
* Export and integration tests: 160 passed, 2 skipped.
* Export application self-tests: 47/47.
* Sample editor self-tests: 61/61.
* Integration application self-tests: 103/103.

These results are encouraging but remain implementation-reported Linux development evidence until independently reviewed and verified across the required platforms.

3. New engineering findings

Finding 1 — Export transaction integrity

Investigate the possibility of an interrupted export leaving a completed-looking pack without its separate manifest.

Implement a robust transaction and recovery strategy covering:

* Interruption between individual rename operations.
* Application termination.
* Incomplete export recovery.
* Destination storage removal.
* Preservation of existing destination files.
* Accurate reporting of failed or incomplete exports.

Add deterministic fault-injection tests covering every relevant transaction stage.

Do not mark the export successful unless all required files have been committed.

Finding 2 — Dither behaviour

Investigate the discrepancy between the GUI option “When reducing (TPDF)” and the export planner’s requested dither behaviour.

Define and verify the correct behaviour for:

* Bit-perfect copying.
* Bit-depth reduction.
* Bit-depth expansion.
* Sample-rate conversion.
* Processed audio rendered to integer formats.
* Floating-point exports.
* Multiple processing stages.

Prevent unnecessary repeated dithering.

Ensure the GUI, export planner, renderer and manifest accurately describe the actual processing performed.

Submit the proposed DSP policy and numerical validation evidence to ChatGPT before formal acceptance.

Activate the former export worker temporarily if necessary to resolve these findings, then suspend it again.

4. Independent Engineering Review 04

Complete all remaining sections of Review 04.

Provide a consolidated package covering the 13 independent engineering decisions, including:

* ClipLoader deterministic lifetime tests.
* ThreadSanitizer results.
* Database migration failure and recovery tests.
* SQLite 3.55.0 acceptance evidence.
* Mono and channel conversion.
* Time-stretch measurement instrumentation.
* Vintage sampler validation.
* Musical key detection accuracy.
* Similarity and duplicate detection.
* Export transaction integrity.
* Dither behaviour.

Include exact source references, commit hashes, original acceptance criteria, raw measurements and reproducible test commands.

Do not wait for every unrelated roadmap feature to be completed before submitting the engineering package.

5. Owner approval package

Present only the following eight essential decisions for Beta Test 1:

* Item 3 — Experimental near-duplicate detection.
* Item 42 — Vintage sampler styles and validation labels.
* Item 43 — Text size and accessibility.
* Item 45 — Mono export availability.
* Item 46 — Time-stretch availability.
* Item 32 — Phase 1 GUI corrections.
* Item 1 — Creation of the separate beta branch.
* Item 2 — Repository visibility.

For item 43, prepare a visual comparison of the current text size and a proposed larger-text accessibility setting.

The larger-text setting should preserve the approved Modular Dark design and accommodate users who find smaller text difficult to read.

Do not implement a major GUI redesign without approval.

Keep the other owner decisions available for beta testing or later roadmap stages.

None of these decisions is automatically approved by this prompt.

6. Beta preparation

Continue prioritising:

1. Stability.
2. Database integrity.
3. Source audio preservation.
4. Reliable sample organisation.
5. Non-destructive editing.
6. Accurate sample analysis.
7. Reliable export.
8. Beta usability.

Do not delay the first integrated beta for advanced experimental features that can safely be deferred with owner approval.

Once the remaining corrections are integrated, run one full cross-platform CI matrix and prepare the next macOS Apple Silicon DMG.

7. Resource management

Maintain the adaptive development model.

* Two active streams while appropriate.
* Temporarily activate additional workers only for independent, necessary tasks.
* Share build caches.
* Batch integration changes.
* Avoid duplicate CI runs.
* Preserve all suspended workers’ checkpoints.
* Do not weaken engineering standards to reduce costs.
* Respect Music Production Protection.

8. Next checkpoint

Report:

* Remaining P0 and P1 blockers.
* Status of the two new engineering findings.
* Completed independent review package.
* Eight essential owner decisions.
* Latest integration commit.
* Cross-platform test results.
* Estimated time until the next downloadable beta.

Do not merge into main, overwrite the previous Phase 1 beta or formally release Beta Test 1 without my approval.

Proceed immediately with all authorised work. Notify me when Independent Engineering Review 04 is ready for ChatGPT’s assessment.
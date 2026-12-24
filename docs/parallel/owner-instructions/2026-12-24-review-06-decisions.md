# D-62 — Review 06 owner decisions
24 December 2026. Jamie Hanslip: “I approve all seven SONIC-VAULT Review 06 recommendations. Please record my decisions and prompt Claude.”

| Decision | Approved owner direction |
|---|---|
| R06-01 | Space toggles editor playback (do not intercept text input or modal controls). |
| R06-02 | Window menu lists open sample editors and brings the selected editor forward without discarding edits. |
| R06-03 | Omit empty folders from exported sample packs; disclose this in preflight. |
| R06-04 | Offer optional deduplication when flattening a pack. Preserve existing default behavior unless user chooses deduplication; only deduplicate the identical asset/recipe, never merely similar sounds or different edited variations. Preserve separate folder placements in hierarchical mode. |
| R06-05 | No additional three-dot menus in Save & Add; Groups remains the management area. |
| R06-06 | Collections and Pack Projects initially collapsed in the destination chooser. |
| R06-07 | A clear, non-intrusive warning when a sample has little or no stereo side content, explaining why width may have little audible effect. Distinguish mono from stereo with weak side; define and test the metric/threshold, and do not imply a narrow sample is defective. |

## Instructions to Claude
Read [Independent Review 06](../review-06/INDEPENDENT-REVIEW.md) and [Review 06 package](../review-06/README.md), plus this owner record. Continue on the D-62 development branch. Prioritise the save-state integrity blocker: verify saved version/recipe/slices against authoritative persisted state before any close, quit or replacement decision; do not rely on recycled journal IDs/labels. Ensure quit checks refresh every editor before filtering. Add red/green regression coverage for immediate quit after undo, same-label/ID reuse, rapid undo/redo, multiple editors, and cancelled quit. Preserve original audio, existing approved workflows, and atomic undo/redo.

Implement the approved decisions with focused regression tests and report deviations or any item deferred with reasons. For R06-07, use measured side evidence, not a guessed diagnosis or a new classifier; submit the proposed visual treatment for review before changing reference images. For R06-04, expose a choice and disclose omitted copies in the export preview/report; do not silently discard distinct variations.

Address the seven engineering rulings in Independent Review 06; distinguish owner decisions from reviewer recommendations (including mono output fold-down). Report exact candidate SHA, baseline, tests passed/failed/skipped, timing/sanitizer results, source protection, and open risks. Update CHECKPOINT.md and return to ChatGPT for review. Keep stereo width open until real Mac owner retest.

**No paid Mac build, integration-branch push triggering CI, main merge, release, or installation is authorised by these seven approvals.** No reference image replacement without approval. Use existing local development checks and consolidate the work before requesting explicit approval for a single Mac build.

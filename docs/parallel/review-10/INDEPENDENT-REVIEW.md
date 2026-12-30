# Independent engineering review 10 — D-69
30 December 2026 | Reviewer: ChatGPT | Evidence pinned to develop `8885547d`

**Disposition: GO to request Jamie's explicit permission for ONE paid macOS-only diagnostic run of `e8ccb51808942fc1f08843ac5bb2a72ae8d9f193`. Not release approval.** Package B remains held; filter/shaper are absent. No main merge, tag/release, additional paid run, or reference replacement. The reviewer has not executed the tests, listened to the app, or authorized expenditure on the owner's behalf.

## 1. Seven decisions

| Decision | Independent ruling |
|---|---|
| 1. Akai L1 | Accept the measured loss as a documented legacy characteristic for diagnostic evaluation. Retain L1 FAIL (31/3240, worst 6.54 dB); do not change /1 or silently compensate. |
| 2. Akai L3 / A2 / A3 | Accept the two near-tie deviations only as a scoped diagnostic exception; retain L3 FAIL and qualify the scope of A2/A3. A general fidelity or cross-platform equivalence claim is not approved. |
| 3. B compatibility | Accept the second Linux compatibility gate within the reported test scope; retain the first gate FAIL. Not authorization to enable 1.1 or ship B. |
| 4. B5 | Approve developing tg.slicefit/2 and pre-registered independent held-out validation. Keep the original cut-off kick in a retained stress set; separately test a corrected natural-envelope fixture set. B5 /1 stays FAIL. |
| 5. Shaper tiny values | Apply T9's source exemption to the addendum prospectively; retain the as-written 48/672 failure and evidence. Do not zero legitimate source values just to pass a test. |
| 6. Filter slow silence | Accept the documented subaudible state decay for offline /1, not as extra rendered audio or a real-time guarantee. No need for /2 solely on this evidence. |
| 7. Filter and shaper integration | Conditional GO for a future joint candidate, hidden/off for user-facing creation pending approved UI. Not this Mac build; no release or activation. |

### A — Classic Akai

P2 is encouraging (4860/4860, worst 0.005 cent); P4 has 232/900 unmeasurable cases and cannot be represented as a complete pass. A4/V2 and A6/V4 remain failed. Level loss is inherited from the original. Retain the original criteria and raw results as well as the new character criteria; no rewriting failures as successes. Whole-output pitch can be substantially different; end truncation/silence and possible loop seam discontinuities are genuine limitations. At long stretch settings, missing output can reach about 102 ms at Cycle 1000 or 203 ms at Cycle 2000 in the reported tests. Do not describe this as universally pitch-preserving or seamless. Owner listening decides whether the character is useful. A later alternative algorithm must be separately versioned and evaluated.

The L3 exceptions involve near-equivalent splice candidates and waveform differences, not merely harmless numeric noise (up to 0.5 full scale in the reported fixtures). Preserve these cases. For the diagnostic, check Mac golden hashes with the existing suite and include the exact near-tie fixtures in platform comparison evidence; no weakening of expected hashes. Before general release, establish a deterministic tie policy and verify reproducibility across supported platforms, including base and near-tie perturbations. If resolving the tie changes existing /1 rendering, propose a versioned method and compatibility treatment rather than silently altering recipes. A mismatch in required Mac goldens blocks diagnostic delivery until reviewed.

### B — Slices to tempo

Accept compatibility as a scoped Linux result (16 steps per older build; mouse Save and Make Slices exercised; some other actions not by mouse). The invariant is essential: no link to a recipe unreadable as 1.0. Audit all write paths, validate actual readability (not the version field alone), and fail closed on malformed or pre-existing invalid state. Do not rely on triggers installed only on one connection; verify every writable application connection. Undo/Redo and saves must remain atomic. Resolve the reported separate-transaction EditorHost save path on damaged links before turning on B. Complete the production Save as New Sample route and app-level/sanitizer/platform checks before enabling 1.1.

B5 remains failed; individual onset recall is not identical to guaranteed preservation of every detected musical hit. Keep the original generator and its scores immutable as a stress benchmark. Create a separate versioned fixture set without the inadvertent artificial cutoff and annotate source onsets independently. Freeze detector qualification, scoring, held-out fixtures and thresholds before running /2: recall >=0.95 and extra onset budget <=1/7 under the established protocol. Report gap and repeat separately, all ratios, dense and separated breaks, attenuation or loss of attacks and tails. Longer fade must be confined to the necessary tail before a gap, preserve attacks, and not modify untouched portions; retain B3/B4/B6 and other regression gates as applicable, including bit identity where specified. If repeat cannot pass its own gate, keep it unavailable independently of gap. Real breaks and owner's listening remain outstanding. No new paid run for B without explicit authorization.

### D — Filter and transient shaper

Record T9 source condition explicitly: distinguish source subnormals that pass through from new ones generated by processing. Verify zero/bypass identity, no newly created subnormals from normal inputs, finite output, determinism and platform denormal handling; do not blanket-flush source audio to get a pass.

Filter silence figures describe internal state decay for a very small cutoff, not authorized extra render duration or an audible tail requirement. Verify finite output, existing length contract, silence, and real-time CPU/denormal behaviour before enabling controls. F14 and T13 remain unbuilt; F12/T11 Linux only; F15/T15 owner not run. +28.9 dB filter growth and reported shaper boosts/lookahead need headroom guidance, reliable clip indication and safe monitoring levels before visible audition controls become available. Do not conceal clipping via unrequested gain changes to renders/exports. Retain all reported peaks, quiet-tail and pre-hit findings.

Future integration is permitted only while user-facing controls are hidden/unavailable and creation/enable paths gated. Existing recognized recipes may be tested in preview/render as documented; no silently dropped stages, no destructive fallback, no unintended writing of new recipe versions. Test real older apps' GUI, saves, packs and exports as well as module compatibility. Run integrated GUI regression and sanitizer checks. Secure owner approval of control designs and real-time behavior before visible activation. This does not approve a second Mac job.

## 2. Diagnostic Mac preflight

Read preflight and owner checklist at the pinned evidence commit. Independently compared da37dfef to e8ccb518 on GitHub: one commit, only two changed files (EditorFixesSelfTest.cpp and EditorWindowA.cpp, 9 changed lines total), consistent with the documented final copy/layout adjustment.

The Linux window-order fault is reproduced on the accepted base and attributed to the no-window-manager test environment; the harness correction does not establish macOS correctness. Six reported final ASan saved-state runs have zero check failures (three at each size); these preceded the last changes. Exact candidate: 942/950 library checks passed, four intended failures, four skipped; targeted editor/saved-state/playback checks green with one small-layout skip. No claim that every suite or sanitizer was rerun on exact candidate. Two old screenshot diffs remain, no replacements.

SV-ENG-049 stays open until actual Mac evidence; SV-ENG-050 remains open (one observed modal keyboard transfer, not reproduced in 27 subsequent runs). 045 remains unresolved, 040/041 watched, 046/047 pending Mac. Physical audio, macOS, Windows and unrun sanitizer/performance checks are not certified.

**Conditions for one diagnostic attempt**
- Jamie explicitly authorizes one paid macOS-only run. Use the exact immutable candidate above, existing workflow only=macos, and avoid any second workflow from branch advancement. Record the workflow run, commit, self-test output, artifacts/checksum, failures/skips. No automatic retry consuming another paid run.
- Confirm B absent, 1.1 write impossible, filter and shaper absent, database 14 and recipe 1.0 unchanged. No merge main, release, or promotion to stable.
- Mac self-tests including golden hashes, undo/quit, multiple editors, modal focus, covered field and exchange must pass before delivery; record any unresolved failure, do not hand over a failed candidate as ready.
- Keep test library and app-data backups. Older apps preserve unsupported Akai recipes and refuse render/export under the reported tests, but an older-app save can update length without stretching. Do not edit these new recipes in older versions; use the copied library for this diagnostic.
- Owner checks are diagnostic listening and operation, not repeated acceptance of unrelated previous features.

## 3. Design and owner checklist corrections

Reviewed actual akai-time-section.png: consistent with existing editor, readable layout at the shown size, clear three character choices and cycle/tempo/length fields. Engineering visual recommendation: acceptable for diagnostic; final UX approval belongs to Jamie after trying it (step 13). Non-blocking polish: clarify Length ratio and cycle units/reference sample-rate behavior in tooltip. No need for a redesign or paid rebuild solely for approval of the screenshot.

Keep the 16-step list, about 25 minutes, but amend instructions (docs only) before handing it over:
- Step 4: after reopening in step 3, create and save a fresh slice-marker change (use a second break if helpful), then Command-Z in the main window and Command-Q; select Quit keeping Undo, reopen and verify precisely that newly undone change remains absent. Do not assume Undo history survives a restart.
- Step 6: identify all three samples, different pitch settings and one chosen folder; verify saved variation's actual pitch and that the other two are not saved.
- Step 8: test typing, Tab and Shift-Tab while the actual question/modal is open, ensuring focus stays inside and no sample starts playing. Record SV-ENG-050 observations.
- Steps 9–11: label Akai as intentional character, with potentially large pitch/level changes, truncated audio or audible silence at end and possible seam gaps; ask Jamie to accept/reject the sound rather than assume gaps are small or desirable. Keep gain moderate.
- Step 12: disable Ableton Warp for duration/sound comparison, use the processed file and verify the source remains unchanged.
- Step 13: Jamie approves/rejects the controls on the installed app.
- Steps 14–16: identify the expected source-relative cursor mapping on exchange and crop (if the previous position falls outside the new region, restart at its start rather than insist on the same position). Test repeat and near-end exchange; warn of measured equal-power switch peak up to +3.01 dB for up to 5 ms, monitor at safe level. Record unexpected clicks, stutter, repeats, clipping, or missing audio.

No repeat of already passed width, generic search, multi-selection, folder registration, normal export or MIDI acceptance unless a new regression appears. Include comments and build/device/sample-rate fields in the returned checklist. Any failed item requires evidence and a decision; passing the short checklist does not certify Package B or D.

## 4. Next actions

Claude may proceed with approved non-paid development/validation in parallel, keeping the separate branches. Prepare the amended diagnostic checklist and recovery instructions. Ask Jamie for the single paid build authorization; only then dispatch the exact candidate if not already dispatched. Keep release gates and listening judgments open. Return a single Mac diagnostic DMG/artifact with the targeted checklist rather than a release. No owner approval is inferred from this reviewer document.

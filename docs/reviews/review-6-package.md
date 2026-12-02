# Independent engineering review, round 6: package for the reviewer

This package is for ChatGPT, as independent reviewer of SONIC-VAULT.

It answers the reviewer's round 6 corrective instructions of 1 December 2026 and completes the round 5 response ([round 5 package](review-5-package.md)). Rounds 5 and 6 are delivered as **one corrective release** on branch `phase-1/core-library`, pull request #2.

**The build.**
- **Commit.** The commit that adds this package carries `[print-dmg]`, and its CI run builds the DMG. Its commit ID, CI run and DMG name and SHA-256 are in the pull request description, because they exist only once this commit is built.
- **Database schema:** 5 (migration `0005_user_resets_and_acknowledgements.sql`).
- **Identity.** Help › About This Build in the app shows the commit and the schema; `SonicVault --build-info` prints both.

**Evidence.** Everything below is **implementation-generated evidence** unless marked "owner": SONIC-VAULT's tests, CI runs, sandbox runs, and one independent computation (scipy) for a DSP expectation. Nothing is independently verified. **Phase 1 is not accepted. Phase 2 has not started. Neither pull request is merged.** Paula's Revenge and DSP-Lab were not touched.

## 1. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R26: fair locking between the interface and the scanner (interactive busy handler, background yield, 1 ms polling on both sides, busy timeout before the journal mode), no I/O inside transactions | `modules/sv_db/src/Database.cpp` (`applyPragmas`, `setInteractive`, `interactiveBusyHandler`, `backgroundBusyHandler`, `yieldToInteractiveWriters`, `Transaction`); `modules/sv_library/src/Scanner.cpp` (discovery `flush`); `[responsiveness]` and `[contention]` tests |
| 2 | SV-R26: the stress script and the report's attribution (all intervals kept; foreground split) | `app/Main.cpp` (`InteractionSelfTest`); `app/gui/StallMonitor.*`; `app/gui/Evidence.cpp` |
| 3 | D-27: acknowledgement history and the derived review state | `schema/migrations/0005_user_resets_and_acknowledgements.sql`; `modules/sv_library/src/Edits.cpp`; `tests/unit/test_edits.cpp` |
| 4 | Reference purpose as evidence (content-type/2.1) | `modules/sv_library/src/ContentType.cpp`; `Resolve.cpp`; `modules/sv_search/src/Search.cpp`; `[content]` tests |
| 5 | Migration tests from every released schema; failure rollback; restore; refusal | `tests/unit/test_upgrade.cpp` (`[migration]`); `tests/fixtures/legacy/`; `tools/repro/make_schema_fixtures.sh`; `tools/package/check_packaged_app.sh` |
| 6 | Loader boundary and stress tests | `tests/unit/test_engine.cpp` (`[stress]`); `ClipLoader` test hooks |

## 2. Response to each instruction

Eight-part entries are in the [engineering issue register](../registers/engineering-issues.md), section "Round 6 corrections".

| § | Instruction | Response | Evidence |
|---|---|---|---|
| 1 | PR and documentation consistency; review-5 package; links; build identity | PR #2 rewritten through SV-R30 and round 6; [round 5 package](review-5-package.md) published; every internal link checked (`tools/docs/check_links.py`, 0 broken); build identity in the PR description | This package; the link check |
| 2 | SV-R26 audit, stress tests, attributed figures, async write queue if edits stall | Audit table in the register. Root causes found and corrected: interface writes starved by the scanner (reproduced 229-334 ms; Windows CI 892 ms); a write transaction held across the folder walk; a scanner starved in reverse; connections opened without a busy handler (`SQLITE_BUSY_RECOVERY`); checkpoints on the interface connection. Stress script combines scanning, auditioning, editing, undo, searching, resizing and navigation | Section 3 |
| 3 | SV-R24 three states, distinct actions, persistence, batch, DJ Nut Nut | Field menu: Clear, Reset to automatic, Undo, Redo (named); "none" persists through restart, rescans, re-analysis, reclassification, backup and restore; nested transactions as savepoints for batches | `[edits]`, `[persistence]`, `[migration]`; evidence self-test |
| 4 | SV-R13/R28 mixed libraries, reference purpose, unknown not shown as a track, explicit music search, owner precedence | content-type/2.1: strong sample evidence wins in reference libraries; acapellas and stems are source material; "Unidentified (reference)"; "tracks", "mixes", "reference" search music | 22-case collection; scanned two-library test |
| 5 | SV-R16/R29 distinctions; D-27; corpus; DC wording | D-27 implemented; twelve corpus rows; DC "estimated uncertainty" | 64 DSP rows PASS; independent check of DSP-R16-17b |
| 6 | SV-R18 validation; no uninitialised samples; sanitizers; no RT violations | Poisoned-buffer boundary test on slow storage with underruns; cancellation; 8-192 kHz; shutdown mid-load; ASan/UBSan on CI; ThreadSanitizer locally; `[rt]` hooks. Underrun recovery unchanged and internal; no adaptive buffering | Section 4 |
| 7 | SV-R21 | No change; correctness tests and the 100k benchmark kept | `[benchmark]` |
| 8 | SV-R14 six files | Owner procedure with independent software; decoders tried listed per file; not called corrupt | Testing guide §15, step 7 |
| 9 | SV-R25/R27 lifecycle and accuracy | Reason and outcome per scan job (completed, cancelled, failed, offline, interrupted); interrupted scans marked at start-up | `[lifecycle]` test |
| 10 | SV-R22 migrations | Fixtures for schemas 2, 3 and 4 made by each build's own code; user data, collections, virtual samples, versioning, acknowledgement history, failed upgrade, backup and restore, refusal | `[migration]` tests; packaged-app check |
| 11 | SV-R30 | No change; corpus limitations documented | Register |
| 12 | GUI | Renderings by the compiled macOS app on CI (1× and 2×); saved preferences round trip in the self-test; baselines unchanged | Section 5 |
| 13 | Deliverables | This package, registers, roadmap, PR, CI results, DSP results, known limitations, renderings, DMG, one-session checklist | Below |
| 14 | Governance | Thresholds unchanged; nothing marked independently validated; no unrelated features; no telemetry or online services; other repositories untouched | — |

## 3. SV-R26 measurements

Median, p95, p99, maximum and threshold violations; every interval kept; never averaged. The threshold is unchanged: no interval over 83 ms while scanning.

| Environment | When | Intervals | p50 | p95 | p99 | max | > 50 ms | > 83 ms |
|---|---|---|---|---|---|---|---|---|
| Owner, reference Mac, `aa4cf52` (round 5) | scanning | — | — | — | — | 612.1 ms | — | **9** |
| Sandbox stress (2 vCPU, software rendering; 178 actions, 44 edits or undos, 34 auditions) | scanning | 952 | 33.1 | 43.8 | 68.5 | 99.6 | 35 | **1** |
| Sandbox | not scanning | 351 | 33.2 | 40.3 | 53.6 | 59.6 | 8 | 0 |
| Hosted Mac, CI `92f707e` (289 actions, 72 edits or undos) | scanning | 701 | 103.4 | 180.9 | 184.4 | 680.5 | 572 | 437 |
| Hosted Mac | not scanning | 132 | 121.6 | 178.8 | 210.7 | 286.2 | 104 | 88 |

**Attribution.**
- **Sandbox.** The one interval over 83 ms was painting (34 ms) plus 31 ms covered by no operation.
- **Hosted Mac.**
  - Intervals sit at about 180 ms whether or not a scan runs, idle included, and about 150 ms of each is covered by no app operation.
  - The app is never the active app with a visible window there. Holding a user-initiated activity (no App Nap) did not change this, so App Nap is not confirmed as the cause; the runner's environment remains the likely one.
  - The hosted Mac cannot judge the threshold. The reference Mac decides.
- **Edits and undo.**
  - Sandbox: at most 31.4 ms (edit) and 40.9 ms (undo).
  - Hosted Mac: 10.9 ms and 13.9 ms.
  - In neither are they the main operation in an interval over 83 ms. The asynchronous write queue is therefore not brought forward yet (question 1 below).
- **Candidate.** "Update inspector (selection)" reached 62.8 ms once on the hosted Mac (the first selection). It is listed for the reference-Mac report to confirm or clear.

**Write-wait test** (an interface write every 5 ms during a scan of a slow drive):
- before the fix: 229-334 ms;
- after, sandbox: 13-23 ms;
- after, hosted Windows: up to 111 ms;
- limit: 250 ms.

**SV-R03 contention test** (interface writes every 2 ms during a scan that is cancelled, restarted and backed up):
- before, Windows CI: p99 489 ms, max 892 ms;
- after, sandbox: p99 14-16 ms, max 40 ms;
- combined runs: 4 of 6 failed before the busy-timeout fix; 8 of 8 passed after it.

## 4. Test, DSP and sanitizer results

- **Unit and integration tests.** 101 test cases pass locally (Linux).
- **CI.** The run for the build commit (PR description) covers macOS, Windows and Linux, with ASan and UBSan on Linux. The last code commit before the documents, `182fd1c`, is in the PR description too.
- **DSP report.** 64 rows, all PASS.
  - New: DSP-R16-11 to -20, -15b, -17b, -17c, -19b.
  - Expected classes are derived from the signals. Three of my first expectations were wrong; the detector was right: reconstruction overshoot gives "true peak over".
  - DSP-R16-17b was checked independently: scipy, 8× polyphase, +2.61 dBTP at −3.00 dBFS (`tests/dsp/independent/true_peak_saturated_break.py`).
- **ThreadSanitizer**, local; the engine, scanning, edits, upgrade, lifecycle and stress tests, 48 cases:
  - no race in SONIC-VAULT's code;
  - races reported inside libebur128's static tables (KI-43); its initialisation is now serialised, and the remaining read-during-identical-rewrite is third-party;
  - two timing checks fail under TSan's slowdown (KI-44).
- **Real-time hooks.** No allocation, free, lock or I/O on the audio thread (`[rt]`).

## 5. Renderings

Rendered by the compiled app on the CI Mac and in the sandbox. They are component snapshots, not screen captures (KI-50); the macOS set is in the CI run's artifact. New since the approved baselines:
- `layouts/info-set-by-you-with-reset.png`: provenance, Reset, "none, set by you";
- `layouts/high-dpi-2x-info-set-by-you.png`: 2× rendering;
- `layouts/health-audio-quality-warnings.png`: acknowledgement filter, Acknowledge and Withdraw, the export option on its own row;
- `layouts/rack-hidden-sidebar-narrow.png`: narrow inspector, wrapped warning;
- `main-*.png`: "Automatic: …" in the category list, Type and Category rows, wrapped warnings.

Saved interface preferences are checked by the evidence self-test. **Baselines are unchanged** until the owner approves.

## 6. Known limitations

KI-40 to KI-50 in [known issues](../registers/known-issues.md):
- **Responsiveness** not shown to be met; the blocker.
- **Edits** still run on the message thread.
- **libebur128** race inside the dependency.
- **Timing checks** fail under TSan's slowdown.
- **Clipping class** is a waveform measure; soft saturation is not detected.
- **DC uncertainty** is an estimate.
- **No seeking** in Phase 1.
- **No bulk editing** in Phase 1.
- **Restore** is by opening a backup file.
- **Renderings** are component snapshots.

## 7. Owner testing

One session, no full-library rescan, no repeated benchmarks: [testing guide §15](../phase-1/TESTING-ON-YOUR-MAC.md#15-rounds-5-and-6-one-test-session). It re-measures one library while the app is in use. That is the only way to measure SV-R26 on the reference Mac, and it also gives scan throughput (SV-R27) and the scan records (SV-R25).

## 8. Questions for the reviewer (architectural, before anything irreversible)

1. **Asynchronous write queue (Phase 2).** After the locking corrections, edits are not the main operation in any interval over 83 ms. I propose to bring the queue forward only if the reference-Mac report shows an edit, undo or rating as the main operation in such an interval. Do you agree with that criterion?
2. **Migration 0005 changed before release.** The D-27 table and the scan-job columns were added to migration 0005, which no released build contains. The owner's library is at schema 4. Once this build is released, 0005 is frozen like the others. Any objection?
3. **content-type/2.1 changes round 4's Q3 rule.** Reference libraries no longer make every untyped file music. The owner's first start of this build reclassifies once, without decoding.
4. **Measuring responsiveness.** The hosted macOS runner cannot measure SV-R26 (about 180 ms idle intervals). Acceptance therefore rests on the owner's reference Mac, with the report's attribution as evidence for your review.

## 9. Outstanding for Phase 1 acceptance

- **Responsiveness (A-02, blocker):** the reference-Mac session.
- **Owner checks:** the six files (A-09); search exclusion (A-13); manual metadata, acknowledgements and the pitch warning (A-14); scan records (A-15); throughput (A-04).
- **Visual review** and baseline approval (A-07, A-08).
- **Independent review** of all of the above.

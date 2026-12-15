# Stream D — Advanced AI and DSP

**Branch:** `phase-4/ai-dsp` (from `develop`; PR into `develop`). **Owns:** `modules/sv_ml/`, new `ml_*` files in `sv_analysis`, `tools/model-pipeline/`, `prototypes/ai-dsp/`, `docs/research/ai-dsp/`, `tests/dsp/ai-dsp/`, `schema/proposed/D-*`, `tests/streams/ai-dsp*`, this file.

## Scope (the owner's list)
Research, architecture, isolated prototypes and validation for: instrument classification; sample-type classification; drum, bass and breakbeat recognition; improved pitch and root-note estimation; musical key detection; BPM detection; octave-error detection; genre classification; audio embeddings; confidence scoring; metadata provenance; user-corrected classifications; personalised classification; local Apple Silicon inference.

## Rules specific to this stream
- **All processing local.** No mandatory cloud, no telemetry. Models are user-installed with checksums (D-17).
- **Licences first:** every paper's code, model and weights is checked and recorded as a proposal for the licence register; non-commercial or GPL/AGPL weights are excluded without an approved licence.
- **Validation is DSP-Lab compatible**, without modifying DSP-Lab: independent analytic or annotated references, never the implementation as its own reference; missing data is ERROR.
- **No accuracy claim** before an evaluation report (doc 07 §4): per-class precision, recall, F1, confusion, calibration.
- Prototypes on synthetic or generated material in this sandbox; real-library evaluation is a later owner step.

## Order of work
1. Research survey and model-licence survey (`docs/research/ai-dsp/`).
2. Architecture: `sv_ml` runtime interface, model registry, provenance (contract C5), confidence, user corrections and personalisation.
3. Prototypes with validation: key, BPM, octave-error detection, root-note estimation; classification baselines from DSP features.
4. Embedding contract C2 (provider side) and a reference provider for tests.

## Acceptance criteria (draft, for review)
- Each prototype has a validation report against independent references, with its method version.
- Licence survey complete for every candidate model before any is proposed for use.
- C2 documented and implemented by a test provider.

## Integration dependencies
Phase 1 PCM and provenance (C1, C5). Provides C2 to Stream E.

## Status

**First increment, 1 December 2026.** Branch `phase-4/ai-dsp`, from `develop` at `b4693c3`. Not pushed: the lead pushes.

**Delivered**
- Research and model-licence survey: [docs/research/ai-dsp/SURVEY.md](../research/ai-dsp/SURVEY.md).
  - Written without network access. Every licence and figure is marked as either recorded in the licence register (R✔, November 2026, not re-checked) or to verify (TV).
  - No model or dependency was added or downloaded.
- Architecture: [docs/research/ai-dsp/ARCHITECTURE.md](../research/ai-dsp/ARCHITECTURE.md) and a proposed ADR (`docs/research/ai-dsp/adr/`, for the lead to number). It covers the runtime interface, model registry, provenance, confidence, personalisation and C2.
- **Contract C2** (`embedding/1.0`) in `modules/sv_ml` (`Embedding.h`, `Result.h`) with the deterministic reference provider `sv::ml::testing::BandEnergyProvider`. Tests: `tests/streams/ai-dsp/test_embedding_contract.cpp`, 5 cases, 71 assertions, passing in the normal build and under ASan and UBSan.
- **Prototypes** in `prototypes/ai-dsp`, validated on generated material only ([VALIDATION.md](../research/ai-dsp/VALIDATION.md)):
  - `key/0.1.0-proto`;
  - `tempo/0.1.0-proto`;
  - `pitch-track/0.1.0-proto`, `polyphony/0.1.0-proto`, `octave-check/0.1.0-proto` and `root-note/0.1.0-proto`;
  - `classifier/0.1.0-proto` (evaluation machinery only).
  - Test suite: 44 unittest tests passing.
  - Full validation run: 1,744 self-checks PASS, 5 FAIL, 0 ERROR (exit 1, recorded and not tuned away).
- Schema proposal `schema/proposed/D-ml-registry-and-provenance.sql`, with its test.

**Findings** (details in VALIDATION.md)
- **F-D1, key.** A square-wave C major progression is read as G major: harmonic weighting also attenuates octave doublings of the bass.
- **F-D2, tempo.** The rhythm gate refused a swung 174 BPM break: the gate checks only the chosen metrical level.
- **F-D3, pitch.** A +5 to 5.6 cent bias at about 1 kHz from the 22.05 kHz analysis rate.
- **F-D4 to F-D6, characterisation:**
  - a sub whose fundamental is 20 dB under its 2nd harmonic reads an octave up;
  - a power chord reads as its implied fundamental;
  - 30 Hz is just outside the search range.

**Not done in this increment**
- C++ ports of the DSP methods (`sv_analysis/src/ml_*`).
- `InferenceSession` and `ModelRegistry` code.
- `tools/model-pipeline`.
- Any model evaluation (D-13 needs the reference Mac, models and licence checks).
- Real-library evaluation (D-14).
- Comparison with reference pYIN or librosa (not available here; GPL code excluded).

**Integration readiness**
- **C2 is ready for Stream E to build against.** The lead decides whether the additive changes stay `embedding/1.0`.
- **Nothing here changes Phase 1 behaviour.** The prototypes, survey and architecture are for review.
- The schema proposal awaits the lead's migration number.

**Owner and lead decisions needed:** listed in ARCHITECTURE.md §11 (tempo octave, sub-dominant fundamentals, key for full loops, audio genre, cross-provider embeddings, C2 additions, KI-64 resolution, personal-head trigger).

**Second increment and Independent Review 01, 2 December 2026.** Commits `8ff2648` to `07c3da0` on `phase-4/ai-dsp`, plus this Status update. Not pushed: the lead pushes.

**Delivered**
- **Fixes as new method versions.** F-D1 to F-D6 are fixed, fully or partly, in the `0.2.0-proto` methods. `0.1.0-proto` is frozen and still selectable, and it reproduces the first increment's 1,785 records exactly.
- **C++ ports** `tempo/0.2.0`, `key/0.2.0` and `octave-check/0.2.0`, in `sv_analysis` `ml_*` files compiled through `modules/sv_ml/module.cmake`:
  - analytic report: 193/193;
  - parity with Python: 226/226, maximum deviation 2.1e-13;
  - details in [PORT-VALIDATION.md](../research/ai-dsp/PORT-VALIDATION.md).
- **`sv_ml` model registry and inference interface:** manifest, SHA-256, licence gate, no download. Tested with a 48-byte dummy model; no real model.
- **`tools/model-pipeline`:** D-13 protocol skeleton (pinned, no network). Evidence kinds (`ai_prediction`, `filename_assertion`, `fused`, `control`) are kept apart in its reports.
- **Validation matrices**, synthetic only and not real-world accuracy:
  - fresh: 0.1.0 1,690 PASS / 99 FAIL; 0.2.0 1,779 / 10;
  - drum and bass (breaks, short hits, subs and 808s, Reese, detuned, FM, distortion, attack and decay instability, polyphony): 0.1.0 655 / 55; 0.2.0 687 / 23;
  - records in `docs/research/ai-dsp/validation/increment-2/`.
- **Pad tempo check.** The pad "no tempo" expectation is gating again (it had been moved to characterisation before the `8ff2648` runs).

**Open findings** (0.2.0)
- F-D5: sine-only fifth dyads.
- F-D7: tempo 4:3 on a short excerpt.
- F-D8: pad tempo policy.
- F-D9: the 25 Hz floor lengthens the minimum duration to 86.4 ms.
- F-D10: Reese at 28.9 Hz refused.
- F-D11: natural-minor i–VI–III–VII progressions read as the relative major (12/12).
- F-D12: a sustained Reese note gets a key.
- F-D13: FM ratio 2, index 3, refused.
- F-D14: 2-bar half-time break at 174 BPM reads 99.4.
- F-D15: low-passed wide Reese gets the 7th or 5th harmonic as its root, a wrong value.
- F-D16: chopped breaks not snapped.
- F-D17: 175.9996 BPM reported as 88.

**Not done:** FINDINGS-REPORT.md (its text is in the stream report to the lead), D-13 on the reference Mac, D-14 real-library evaluation, the C2 `embedding/1.1` switch (waits for develop), and personal-head code.

**Third increment, 2 December 2026.** Commits `8fab40c` to `481466b` and this update. Not pushed.

**Delivered**
- `develop` (`35f3c33`) is merged.
- `sv_ml` uses the shared contracts:
  - `sv::Result` and `sv::Error` (`message`);
  - C2 `embedding/1.1` and `PcmInfo` from `sv_contracts`;
  - an `inputHash` built from the PCM hash.
- `0.3.0-proto` methods, with `0.1.0` and `0.2.0` frozen and reproduced exactly:
  - `root-note`: harmonic locks are skipped (F-D15);
  - `key`: the opening bass picks the relative minor (F-D11), and a single harmonic series is static harmony (F-D12).
- A fresh3 matrix of fresh material: 0.2.0 391 PASS / 108 FAIL, 0.3.0 440 / 59. All 49 verdict changes are from FAIL to PASS.
- VALIDATION.md covers F-D11 to F-D19.

**Open:**
- F-D11 is partly fixed: i–VII–VI–VII and i–iv–VI–VII loops are still wrong.
- F-D12 still fails for wide-detune notes and detuned chords.
- F-D18 (new): major loops with a vi chord read as the relative minor.
- F-D19 (new, policy): a loop starting on vi is reported in the minor key.
- F-D13, F-D14, F-D16 and F-D17.

**Not done:** the C++ port of root-note.

**Fourth increment, 2 December 2026.** Commits `4953f51` to `aff518f` and this update. Not pushed.

**Delivered**
- **Migration 10:** `ml_models.declared_preprocessing`, with the per-row version as the authority. A committed test applies migrations 9, 10 and 11 in every order.
- **C++ `root-note/0.3.0`,** with `pitch-track/0.2.0` and `polyphony/0.2.0`.
- **C++ `key/0.3.0`,** with 0.2.0 still selectable.
- **Analytic report:** 282/282 gating rows; characterisation 11/12 (one single-note F-D12 probe fails, in the Python reference too).
- **Parity:** 374/374.
- **ASan and UBSan with `halt_on_error`:** clean.

**Not done:** no method changes (fresh3 is used up; F-D18 and F-D19 wait for the owner).

**Fifth increment, 2 December 2026 (tempo).** Commits `ab53037` to `ef7aec3`, plus the VALIDATION.md and Status commit. Not pushed.

**Delivered**
- The fresh4 tempo matrix, committed before any method change.
- `tempo/0.3.0-proto`: short-material salience, and loop-length evidence.
- fresh4 run once: 97 / 22 → 101 / 18. Five records improved and one regressed (F-D20).
- Development matrices: dnb 705 / 5; fresh 1,780 / 9; original unchanged.

**Open**
- F-D16.
- F-D17 above the edge (the owner's range).
- F-D20 (the gate regression; needs the lead's decision).
- F-D21.

**Not done:** the C++ port of `tempo/0.3.0`, which waits for the F-D20 decision.

**Sixth increment, 2 December 2026 (tempo 0.3.1).** Commits `74ce565` to `b21d5b9`, plus the records and docs commit. Not pushed.

**Delivered**
- The fresh5 matrix, committed first.
- `tempo/0.3.1-proto`: the gate at 0.2.0's estimate (E-108).
- fresh5 run once: 67 / 25 → 66 / 26. One record now refused, as E-108 specifies.
- C++ `tempo/0.3.1`, with `tempo/0.2.0` kept:
  - analytic report: 298/298 gating rows; characterisation 17/18;
  - parity: 439/439;
  - ASan and UBSan: clean.
- F-D21: cause found (see VALIDATION.md).

**Open**
- F-D22: sparse half-time loops called not rhythmic.
- F-D23: the latent low-onset gate path.
- F-D16 and F-D17 (the owner's range), and F-D8.

**Seventh increment, 2 December 2026 (tempo 0.4.0).** Commits `c33b614` to `8de1502`, plus the records and docs commit. Not pushed.

**Delivered**
- The fresh6 sparse matrix, committed first.
- `tempo/0.4.0-proto`: the sparse-loop test (F-D22) and the low-onset gate at 0.2.0's estimate (F-D23).
- fresh6 run once: 72 / 8 → 78 / 2. No regressions; every counter-case except the F-D8 pad stays refused.
- C++ `tempo/0.4.0`:
  - analytic report: 308/308 gating rows; characterisation 29/34;
  - parity: 514/514;
  - ASan and UBSan: clean.

**Open**
- F-D22 remaining cases (grid alignment).
- F-D8 and F-D21 (owner policy).
- F-D16, and F-D17 (the owner's range).

**Eighth increment, 2 December 2026 (Review 02, D-35, E-115).** Commits from the merge of `develop` (`989396b`) to the docs commit. From 12:35 the stream pushes its own branch (the lead's process change).

**Delivered**
- **Failing cases restored to gating.**
  - The 12 C++ single-note key rows and the Catch2 single-series check on MIDI 29 are gating again. They fail as known F-D12 failures: report 319 / 1 of 320 gating rows; Catch2 2 assertions.
- **Frozen baselines reproduced.** `reproduce_baselines.py` reruns all 16 committed validation records. 15 are identical field by field; `fresh-0.2.0` differs in role and reason only, on the four pad rows restored to gating (F-D8).
- **The two revised C++ bounds** keep their independent references: `reference_bounds.py`, a committed record, and `test_reference_bounds.py`.
- **fresh7** (key, tempo and root material for the Review 02 policies) was committed before any method change.
- **New prototype versions:**
  - `tempo/0.4.1-proto`: no tempo from three hits; the alternatives are those of the reported tempo.
  - `key/0.4.0-proto`: the first chord decides nothing; relative major/minor ambiguity is reported as a pair.
  - `root-note/0.4.0-proto`: octave candidates.
  - `written-compare/0.2.0-proto`: the KI-64 refinement.
- **fresh7 run once:** 577 / 302 → 772 / 107. 206 verdicts move from FAIL to PASS and 2 from PASS to FAIL (F-D25).
- **ARCHITECTURE.md:** the identity rules for embeddings (proposals for `embedding/1.2`: decoder provenance and region identity); personal learning opt-in; one-shot genre; user labels.

**Open**
- **Known failures (gating):** F-D12.
- **New findings:**
  - F-D24: profile errors outside the relative pair;
  - F-D25: a wrong pair where 0.3.0 refused;
  - F-D26: bass straddling bias;
  - F-D27: a wide Reese refused, so it has no candidates.
- **Unchanged:** F-D22 (cause found, not yet fixed) and F-D8.
- **Owner:** F-D17 (range), and how a relative pair is shown.

**Not done:** C++ ports of `key/0.4.0`, `tempo/0.4.1` and `root-note/0.4.0`; the C++ ports stay at `key/0.3.0`, `tempo/0.4.0` and `root-note/0.3.0`.

**Ninth increment, 2 December 2026 (after E-116).** Commits from the merge of `develop` (`8d6cbe7`) to the docs commit. Pushed by the stream.

**Delivered**
- **C++ ports, all selectable; the defaults are unchanged (E-116):**
  - `key/0.4.0`;
  - `tempo/0.4.1`;
  - `root-note/0.4.0`;
  - `written-compare/0.1.0` and `0.2.0`.
  - Results:
    - analytic report: 463 / 2 of 465 gating rows; the 2 are F-D12 known failures, one restored and one in key/0.4.0;
    - parity: 780/780;
    - Catch2: 29/30 test cases, the known failure only.
- **fresh8**, committed before any method change.
- **`tempo/0.4.2-proto`** (F-D22: grid alignment over the hits):
  - development: +13 loops, no regression, null 0/437;
  - fresh8, run once: no change.

**Open**
- **F-D22:** two different bars, not yet handled.
- **F-D24:** confirmed on fresh8. 94/108 and 47/108 wrong.
- **F-D8:** pads, engineering since E-116.
- **For the reviewer:** whether four or five equal hits keep a tempo (E-116).
- **F-D12:** known failures.
- **Owner:** F-D17, and how relative pairs are shown and searched.

**Pending on the lead's PR #13:** the provider copies `PcmInfo::decoder` and sets the region (`embedding/1.2`) once that PR merges.

**Checkpoint, 2 December 2026 (after the ninth increment).** `9247633` to `1e3d80d`, pushed: fresh9 committed before `key/0.5.0-proto` and `tempo/0.5.0-proto`; the D-14 reference-set plan and local-only tooling (`bb69597`); the fresh9 structure test switched to stub methods (`1e3d80d`). The session then stopped (HANDOVER-2026-12-13).

**Session of 14 December 2026 (recovery, D-49 priority 3).** Commits `a3c0437` to the docs commit of this session.

**Delivered**
- **C2 `embedding/1.2` adopted** (`7f2513b`), recovered from `handover/2026-12-13/D`: the reference provider copies `PcmInfo::decoder`, has `embedRegion()`, and `contractViolation()` checks regions. Storage: **migration 11's `embeddings` table only** (the lead's decision, 14 December); proposal 10 records the requirement and does not touch the table (`9ca79af`).
- **fresh9 verified and declared used** (`a3c0437`): no fresh9 result exists anywhere, but real methods (key/0.3.0, tempo/0.4.0, root-note/0.3.0) had processed its 25-record quick subset at least three times, and the record about it is inaccurate in two places. Set 0.5.0 therefore has **no untouched validation**.
- **fresh10** (`bc48eff`): 611 records, committed before any later method version; it judges the next revision and `run()` refuses it on every set that exists now.
- **fresh9 run once as development material** (`b61f5c6`): set 0.5.0 removes every wrong key (F-D24 142 → 0 of 216, F-D25 37 → 0 of 72, F-D12 3 → 0 of 24) and every pad tempo (F-D8 4 → 0 of 9) on that material. Development evidence on a partly exposed synthetic set, not an untouched validation and not real-world accuracy.
- **C++ ports** `key/0.5.0`, `tempo/0.4.2`, `tempo/0.5.0` (`b73a371`), selectable; defaults unchanged (E-116).

**Open**
- **F-D22:** sparse loops whose two bars differ now get a tempo but are not snapped (seam correlation 0.24–0.66 < 0.7); two at 7:8 and 2:3.
- **F-D27:** refused wide Reese basses have no octave candidates (no root-note revision yet).
- **F-D12 (gating, intended):** the C++ key/0.3.0 and key/0.4.0 single-note rows still fail.
- **For the reviewer:** four and five equal hits (E-116). **Owner:** F-D17, relative-pair display and search, the D-14 plan.

**Next:** the next revision (key, tempo, root-note) on development material including fresh9; then fresh10 run once on it; its C++ ports.

**Session of 14 December 2026, continued (lead's second list).**
- **Merged `develop` (`bca66e5`)** with a merge commit (`9ac29bd`): CI parity steps now run under `!cancelled()`.
- **Schema:** E re-pinned to `567fd3f`; migration 11 depends on 10 (the lead's decision, option a; `6bfebda`).
- **Set 0.6.0** (`6fe58f7`), developed on development material only:
  - `tempo/0.6.0-proto`: the phrase-level seam test (F-D22, loops of two phrases or more);
  - `root-note/0.5.0-proto`: octave candidates when the note is refused (F-D27);
  - key unchanged (0.5.0).
- **Frozen** (`24ea638`); **fresh10 run once** on it (`c01ab8b`): gating 508 PASS, 87 FAIL, 0 ERROR of 595 (synthetic, not real-world accuracy).
  - Fixed on untouched data: F-D22 for 4-bar loops (8/8), F-D8 (11/11), F-D25 (0/72 wrong), F-D27 for refused notes (29/30).
  - Not fixed: F-D24 (79/288 wrong); F-D12 for detuned chords (3/4).
  - New: F-D29, a wide Reese read as its third harmonic with gate ok.
- **C++ ports** `tempo/0.6.0`, `root-note/0.5.0` (`29b988c`), selectable, defaults unchanged: parity 1,249/1,249; Catch2 35/37 with only the two intended gating failures.
- **Open:**
  - F-D24 (fresh10 79/288 wrong) and F-D12 for detuned chords;
  - F-D22 for one-phrase (8-beat) loops and two metrical-level cases;
  - F-D29 (new): a wide Reese at MIDI 37 reported as MIDI 56 (gate ok);
  - F-D28 (new): the bar-level seam snaps near-whole-beat excerpts to a wrong exact tempo (63 of 200 on a stress null, every version);
  - F-D12 gating rows for key/0.3.0 and 0.4.0 in C++ (intended).

**Session of 14 December 2026, continued (lead's third list).**
- **fresh11** (`4f54120`) committed before any method change.
- **Set 0.7.0** (`e2fd3c5`), developed on development material only (fresh10 included since its run):
  - `key/0.6.0-proto`: `scale_ambiguous` when the used pitch classes fit two relative pairs' scales (F-D24), and a one-chord test (F-D12);
  - `tempo/0.7.0-proto`: a snap needs the hits on the loop's grid counted from the file start (F-D28, partly);
  - `root-note/0.6.0-proto`: a measured pitch that is a harmonic of one detuned series is withdrawn (F-D29).
  - Cost recorded: key/0.6.0 refuses 216 right keys on development material and moves two exact-key records of the fresh matrix to FAIL (refusals); for the reviewer.
- **Frozen** (`dfc30d8`); **fresh11 run once** (`16d6128`): gating **693 PASS, 18 FAIL, 0 ERROR of 711** (synthetic, not real-world accuracy).
  - Fixed on untouched data: F-D24 (0/360 wrong, by refusal), F-D12 (8/8 detuned chords refused).
  - Partly: F-D28 (8/40 excerpts snapped wrong, 5 of them cut at a beat).
  - Open: F-D22 (2-bar 13/20, 4-bar 6/8).
  - New: F-D30, random hits at the rhythm gate's edge got a tempo (unsnapped).
- **C++ ports** `key/0.6.0`, `root-note/0.6.0`, `tempo/0.7.0` (`4a5d487`), selectable, defaults unchanged: parity 1,563/1,563 (314 new); Catch2: the three new cases pass, only the two intended gating failures remain.
- **Open:** F-D22 (one-phrase loops; 4-bar loops whose phrase seam is below 0.98), F-D28 (excerpts cut at a beat), F-D30, F-D12 gating rows for key/0.3.0 and 0.4.0 in C++ (intended), F-D17 (owner).

**Session of 15 December 2026 (D-51, item 1: D's analysis in the integrated app).** Branch `integration-work/D-app`
from the integration head `04dfa964`. Commits from `34c6c125`; details and test counts in
[the Review 03 package](../parallel/review-03/stream-D.md), section "Session of 15 December 2026".

**Delivered**
- **The integrated app runs Stream D's methods, as suggestions.** Before this, `sv_ml` and the `ml_*` ports had no caller
  outside their own files (Stream A's audit).
  - *Methods and versions:* the last accepted C++ defaults: `tempo/0.4.0` (E-112), `key/0.3.0` and `root-note/0.3.0`
    (kept by E-116), and `octave-check/0.2.0` applied to the pitch Phase 1 measured. The choice of key version is the
    reviewer's open key/0.6.0 question, now also owner question D-1.
  - *Where:* the scanner's suggestion pass (`ScanOptions::suggestions`; the app sets it), after the decode pass, on the
    scanner's workers (cancel, pause and the SV-R26 worker limit apply). Each file is read again through C1
    (`PcmReader`, read-only); if its PCM hash differs from the scan's, nothing is written. Files over 60 s are not read
    (the methods were validated on loops and one-shots only); their stages say so.
  - *Stored as evidence, never as values:* one assertion per result (source `dsp`, producer = method and version,
    confidence NULL because no calibrator exists, evidence with gate, raw score, `"calibrated": false`,
    `"evidence_kind": "dsp_measurement"`, input hash and decoder) under subjects of their own (`bpm_suggestion`,
    `key_suggestion`, `root_note_suggestion`, `octave_check`), which resolution, automatic field values and the evidence
    boxes do not read. So no resolved attribute or label changes: user_confirmed, user_override, locked and rejected
    values are kept (rule 4), and so is every automatic value.
  - *Stages:* `tempo`, `key`, `root_note`, `octave_check` (migration 10's stage names) at the method versions, shown in
    the Analysis tab's "Measured with" and in Library Health. They are not decode stages, so Phase 1's decode pass and
    its upgrade tests are unchanged.
  - *Upgrade path:* a file's suggestions are measured again only when a stage is missing, failed or at another method
    version, or when the file was analysed again after them (new audio).
  - *Shown:* the inspector's Analysis tab, "Suggested from the audio (not applied)": value, method, raw score
    (uncalibrated), whether your value is kept, whether older.
- **Owner questions** D-1 to D-10: [docs/parallel/owner-questions/D.md](../parallel/owner-questions/D.md).

**Not done (paused on decisions or dependencies):** genre from audio (D-5, needs a model and D-14), personal learning
(D-15 is approved, but it learns over an embedding model, D-7), the "Use suggestion" action (D-4). No new method revision.

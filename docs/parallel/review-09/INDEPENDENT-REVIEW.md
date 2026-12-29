# SONIC-VAULT — Independent Engineering Review 09

Date: 29 December 2026. Reviewer: ChatGPT.
Reviewed: develop `869dcb1b`, [evidence package](README.md), joint candidate `0b03558a`, isolated B `306fb86a`. Review 08 remains in force except for explicitly prospective changes below.

**Verdict: conditional GO to REQUEST one diagnostic Mac build, not release acceptance.** First complete the bounded SV-ENG-049 triage and safety preflight below. The owner must explicitly approve the build. B must remain disconnected and recipe 1.1 writes off. A is a legacy character algorithm candidate, not a pitch-preserving stretcher that has passed its original gates.

Reviewed the package, detailed A/B/D reports, both D specifications and their Python prototype checks, SLICEFIT-SPEC, Undo/Quit report, ADRs 0040/0042 and raw joint summaries. These are implementer-produced measurements and source/specification review, not independent execution or Mac/device evidence.

## 1. Six decisions

### 1 — A4 pitch: accept a prospective character-mode-specific criterion, not a retrospective pass.

The original A4/V2 result remains FAIL (78/126 outside 1 cent, worst 86 cents). Agreement with the Paula reference and numerical port is excellent evidence of fidelity, not evidence that pitch is preserved across the output. Cycle joins produce real spectral sidebands / apparent pitch shifts.

- Approve the principle of separate within-cycle pitch and whole-output character measures, only for Classic Akai-style CLASSIC/REVISED/HARD. Transparent S5 requirements are unchanged.
- Before new measurements, publish a versioned addendum retaining original results. Keep the 1-cent criterion within uncontaminated cycle interiors with an independent estimator validated on known detunes. Use a phase-aware fit across multiple interiors with independent phase offsets, or adequately long/appropriate synthetic test segments, for short cycles where an individual fit is unreliable. Demonstrate coverage of the supported rate/cycle/ratio combinations. Do not silently discard the four ERROR rows; report remaining unmeasurable cases and their coverage limitation explicitly.
- Whole-output pitch, sidebands and worst cases remain reported per mode, rate, ratio and cycle, compared to the original. Include fresh fixtures, including varied source frequencies and short samples. Retain A2/A3 and all other original tests.
- A may be included in a labelled diagnostic build with the limitations visible: character effect, not guaranteed pitch preservation. No claim of passing A4 or V2 unless a separately identified revised criterion passes. Owner listening is mandatory before acceptance.
- Document the existing tail gaps at ratios above 1; do not silently change the legacy output. Offer a distinct fixed algorithm/version only as a later proposal if the gaps are unacceptable. Confirm loop boundaries and audible behaviour. The added [controls](akai-time-section.png) are subject to owner visual approval; no reference screenshot replacement yet.

### 2 — A6 level: accept separate steady-cycle and startup criteria.

Original A6/V4 level remains FAIL: six Classic first-to-second transitions fail, worst 2.56 dB. A steady-state measurement may exclude that first transition only if it is explicitly separated, not dropped.

- Preregister a versioned character-mode-only addendum with the original 1 dB limit from the second to subsequent cycles (Classic and Revised), retaining HARD reporting.
- Measure and report first-to-second transition separately against original reference (same transition, aligned input and quantisation), including worst loss and startup/end behaviour. Do not accept a regression beyond numerical tolerance relative to the original; keep the 2.56 dB legacy loss visible rather than making it a general permissible new limit.
- Fresh fixtures and complete results including failing original values. No threshold tuning after seeing revised results. Validate by owner audition on real breaks; no general V4/transparent pass claim.

### 3 — B compatibility: approve the proposed design for isolated implementation, not enabling 1.1.

Rules preventing marker-linked slices from becoming 1.1, and Save as New Sample for a fitted slice, are sound in principle. The original gate FAILED in both fallback builds; retained history/Undo does not make silent replacement safe.

- Enforce the invariant transactionally at every write/link/restore/import/copy path, not just the editor. A marker cannot point to a sample with a 1.1 current recipe, including activation of versions, Undo/Redo, cloning, relinking, backup/restore, deletion/restoration and race/conflict paths. Make slices and saveSliceVersions must not create/activate 1.1 on a linked slice. Preserve all existing links and source files on refusal.
- An independent Save as New Sample is unlinked, carries the intended recipe, and does not change any existing marker or current version. Fail closed on unreadable recipes and invalid graph state.
- Rerun the full gate on isolated copies using actual fallback apps `3e40c8d6` and `44b401ff` where interactive paths exist; compare current recipes/links, rendered meaning, history and original audio, not merely row counts. Include the previously unsafe Make Slices and Save paths, attempted bypasses and restoration. Test the same class of problem with Akai recipe 1.0 using an older renderer that cannot implement that stage (unavailable does not mean moved or editable). Record older-app limitations accurately.
- Keep B disconnected, `writeSchema11` off, and no real-library 1.1 writes until all gates pass and reviewed. No migration or shipped fallback changes assumed. A separate new-schema compatibility decision may be needed if the invariant fails.

### 4 — B5 dense breaks: retain FAIL; approve development of a qualified onset instrument.

The baseline detector finds only 50.8% of annotated dense hits. It is unfit as sole judge there. R2 also fails at x0.8 (0.846) and x0.9 (0.929); neither may be reclassified as pass. B2/B3 preservation of source samples is necessary, not sufficient evidence of perceptual onset integrity. The separated-break pass is valid for that set only.

- Keep existing results and instrument version. Keep the 0.95 recall and extra-onset threshold (no more than one per seven hits); define one-to-one matching and tolerance before evaluation so one detected hit cannot claim multiple annotations.
- Develop an independent versioned detector on development-only sounds, using multi-band/whitened spectral flux or equivalent local adaptive onset detection rather than a fixed 10 dB rise; test against known annotations, false hits, deliberately softened/removed/extra hits, varying spacing, levels and decay, and both tails. An independent local onset-template or attack-energy comparison can supplement it, not replace extra-onset screening. Calibrate the measurement on unprocessed dense breaks first (at least 0.95 recall and the same extra-onset budget). Measure representative audio without relying on the recipe's markers as detections.
- Preregister new seeds/held-out dense and separated fixtures before evaluation; do not retune after observing them. Report R1/R2 and per-condition distributions, not just aggregate. Preserve the original held-out evidence as historical failure. If the instrument cannot qualify, report B5 unresolved and return for review, not a waiver or a pass.
- Jamie's real-break B9 in Ableton is still required. No need for the owner to do this now. Preserve B1–B4, B6–B8; document the B1 reference correction and test exact half cases independently.

### 5 — D1 and D2: approve both specifications for implementation, with clarifications.

**D1 tg.svf/1:** accept fixed QA first stage and Q/QA second stage (up to 36.96), band/notch stage-Q adjustment, honest 2-pole/4-pole labels, and refusal rather than silent parameter limiting. Approve F2 complex absolute error 1.15e-6, approximately the 0.01 dB amplitude tolerance at -60 dB. F1–F15 stand.

- The fixed-parameter pole proof is not by itself a proof of stability for time-varying cascades. The offline/preview implementation may proceed; later real-time implementation remains subject to F14, rapid shape/slope exchanges, all supported rates/cutoff corners and bypass/latency checks.
- State explicitly that F8 impulse-response bounds are for the tested 1 kHz/44.1 kHz configuration, not universal signal bounds; sweep for worst-case headroom across all supported settings and ensure warning/export behaviour is honest. Check near full-scale inputs/audio output safety; no hidden limiter or gain in the stage.
- Define F7 silence duration/decay criterion using the worst low-cutoff/high-Q corner; don't assume ten seconds of silence is always sufficient to flush every state. Use an explicit measured bound and retain exact-zero eventual decay. Keep independent digital response and recursion references, including near-notch phase/error.

**D2 tg.transient/1:** accept three envelopes instead of two, ±12 dB range/refusal above limits, and 1 ms look-ahead; below 30 Hz possible modulation is acceptable as an explicit limitation at fast settings, not a claim of transparent sub-bass processing. Preserve T1–T15.

- Criteria were chosen after the prototype, before product code; call them prospective product conformance criteria, not independent held-out validation of the design. Freeze them before implementation. Add separate independent fixtures selected without tuning (dense hits, mixed bass/breaks, phase-opposed stereo, quiet tails, block boundaries, low sub frequencies, different initial phases/rises/levels, very short slices).
- Define measurement windows, RMS level floor/settling/end padding explicitly. The prototype excludes end-adjacent samples for steady tones; distinguish actual steady interior from start/end behaviour. Report pre-hit gain, short hit suppression and below-floor recovery; a completely quiet independent input is bit-identical, but quiet material just before/after a loud hit can be affected by look-ahead and envelope memory. Do not claim otherwise.
- Report clipping/headroom and real latency; no hidden clipping or gain. For later real-time version verify delay/flush and bypass alignment; preview/offline remain one implementation. Do not ship real-time variants on untested claims.

D1/D2 coding may proceed on their own branches; they are not in the requested joint Mac build and need separate evidence/acceptance. No need to wait for the Mac build to start them.

### 6 — D3: keep existing equal-power pitch/A-B curve, equal gain for crop.

Accept Linux engineering evidence for the zero repeated block criterion with tested simulated timing. Retain accepted equal-power pitch/A-B transition rather than redesigning it now. Document up to +3.01 dB for correlated signals during the 5 ms switch; test correlated/full-scale cases for safe output handling and verify listening on a real device. Any later change to equal gain/correlation-adaptive switching needs separate measured proposal and approval.

For cyclic stretch, the linear timeline is a nominal source-position mapping, not an exact map of samples read by cyclic/crossfaded algorithms. Document that distinction. B has a piecewise mapping and is excluded; verify it explicitly before integration. Confirm ADR-0042 behaviour including cropped-away position, rapid changes, looping and ended/stopped voices.

## 2. SV-ENG-047/046

The redesign reads the actual undo journal, protects newer edits, works without an editor open, handles unrelated undone steps, and has restart assertions. Accept Linux evidence provisionally. Keep SV-ENG-047/046 open until macOS testing. Add an explicit changed-source restoration test (metadata-only reasoning is not a test); verify source bytes, restore refusal/conflict behaviour and no unrelated writes. Normal clean close/quit stays immediate. Other redo history remains session-only; document this limit. The owner need not test unrelated previously accepted workflows.

## 3. SV-ENG-049 and Mac build gate

The ordinary runs are encouraging (all eight pass, including three overloaded), but sanitizer failures include Save & Add, missed answers and unexpected Quit prompts. Zero sanitizer diagnostics does not prove the UI is correct. It is not established that this is only a test harness or Linux windowing issue. Under the standing unexplained-failure rule, **049 holds a normal delivery/release**.

Approve a bounded diagnostic-build exception only after the following preflight:
1. Reproduce/triage failures on the exact candidate and, where practical, the accepted baseline under the same stressed/sanitized conditions. Capture active window/modal/focus, target identity, input delivery and library before/after. Distinguish an incorrectly targeted synthetic click from a real app accepting wrong input, wrong saves or false Quit decisions. No sleeps-only or timeout-only cure.
2. Run focused multi-editor Save & Add / Quit / no-change checks with deterministic window readiness and explicit database assertions; ordinary build passes. If any wrong recipe, wrong association, loss, unexpected close, write despite cancel or other state corruption is observed, HOLD and fix before requesting the build. If only a slow/test-window failure remains with no demonstrated state loss, document it and keep 049 open; the diagnostic Mac build may then be requested to discriminate platform behaviour.
3. Confirm B absent, schema 1.1 off; old recipe/source protection (including A on fallback), changed-source metadata restore, and candidate-specific smoke tests. Raw joint summaries identify `e887958b` for most runs and `0b03558a` for repeated editor/entry. Record the exact eventual build SHA, diff since tested tree and repeat impacted checks. Preserve all reported failures/skips and screenshot differences; do not silently replace approved reference images.
4. Provide the owner with the added time-section screenshot and character-mode limitations for approval. Request **one** Mac diagnostic build only, no paid CI/build until Jamie explicitly authorises. The diagnostic build is not a release or permission to merge main. If preflight cannot be satisfied, return evidence rather than ask for paid build.

Also keep SV-ENG-045 unresolved, 040/041 monitored, and note long MP3/time-limit and Save & Add ASan timing issues. Raw results contain 941/949 passes, four intended failures and four skipped checks, not a perfect suite. Two app runs contain no assertions. Windows and full-app TSan remain unverified.

## 4. Minimal next Mac acceptance

On a copied/test library; verify source protection and build identity. Automated Mac hashes/GUI checks and real audio-device exchange evidence first. Owner checks only:
- Quit after undoing saved slices (Cancel, keep Undo, restore; reopen once; clean quit); covered-field/focus behaviour and targeted multi-editor Save & Add / Quit check for 049.
- Classic Akai character modes, two tempos/cycle lengths, real breaks, listen for pitch/level character and loop end gaps; controls approval. Not acceptance of transparent stretch.
- Crop, pitch and A/B while playing on actual device, including near end and loop, no jumps/repeated blocks or unwanted clicks; document short pre-existing equal-power swell.

No B or filter/shaper acceptance in this build. No release until applicable gates and owner acceptance. C waits for A/B; E research stays separate, no supplier contact or purchase. Continue engineering in parallel while preparing the bounded preflight.

**Review conclusion:** yes to asking Jamie for one Mac build when preflight is satisfied; no unconditional release or claim that A4/A6/B5/compatibility, SV-ENG-049 or Mac verification have passed. Do not ask Jamie to repeat the full prior acceptance suite.

# Master development dashboard

Updated by the lead. Figures are what was actually run; "not run" means not run. Implementation
evidence only, not independent verification (D-29, [plan](PLAN.md)).

**Last update:** 2 December 2026, 01:30. Since the last update: "Parallel Development Independent Review 01" was received (00:44) and is being carried out (table below). The lead's contracts are finished and in review as PR #3. The first macOS ThreadSanitizer run passed.

**Running now (6 agents):**
- A: SV-R44 and migration 0008 (`phase-1/final-closeout`).
- B to F: the Review 01 increments on their branches.

The cloud environment restarted twice, at about 01:07 and 01:15. Each agent was resumed from its saved transcript. No committed work was lost. Uncommitted edits stayed in the worktrees, but builds and tests that were running then had to be run again. C++ builds run one at a time (2 cores, 7 GB).

The commits below are local stream heads. A stream branch is pushed when its report is received.

| Stream | Agent | Branch | Commit | Progress | Integration readiness |
|---|---|---|---|---|---|
| A Core stability, Phase 1 closeout | stream agent A | `phase-1/final-closeout` → `phase-1/core-library` | `efaaf74` | closeout delivered; SV-R44 in progress: migration 0008, one sample-path resolver, app paths, regression tests, ADR-0010 | SV-R44 merges after its report and green CI |
| B Library organisation | stream agent B | `phase-2/library-organisation` | `12823e3` | second increment done; Review 01 increment running (PNG decoder evaluation, undo of collapse, virtual-sample independence, approval package) | headless parts ready for review; GUI waits for mockup approval |
| C Sample editor | stream agent C | `phase-3/sample-editor` | `c59c8a3` | renderer 0.3.0 (true peak), slicing, three editor variants delivered; Review 01 DSP definitions running | adopts C4 `render/1.1` after PR #3 |
| D AI and DSP | stream agent D | `phase-4/ai-dsp` | `07c3da0` | 0.2.0 method versions for F-D1..F-D6, C++ ports, model registry, drum-and-bass matrix; findings report running | C2 `embedding/1.1` in PR #3 |
| E Similarity | stream agent E | `phase-5/similarity` | `75c6266` | `sv_similarity` in C++ with parity tests; 100k and 1M measurements (sandbox, provisional); Review 01 items running | production waits for D |
| F Export | stream agent F | `phase-6/export` | `f4f568f` | C6 cache, SFZ and Decent Sampler writers, MPC Live 3 verification kit, first Phase 2 exit export measurement | report due; render path adopts C4 after PR #3 |
| Lead contracts | contracts agent (finished) | `lead/contracts-1` | `1eda85d` | `sv::Result`, `sv_contracts` C1–C7, C1 `PcmReader`, registers | **PR #3 into `develop`**, CI running |

## Independent Review 01: next deliverables

| # | Deliverable | Status |
|---|---|---|
| 1 | SV-R44 and schema 8 evidence | A: in progress. Committed (`6b74da9`…`efaaf74`): migration 0008 (`library_links`) with a schema 7 upgrade fixture; `SamplePaths` resolver; audition, waveform, drag, Reveal and Library Health open files through it; regression tests for aliases, moved and unavailable targets, loops, and 0008 rollback and recovery; ADR-0010; testing guide §20. Waiting for A's report and test results |
| 2 | Organisation GUI package | Mockups (9) delivered for approval; B is assembling the consolidated approval package |
| 3 | Three editor mockups | Delivered on the "Choose the editor design" page; **waiting for the owner's choice** |
| 4 | Editor DSP validation | C in progress: renderer 0.3.0 (`tg.truepeak/1`); the Review 01 definitions of DC removal, mid-side scaling, clipping, normalisation, quantisation, resampling quality and dither are being written |
| 5 | AI/DSP findings report | D in progress: validation records for both method versions (`07c3da0`); `FINDINGS-REPORT.md` with F-D1..F-D6 one by one to come |
| 6 | Similarity progress | E in progress: four duplicate definitions and the trade-off study to come |
| 7 | Export and MPC progress | F: MPC Live 3 verification kit committed (`374a5db`: owner procedure, generated test pack, results template); report due |
| 8 | Contract updates | Done: PR #3 (C1–C7, `sv::Result`, `PcmReader`, registers). Streams adopt after it merges |
| 9 | Dashboard | This page |
| 10 | Stream review packages | After each Review 01 report: `docs/reviews/stream-<X>-review-01.md` and a PR from each stream into `develop` |

## Per stream

Each stream's section lists: completed deliverables, active tasks, blockers, dependencies, tests run
(with results), outstanding findings, owner decisions required.

### A — Core stability and Phase 1 closeout
- **Completed:** closeout registers and review package; SV-R38 attribution correction (`d922c5b`, `74235b2`, `3241b47`); Linux report self-test restored (`af03754`).
- **Done since kickoff:** closeout DMG `SONIC-VAULT-0.1.0-5676219f-macOS.dmg` (6,545,084 bytes, SHA-256 `acdcb950…66bc`) taken from push run 46755925485, its image checked outside a Mac (commit and closeout strings present), delivered to the owner's Downloads; `beta/0.1.0-phase1` → `5676219`; PR #2 description updated.
- **Baselines:** approved by the owner (1 December 2026, 22:29); macOS and Linux replaced from run 46753462771 (`401ec64`). Run 46760603395: every job green, screenshot comparisons 7/7 PASS on each platform (mean difference 0.0). Fast-forwarded into `phase-1/core-library` (`8922eac`) and merged into `develop`.
- **Active:** SV-R44 per D-30 (commits listed in the Review 01 table); SV-R35 and KI-66 monitoring.
- **Tests:** CI `af03754`: macOS 141, Linux (ASan, UBSan) 134, Windows 129 pass; only the screenshot comparisons fail, by design.
- **Owner decisions:** the 21:06:48 report's two tables (SV-R38; testing guide §19). SV-R44 was decided by D-30.

### B — Library organisation (`61c6728`; since then `333129f`…`12823e3`)
- **Since `61c6728`:**
  - undo steps persisted in `command_journal`;
  - collapse state goes through the Organiser only, which addresses the `toggleCollapsed` undo finding;
  - portable `.svcollection` files;
  - the performance harness;
  - C3 1.1 paging;
  - D-09: independent copies by default.
  
  The Review 01 increment is running.
- **Done:** nine mockups (`design/organisation/png/`); `sv_virtual` Organiser (groups, subgroups, nested folders to 16 levels, collections, smart folders, saved searches, project shells; every operation one transaction and one undo step, conflicts refused); `SmartQuery` compiling to the search bar's query; C3 `CollectionStore`; C7 backup with checksum, version and integrity checks, matching by content hash, pending items never dropped; bounded in-house PNG decoder and icon import into app data; 29 new original icons; `schema/proposed/B-organisation.sql`.
- **Tests:** sandbox: 29/29 stream cases (31,877 assertions), also under ASan and UBSan; Phase 1 `[search]` 8/8. CI stream checks run 46771532995: 163/163 ctest (ASan, UBSan) on Linux.
- **Findings:** Phase 1 `Search.cpp` builds SQL text from status and content-type values (internal callers today; low severity, Stream A); `toggleCollapsed` bypasses undo.
- **Owner decisions:** mockups and five visual proposals; collections flat; nesting limit 16; collapse as an undo step; restore default; icon limits; icons embedded in backups; "any of" smart folders.
### C — Sample editor (`7876afb`; since then `becb2e0`…`c59c8a3`)
- **Since `7876afb` (report pending):** breakbeat slicing (`tg.onset.flux/1`); renderer 0.2.0 (repitch with r8brain, baked loop crossfade, TPDF dither); renderer 0.3.0 (true peak `tg.truepeak/1`, true-peak normalisation, spectrum data). The loop crossfade is ported from Paula's Revenge, and the lead checked its provenance header. It names the repository, `Source/engine/SampleTools.cpp` `prv::crossfadeLoop`, commit `e9348ec`, the D-19 approval and what changed. Paula's Revenge itself was not modified.
- **Done:** architecture, Paula's Revenge review (read only, nothing copied), ADR proposals P-1 to P-5; `sv_recipe` (strict reader, schema and doc 09 rules, canonical form, SHA-256 identity); `sv_render` 0.1.0 (float64 core: region, reverse, loop mapping, five fade curves, gain, peak normalise; deterministic WAV; render key; writes only to its output folder; unimplemented stages refused); `sv_editor` session (markers, loops, zero-crossing snapping, crop, trim silence, undo and redo to exact recipe states; audition plays the render); `Stretcher` interface and S-5 plan; editor mockup.
- **Tests:** sandbox: 24/24 cases (92,302 assertions) with GCC, the same with clang 18 (byte-identical renders), and with GCC ASan and UBSan; independent references: CPython for canonical numbers, jsonschema on 161 corpus cases, a NumPy renderer byte-identical on 16 cases. CI stream checks run 46768059770: 158/158 on Linux (ASan, UBSan).
- **Findings:** C4 should take a PCM source, not only `PcmInfo`; C1 should carry the PCM hash as well as the file hash; `sv_render` writes files although §3.1 says no file-system headers (core is pure); Phase 0 example hashes differ from the canonical form; two semantic rules to add to doc 09; DC removal and mid/side scaling undefined; macOS and Windows byte identity unmeasured.
- **Owner decisions:** editor mockup; the AKAIZER licence terms; default normalise target (−0.3 dBFS proposed); stretcher candidates needing licences or cost (Rubber Band, élastique, SoundTouch).
### D — AI and DSP (`f83f78b`; since then `8ff2648`…`07c3da0`)
- **Since `f83f78b` (report pending):**
  - prototypes 0.2.0 with fixes for F-D1..F-D6 as new method versions, and 0.1.0 kept frozen;
  - C++ ports of tempo, key and octave check with analytic and parity checks;
  - `sv_ml` model registry (no download);
  - the D-13 evaluation pipeline skeleton;
  - the drum-and-bass validation matrix, with evidence kinds kept apart.
- **Done:** research and model-licence survey (to-verify items marked; no network); architecture (inference only in the analysis worker, registry with SHA-256 and licence gate, calibrated confidence, provenance, personal heads from confirmed labels only) and ADR draft D1; C2 `EmbeddingProvider` header with a deterministic test provider; Python prototypes: key, tempo, pitch track, polyphony and octave check, root note, DSP-feature baseline classifier; `schema/proposed/D-ml-registry-and-provenance.sql`.
- **Tests:** sandbox: C2 5/5 (also ASan and UBSan); Python 44/44; validation at `18bc853` on generated material only: 1,744 checks PASS, 5 FAIL, 0 ERROR (failures recorded as findings F-D1 to F-D6, not hidden). CI stream checks run 46768073765: 139/139 Linux, Python 44 OK.
- **Owner decisions:** tempo octave default; sub-bass root when the 2nd harmonic dominates; key for full loops; audio genre at all; personal-head training trigger; KI-64 resolution.
### E — Similarity (`22c20bb`; since then `ffabd53`…`75c6266`)
- **Since `22c20bb` (report pending):** `sv_similarity` in C++ with parity and sanitizer tests; vectorised kernels with results bit-identical to before; 100k and 1M index measurements in C++ (sandbox, provisional).
- **Done:** architecture (exact, audio and near duplicates kept apart; user pair decisions win), licence survey (Chromaprint's packaged copyright corrected), mock C2 spec and reference, ADR drafts E1 and E2; near-duplicate fingerprint prototype; vector-index benchmark; `schema/proposed/E-near-duplicates.sql`.
- **Measured (sandbox VM, not the reference Mac):** near duplicates on the TEST split at the DEV-chosen 1 % point: recall 0.958, FPR 1.10 % (baseline 0.818); 1M synthetic 512-d vectors: IVF-PQ64 with re-rank 4.2 ms p50 at recall@10 0.821, 67 MiB resident; IVF-Flat recall@10 0.991 at 67.5 ms; peak RSS 1,474 MiB.
- **Tests:** Python 33/33 locally; CI stream checks run 46769256254: Python 33 (1 skipped: no ffmpeg on the runner), 134/134 Linux.
- **Owner decisions:** meaning of "near duplicate" (shown as Similar, never acted on automatically); own fingerprint instead of Chromaprint; draft budgets at 1M; fingerprint cache size; index back end deferred to a reference-Mac benchmark.
### F — Export (`e317b98`; since then `fd6a75a`…`f4f568f`)
- **Since `e317b98` (report pending):**
  - C6 cache (LRU budget, per-owner pins, kept area);
  - marked staging folders with start-up cleanup;
  - SFZ and Decent Sampler program writers;
  - export job rows mapped onto the existing tables;
  - render through the C4 mock;
  - an independent validator;
  - the MPC Live 3 verification kit;
  - the first sandbox measurement of the Phase 2 exit export.
- **Done:** architecture (C6 cache and kept renders as two areas, naming grammar, per-file-system rules, staging and no-replace rename, manifests, export conversion, DAW matrix plan, device constraints); `sv_export` (Unicode 15.1 NFC/NFD and case folding from generated tables, `NamingTemplate`, `planExport`, folder export and own STORE-only ZIP writer with failure injection and rollback); 9 draft device profiles with every fact "to verify"; `schema/proposed/F-render-cache.sql`.
- **Tests:** sandbox: 41 cases (79,102 assertions), 40 pass + 1 root-only skip (41/41 as an unprivileged user), also under ASan and UBSan; ZIP read back by Python `zipfile`; 6,334 Unicode reference lines. CI: the first stream run failed one Python test on the runner's older jsonschema (`$id` resolution); fixed in `e317b98`; stream checks run 46770805043: 177/177 Linux, Python 17 (2 skipped: no jsonschema).
- **Owner decisions:** stereo to mono for mono-only devices; manifest inside the pack; which profiles to verify first; reference `.xpm` files from the MPC; the two-area render store; name rules for shared packs; ZIP compression; the device list (MC-707/MC-101 profile added).

### Cross-stream requests to the lead
- ~~A shared `Result<T>` in `sv_core`~~ — done in PR #3 (`sv::Result`, `sv::Error`; snake_case codes; misuse aborts).
- ~~The C1 random-access `PcmReader` with file hash and PCM hash~~ — done in PR #3 (`pcm-access/1.1`).
- ~~Migration numbers~~ — assigned: 8 SV-R44 (A), 9 B, 10 D, 11 E, 12 F; C needs none. D's `analysis_stages` rebuild is to be merged with every stream's stage needs in one rebuild.
- ~~Register rows from the first reports~~ — done in PR #3 (method versions, format versions, dependencies and licences, ADR numbers). Rows from the Review 01 reports follow.
- ~~C4 header shape and C2 additions~~ — done in PR #3: C4 `render/1.1` takes a `PcmSource`, uses `sourcePcmHash` and adds `convert()`; C2 `embedding/1.1` with `preprocessingVersion()`.
- ADR numbers: 0010 is SV-R44 (written by A); 0011–0015 B, 0016–0020 C, 0021 D, 0022–0023 E, 0024–0027 F (moved up by one before any stream used them).
- `resources/icons/builtin/` assigned to B.
- Open:
  - a scanner hook for fingerprints without a second decode (E; touches `sv_library`, so Stream A after SV-R44);
  - `Search.cpp` parameter binding (Stream A);
  - the dither seed for conversion-only renders (C, when dither for `convert()` is implemented);
  - whether C's previews of heavy recipes need their own C6 pin owner (C, F);
  - F's `export_render` cache kind (to join migration 12);
  - C5 label identity by taxonomy slug (D to confirm).

## CI coverage
- **macOS ThreadSanitizer (KI-21): now in CI.**
  - First run: `develop` `469a9fa`, run 46782857496. 138/138 tests passed with `halt_on_error=1` and no sanitizer reports, in 341 s.
  - Excluded by exact name: "Edits stay responsive while scanning", "Interface writes during a scan wait only" and "A long MP3 starts playing". These three timing assertions run several times slower under TSan; they run in every other job.
  - The other jobs of that run passed: Linux (ASan, UBSan), Linux GUI screenshots, Windows, macOS app.
- **Still owed before the integration branch claims them:**
  - DSP numerical validation against DSP-Lab profiles (Phase 3a);
  - a search-performance threshold in CI (the 100k benchmark is reported; its threshold is checked on the reference Mac);
  - cross-platform render comparison (C's byte-identical renders measured on Linux GCC and clang only; macOS and Windows come with C's PR into `develop`).

## Owner decisions required
| Decision | Stream | Asked |
|---|---|---|
| ~~SV-R44: correct now or carry into Phase 2~~ — **decided: correct now with migration 0008 (D-30)** | A | answered 1 Dec 2026 |
| Organisation mockups (9) and their visual proposals | B | 1 Dec 2026 |
| Editor mockup draft 1 — superseded by D-31: **three editor variants for the owner to choose from** (in progress) | C | 1 Dec 2026 |
| ~~"Parallel Development Independent Review 01"~~ — received 00:44, being carried out | lead | answered 2 Dec 2026 |
| Editor design: variant A, B or C ("Choose the editor design" page), and proposals P-1 to P-12 | C | 2 Dec 2026 |
| AKAIZER licence terms; default normalise target (−0.3 dBFS proposed) | C | 1 Dec 2026 |
| Lead decisions in PR #3, for review: embedding identity by PCM hash; first-publication minor-bump rule for contracts | lead | 2 Dec 2026 |
| SV-R38: the 21:06:48 report's Volumes and Folder walks tables | A | 1 Dec 2026 |
| Stream questions (see each stream above) | B–F | 1 Dec 2026 |

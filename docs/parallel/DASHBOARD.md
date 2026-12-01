# Master development dashboard

Updated by the lead. Figures are what was actually run; "not run" means not run. Implementation
evidence only, not independent verification (D-29, [plan](PLAN.md)).

**Last update:** 2 December 2026, 00:10 — second round started after the owner's decisions D-30 to D-32 (recorded on `phase-1/final-closeout`, `532f7f9`).

**Running now (8 agents):** A SV-R44 and migration 0008 (`phase-1/final-closeout`); lead contracts and registers (`lead/contracts-1`); C editor mockups ×3 (`phase-3/editor-mockups`); B, C (engine), D, E, F second increments on their branches. C++ builds run one at a time (2 cores, 7 GB).

| Stream | Agent | Branch | Commit | Progress | Integration readiness |
|---|---|---|---|---|---|
| A Core stability, Phase 1 closeout | lead | `phase-1/final-closeout` → `phase-1/core-library` | `8922eac` | closeout build delivered; `beta/0.1.0-phase1`; baselines approved and replaced; CI fully green | merged into PR #2's branch and into `develop` |
| B Library organisation | stream agent B | `phase-2/library-organisation` | `61c6728` | mockups (9) for approval; `sv_virtual` model, C3, C7 backup, PNG checks, `SmartQuery`; proposed migration 9 | headless parts ready for review; GUI waits for mockup approval |
| C Sample editor | stream agent C | `phase-3/sample-editor` | `7876afb` | architecture; Paula's Revenge review (read only, nothing copied); `sv_recipe`, `sv_render` 0.1.0, `sv_editor`, `sv_dsp`; stretch interface and S-5 plan; editor mockup | recipe, renderer and session ready for review; C4 shape to agree |
| D AI and DSP | stream agent D | `phase-4/ai-dsp` | `f83f78b` | survey and licence survey; architecture; C2 header and test provider; 6 Python prototypes with validation; proposed schema | C2 ready for E; prototypes for review only |
| E Similarity | stream agent E | `phase-5/similarity` | `22c20bb` | architecture; near-duplicate fingerprint and index prototypes with measurements at 100k and 1M (sandbox); mock C2; proposed schema | for review; production waits for D |
| F Export | stream agent F | `phase-6/export` | `e317b98` | architecture; `sv_export` naming, planner, folder and STORE ZIP export; 9 draft device profiles; proposed schema | isolated module ready for review; render path waits for C |

## Per stream

Each stream's section lists: completed deliverables, active tasks, blockers, dependencies, tests run
(with results), outstanding findings, owner decisions required.

### A — Core stability and Phase 1 closeout
- **Completed:** closeout registers and review package; SV-R38 attribution correction (`d922c5b`, `74235b2`, `3241b47`); Linux report self-test restored (`af03754`).
- **Done since kickoff:** closeout DMG `SONIC-VAULT-0.1.0-5676219f-macOS.dmg` (6,545,084 bytes, SHA-256 `acdcb950…66bc`) taken from push run 46755925485, its image checked outside a Mac (commit and closeout strings present), delivered to the owner's Downloads; `beta/0.1.0-phase1` → `5676219`; PR #2 description updated.
- **Baselines:** approved by the owner (1 December 2026, 22:29); macOS and Linux replaced from run 46753462771 (`401ec64`). Run 46760603395: every job green, screenshot comparisons 7/7 PASS on each platform (mean difference 0.0). Fast-forwarded into `phase-1/core-library` (`8922eac`) and merged into `develop`.
- **Active:** SV-R44 per the owner's decision; SV-R35 and KI-66 monitoring.
- **Tests:** CI `af03754`: macOS 141, Linux (ASan, UBSan) 134, Windows 129 pass; only the screenshot comparisons fail, by design.
- **Owner decisions:** SV-R44 (correct now with migration 8, or Phase 2); the 21:06:48 report's two tables (SV-R38).

### B — Library organisation (`61c6728`)
- **Done:** nine mockups (`design/organisation/png/`); `sv_virtual` Organiser (groups, subgroups, nested folders to 16 levels, collections, smart folders, saved searches, project shells; every operation one transaction and one undo step, conflicts refused); `SmartQuery` compiling to the search bar's query; C3 `CollectionStore`; C7 backup with checksum, version and integrity checks, matching by content hash, pending items never dropped; bounded in-house PNG decoder and icon import into app data; 29 new original icons; `schema/proposed/B-organisation.sql`.
- **Tests:** sandbox: 29/29 stream cases (31,877 assertions), also under ASan and UBSan; Phase 1 `[search]` 8/8. CI stream checks run 46771532995: 163/163 ctest (ASan, UBSan) on Linux.
- **Findings:** Phase 1 `Search.cpp` builds SQL text from status and content-type values (internal callers today; low severity, Stream A); `toggleCollapsed` bypasses undo.
- **Owner decisions:** mockups and five visual proposals; collections flat; nesting limit 16; collapse as an undo step; restore default; icon limits; icons embedded in backups; "any of" smart folders.
### C — Sample editor (`7876afb`)
- **Done:** architecture, Paula's Revenge review (read only, nothing copied), ADR proposals P-1 to P-5; `sv_recipe` (strict reader, schema and doc 09 rules, canonical form, SHA-256 identity); `sv_render` 0.1.0 (float64 core: region, reverse, loop mapping, five fade curves, gain, peak normalise; deterministic WAV; render key; writes only to its output folder; unimplemented stages refused); `sv_editor` session (markers, loops, zero-crossing snapping, crop, trim silence, undo and redo to exact recipe states; audition plays the render); `Stretcher` interface and S-5 plan; editor mockup.
- **Tests:** sandbox: 24/24 cases (92,302 assertions) with GCC, the same with clang 18 (byte-identical renders), and with GCC ASan and UBSan; independent references: CPython for canonical numbers, jsonschema on 161 corpus cases, a NumPy renderer byte-identical on 16 cases. CI stream checks run 46768059770: 158/158 on Linux (ASan, UBSan).
- **Findings:** C4 should take a PCM source, not only `PcmInfo`; C1 should carry the PCM hash as well as the file hash; `sv_render` writes files although §3.1 says no file-system headers (core is pure); Phase 0 example hashes differ from the canonical form; two semantic rules to add to doc 09; DC removal and mid/side scaling undefined; macOS and Windows byte identity unmeasured.
- **Owner decisions:** editor mockup; the AKAIZER licence terms; default normalise target (−0.3 dBFS proposed); stretcher candidates needing licences or cost (Rubber Band, élastique, SoundTouch).
### D — AI and DSP (`f83f78b`)
- **Done:** research and model-licence survey (to-verify items marked; no network); architecture (inference only in the analysis worker, registry with SHA-256 and licence gate, calibrated confidence, provenance, personal heads from confirmed labels only) and ADR draft D1; C2 `EmbeddingProvider` header with a deterministic test provider; Python prototypes: key, tempo, pitch track, polyphony and octave check, root note, DSP-feature baseline classifier; `schema/proposed/D-ml-registry-and-provenance.sql`.
- **Tests:** sandbox: C2 5/5 (also ASan and UBSan); Python 44/44; validation at `18bc853` on generated material only: 1,744 checks PASS, 5 FAIL, 0 ERROR (failures recorded as findings F-D1 to F-D6, not hidden). CI stream checks run 46768073765: 139/139 Linux, Python 44 OK.
- **Owner decisions:** tempo octave default; sub-bass root when the 2nd harmonic dominates; key for full loops; audio genre at all; personal-head training trigger; KI-64 resolution.
### E — Similarity (`22c20bb`)
- **Done:** architecture (exact, audio and near duplicates kept apart; user pair decisions win), licence survey (Chromaprint's packaged copyright corrected), mock C2 spec and reference, ADR drafts E1 and E2; near-duplicate fingerprint prototype; vector-index benchmark; `schema/proposed/E-near-duplicates.sql`.
- **Measured (sandbox VM, not the reference Mac):** near duplicates on the TEST split at the DEV-chosen 1 % point: recall 0.958, FPR 1.10 % (baseline 0.818); 1M synthetic 512-d vectors: IVF-PQ64 with re-rank 4.2 ms p50 at recall@10 0.821, 67 MiB resident; IVF-Flat recall@10 0.991 at 67.5 ms; peak RSS 1,474 MiB.
- **Tests:** Python 33/33 locally; CI stream checks run 46769256254: Python 33 (1 skipped: no ffmpeg on the runner), 134/134 Linux.
- **Owner decisions:** meaning of "near duplicate" (shown as Similar, never acted on automatically); own fingerprint instead of Chromaprint; draft budgets at 1M; fingerprint cache size; index back end deferred to a reference-Mac benchmark.
### F — Export (`e317b98`)
- **Done:** architecture (C6 cache and kept renders as two areas, naming grammar, per-file-system rules, staging and no-replace rename, manifests, export conversion, DAW matrix plan, device constraints); `sv_export` (Unicode 15.1 NFC/NFD and case folding from generated tables, `NamingTemplate`, `planExport`, folder export and own STORE-only ZIP writer with failure injection and rollback); 9 draft device profiles with every fact "to verify"; `schema/proposed/F-render-cache.sql`.
- **Tests:** sandbox: 41 cases (79,102 assertions), 40 pass + 1 root-only skip (41/41 as an unprivileged user), also under ASan and UBSan; ZIP read back by Python `zipfile`; 6,334 Unicode reference lines. CI: the first stream run failed one Python test on the runner's older jsonschema (`$id` resolution); fixed in `e317b98`; stream checks run 46770805043: 177/177 Linux, Python 17 (2 skipped: no jsonschema).
- **Owner decisions:** stereo to mono for mono-only devices; manifest inside the pack; which profiles to verify first; reference `.xpm` files from the MPC; the two-area render store; name rules for shared packs; ZIP compression; the device list (MC-707/MC-101 profile added).

### Cross-stream requests to the lead
- A shared `Result<T>` in `sv_core` (B, D and F each carry a local one).
- The C1 random-access `PcmReader` carrying both the file hash and the PCM hash (C, D, E).
- Migration numbers: B → 9, D, E, F → to assign at integration (C needs none); D's `analysis_stages` rebuild to be merged with other streams' needs.
- Register rows (method versions, format versions, dependencies such as the Unicode data, ADR numbers) from each report.
- A scanner hook for fingerprints without a second decode (E).
- Agree the C4 header shape (C, F) and the C2 additions (`preprocessingVersion`; 1.0 or 1.1).

## Not yet in CI (owed before the integration branch claims them)
ThreadSanitizer on macOS (KI-21); DSP numerical validation against DSP-Lab profiles (Phase 3a);
a search-performance threshold in CI (the 100k benchmark is reported, its threshold is checked on the
reference Mac).

## Owner decisions required
| Decision | Stream | Asked |
|---|---|---|
| ~~SV-R44: correct now or carry into Phase 2~~ — **decided: correct now with migration 0008 (D-30)** | A | answered 1 Dec 2026 |
| Organisation mockups (9) and their visual proposals | B | 1 Dec 2026 |
| Editor mockup draft 1 — superseded by D-31: **three editor variants for the owner to choose from** (in progress) | C | 1 Dec 2026 |
| "Parallel Development Independent Review 01": the document has not been received; requested from the owner | lead | 2 Dec 2026 |
| Stream questions (see each stream above) | B–F | 1 Dec 2026 |

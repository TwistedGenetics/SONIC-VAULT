# Method-version register

Every method that writes stored values carries a version, recorded with each value (provenance,
contract C5). A change to a method's output changes its version; values made by an older version are
re-derived or flagged, never silently mixed. Streams add rows here through the lead (D-29).

## In use (Phase 1)

| Method | Version | Where | What it produces |
|---|---|---|---|
| Features | `features/1.2.0` | `sv_analysis` | peak, RMS, crest, DC, silence, loudness inputs, pitch estimate |
| Loudness | `loudness/1.0` | `sv_analysis` (libebur128) | integrated loudness, max momentary, LRA, true peak |
| Pitch | `pitch/1.0` | `sv_analysis` (YIN from Paula's Revenge) | f0, confidence, stability |
| Clipping | `clipping/2.0` | `sv_analysis` | clip runs and status (SV-R16) |
| Content type | `content-type/2.2` | `sv_library` | one-shot, loop, music, ... (SV-R13, SV-R33) |
| Name parser | `name-parser/1.5` | `sv_library` | evidence from names and folders (SV-R34, SV-R41; 1.5: SV-BETA-009, "FX" alone is a sound effect) |
| Filename stage | `filename/1.5` | `sv_library` | the classification pass's stage version |
| Open and decode | `decode/1.2` | `sv_audio_io` (`decodeStageVersion`) | decoder choice, failure diagnosis (SV-R14, SV-R22) |
| Waveform levels | `waveform/2` | `sv_waveform` | overview levels for drawing only (SV-R32, SV-R39) |
| Discovery | `discovery/3` | `sv_library` (`discoveryVersion`) | the folder-walk record (`scan_jobs.discovery_json`) and `library_links`; Finder aliases to files are taken only after every folder is read and only when outside the library and not already reached (SV-R42, SV-R44). `discovery/2` was never listed here |
| Canonical PCM hash | `sv-pcm-f32le/1` | `sv_library` scanner (`audio_hash`); `sv_audio_io` `PcmReader` (C1 `pcmHash`) | xxh3-128 of `sv-pcm-f32le/1:<rate>:<channels>` and the decoded frames as float32 LE (definition in `sv/contracts/PcmAccess.h`). In use since Phase 1; first registered here, from Stream C's report |

## Reported by streams, not yet integrated

From the streams' first-increment reports (1 December 2026), recorded by the lead on 2 December 2026.
Each method is on its stream's branch only. A `-proto` version is a Python prototype: it writes no
stored value, and makes no accuracy claim beyond its recorded validation. Names are final only when the
method is integrated; a clash is resolved by the lead.

| Method | Version | Stream | Where | What it produces |
|---|---|---|---|---|
| Recipe model | `recipe/1.0.0` | C | `sv_recipe` | recipe schema version, validation (schema and doc 09 rules) |
| Canonical recipe | `recipe-canonical/1` | C | `sv_recipe` | canonical JSON whose SHA-256 is the recipe hash (ADR proposal P-1) |
| Renderer | `0.3.0` (`renderer`; 0.1.0 and 0.2.0 recipes render to the same bytes) | C | `sv_render` | part of every render key (C4). 0.2.0 added repitch (r8brain), the baked loop crossfade and TPDF dither; 0.3.0 added true peak and true-peak normalisation. All 8 golden renders are byte-identical on Linux, macOS and Windows (PR #5 run 46805947452) |
| Render-key version | `0.3.1` where r8brain runs (a repitch, a change of rate), else `0.3.0` | C | `sv_render` (`keyVersion`, `conversionKeyVersion`) | the oldest renderer that gives these bytes; r8brain without fused multiply-add in every module (ADR-0045, SV-ENG-053, open until real Apple Silicon has run it). Recipes still say 0.3.0 |
| True peak | `tg.truepeak/1` | C | `sv_dsp` | BS.1770-4 Annex 2 method, own 4× 97-tap interpolator |
| True-peak normalisation | `tg.normalise.true-peak/1` | C | `sv_render` | stage 10 with a true-peak target |
| Spectrum | `tg.spectrum/2` (replaces `/1`) | C | `sv_dsp` | spectrogram and mean spectrum for display; larger FFTs for narrow low bands |
| Onsets | `tg.onset.flux/1` | C | `sv_dsp` | breakbeat slicing onsets |
| Loop crossfade | `tg.loop-xfade/1` | C | `sv_dsp` | baked loop crossfade, ported from Paula's Revenge (`e9348ec`) with provenance |
| DC removal, channel modes | `tg.dc-remove/1`, `tg.channels/1` | C | `sv_render` | **proposed**: refused in the default path until the independent review. `tg.channels/1` was measured for enabling by default on 15 December (DSP-SPECIFICATIONS §2.1). It is held behind `sv::render::channelsByDefault = false` because target (Ca) was not met as written; the decision on the disclosed amendment is the lead's |
| Dither | `sv-dither/1` | C | `sv_render` | TPDF dither and its seed |
| Equaliser | `tg.eq.biquad/1` | C | `sv_dsp` (`Eq`, `Biquad`) | recipe stage 6 eq, minimum phase, W3C Audio EQ Cookbook biquads (Q form, Direct Form I); 0 dB bands skipped |
| Stereo width | `tg.width/1` | C | `sv_dsp` (`StereoWidth`) | recipe stage 6 width without bass mono (E-111 bound for review) |
| Break to tempo by slices | `tg.slicefit/1` | D-67 B | `sv_dsp` (`SliceFit`), stage `sv_render` (`SliceStage`, hidden: `RenderOptions::enableSlices`, off) | recipe 1.1, `time.algorithm` slices (ADR-0041); proposed, off in the app |
| Break to tempo by slices, softer ends | `tg.slicefit/2` | D-70, D-71 B | the same | recipe 1.1 with tail `gap` only; proposed, off in the app. Its repeated tail is research in `sv_dsp`, no recipe value. Since D-73 the stage refuses slices whose fade would reach into the first 10 ms (`slices_attack`) |
| Vintage sampler styles | `tg.vintage/1` | C | `sv_dsp` (`Vintage`) | recipe stage 6 vintage_sampler: SP-1200, MPC60 and S1000 styles (published nominal word length and rate; our own filters; hardware-inspired, D-41); S950 and Amiga refused until a rate is decided (DSP-SPECIFICATIONS §12) |
| Filter | `tg.svf/1` | C (D-69) | `sv_dsp` (`Svf`) | recipe stage 6 filter: trapezoidal state-variable filter, 12 and 24 dB, 20 Hz to 0.45 of the rate (SPEC-SVF-1, ADR-0043) |
| Transient shaper | `tg.transient/1` | C (D-69) | `sv_dsp` (`Transient`) | recipe stage 6 transient_shaper: attack and sustain up to 12 dB, 1 ms look-ahead (SPEC-TRANSIENT-1, ADR-0044) |
| Loudness | `tg.loudness/1` | C | `sv_dsp` (`Loudness`) | **proposed**: BS.1770-4 one or two channels, EBU Tech 3341 within ±0.1 LU; behind `enableProposedMethods` until review |
| Export conversion | `convert()` with `r8brain.24/7.7` and `tg.channels/1` | C | `sv_render` | rate changes between 44.1, 48 and 96 kHz; channel changes still proposed (E-110) |
| Fades | `tg.fade/1` | C | `sv_dsp` | five fade curves (P-3) |
| Zero crossings | `tg.zero-crossing/1` | C | `sv_dsp` | zero-crossing search for snapping |
| Peak normalisation | `tg.normalise.peak/1` | C | `sv_render` | peak normalisation gain |
| Render settings text | `sv-render-settings/1`; `/2` with a loop or root to write | C | `sv_render` | canonical settings text whose SHA-256 is `settingsHash` (C4). Since `render/1.4` the root can be the source's (ADR-0037); the text and method are the same, and without it so is every key |
| Render key digest | `sv-render-key/1` | C (definition now in `sv_contracts`) | `sv_render`, `sv/contracts/Render.h` | the render's file name stem and C6 id |
| Key | `key/0.6.0-proto` (Python default; 0.1.0 to 0.5.0 frozen and selectable) | D | `prototypes/ai-dsp` | key estimate. 0.2.0 fixed F-D1; 0.3.0 part of F-D11 and F-D12; 0.4.0 (`0b10a81`): the first chord decides nothing, relative pairs reported (`relative_ambiguous`). 0.5.0 (`c5a2b24`): full 0.5 s segments only (F-D12) and the scale fit (F-D24, F-D25). Sets: `0.5.0` and `0.6.0` (key/0.5.0 in both). fresh9 was declared used (`a3c0437`), so key/0.5.0 has development evidence only (`b61f5c6`). 0.6.0 (session of 14 December 2026, set `0.7.0`): `scale_ambiguous` when the used pitch classes fit two relative pairs' scales (F-D24) and the one-chord test (F-D12); judged once by fresh11 |
| Key (C++) | `key/0.3.0` (default, E-116), `key/0.2.0`, `key/0.4.0`, `key/0.5.0`, `key/0.6.0` | D | `sv_analysis` (`ml_Key`) | ports, selectable; parity in PORT-VALIDATION.md; called by the app's suggestion pass on the integration branch (D-51): stored as suggestions, never applied (default versions only) |
| Tempo | `tempo/0.6.0-proto` (Python default; 0.1.0 to 0.5.0 frozen and selectable) | D | `prototypes/ai-dsp` | tempo estimate. 0.3.1 fixed F-D20 (E-108); 0.4.0 the sparse-loop test (F-D22); 0.4.1: no tempo from three hits, alternatives of the reported tempo; 0.4.2 (`90297e9`): alignment over the hits; 0.5.0 (`0f201dd`): pads get no tempo (F-D8), strong alignment (F-D22). 0.6.0 (session of 14 December 2026): the phrase-level seam test (F-D22: a loop of 16 beats or more snaps when its seam correlates at least 0.98 with the boundary one phrase earlier). Set `0.6.0` = key/0.5.0, tempo/0.6.0, root-note/0.5.0, octave-check/0.2.0; judged once by fresh10. 0.7.0 (set `0.7.0`): a snap needs the hits' grid phase within 20 ms of the onset latency (F-D28, partly); judged once by fresh11. Python default now `tempo/0.7.0-proto` |
| Tempo (C++) | `tempo/0.4.0` (default, E-116), `tempo/0.3.1`, `tempo/0.2.0`, `tempo/0.4.1`, `tempo/0.4.2`, `tempo/0.5.0`, `tempo/0.6.0`, `tempo/0.7.0` | D | `sv_analysis` (`ml_Tempo`) | ports, selectable; parity in PORT-VALIDATION.md; called by the app's suggestion pass on the integration branch (D-51): stored as suggestions, never applied (default versions only) |
| Pitch track | `pitch-track/0.2.0-proto`; C++ `pitch-track/0.2.0` | D | `prototypes/ai-dsp`; `sv_analysis` (`ml_RootNote`) | f0 track (F-D6 fixed: down to 25 Hz) |
| Polyphony | `polyphony/0.2.0-proto`; C++ `polyphony/0.2.0` | D | `prototypes/ai-dsp`; `sv_analysis` | mono or poly decision, fifth-dyad rule (F-D5 partly fixed) |
| Octave check | `octave-check/0.2.0-proto`; C++ `octave-check/0.2.0` | D | `prototypes/ai-dsp`; `sv_analysis` | octave-error check, `weak_fundamental` flag (F-D4); C++ 0.2.0 called by the app's suggestion pass on the integration branch (D-51): stored as suggestions, never applied |
| Root note | `root-note/0.6.0-proto` (Python default; 0.1.0 to 0.5.0 frozen and selectable); C++ `root-note/0.3.0` (default, E-116), `root-note/0.4.0`, `root-note/0.5.0`, `root-note/0.6.0` | D | `prototypes/ai-dsp`; `sv_analysis` (`ml_RootNote`) | root note. 0.3.0 skips harmonic locks (F-D15); 0.4.0 (`b4c940d`): `octave_candidates` with evidence, no decision changes. 0.5.0 (session of 14 December 2026): candidates also when the note is refused (`atonal`, `not_single_pitch`) for one detuned harmonic series, as evidence only (F-D27). 0.6.0 (set `0.7.0`): a measured pitch that is the 2nd to 5th harmonic of one detuned series is withdrawn (`series_harmonic`, or `octave_ambiguous` for an octave) with the centre's candidates (F-D29); judged once by fresh11 C++ `root-note/0.3.0` called by the app's suggestion pass on the integration branch (D-51): stored as suggestions, never applied. |
| Written-note comparison | `written-compare/0.2.0-proto` | D | `prototypes/ai-dsp` | KI-64: a written octave physically present among the octave candidates (partial at least −30 dB) is `written_octave_supported`; the other naming convention is never chosen this way. Adoption in `Resolve` is a lead decision, pending |
| Classifier | `classifier/0.1.0-proto` | D | `prototypes/ai-dsp` | baseline classifier (evaluation machinery only) |
| DSP features | `dsp-features/0.1.0-proto` | D | `prototypes/ai-dsp` | the classifier's feature vector |
| Fingerprint | `fingerprint/0.1-proto` | E | `prototypes/similarity`; `sv_similarity` (`Fingerprint.h`) | fine-structure fingerprint for near duplicates; C++ bit-exact with Python |
| Fingerprint summary | `fp-summary/0.1-proto`; C++ port with a Python parity fixture | E | `prototypes/similarity` (`fingerprint.METHOD_SUMMARY`); `sv_similarity` | summary vector for candidate search; on the integration branch (D-51) computed by the app's similarity indexer and kept in the similarity cache |
| Similarity cache format | `similarity-cache/1` (file format SVFP 1) | E | `sv_similarity_service` | per-sound fingerprints and summaries in the cache folder (derived data, rebuilt if deleted; owner question Q56) |
| Fingerprint baseline | `fingerprint-philips/0.1-proto` | E | `prototypes/similarity` | band-difference baseline, for comparison only; never stored |
| Pitch variants | `pitch-variant/0.1-proto` | E | `prototypes/similarity` (`pitch_variants.py`); `sv_similarity` (`PitchVariant.h`, r8brain or polyphase restoration) | pair suggestions of their own kind `pitch_variant` (score, shift, likely mode); never grouped; the kind waits for the owner's decision 7 |
| Pitch variants, resampling | `r8brain.24/7.7, unfused` | E | `sv_similarity` (`Restore.cpp`), `PitchResult::resampling` | provenance of the scores calculated on request since 31 December 2026 (ADR-0045); none was ever stored |
| Pitch-invariant summary | `pitch-invariant-summary/0.1-proto` | E | `prototypes/similarity` (`pitch_invariant.py`); `sv_similarity` (`PitchInvariant.h`) | 160-d candidate vectors for pitch variants; C++ and Python bit-identical on the tested items; recall@10 0.85 on generated splits (vs 0.41–0.46 for `fp-summary`); `feature_vectors` mode `pitch_invariant` if adopted |
| Near duplicates | `near-duplicate/0.1-proto` | E | `prototypes/similarity`; `sv_similarity` (`NearDuplicates.h`, `Kinds.h`) | near-duplicate verification and grouping; label "Near duplicate" (D-43); shown in the app's Similar tab, experimental (D-51; precision 0.238 on generated tonal one-shots, Q50); `near-duplicate/0.2` proposed (duration-consistency gate), to be judged on fresh seeds (rule 13) before it reaches the app |
| Near duplicates | `near-duplicate/0.2-proto` | E | `prototypes/similarity` (`NEAR-DUPLICATE-0.2-PROTOCOL.md`, `eval_near_duplicates_v02.py`); `sv_similarity` (`NearDuplicates.h` duration gate, evaluation only) | **Evaluation only; not used by the app; 0.1 stays (lead, 22 Dec).** Duration gate (minRatio 0.70, slack 0.15 s) frozen on DEV seed 201 before the fresh sets were run once (rule 13). Generated audio only, not real-world accuracy: F1 medium FP 242 to 103, recall 0.9627 to 0.9618; F2 tonal one-shots precision 0.247 to 0.396, recall 1.000. Adoption waits for the independent review of RESULTS.md section 7 |
| Pitch variants | `pitch-variant/0.2-proto` | E | `sv_similarity`, `sv_similarity_service` (`LibrarySimilarity`), Similar tab | Used by the app since E-app2 (`2c885e5b`): "Repitched copy" and "Same sound, other note" for the selected sample (D-44, D-45); computed on a worker, never stored or grouped; labelled experimental; no approved design (deviation SIM-2, E-Q2) |
| Vector index | `ann-index/ivfpq-0.1-proto` | E | `prototypes/similarity`; `sv_similarity` (`VectorIndex.h`) | IVF-PQ index with exact re-ranking (back end decided after a reference-Mac benchmark) |
| Vector index | `ann-index/ivfflat-f16-0.1-proto` | E | `sv_similarity` (`IvfFlat.h`); `prototypes/similarity` | IVF-Flat (float16 list copy, exact scores) |
| Exact search | `ann-index/bruteforce-f16-0.1-proto` | E | `sv_similarity` (`VectorIndex.h`); `prototypes/similarity` | exact float16 search |
| Vector index | `ann-index/hnsw-f16-0.1-proto` | E | `sv_similarity` (`Hnsw.h`) | own HNSW written from the published algorithm, for the trade-off study only (E `fe55d24`); not a production choice; 100k sandbox comparison in E `500b3fa` (recall@10 0.938/0.969/0.983 at ef 64/128/256; insert 6.3 ms, over the 1 ms draft budget) |
| Mock embedding (tests only) | model `sv-mock-embedding` `1.0`, preprocessing `mock-preproc-1` | E | `MockEmbedding.h`, `prototypes/similarity/mock_embedding.py` | deterministic C2 vectors for tests; never installed or shipped |
| Embedding export (tool) | `export-embeddings/0.1-proto` | E | `prototypes/similarity/export_embeddings.py` | reads a copy of a schema-11 database; runs on the owner's library only with his permission |
| Naming template | `naming-template/1.0` | F | `sv_export` | template grammar and filters for export names |
| ~~Export names~~ | ~~`export-names/1.0`~~ | F | — | **withdrawn**: Stream F confirmed it was only a proposed name, never in code. The name pipeline is covered by `naming-template/1.0` and ADR-0027 with Stream F |
| Export manifest | `export-manifest/1.1` (E-107; 1.0 lacked `source_format`, `output_format`, `programs`, `source_pcm_hash`) | F | `sv_export` | the manifest written with an export |
| SFZ program | `program-sfz/0.1` | F | `sv_export` (`Programs`) | SFZ programs for an export |
| Decent Sampler program | `program-dspreset/0.1` | F | `sv_export` (`Programs`) | `.dspreset` programs for an export |
| Pack QA | `pack-qa/0.2` | F | `sv_export` (`PackQa`) | read-only checks of plans and written packs (integrity, targets, metadata, Phase 1 content measurements); mixed sample rates are an error only when the target's `audio.uniform_sample_rate` fact is verified, otherwise a warning (Review 02, F `4fd501d`); content thresholds wait for the owner |
| Kit | `kit/0.1` | F | `sv_export` (`Kit`) | kit data model (pads on MIDI notes, layers over velocity ranges, optional round-robin) and its `KitIssue` codes; programs written as SFZ or Decent Sampler (F `d1d90d6`); engine only, no GUI |
| Device profile | `export-profile/<id>/0.2` | F | `schema/export-profiles/` | akai-mpc-standalone, polyend-tracker, dirtywave-m8, ableton-push-3, roland-p-6, roland-mc-707-mc-101: manifest written beside the pack, not inside (Review 02, F `cdf2e25`); channels kept unless a verified fact says otherwise. generic-folder, sfz and decent-sampler stay `0.1`. Every device fact still to verify; every compatibility status `untested` |
| Render cache | `render-cache/1.0` | F | contract C6 | cache keys, areas and layout |
| Embedding | `embedding/<model>/…` | D | `sv_ml` | one row per model, each with its validation report before any accuracy claim (none yet) |

## Format versions (documents and stored definitions, not methods)

These version a document or a stored definition rather than a method's output. A reader refuses a newer
version than it knows.

| Format | Version | Stream | Where | Notes |
|---|---|---|---|---|
| Collections contract | `collections/1.0` | B | `sv/contracts/Collections.h` (C3) | read-only view of the organisation tree |
| Organisation backup | `organisation-backup/1.0` | B | `sv_virtual` `Backup.h`; constants in `sv/contracts/OrganisationBackup.h` (C7) | `format` `sonic-vault/organisation-backup`, `version` `"1.0"` |
| Smart query | `SmartQuery` v1 (`smartQueryVersion = 1`) | B | `sv_search` `SmartQuery.h` | JSON in `saved_queries.query_json`; Phase 1's `{"text": …}` without a version reads as v1 |
| Organisation change | `organisation-change` v1 | B | `sv_virtual` `ChangeSet` | `format` `sonic-vault/organisation-change`, `version` 1; undo records, for the F-06 journal |
| IVF-PQ index file | `SVIP` v1 | E | `sv_similarity` `IndexFile.cpp` | little-endian, xxh3-128 checksum, refuses other vectors; a cache, rebuilt rather than migrated |
| IVF-Flat index file | `SVIF` v1 | E | `sv_similarity` `IvfFlat.cpp` | the same rules; vectors stay in the vector file |
| HNSW index file | `SVHN` v1 | E | `sv_similarity` `Hnsw.cpp` | xxh3-128 checksum, rows inside, level-generator state saved; a cache, rebuilt rather than migrated |
| Generated vectors | `sv-e-cpp-space/1` | E | `sv_similarity_bench generate` | the clustered model of `vectors.py` ported to C++; development and the reference-Mac part A only |
| Vector store file | `SVVS` v1 | E | `sv_similarity` `VectorStore.h/.cpp` | float16 rows and ids, xxh3-128 checksum; a cache |
| Benchmark vectors | `sv-e-bench-vectors/1` | E | `prototypes/similarity/vectors.py` | development only |
| Pitch-candidate pool | `sv-e-pitch-pool/2` (replaces /1; adds related recall); pairs `sv-e-pitch-pairs/1` | E | `prototypes/similarity/export_pitch_pool.py`; read by `sv_similarity_bench pitchinv` | generated data, development only |
| Render-cache index | `render-cache-index/2` | F | `sv_export` `RenderCache` | the store's own snapshot and journal |
| Export staging marker | `sv-export-staging/1` | F | `sv_export` | marks a staging folder as an export's own |
| Export settings and report | `export-settings/1`, `export-report/1` | F | `export_jobs.settings_json`, `report_json` | stored with each export job |
| Evaluation instrument (test tree only) | `tg.eval.lsd/1` | C | `tests/streams/editor/eval/` | independent log-spectral distance for S-5 (E-103); not a product method |
| Export profile document | `export-profile/1.0` | F | `schema/export-profiles/*.json` (`format` member) | the profile file format; each profile also has its own version (method row above) |
| Integration contracts | see [INTEGRATION-CONTRACTS.md](../architecture/INTEGRATION-CONTRACTS.md) | lead | `modules/sv_contracts` | `pcm-access/1.1`, `embedding/1.1`, `render/1.1`, `provenance/1.0`; C3, C6 and C7 as above |

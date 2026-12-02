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
| Name parser | `name-parser/1.4` | `sv_library` | evidence from names and folders (SV-R34, SV-R41) |
| Filename stage | `filename/1.4` | `sv_library` | the classification pass's stage version |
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
| Renderer | `0.1.0` (`renderer`) | C | `sv_render` | part of every render key (C4); stages 1, 2, 4, 7 (points), 8, 9, 10 (peak); others refused |
| Fades | `tg.fade/1` | C | `sv_dsp` | five fade curves (P-3) |
| Zero crossings | `tg.zero-crossing/1` | C | `sv_dsp` | zero-crossing search for snapping |
| Peak normalisation | `tg.normalise.peak/1` | C | `sv_render` | peak normalisation gain |
| Render settings text | `sv-render-settings/1` | C | `sv_render` | canonical settings text whose SHA-256 is `settingsHash` (C4) |
| Render key digest | `sv-render-key/1` | C (definition now in `sv_contracts`) | `sv_render`, `sv/contracts/Render.h` | the render's file name stem and C6 id |
| Key | `key/0.1.0-proto` | D | `prototypes/ai-dsp` | key estimate (finding F-D1 open) |
| Tempo | `tempo/0.1.0-proto` | D | `prototypes/ai-dsp` | tempo estimate (finding F-D2 open) |
| Pitch track | `pitch-track/0.1.0-proto` | D | `prototypes/ai-dsp` | f0 track (finding F-D3 open) |
| Polyphony | `polyphony/0.1.0-proto` | D | `prototypes/ai-dsp` | mono or poly decision |
| Octave check | `octave-check/0.1.0-proto` | D | `prototypes/ai-dsp` | octave-error check of a pitch |
| Root note | `root-note/0.1.0-proto` | D | `prototypes/ai-dsp` | root note (findings F-D4 to F-D6) |
| Classifier | `classifier/0.1.0-proto` | D | `prototypes/ai-dsp` | baseline classifier (evaluation machinery only) |
| DSP features | `dsp-features/0.1.0-proto` | D | `prototypes/ai-dsp` | the classifier's feature vector |
| Fingerprint | `fingerprint/0.1-proto` | E | `prototypes/similarity` | fine-structure fingerprint for near duplicates |
| Fingerprint summary | `fp-summary/0.1-proto` | E | `prototypes/similarity` | summary vector for candidate search |
| Near duplicates | `near-duplicate/0.1-proto` | E | `prototypes/similarity` | near-duplicate verification and grouping (shown as Similar only) |
| Vector index | `ann-index/ivfpq-0.1-proto` | E | `prototypes/similarity` | IVF-PQ index with exact re-ranking (back end decided after a reference-Mac benchmark) |
| Naming template | `naming-template/1.0` | F | `sv_export` | template grammar and filters for export names |
| Export names | `export-names/1.0` | F | `sv_export` | the name pipeline (NFC, per-file-system rules, collisions). Named in F's report; the string is not in the branch's code at `e317b98`, to confirm with Stream F |
| Export manifest | `export-manifest/1.0` | F | `sv_export` | the manifest written with an export |
| Device profile | `export-profile/<id>/0.1` | F | `schema/export-profiles/` | one row per profile when integrated; nine drafts, every device fact to verify |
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
| Export profile document | `export-profile/1.0` | F | `schema/export-profiles/*.json` (`format` member) | the profile file format; each profile also has its own version (method row above) |
| Integration contracts | see [INTEGRATION-CONTRACTS.md](../architecture/INTEGRATION-CONTRACTS.md) | lead | `modules/sv_contracts` | `pcm-access/1.1`, `embedding/1.1`, `render/1.1`, `provenance/1.0`; C3, C6 and C7 as above |

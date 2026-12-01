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

## Planned by stream (names provisional until integrated)

| Method | Stream | Notes |
|---|---|---|
| `recipe/1.0.0` | C | recipe schema version (doc 09) |
| `renderer/…` | C | part of the render key (contract C4) |
| `key/…`, `tempo/…`, `octave-check/…`, `classifier/…`, `embedding/<model>/…` | D | each with its validation report before any accuracy claim |
| `fingerprint/…`, `near-duplicate/…`, `ann-index/…` | E | |
| `export-profile/<device>/…` | F | per device profile |

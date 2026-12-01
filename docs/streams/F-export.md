# Stream F — Sample-pack creation and export

**Branch:** `phase-6/export` (from `develop`; PR into `develop`). **Owns:** `modules/sv_export/`, `prototypes/export/`, `docs/research/export/`, `schema/export-profiles/`, `schema/proposed/F-*`, `tests/streams/export*`, this file. **Started as:** architecture and isolated prototypes.

## Scope (the owner's list)
Sample-pack construction; batch renaming; folder hierarchy export; ZIP export; uncompressed folder export; virtual sample rendering; hardware sampler export profiles; MPC-compatible workflows; drag and drop into DAWs; rendered-audio cache management.

## Rules specific to this stream
Production integration waits for B (collections, C3) and C (rendering, C4): use their mocks. Exports never write inside a library (only `sv_files` may, and only on confirmation). Device profiles are documented from vendor documentation; "compatible" is claimed only after the owner tests on the device or vendor software (Phase 6 exit). Licences first for any ZIP or format library.

## Acceptance criteria (draft, for review)
Architecture document; naming-template engine with collision handling and invalid-character rules per file system; folder and ZIP export with manifests and failure injection (partial writes cleaned up, nothing overwritten without confirmation); render-cache design (contract C6); device profile research notes; DAW drag matrix (SV-R09) plan.

## Integration dependencies
C3 from B, C4 from C. Provides C6 (render cache) to C.

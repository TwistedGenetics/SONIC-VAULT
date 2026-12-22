# SV-ENG-002: a converted, unedited sample loses its own loop and root

Implementation-reported, Linux cloud workspace. Branch `integration-work/fix-F2` from the D-57 merge (`56018222`).

## Symptom
A pack export that changes a sample's rate or bit depth writes a file without the loop and root note the original
file holds, and says nothing. A sample that is copied unchanged keeps them.

## Cause
`renderToCache` (`modules/sv_export/src/Rendering.cpp`) gives the renderer's `convert()` the decoded audio only; the
source's `smpl` chunk was read by the scanner and used nowhere in an export.

## Change
- **What is carried:** from the file's own first `smpl` chunk: the first loop with its type (forward, alternating,
  backward) and play count, and the note with its pitch fraction, as the file states them, note 0 included. The loop is
  mapped to the output's rate, first and last frame included. Never a value from the library, the file's name or analysis.
- **"Root not stated"** (the `SVNR` mark of SV-ENG-001) stays marked.
- **Left out, and said** in the report for that file, the manifest (an issue `loop-left-out` of that item; the manifest's
  schema is unchanged), the job's record (`file_notes`) and
  under the file on the report sheet: "The original has 2 loops; only the first was written."; "The original's loop lies
  outside its audio, so it was not written."; "The original has 2 loops; none was written: the first lies outside its
  audio." If the first loop is bad, the second is not put in its place.
- **Not carried** (known limitations): the `acid` tempo; a root stated only in an `acid` or `inst` chunk; a loop's
  sub-frame fraction; the chunk's maker and SMPTE fields.
- **Copies** are untouched, byte for byte. **Edited sounds** still state their recipe, not their source's chunk.
- **Cached conversions:** the mechanism of SV-ENG-001. The chunk is part of the settings hash only when there is something to
  write, so an earlier conversion of such a file is not served for it, and every other key is unchanged. The settings text
  of a file *with* a loop or root gained the type, play count and pitch fraction, so renders made by a build between
  SV-ENG-001 and this one are made once more. No schema change; the dither does not depend on it.
- **Contracts (additive):** `SampleMetadata` has `loopType`, `playCount` and `pitchFraction` (`pingPong` is gone);
  `PcmSource::sampleChunk()` in C1, none by default, so no caller of the export has to remember it.

## Points to know
- **22.05 kHz:** the converter offers 44.1, 48 and 96 kHz only as output, so an export *to* 22.05 kHz is refused with its
  reason, as before. Tested as a refusal; 22.05 kHz is tested as a source.
- **A loop end one frame past the audio** (some programs write the end that way) counts as outside: not written, and said.

## Tests
Two new cases, tag `[source]`, in `tests/integration/export-contracts/test_export_service.cpp`. Files are read by the
independent Python reader; expected frames were worked out by hand; clicks on the loop's first and last frame confirm them.
1. 14 source files exported through `ExportService`, 24-bit 44.1 kHz to 48 kHz 16-bit and to 16-bit: forward, alternating,
   backward, whole file, play count 3, two loops, a loop one frame past the end, a loop whose end is before its start, two
   loops with a bad first one, root only (with a pitch fraction), note 0, marked with a loop, marked with a bad loop, and no
   chunk. For each: the file, the item's notes, the manifest and the job's record. The manifest also passes the independent
   validator and its JSON schema. An edited sound of a looped source states nothing of that source.
2. 22.05 to 44.1 kHz, 96 to 48 kHz; to 22.05 kHz refused; a copy byte for byte; with dither, the file with the chunk is
   the file without plus the chunk; an earlier build's conversion is replaced for the looped file and still used for the
   plain one; the note is still given when the conversion comes from the cache.
The library is hashed before and after both.

| Commit | Run | Result |
|---|---|---|
| `2cf42830` | export, integration, contract, reader and renderer tests | 235: 233 passed, 2 skipped (they need a real read-only folder and a small real volume) |

First run: 1 failure. The validator refused a new `notes` field on manifest items, so a loop left out is now one of the
manifest's existing issues. The whole gui suite was not run on this branch.

## Not verified
Any real sampler; files from real sample libraries (the test files' chunks are written number by number in the test);
macOS and Windows; the report sheet's new lines have not been looked at on screen; DSP-Lab.

## Owner retest
1. Take a WAV that has a loop in your sampler, and add its folder to the library.
2. Export it in a pack that changes the rate or bit depth (for example 48 kHz, 16-bit).
3. Load the exported file: the loop and root note should be there. If the original had several loops, the export report says
   that only the first was written.

# ADR-0045: One arithmetic for the resampler, and renderer identity 0.3.1 for what it touches

**Status:** Proposed, 31 December 2026 (D-73, SV-ENG-053, Review 12 ruling 1). The criteria at the end were committed before the code.
**Review 13, ruling 1 (31 December 2026):** accepted for the next diagnostic Mac candidate only, on condition of a check on the platform. **SV-ENG-053 is open until real Apple Silicon has run it.** The literal K5 (part of R13) was not met: lines of
`sv_render` that name the renderer in a key changed. A narrow exception was given for those lines; its sound hashes are equal. This ADR stays Proposed until the owner approves it.

## Context
r8brain is header code. Three modules compile it: `sv_render` with `-ffp-contract=off`, `sv_engine` and `sv_similarity` without. The linker keeps **one** copy of each function. In the app that is the copy of `sv_engine`, so on
Apple Silicon Repitch probably runs with fused arithmetic, although the renderer has the flag ([D71-A](../research/editor/D71-A.md)). After the repair a Mac can give other last bits, and after a Repitch Classic Akai can take other joins.

**Where identity is kept today** (read in the code at `6e8c568f`):

| What | Where | Holds the renderer version? |
|---|---|---|
| Render key (C4), file name of a stored render | `contracts::RenderKey`, made only by `FileRenderer::keyFor` and `conversionKeyFor` | yes, one of its four fields |
| Render store: export, packs (C6) | `RenderCache`, index file and `cache_entries.algo_version` | yes, in every entry |
| Edited sounds in the lists: waveform and audition | memory only; the key is the digest of the render key | yes, through the digest; gone when the app closes |
| WAV dragged out of the editor | folder `Dragged Audio`, one folder per recipe; a file already there is never overwritten, the new one goes beside it | no, and not needed |
| Exported files and packs | the user's folders | no |
| Saved recipe | `engine.render_version` and `algorithms.resampler`, both inside the recipe's hash, and that hash seeds the dither | its own field, written once |
| Preview clips of originals at the device's rate | memory only (`ClipLoader`) | no |
| Feature vectors, fingerprints, near-duplicate pairs | database and similarity cache, with their own method names | no; they do not use r8brain |
| "Repitched copy" and "Same sound, other note" | calculated on request, never stored | no; they use r8brain |

r8brain is the only arithmetic that a flagged and an unflagged file share: read with `nm` over all objects of the library build, the other shared functions copy or free memory.

## Decision
1. **One rule.** `sv_tp_r8brain` itself carries the option. Whoever links it gets it and cannot forget it. For Visual Studio the option is `/fp:precise`, written out. It is already the default, so nothing changes there.
2. **Similarity: only the resampling.** The one call moves to a file of its own (`Restore.cpp`), in a target of its own. The other files of `sv_similarity` keep their options. With the rule on the whole module, the arithmetic of
   stored vectors and fingerprints would change on a Mac under the same method name, and the library would have to be analysed again.
3. **New identity `0.3.1`, only where r8brain runs:** a recipe whose pitch ratio is not 1, and a conversion that changes the sample rate. Every other render keeps `0.3.0`: its bytes do not change, and its stored results stay valid.
   The version in a key is therefore **the oldest renderer that gives these bytes**.
4. **Saved recipes do not change**: not their text, not their hash, not `render_version` (0.3.0: which definition, not which last bits). New recipes are written as before, so an older app opens them too, and the dither stays.
5. **Old renders stay.** Nothing is deleted, renamed or overwritten because of the version. An entry that says 0.3.0 for a recipe with Repitch, or for a change of rate, is the older renderer's output. `RenderCache::otherVersions(key)`
   finds it beside the new one. It is never served for the new key. The disposable area keeps its size limit as before; the kept area, exports and dragged files are never touched.
6. **Making it again is an act of the user:** the next export or drag makes a new file, by the existing rules for a file of the same name.
7. **No new database version** (14 stays), no migration, no analysis started. No text or picture in the window changes: refusals still name renderer 0.3.0.
8. **Similarity scores:** stored ones are untouched and unchanged. Scores of the two pitch relations come from the new arithmetic from now on; the result names it (`resampling`). None was ever stored, so there is no old one to mark.

## Limits
- **The older Mac bytes cannot be made again** by this version. What exists stays. Under emulation the two differ after Repitch by at most -262 dB of full scale, but with Revised behind it by up to -6.7 dB where a join moved.
- One flag does not make systems equal. sin, cos and exp of the system still shape r8brain's filters, and MP3 and Vorbis decoders are calculated. **No promise of equal bytes across systems.**
- On Linux and Windows the bytes stay, yet Repitch renders get the new key too: one identity, the same on every system. Cost: each is made once more.
- An older app beside this one shares the store and uses only its own keys.

## Alternatives
- *0.3.1 for every render:* simple, but it makes every stored render invalid for no change of a byte. Review 12 rules out wholesale invalidation.
- *A new resampler name in recipes:* changes recipe hashes and the dither, and older apps would refuse new recipes.
- *Link the renderer first:* depends on each linker; the fault would come back unseen.
- *A library of its own that alone compiles r8brain:* also right, with a larger change in three modules. The check of criterion R2 gives the same safety.

## Criteria (fixed before the code)
| # | Criterion | Limit |
|---|---|---|
| R1 | Before the repair a test fails and names the files that compile r8brain without the flag | fails, names `sv_engine` and `sv_similarity` |
| R2 | After it, every compile command that can see r8brain, in app, tools and tests, ends with contraction off | all; also for a consumer added later |
| R3 | In the link of the app and of the test programs, every kept r8brain function comes from a file with the flag | all |
| R4 | Files of `sv_similarity` other than `Restore.cpp` have the same options as before | equal |
| R5 | 39 golden and 12 near-tie values; the 18 render hashes of `render_golden.json` | unchanged, no recorded value edited |
| R6 | 72 chain values from a program linked with the app's own list of libraries in the app's order | 72 of 72 |
| R7 | Key without Repitch and without a change of rate | the same digest as before |
| R8 | Key with either | another digest; with 0.3.0 put in its place, the old digest |
| R9 | A store with 0.3.0 entries in both areas, opened and used by the new version | old files and entries there, byte for byte; never served for a new key; found by `otherVersions` |
| R10 | Saved recipes with Repitch, and with Repitch and Akai | open; same text and hash; render |
| R11 | Export, drag-out and preview of the same edit | the same sound; an older file is not overwritten |
| R12 | Database | version 14, no row changed by opening |
| R13 | K1 to K5 of AKAI-CHAIN-CRITERIA-1 over the 542 sounds, arm64 under emulation included | as written there; **K3 stays FAIL until that run passes** |

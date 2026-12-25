# Integration test "Similarity" (D and E), 14 December 2026

Row "Similarity" of [INTEGRATION-TESTS.md](../INTEGRATION-TESTS.md) (D-48): *D's embedding provider feeds E's
index: C2 1.2 identity (`inputHash`, decoder, region) round-trips through storage; pair decisions survive a
decoder change only under D-46's rule.* Written by Stream E on the local branch `integration-work/E`, cut from
the integration head `bacfcae` (develop plus all six streams plus migrations 0009 to 0012); not pushed, the
lead merges it.

## What runs

`tests/integration/similarity_c2_storage_and_keep.cpp`, executable `sv_tests_similarity_integration`
(`tests/integration/similarity_integration.cmake`, included through the one-line hook
`tests/streams/similarity_integration.cmake`, so no lead-owned file is edited; remove the hook if the lead adds a
glob for `tests/integration/*.cmake`). ctest names start with `integration similarity:`; label `integration`.

**Components, all real, none mocked:**
- **D:** `sv::ml::testing::BandEnergyProvider`, C2 `embedding/1.2`: D's only C2 implementation today, a
  deterministic reference provider for tests (no production model is chosen yet, D-13).
- **C:** `sv::render::pcmHash`, C1's canonical PCM hash (`sv-pcm-f32le/1`), for the inputs' identity.
- **E:** `EmbeddingCatalog` (one item per input, `sameInput`), `keep::preview / apply / undo`
  (`keep-decisions/0.1-proto`, D-46).
- **Lead / sv_db:** `openLibraryDatabase` on a new file, migrated to **schema 12**; migration 0010's
  `ml_models.state`; migration 0011's `embeddings`, `near_duplicate_decisions`, `decision_keep_runs` and
  `decision_keep_items` with their triggers.

**Inputs:** synthetic mono audio at 44.1 kHz (a decaying tone with a fifth, a noise burst, a 55 Hz bass),
generated in the test. Nothing outside a temporary folder.

## Cases and pass conditions

1. **C2 identity through storage.** Embeddings of the tone (decoder `dr_wav/0.14.7`), the noise
   (`dr_flac/0.12.42`), a region of the tone (frames 4,410 to 26,460) and the tone again from another decoder
   (`dr_mp3/0.6.40`, the same PCM).
   - The catalogue gives three items: the second decoder is the same input (`sameInput`), recorded as
     `decoderDiffers`; the region is another input.
   - Stored in `embeddings` (catalogue id = row id, float32 values) for a model in state `verified`, then
     read back with `inputHash` rebuilt as the `embedding_samples` view does.
   - **Pass:** for every item, the read-back embedding has the same `inputHash`, `decoder` and `region`,
     `sameInput` and `comparable` hold, the values are identical bit for bit, the catalogue finds it, and a
     catalogue rebuilt from storage gives the same ids. The same input stored twice is refused (UNIQUE), so is
     a model not in state `verified`; `integrity_check` and `foreign_key_check` are clean.
2. **Decisions across a decoder change (D-46).** A "not a duplicate" decision between the tone and the bass.
   - *Frames bit-identical* (a stand-in for a new hash method; evidence computed by applying the old method
     to the new decode): kept only after confirmation (`not_confirmed` first); recorded as a new decision with
     `carried_from`, the old one not ended; the run and its items recorded and linked; previewing again lists
     nothing; deleting the audit trail or a decision is refused; undo ends exactly the recorded row with
     `undone`, and the run cannot move back.
   - *The decoder's output changed* (one sample, one ulp): review `earlier_decoding`, nothing recorded; the
     database refuses turning that item into a keep.
   - *The file's bytes changed since the decode:* review `identity_unverified`; *the library changed since the
     preview:* `stale_preview`, nothing recorded.
   - **Pass:** each outcome as stated; `integrity_check` clean.

## Result

**PASS, 2 of 2** (14 December 2026, 12:55 UTC; the lead's FIFO slot, high lane).
- **Environment:** Linux cloud workspace, x86-64, 2 vCPU, GCC 13.3, RelWithDebInfo, system SQLite 3.45 (CI
  uses the pinned 3.50.4); `/home/claude/lead/svbuild.sh <int-E> libs`, then
  `svtest.sh <int-E> libs -R "integration similarity"`.
- **Code:** the integration head `bacfcae` plus this commit (the test, its cmake include and hook, this record).
- **Results** (ctest, JUnit in `build/local-libs/junit.xml`):

| Test case | Result | Time |
|---|---|---|
| D's C2 1.2 embeddings keep their identity through E's catalogue and migration 0011 | pass | 0.09 s |
| Pair decisions survive a decoder change only under D-46's rule (three sections: frames identical; decoder output changed; bytes or library changed) | pass | 0.21 s |

- **The first build failed in this test only** (it included `tests/unit/TestSupport.h`, which needs
  `sv_platform`); everything else on the integration branch built. Fixed with a local temporary-folder helper.
- **Not covered here:** Windows and macOS (CI is the authority there once the lead merges this); a production
  embedding model (D-13); the scanner hook that will produce the successions (Stream A). The decoder change
  is simulated from synthetic decodes: the frames-identical case uses a test-only stand-in for a later PCM hash
  method, with the evidence computed the way the rule requires (the old method over the new decode).


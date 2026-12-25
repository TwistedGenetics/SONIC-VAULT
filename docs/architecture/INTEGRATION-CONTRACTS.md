# Integration contracts between streams

Each contract lets a dependent stream build and test against an interface and a mock before the real implementation exists.

- **Headers.** Every contract is a header in the lead-owned, header-only module [`modules/sv_contracts/`](../../modules/sv_contracts/include/sv/contracts/) (namespace `sv::contracts`, CMake target `sv_contracts`, which depends on `sv_core` only). The header is authoritative: its comments state every guarantee and error code. This page summarises them and records their history.
- **Results.** Every contract returns `sv::Result<T>` or `sv::Result<void>` with `sv::Error { code, message }` from [`sv/core/Result.h`](../../modules/sv_core/include/sv/core/Result.h). No exceptions cross a module boundary; codes are `lower_snake_case`.
- **Versions.** Contracts are versioned as `name/MAJOR.MINOR`, and each header carries its version as a constant.
- **Changes.** The providing stream proposes a change in its stream report; the consuming streams review it; the lead edits the header. A change that breaks a consumer or changes the meaning of a stored value is a MAJOR bump, approved by the lead after the consumers' review. An addition is a MINOR bump.
- **First publication (2 December 2026, branch `lead/contracts-1`).** The shapes first published on this page were starting points: no code on `develop` implemented them, and no value was stored under them. Where the first header differs from its starting point, the version takes a MINOR bump, not a MAJOR one, so that streams which built against the published text see the change. From now on the MAJOR rule above applies.
- **Mocks and fixtures** are synthetic. No commercial or owner material is used. Streams adapt their local mirrors with aliases (`using CollectionStore = sv::contracts::CollectionStore;`), and do not fork a contract.

| Contract | Header | Version | Provider | Consumers |
|---|---|---|---|---|
| C1 PCM access | `PcmAccess.h`; implementation `sv/audio_io/PcmReader.h` | `pcm-access/1.2` | lead (`sv_audio_io`) | C, D, E, F |
| C2 Embeddings | `Embedding.h` | `embedding/1.2` | D (`sv_ml`) | E, search |
| C3 Collections | `Collections.h` | `collections/1.1` | B (`sv_virtual`) | F, GUI |
| C4 Rendering | `Render.h` | `render/1.4` | C (`sv_render`) | F, audition |
| C5 Provenance | `Provenance.h` | `provenance/1.0` | lead (Phase 1) | D, E, B |
| C6 Rendered-audio cache | `RenderCache.h` | `render-cache/1.0` | F (`sv_export`) | C, F, drag-out |
| C7 Organisation backup | `OrganisationBackup.h` | `organisation-backup/1.0` | B (`sv_virtual`) | lead, F |

Tests: `sv_tests_contracts` (`tests/contracts/`) compiles each header alone, checks each interface's shape, and runs one case per contract against a trivial mock.

## Identity hashes (used by C1, C2, C4, C6)

Both are xxh3-128, written as **hash text**: `xxh3-128:` followed by 32 lower-case hex digits (the canonical, big-endian digest).
- **`contentHash`** is the hash of the file's bytes (`sample_files.content_hash`).
- **`pcmHash`** is the hash of the canonical PCM, method `sv-pcm-f32le/1` (`sample_files.audio_hash`). It covers the header `sv-pcm-f32le/1:<rate>:<channels>`, then every decoded frame, interleaved, as float32 little-endian.

The text form is the one the recipe schema already uses for `source.audio_hash`. Formats that store bare hex keep it, and convert at the boundary with `hashHexOf()` and `hashText()`. Examples are organisation backups and export manifests.

A metadata-only change to a file changes `contentHash` but not `pcmHash`. A different decoder output changes `pcmHash`.

## C1: PCM access for precise editing

Version **`pcm-access/1.2`**. Provider: the lead (`sv_audio_io`). Consumers: C, D, E, F.

- **Interface.** `PcmSource` has `info()`, returning `PcmInfo { channels, sampleRate, frames, contentHash, pcmHash }`, and `read (start, count, float* const* channels) const`. `read` returns exact frames as float32 per channel, bit for bit as a sequential decode produces them. It returns `min(count, frames - start)` frames.
- **Addition of 22 December 2026 (SV-ENG-002; the version string is the lead's to change):** `sampleChunk()` returns the source file's own `smpl` chunk as stated and unchecked (`SourceSampleChunk`), none by default.
- **Errors.** `read_range`, `read_error`, `source_changed`.
  - On macOS and Linux another program can change a file while a reader holds it. The next read notices the changed size or modification time and returns `source_changed`.
  - On Windows the decoders open files with `_wfopen_s`, which shares no access. While a reader holds a file, other programs cannot write to it, so `source_changed` does not occur. This was found by the first Windows CI run of PR #3; the test pins both behaviours.
  - A reader that keeps the decoded frames in memory never reads the file again.
- **Rules.**
  - A source never uses the waveform overview cache, and never writes.
  - `read()` is thread-safe per instance, and is not for the audio thread.
  - The header includes no file-system header, so the pure render core may use it.
- **Implementation.** `sv::audio::PcmReader::open (path, options)`:
  - **Open.** It reads the file once for `contentHash`, and decodes it once (the scanner's decoders and checks) for `frames` and `pcmHash`.
  - **Exact seek.** For uncompressed, float, A-law and mu-law WAV and AIFF, and for FLAC, reads seek exactly.
  - **Other decoders.** They keep the decoded PCM in memory, within a budget of 64 MiB by default.
  - **Fallback.** Beyond the budget, a backward jump reopens the file and decodes forward from the start.
  - **Tested** against analytically known samples, and against the scanner's `content_hash`, `audio_hash` and `frames` for the same files.

**Changes from 1.1** (Review 02, E-116): `PcmInfo` gains `decoder`, the decoder and its version that produced the frames (for example `dr_wav/0.14.7`, as the scanner records it), empty only for a source with no file decoder. `PcmReader` fills it. Additive: 1.1 sources compile unchanged and report an empty decoder.

**Changes from 1.0** (asked for by C, D and E):
- `PcmInfo` carries `pcmHash` as well as `contentHash`, and both are defined as hash text.
- The interface is the abstract `PcmSource`, which C's renderer and in-memory sources also implement. `PcmReader` is its file-backed implementation.
- `read` is `const` and returns frames read.

## C2: Features and embeddings

Version **`embedding/1.2`**. Provider: Stream D. Consumers: Stream E, the search engine.

- **Interface.** Stream D's shape:
  - `ModelId { name, version, weightsSha256 }`;
  - `Embedding { model, values, inputHash }`;
  - `EmbeddingProvider` with `dimension()`, `model()`, `preprocessingVersion()` and `embed (PcmInfo, channels, frames)`.
- **Errors.** `invalid_input`, `non_finite_input`, `silent_input`, `too_short`, `model_error`.
- **Values.** Embeddings are L2-normalised, finite and have exactly `dimension()` values.
- **inputHash** is `<pcmHash>/<preprocessing version>`, split at the **first** `/`. A preprocessing version may itself contain `/` and `+`, for example D's `clap-48k-mono-10s/1+ort-coreml-fp16`.
- **Comparability.** `comparable()` holds only for the same `ModelId` and the same preprocessing version. Old and new vectors are never compared.
- **Storage.** Embeddings are stored in `embeddings` (doc 08), keyed by sample and model.
- **Mock.** E's mock returns deterministic unit vectors seeded from the hash's hex digits, with planted near neighbours.

**Changes from 1.1** (Review 02: "PCM-hash embedding identity with decoder and preprocessing provenance, versioned namespaces and region-specific identity"; proposed by D, accepted in principle as E-116):
- `Embedding::decoder` copies C1's `PcmInfo::decoder`, so a stored vector records which decoder made its input.
- `Embedding::region` (`EmbeddingRegion { start, frames }` in source frames) identifies the embedded part of the source; absent means the whole source. It is **not** part of `inputHash`, which keeps its 1.1 grammar.
- `sameInput (a, b)`: the same `inputHash` and the same region. The decoder is recorded, not compared, because a decoder change that alters the PCM already changes `pcmHash`. `comparable()` is unchanged.
- Additive: 1.1 providers compile unchanged (empty decoder, no region). Storage of the two fields is for D's and E's migrations (10, 11), coordinated by the lead.

**Why 1.1, not 1.0 or 2.0.**
- **Not 1.0.** The 1.0 text was published, and Stream E specified its mock against it. Keeping 1.0 would hide three differences:
  - a new pure virtual, `preprocessingVersion()`;
  - a defined `inputHash` grammar;
  - `inputHash` based on the PCM hash, not the file's content hash.
- **Not 2.0.** Nothing implemented 1.0 on `develop` apart from D's own test provider, and no embedding has been stored.

**Changes from 1.0:**
- **`preprocessingVersion()`** (D).
- **`inputHash` uses `pcmHash`** instead of the file's content hash. An embedding depends only on the decoded audio. A tag edit therefore no longer makes it look stale, and a decoder change now does.
- **The separator is `/`, split at the first one.** D's helper already split at the first `/`, although its header comment said "last". E's mock used `+`, which D's own provider suffixes also contain.
- **`PcmInfo` is C1's** (D's mirror becomes an alias).
- **D's other helpers** (`l2Normalise`, `cosine`, `contractViolation`) stay in `sv_ml`; they are not part of the contract.

## C3: Collections and pack projects

Version **`collections/1.1`** (1.0 plus paging, from Stream B's third increment, accepted by the lead on 2 December 2026). Provider: Stream B. Consumers: Stream F, the GUI.

- **1.1:** `count(node)` and `items(node, offset, limit)`. Both have default implementations over `items(node)`, so a 1.0 provider still compiles. A negative offset or limit is refused with `invalid_argument`; an offset past the end gives an empty list. A provider that overrides `items(node)` and calls the paging overload on its own type adds `using CollectionStore::items;`.

- **Interface.** Stream B's shape: `CollectionStore` with `children (parent)`, `items (node)` and `info (node)`, plus `NodeKind`, `NodeId`, `ItemRef`, `IconRef` and `NodeInfo`.
  - `children` returns nodes in user order.
  - `items` evaluates smart folders; a group has none.
  - `NodeInfo` holds the id, UUID, parent, kind, name, description, colour, icon, collapsed state, position, sort key, and the tempo and key of song projects.
- **Errors.** `not_found`, `database`.
- **Non-destructive.** No operation on a node changes or moves an audio file, and deleting a node never deletes audio.
- **Mock.** F's mock is an in-memory tree.
- **Still 1.0.** 1.0 named `NodeInfo` without defining it. Defining it completes 1.0 and changes no member.

## C4: Rendering

Version **`render/1.4`**. Provider: Stream C. Consumers: Stream F, audition of processed samples.

- **1.2 (2 December 2026, Stream F's request):** `keyFor (PcmInfo, Recipe, RenderSettings)` and `conversionKeyFor (PcmInfo, RenderSettings)`.
  - Each returns the key that `render()` or `convert()` would give, without reading audio or writing anything, so the render store (C6) can look a render up before it renders.
  - They raise the same recipe and settings errors as the render itself. The source is checked only by its `PcmInfo`.
  - When `keyFor()` succeeds and the render then succeeds on that source, the two keys are equal. A contract test checks this with a mock.
  - The defaults return `unsupported_operation`, so a 1.1 provider still compiles. The application's provider (Stream C's `FileRenderer`) must implement both.
  - Until it does, Stream F's store keeps refusing renders whose key it cannot know in advance (`render_mismatch`), rather than storing them under a stand-in key.

- **Addition of 22 December 2026 (SV-ENG-001; `render/1.3`, accepted by the lead):** loop points and root note in the file.
  - `RenderSettings.writeRecipeMetadata` (default off): `render()` writes the loop and root the recipe holds and its `metadata_out` asks for, as a `smpl` chunk after `data`.
  - `RenderSettings.metadata` (`SampleMetadata { loop, loopType, playCount, rootMidi, pitchFraction }`, default empty; loop in source frames): `convert()` writes it, mapped to the output's rate.
  - `Renderer::recipeMetadata (Recipe)`: what `render()` would write, for a caller that renders in two steps (ADR-0030). The default returns nothing, so a 1.2 provider still compiles.
  - When there is something to write it is part of the settings hash (`sv-render-settings/2`), so the key differs. When there is nothing, the settings text, key and bytes are those of 1.2. The dither seed never depends on it.

- **Addition of 23 December 2026 (D-59, ADR-0037; `render/1.4`, accepted by the lead):** the source's root note.
  - `RenderSettings.sourceRoot`, and the same argument of `recipeMetadata()`: the established root of the source, before the recipe's repitch. It is used only when the recipe holds no root, and `metadata_out` can forbid it.
  - Which roots are established is decided by `library::establishedRootNote`: set or accepted by the person, in the file, or in the file's name with its octave.
  - Without it, the settings text, key and bytes are those of 1.3. With it, only the `smpl` chunk and the settings hash differ. The recipe, its hash and the audio do not.

- **Interface.**
  - `Renderer::render (PcmSource, recipe::Recipe, RenderSettings, outputDirectory, CancelToken)`.
  - `Renderer::convert (PcmSource, RenderSettings, outputDirectory, CancelToken)`, the conversion-only render.
  - `RenderSettings { sampleRate, bitDepth, floatOutput, channels, ditherMode, format }`.
  - `RenderKey { sourcePcmHash, recipeHash, settingsHash, rendererVersion }`.
  - `RenderResult { key, file, outputSha256, frames, loop, clippedSamples, overSamples }`.
- **Key digest.** `renderKeyDigest()` is the SHA-256 of `sv-render-key/1\n` followed by the four fields, each followed by `\n`. It is the output file's name stem, and its id in C6.
- **Guarantee.** The same `RenderKey` gives a byte-identical file on the same build and platform.
- **Writes.** Only into `outputDirectory`, through a temporary name and a rename. The directory is never inside a library or the source's folder; in the application it is C6's staging area.
- **Nothing approximate.** Unsupported stages and settings are refused.
- **Mock.** F's mock copies a synthetic tone, with the recipe hash written into the file name.

**Changes from 1.0:**
- **The source is a C1 `PcmSource`, not `PcmInfo`** (C): the info alone cannot produce audio.
- **`RenderKey.sourceContentHash` becomes `sourcePcmHash`.** Its value is the verified canonical-PCM hash, as C's renderer already used, so a metadata-only change keeps renders.
- **`convert()` is new** (F): a conversion-only render of an original, with `recipeHash = "sv-conversion-only/1"`. It is a separate entry point, because an identity recipe would carry the sample's UUID and differ between identical sources.
- **`RenderSettings.format` is new** (default `wav`). It is already part of C's hashed settings text.
- **`RenderResult` gains** the loop and the clip and over counts.
- **The key digest moves into the contract,** so C6 and C use one definition. It replaces F's draft `renderKeyId`.

## C5: Provenance and method versions

Version **`provenance/1.0`** (unchanged; first header). Provider: the lead (Phase 1 `assertions`, `sample_attributes`, `sample_labels`). Consumers: D, E, B (smart folders read values).

- **Recording.** Every automatic value is an `Assertion` with:
  - a subject;
  - a taxonomy slug for labels;
  - a text or numeric value;
  - an automatic source: `filename`, `folder`, `embedded`, `dsp` or `ai`;
  - a confidence in [0, 1];
  - a producer, the `name/version` method version from the [method-version register](../registers/method-version-register.md);
  - its evidence, as a JSON object.
- **Source names.** `ValueSource` names are exactly schema 1's CHECK lists; a test checks them against `schema/sonic_vault.sql`. `fused` is the resolver's own result, never an assertion's source.
- **Resolution** keeps Phase 1's rule: user-confirmed, overridden, locked and rejected values win (`automaticMayReplace`).
- **New methods.** Stream D adds methods through new method-version rows; it does not change the resolution rule.

## C6: Rendered-audio cache

Version **`render-cache/1.0`**. Provider: Stream F. Consumers: C (preview renders), F, drag-out.

- **Two areas** (F's design; D-10):
  - **`cache`** is disposable: bounded by a byte budget, evicted least recently used, never while pinned.
  - **`kept`** holds drag-out renders. It is never evicted, and is removed only through `planKeptCleanup` and `removeKept`, after the user has seen the list.
- **Keys.** Entries are found by `RenderKey`. Their id and file stem is `renderKeyDigest(key)`.
- **Pins** are per owner (an export job or a pack project). Two owners never release each other's pin.
- **Rendering.** `acquire (key, area, owner, render)` calls `render` once per key, even under concurrency. It hands it a fresh staging directory, refuses a result whose key or location differs (`render_mismatch`), checks the file's SHA-256 and moves it into place.
- **Removal.** Deleting the cache never deletes sources or exported files. It deletes only regular files inside its own area folders, entry by entry.
- **Still 1.0.** 1.0 published only these rules. The kept area is D-10's already-approved store, placed behind the same interface, and no published rule changed.

## C7: Organisation backup

Version **`organisation-backup/1.0`** (unchanged). Provider: Stream B. Consumers: the lead (snapshots, F-42), F.

- **Format.** One JSON document:
  - `format` is `sonic-vault/organisation-backup`, and `version` is `"1.0"`;
  - groups, folders, collections, items, smart folders, saved searches, colours, icon references and order;
  - items by sample content hash (bare hex), library UUID and library-relative path, so the backup survives relinking;
  - `integrity`: the SHA-256 of the rest of the document as canonical JSON.
- **Header.** `OrganisationBackup.h` holds the constants (format, version, integrity member and algorithm, size limit) and `canReadBackupVersion`. The functions stay in `sv_virtual`.
- **Restore** checks JSON, format, version, integrity and structure, in that order. It never writes audio, and it reports or keeps the items it cannot resolve instead of dropping them.
- **Not carried (1.0).** A backup names each virtual sample a folder uses (UUID, name, source file); it does not carry the virtual samples themselves, their recipes and saved versions, slice markers, Recently deleted state, or the undo history. Restored into another library database, references to virtual samples are kept as "not found". The backup dialogue says so (owner question Q74 asks whether a later version should carry them).
- **Virtual samples in Recently deleted (0.2.0, Stream B, 22 December 2026).** A reference to a virtual sample that exists matches whether or not the sample is in Recently deleted. If it was moved there after the backup was made, the restore puts it back in its one undo step; if it was already there, it stays there and its reference stays hidden. "After" compares `virtual_samples.trashed_at` with the backup's `createdAt`, both to the millisecond; equal times count as already there. **Limitation:** exact within one library database; across machines it relies on their clocks.
- **Replace.** Replacing the organisation removes the current folders without moving the virtual samples only they used to Recently deleted: they stay in the database, used by nothing (pinned by `test_backup_acceptance.cpp`; paused under Q6). The restore dialogue states it when Replace is chosen; the safety backup and Undo keep the folders.

## Fixtures shared between streams

Synthetic audio comes from `tools/svault gen-showcase` and from the tests' generators (`tests/unit/TestSupport.h`).
- Streams may add generators in their own test directories.
- A generator used by more than one stream moves to `tests/fixtures/shared/`, which the lead owns.

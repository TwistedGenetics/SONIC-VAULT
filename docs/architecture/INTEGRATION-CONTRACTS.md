# Integration contracts between streams

Each contract lets a dependent stream build and test against an interface and a mock before the real implementation exists.
- **Versions.** Contracts are versioned as `name/MAJOR.MINOR`.
- **Ownership.** The stream that provides a contract owns its header. The lead approves breaking changes (a MAJOR bump) after the consuming streams have reviewed them.
- **Fixtures.** Mocks and fixtures are synthetic. No commercial or owner material is used.

The C++ shapes below are the agreed starting point, and the providing stream writes the real header. A consumer that needs something else asks the provider and the lead; it does not fork the contract.

## C1: PCM access for precise editing

Version `pcm-access/1.0`.

**Provider:** Phase 1 (`sv_audio_io`), maintained by the lead. **Consumers:** C, D, E, F.

```cpp
namespace sv::audio {
struct PcmInfo { int channels; double sampleRate; std::int64_t frames; std::string contentHash; /* xxh3-128 of the file */ };
// Opens a file read-only; decodes exact frames [start, start + count) as float32 per channel.
// Never uses the waveform overview cache. Thread-safe per reader instance; not for the audio thread.
class PcmReader { public: static Result<PcmReader> open (const std::filesystem::path&);
                  const PcmInfo& info() const;
                  Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels); };
}
```

Today `sv_audio_io` provides sequential interleaved reads (`AudioReader::read`, `openFile`, `openRobust`) and the content hash comes from the scanner. Until the lead adds the C1 wrapper (random access, per-channel), consumers read through `AudioReader` and deinterleave, and must not read the waveform cache.

## C2: Features and embeddings

Version `embedding/1.0`.

**Provider:** Stream D. **Consumers:** Stream E, the search engine.

```cpp
namespace sv::ml {
struct ModelId { std::string name; std::string version; std::string weightsSha256; };
struct Embedding { ModelId model; std::vector<float> values; /* L2-normalised */ std::string inputHash; /* sample content hash + preprocessing version */ };
class EmbeddingProvider { public: virtual ~EmbeddingProvider() = default;
                          virtual int dimension() const = 0;
                          virtual ModelId model() const = 0;
                          virtual Result<Embedding> embed (const audio::PcmInfo&, const float* const* channels, std::int64_t frames) = 0; };
}
```

- **Storage.** Embeddings are stored in `embeddings` (doc 08), keyed by sample and model.
- **Versions.** A change of model, weights or preprocessing changes `ModelId` or `inputHash`, and old vectors are never compared with new ones.
- **Mock.** E's mock provider returns deterministic pseudo-random unit vectors seeded from the content hash, with planted near neighbours for recall tests.

## C3: Collections and pack projects

Version `collections/1.0`.

**Provider:** Stream B. **Consumers:** Stream F, the GUI.

```cpp
namespace sv::virt {
enum class NodeKind { group, folder, collection, smartFolder, songProject, packProject };
struct NodeId { std::int64_t value; };
struct ItemRef { enum class Kind { sample, virtualSample } kind; std::int64_t id; };
class CollectionStore { public: virtual ~CollectionStore() = default;
    virtual Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const = 0;   // in user order
    virtual Result<std::vector<ItemRef>> items (NodeId) const = 0;                              // smart folders evaluated
    virtual Result<NodeInfo> info (NodeId) const = 0; };                                        // name, kind, colour, icon, order
}
```

- **Non-destructive.** No operation on a node changes or moves an audio file. Deleting a node never deletes audio.
- **Mock.** F's mock is an in-memory tree.

## C4: Rendering

Version `render/1.0`.

**Provider:** Stream C. **Consumers:** Stream F, audition of processed samples.

```cpp
namespace sv::render {
struct RenderSettings { double sampleRate; int bitDepth; bool floatOutput; int channels; std::string ditherMode; };
struct RenderKey { std::string sourceContentHash, recipeHash, settingsHash, rendererVersion; };   // determinism key
struct RenderResult { RenderKey key; std::filesystem::path file; std::string outputSha256; std::int64_t frames; };
class Renderer { public: virtual ~Renderer() = default;
    virtual Result<RenderResult> render (const audio::PcmInfo& source, const recipe::Recipe&, const RenderSettings&,
                                         const std::filesystem::path& outputDirectory, const CancelToken&) = 0; };
}
```

- **Guarantee.** The same `RenderKey` gives a byte-identical file on the same build and platform.
- **Writes.** Output is written only inside the rendered-audio store, never next to the source.
- **Mock.** F's mock copies a synthetic tone with the recipe hash written into the file name.

## C5: Provenance and method versions

Version `provenance/1.0`.

**Provider:** the lead (Phase 1 `assertions`, `sample_attributes`). **Consumers:** D, E, B (smart folders read values).

- **Recording.** Every automatic value is an assertion with a source (embedded, filename, DSP, ML, user), a method version from the [method-version register](../registers/method-version-register.md), a confidence and its evidence.
- **Resolution** keeps Phase 1's rule: user-confirmed, overridden, locked and rejected values win.
- **New methods.** Stream D adds methods through new method-version rows; it does not change the resolution rule.

## C6: Rendered-audio cache

Version `render-cache/1.0`.

**Provider:** Stream F. **Consumers:** C (audition of processed samples), F.

- **Keys.** Entries are keyed by `RenderKey`, so a render is reused by key.
- **Limits.** The cache is bounded, and entries are evicted least recently used, unless they are pinned by an export or a pack project.
- **Removal.** Deleting the cache never deletes sources or exported files.

## C7: Organisation backup

Version `organisation-backup/1.0`.

**Provider:** Stream B. **Consumers:** the lead (snapshots, F-42), F.

- **Format.** A versioned JSON document of groups, folders, collections, items (by sample content hash and library-relative path, so it survives relinking), smart folders, saved searches, colours, icon references and order.
- **Restore** checks the document's version and integrity first. It never writes audio, and it reports items it cannot resolve instead of dropping them.

## Fixtures shared between streams

Synthetic audio comes from `tools/svault gen-showcase` and from the tests' generators (`tests/unit/TestSupport.h`).
- Streams may add generators in their own test directories.
- A generator used by more than one stream moves to `tests/fixtures/shared/`, which the lead owns.

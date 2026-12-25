#pragma once
// Vector search behind one interface (ADR draft E2): exact brute force, and IVF-PQ with exact re-ranking.
//
// Rules for every implementation:
// - Vectors are L2-normalised; the score is the inner product (= cosine) with the stored float16 vector,
//   computed exactly. An approximate index only chooses candidates; every returned score is exact, so a
//   threshold means the same whatever index is used.
// - Results are ordered by score (descending), then id (ascending), and never contain `exclude` or a
//   removed (tombstoned) item.
// - add() puts an item in an exact delta list that every search includes; remove() tombstones it.
//   mergeDelta() folds the delta list into the index (IVF-PQ: assign to lists and encode).
// - Thread safety: search() is const and may run on several threads at once, but not concurrently
//   with add(), remove(), mergeDelta() or a build. The owner swaps whole indexes (immutable snapshots)
//   to update them while searching.
// - One index holds the vectors of one model and mode (contract C2: vectors of different models or
//   preprocessing are never compared). The caller keeps that pairing (ann_indexes.model_id, mode).
#include "sv/core/Hash.h"
#include "sv/core/Result.h"
#include "sv/similarity/RowIds.h"
#include "sv/similarity/VectorStore.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sv::similarity {

struct Neighbour
{
    ItemId id = -1;
    float score = 0.0f;
};

struct SearchParams
{
    int k = 10;
    ItemId exclude = -1;      // the query sample itself ("find similar to this sample")
    int nprobe = 16;          // IVF lists searched
    int rerank = 500;         // IVF-PQ candidates re-ranked exactly (at least k are)
    int ef = 64;              // HNSW candidates searched at level 0 (at least k + 1 are)
    int threads = 1;          // exact search only: threads used on stores of 131,072 rows or more; the same
                              // results with any number (the order of results is a total order: score, then id)
};

class VectorIndex
{
public:
    virtual ~VectorIndex() = default;
    virtual int dimension() const = 0;
    /** Searchable items: indexed + delta - removed. */
    virtual std::size_t size() const = 0;
    virtual void add (ItemId id, const float* unitVector) = 0;
    /** False if the id is not present (or already removed). */
    virtual bool remove (ItemId id) = 0;
    virtual void mergeDelta() = 0;
    virtual std::vector<Neighbour> search (const float* query, const SearchParams& params) const = 0;
    /** Bytes held in memory by this index (vectors, codes, ids, tables). */
    virtual std::size_t memoryBytes() const = 0;
    /** Method version, recorded in ann_indexes.params_json. */
    virtual std::string method() const = 0;
};

/** Keeps the best k (score desc, id asc). */
class TopK
{
public:
    explicit TopK (std::size_t k) : k_ (k) {}
    void offer (ItemId id, float score);
    std::vector<Neighbour> sorted() const;
    std::size_t capacity() const { return k_; }
private:
    std::size_t k_;
    std::vector<Neighbour> heap;   // min-heap on (score, -id): the worst kept item at the front
};

/** Exact search over float16 vectors. */
class BruteForceIndex final : public VectorIndex
{
public:
    explicit BruteForceIndex (int dimension);
    int dimension() const override { return store.dimension(); }
    std::size_t size() const override { return store.rows() - removedCount; }
    void add (ItemId id, const float* unitVector) override;
    bool remove (ItemId id) override;
    void mergeDelta() override;                // compacts removed rows away
    std::vector<Neighbour> search (const float* query, const SearchParams& params) const override;
    std::size_t memoryBytes() const override;
    std::string method() const override { return "ann-index/bruteforce-f16-0.1-proto"; }
    void reserve (std::size_t n) { store.reserve (n); }
    /** Stores of at least this many rows are searched with SearchParams::threads threads. */
    static constexpr std::size_t parallelRows = 131072;

private:
    VectorStore store;
    std::vector<std::uint8_t> removed;
    std::unordered_map<ItemId, std::size_t> rowOf;
    std::size_t removedCount = 0;
};

struct IvfPqParams
{
    int nlist = 256;
    int m = 64;                     // sub-quantisers (bytes per vector); dimension % m == 0
    int coarseIterations = 15;
    int pqIterations = 15;
    std::uint64_t seed = 1;
};

/** IVF-PQ: coarse spherical k-means lists, product-quantised residuals (m bytes per vector), asymmetric
    distance tables, exact re-rank of the best candidates from float16 rows (in memory, or a RowSource
    such as a VectorFile), plus an exact delta list and tombstones. */
class IvfPqIndex final : public VectorIndex
{
public:
    IvfPqIndex (int dimension, IvfPqParams params);

    /** Trains the coarse quantiser and the PQ codebooks on `n` sample vectors (float32, row-major). */
    void train (const float* sample, std::size_t n);
    bool trained() const { return ! centroids.empty(); }

    /** Bulk build, in batches: assigns and encodes; keeps a float16 copy for re-ranking unless an
        external row source is set (row r of the source must be the r-th vector given here). */
    void encodeBatch (const float* vectors, const ItemId* ids, std::size_t n);
    /** Lays the codes out by list and builds the sorted id index. Call once after the last encodeBatch,
        before add(), remove() or search(). Item ids given to encodeBatch must be unique (throws
        std::invalid_argument otherwise). */
    void finishBuild();
    /** Re-rank from this source instead of an in-memory copy (call before encodeBatch). */
    void setExternalRows (std::shared_ptr<const RowSource> rows);

    int dimension() const override { return dim; }
    std::size_t size() const override;
    void add (ItemId id, const float* unitVector) override;
    bool remove (ItemId id) override;
    void mergeDelta() override;
    std::vector<Neighbour> search (const float* query, const SearchParams& params) const override;
    std::size_t memoryBytes() const override;
    std::string method() const override { return "ann-index/ivfpq-0.1-proto"; }

    // ---- persistence (a rebuildable cache file; ADR draft E2) -----------------------------------------
    // Format "SVIP", version fileVersion, little-endian: parameters, centroids, codebooks, list offsets,
    // codes, position -> row, row -> id, tombstones, the float16 rows the index holds itself, and the
    // digest of the external rows it was built from; then the xxh3-128 of everything before it.
    // Vectors held by an external row source are not written. load() refuses (error, never a partial
    // index) a file whose magic, version, sizes or checksum do not match, and an external source whose
    // dimension, row count or digest differ from the ones the index was built from: "different_vectors".
    // save() writes exactly the path it is given; writing to a temporary name and moving the finished
    // file into place is the cache manager's job.

    static constexpr std::uint32_t fileVersion = 1;
    /** Bytes written. Errors: not_built (never trained or finishBuild not called), delta_not_merged
        (call mergeDelta first), io_error. */
    sv::Result<std::uint64_t> save (const std::filesystem::path& file) const;
    /** Errors: io_error, bad_format (magic, version, sizes, structure), checksum_mismatch,
        missing_row_source, unexpected_row_source, different_vectors. */
    static sv::Result<std::unique_ptr<IvfPqIndex>> load (const std::filesystem::path& file,
                                                         std::shared_ptr<const RowSource> externalRows = nullptr);

    struct Stats { std::size_t indexed = 0, delta = 0, removed = 0, minList = 0, medianList = 0, maxList = 0, emptyLists = 0; };
    Stats stats() const;
    const IvfPqParams& parameters() const { return p; }
    /** Bytes of the in-memory float16 copy used for re-ranking (0 with an external row source). */
    std::size_t rerankRowBytes() const { return ownRows.memoryBytes(); }

private:
    void encodeOne (const float* v, std::int32_t& list, std::uint8_t* code) const;
    void layout();
    void transposeCodebooks();

    int dim, dsub;
    IvfPqParams p;
    std::vector<float> centroids;        // nlist x dim (unit)
    std::vector<float> codebooks;        // m x 256 x dsub
    std::vector<float> codebooksT;       // m x dsub x 256 (for vectorised nearest-codeword search)
    // build staging (insertion order)
    std::vector<std::int32_t> stagedList;
    std::vector<std::uint8_t> stagedCodes;
    std::vector<std::uint32_t> stagedRows;   // empty: row = staging index (initial build)
    // laid out by list
    std::vector<std::size_t> offsets;    // nlist + 1
    std::vector<std::uint8_t> codes;     // position-major, m bytes each
    std::vector<std::uint32_t> rowOfPos; // position -> row in the row source
    detail::RowIds rowIds;               // row -> item id, tombstones, sorted live-id index
    std::size_t removedIndexed = 0;      // removed rows that still have a position
    VectorStore ownRows;
    std::shared_ptr<const RowSource> externalRows;
    detail::DeltaList delta;             // items added since the last merge, exact
};

/** xxh3-128 of a row source's float16 rows, preceded by "sv-ivfpq-rows/1:<dimension>:<rows>". Identifies
    the vectors an index was built from. */
sv::Hash128 rowsDigest (const RowSource& rows);

// ---- k-means (exposed for tests) ---------------------------------------------------------------------

/** Deterministic SplitMix64 stream (also used by the mock embedding provider). */
struct SplitMix64
{
    std::uint64_t state;
    explicit SplitMix64 (std::uint64_t seed) : state (seed) {}
    std::uint64_t next() noexcept;
    /** Uniform in [0, n). */
    std::uint64_t below (std::uint64_t n) noexcept;
};

/** Spherical k-means: assignment by largest inner product, centroids renormalised. Returns k x dim. */
std::vector<float> sphericalKMeans (const float* x, std::size_t n, int dim, int k, int iterations, std::uint64_t seed);
/** Euclidean k-means. Returns k x dim. */
std::vector<float> euclideanKMeans (const float* x, std::size_t n, int dim, int k, int iterations, std::uint64_t seed);

} // namespace sv::similarity

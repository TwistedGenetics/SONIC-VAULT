#pragma once
// IVF-Flat (Stream E, ADR draft E2): coarse spherical k-means lists over a list-ordered float16 copy of the
// vectors. Every candidate in a probed list is scored exactly against its stored float16 vector, so there
// is no approximate score to re-rank: every returned score is the exact cosine, as for brute force; only
// the choice of lists is approximate. Probing every list is exact search.
//
// The same rules as IvfPqIndex (VectorIndex.h): ids unique (finishBuild refuses a duplicate), an exact delta
// list and tombstones, mergeDelta, a sorted id index, search() const and safe to run concurrently with
// other searches but not with updates. Memory: the list-ordered float16 copy (dimension x 2 bytes per item)
// plus about 4 + 4 + 8 + 12 + 1 bytes per item of maps.
//
// Index files: format "SVIF" version fileVersion, little-endian, with an xxh3-128 checksum. The list
// structure and ids are written; vectors that come from an external row source (the vector file) are not,
// only that source's digest, and load() reads them back from the source after checking the digest. The
// refusals are those of IvfPqIndex::load: bad_format, checksum_mismatch, missing_row_source,
// unexpected_row_source, different_vectors; save() refuses not_built and delta_not_merged.
#include "sv/core/Result.h"
#include "sv/similarity/VectorIndex.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace sv::similarity {

struct IvfFlatParams
{
    int nlist = 256;
    int coarseIterations = 15;
    std::uint64_t seed = 1;
};

class IvfFlatIndex final : public VectorIndex
{
public:
    IvfFlatIndex (int dimension, IvfFlatParams params);

    /** Trains the coarse quantiser on `n` sample vectors (float32, row-major, unit). */
    void train (const float* sample, std::size_t n);
    bool trained() const { return ! centroids.empty(); }
    /** The vector file the index is built from: row r is the r-th vector given to encodeBatch. Used only
        to record its digest (save) and to read the vectors back (load); search uses the in-memory copy. */
    void setExternalRows (std::shared_ptr<const RowSource> rows);
    void encodeBatch (const float* vectors, const ItemId* ids, std::size_t n);
    /** Lays the vectors out by list and builds the sorted id index; throws std::invalid_argument on a
        duplicate id. Call once, after the last encodeBatch and before add, remove or search. */
    void finishBuild();

    int dimension() const override { return dim; }
    std::size_t size() const override;
    void add (ItemId id, const float* unitVector) override;
    bool remove (ItemId id) override;
    void mergeDelta() override;
    std::vector<Neighbour> search (const float* query, const SearchParams& params) const override;   // params.rerank unused
    std::size_t memoryBytes() const override;
    std::string method() const override { return "ann-index/ivfflat-f16-0.1-proto"; }

    static constexpr std::uint32_t fileVersion = 1;
    sv::Result<std::uint64_t> save (const std::filesystem::path& file) const;
    static sv::Result<std::unique_ptr<IvfFlatIndex>> load (const std::filesystem::path& file,
                                                           std::shared_ptr<const RowSource> externalRows = nullptr);

    IvfPqIndex::Stats stats() const;
    const IvfFlatParams& parameters() const { return p; }

private:
    int nearestList (const float* v) const;
    void layout (const std::vector<std::int32_t>& list, const std::vector<std::uint16_t>& halves, const std::vector<std::uint32_t>& rows);
    void rebuildIdIndex (std::vector<std::pair<ItemId, std::uint32_t>> fresh);
    std::optional<std::uint32_t> liveRowOf (ItemId id) const;

    static constexpr std::uint32_t noPosition = 0xffffffffu;

    int dim;
    IvfFlatParams p;
    std::vector<float> centroids;          // nlist x dim (unit)
    // build staging (insertion order)
    std::vector<std::int32_t> stagedList;
    std::vector<std::uint16_t> stagedHalves;
    bool built = false;
    // laid out by list
    std::vector<std::size_t> offsets;      // nlist + 1
    std::vector<std::uint16_t> store;      // positions x dim, list-ordered
    std::vector<std::uint32_t> rowOfPos;
    std::vector<std::uint32_t> posOfRow;   // noPosition for rows not in the lists (removed and merged, never encoded)
    std::vector<ItemId> idOfRow;
    std::vector<std::uint8_t> removedRow;
    std::vector<ItemId> sortedIds;         // live ids, ascending, with their rows
    std::vector<std::uint32_t> sortedRows;
    std::size_t removedIndexed = 0;        // removed rows that still have a position
    std::shared_ptr<const RowSource> externalRows;
    // delta list (exact)
    VectorStore delta;
    std::vector<std::uint8_t> removedDelta;
    std::unordered_map<ItemId, std::size_t> deltaRowOfId;
    std::size_t removedDeltaCount = 0;
};

} // namespace sv::similarity

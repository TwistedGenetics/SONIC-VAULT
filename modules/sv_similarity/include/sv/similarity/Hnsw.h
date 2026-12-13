#pragma once
// HNSW (hierarchical navigable small-world graph) over float16 rows: an own implementation of the
// published algorithm (Malkov and Yashunin, IEEE TPAMI 2020; arXiv 1603.09320), written for the index
// trade-off study (Review 02; docs/research/similarity/LICENCES.md section 3.1). No third-party code.
// Method version "ann-index/hnsw-f16-0.1-proto"; not a production choice (ADR draft E2).
//
// - Inner product on unit vectors; every returned score is the exact float16 score, as for the other
//   indexes (VectorIndex.h rules), so a threshold means the same whatever index is used.
// - Insertion: levels drawn as floor(-ln(U) / ln(M)) from a seeded SplitMix64 stream (deterministic for a
//   given insertion order); per level a best-first search with efConstruction candidates, neighbours
//   chosen by the paper's heuristic (Algorithm 4, without extension or kept pruned candidates), at most M
//   links per node above level 0 and 2M at level 0, links made both ways and pruned by the same heuristic.
// - add() inserts at once: HNSW has no separate delta list, so mergeDelta() does nothing. remove()
//   tombstones: the node stays in the graph for navigation and is never returned; its memory is
//   reclaimed only by a rebuild.
// - search(): greedy descent from the entry point, then a best-first search at level 0 with
//   max(params.ef, k) candidates; the best k live items by exact score (score desc, id asc).
// - Thread safety as VectorIndex: search() may run on several threads at once (per-thread scratch).
// - Files: format "SVHN" version 1, little-endian, xxh3-128 checksum; the float16 rows are stored in the
//   file (no external vector file in this prototype).
#include "sv/core/Result.h"
#include "sv/similarity/VectorIndex.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sv::similarity {

struct HnswParams
{
    int M = 16;                   // links per node above level 0 (2M at level 0)
    int efConstruction = 200;
    std::uint64_t seed = 1;
};

class HnswIndex final : public VectorIndex
{
public:
    HnswIndex (int dimension, HnswParams params);

    int dimension() const override { return dim; }
    std::size_t size() const override { return store.rows() - removedCount; }
    void add (ItemId id, const float* unitVector) override;          // throws std::invalid_argument on a duplicate id
    bool remove (ItemId id) override;
    void mergeDelta() override {}
    std::vector<Neighbour> search (const float* query, const SearchParams& params) const override;
    std::size_t memoryBytes() const override;
    std::string method() const override { return "ann-index/hnsw-f16-0.1-proto"; }
    void reserve (std::size_t n);

    const HnswParams& params() const { return p; }
    int maxLevel() const { return topLevel; }
    /** Links at level 0, summed over nodes (for reports). */
    std::size_t level0Links() const;

    static constexpr std::uint32_t fileVersion = 1;
    /** Errors: io_error. Returns the bytes written. */
    sv::Result<std::uint64_t> save (const std::filesystem::path& file) const;
    /** Errors: io_error, bad_format, checksum_mismatch. */
    static sv::Result<std::unique_ptr<HnswIndex>> load (const std::filesystem::path& file);

private:
    struct Candidate
    {
        float score;
        std::uint32_t node;
    };
    float scoreTo (const float* q, std::uint32_t node) const { return dotHalf (q, store.row (node), dim); }
    std::vector<Candidate> searchLayer (const float* q, std::uint32_t entry, int ef, int level) const;
    /** rows: the candidates' float rows in the same order, or nullptr to convert each from the store. */
    std::vector<std::uint32_t> selectNeighbours (const std::vector<Candidate>& candidates, int m, const float* rows = nullptr) const;
    std::vector<std::uint32_t>& links (std::uint32_t node, int lv) { return lv == 0 ? links0[node] : upper[node][(std::size_t) lv - 1]; }
    const std::vector<std::uint32_t>& links (std::uint32_t node, int lv) const { return lv == 0 ? links0[node] : upper[node][(std::size_t) lv - 1]; }
    void shrink (std::uint32_t node, int level, int maxLinks);

    int dim;
    HnswParams p;
    double levelMult;
    SplitMix64 rng;
    VectorStore store;                                     // row r = node r
    std::vector<int> level;
    std::vector<std::vector<std::uint32_t>> links0;
    std::vector<std::vector<std::vector<std::uint32_t>>> upper;
    std::vector<std::uint8_t> removed;
    std::unordered_map<ItemId, std::uint32_t> nodeOf;
    std::size_t removedCount = 0;
    std::uint32_t entry = 0;
    int topLevel = -1;
};

} // namespace sv::similarity

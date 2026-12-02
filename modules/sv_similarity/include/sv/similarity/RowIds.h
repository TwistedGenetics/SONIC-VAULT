#pragma once
// Row bookkeeping shared by the IVF indexes (IvfPqIndex, IvfFlatIndex): which item each row holds, which
// rows are removed (tombstones), a sorted index of live ids, and the exact delta list of items added
// since the last merge. Internal to sv_similarity (namespace detail); not part of its interface.
#include "sv/similarity/VectorStore.h"   // ItemId, VectorStore

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sv::similarity {
class TopK;
}

namespace sv::similarity::detail {

/** Rows in the order they were added: id and tombstone per row, plus a sorted index of the live ids
    (ascending ids with their rows, 12 bytes per item). Rows added since the last indexNewRows() are not
    yet in the sorted index. */
class RowIds
{
public:
    /** Appends a live row; returns its number. */
    std::uint32_t appendLive (ItemId id)
    {
        ids_.push_back (id);
        removed_.push_back (0);
        return (std::uint32_t) (ids_.size() - 1);
    }
    /** Adds removed rows with id -1 until there are n rows (rows of an external source never encoded). */
    void padTo (std::size_t n)
    {
        if (ids_.size() < n)
        {
            ids_.resize (n, -1);
            removed_.resize (n, 1);
        }
    }
    std::size_t rows() const { return ids_.size(); }
    ItemId id (std::uint32_t row) const { return ids_[row]; }
    bool removed (std::uint32_t row) const { return removed_[row] != 0; }
    void markRemoved (std::uint32_t row) { removed_[row] = 1; }

    /** Adds the live rows appended since the last call to the sorted index, and drops removed rows from
        it. Throws std::invalid_argument on a duplicate live id. */
    void indexNewRows();
    /** The row of a live id, or nothing (unknown, removed, or not yet indexed). */
    std::optional<std::uint32_t> liveRowOf (ItemId id) const;

    const std::vector<ItemId>& ids() const { return ids_; }
    const std::vector<std::uint8_t>& removedFlags() const { return removed_; }
    /** Replaces everything (from an index file) and indexes the live rows; throws on a duplicate. */
    void assign (std::vector<ItemId> ids, std::vector<std::uint8_t> removed);
    std::size_t memoryBytes() const;

private:
    std::vector<ItemId> ids_;
    std::vector<std::uint8_t> removed_;
    std::vector<ItemId> sortedIds;
    std::vector<std::uint32_t> sortedRows;
    std::size_t indexedRows = 0;
};

/** Items added since the last merge, searched exactly. */
class DeltaList
{
public:
    explicit DeltaList (int dimension) : store (dimension) {}
    /** Adds an item (the caller removes an earlier copy of the id first). */
    void add (ItemId id, const float* unitVector)
    {
        rowOfId[id] = store.rows();
        store.append (id, unitVector);
        removed_.push_back (0);
    }
    bool remove (ItemId id);
    std::size_t rows() const { return store.rows(); }
    std::size_t live() const { return store.rows() - nRemoved; }
    std::size_t removedCount() const { return nRemoved; }
    bool removed (std::size_t r) const { return removed_[r] != 0; }
    ItemId id (std::size_t r) const { return store.id (r); }
    const std::uint16_t* row (std::size_t r) const { return store.row (r); }
    void clear();
    /** Offers every live item except `exclude` to `top`, with its exact score. */
    void search (const float* query, ItemId exclude, TopK& top) const;
    std::size_t memoryBytes() const;

private:
    VectorStore store;
    std::vector<std::uint8_t> removed_;
    std::unordered_map<ItemId, std::size_t> rowOfId;
    std::size_t nRemoved = 0;
};

} // namespace sv::similarity::detail

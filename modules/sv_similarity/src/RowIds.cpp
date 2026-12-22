#include "sv/similarity/RowIds.h"
#include "sv/similarity/VectorIndex.h"   // TopK, dotHalf

#include <algorithm>
#include <stdexcept>
#include <string>

namespace sv::similarity::detail {

void RowIds::indexNewRows()
{
    // The previous sorted live entries (removed ones dropped) merged with the live rows appended since.
    std::vector<std::pair<ItemId, std::uint32_t>> fresh;
    for (std::size_t r = indexedRows; r < ids_.size(); ++r)
        if (! removed_[r])
            fresh.emplace_back (ids_[r], (std::uint32_t) r);
    std::sort (fresh.begin(), fresh.end());
    std::vector<ItemId> ids;
    std::vector<std::uint32_t> rows;
    ids.reserve (sortedIds.size() + fresh.size());
    rows.reserve (sortedIds.size() + fresh.size());
    std::size_t i = 0, j = 0;
    while (i < sortedIds.size() || j < fresh.size())
    {
        if (i < sortedIds.size() && removed_[sortedRows[i]])
        {
            ++i;
            continue;
        }
        const bool takeOld = j >= fresh.size() || (i < sortedIds.size() && sortedIds[i] < fresh[j].first);
        const ItemId id = takeOld ? sortedIds[i] : fresh[j].first;
        const std::uint32_t row = takeOld ? sortedRows[i] : fresh[j].second;
        if (! ids.empty() && ids.back() == id)
            throw std::invalid_argument ("duplicate item id " + std::to_string (id));
        ids.push_back (id);
        rows.push_back (row);
        (takeOld ? i : j) += 1;
    }
    sortedIds = std::move (ids);
    sortedRows = std::move (rows);
    indexedRows = ids_.size();
}

std::optional<std::uint32_t> RowIds::liveRowOf (ItemId id) const
{
    const auto it = std::lower_bound (sortedIds.begin(), sortedIds.end(), id);
    if (it == sortedIds.end() || *it != id)
        return std::nullopt;
    const auto row = sortedRows[(std::size_t) (it - sortedIds.begin())];
    return removed_[row] ? std::nullopt : std::optional<std::uint32_t> (row);
}

void RowIds::assign (std::vector<ItemId> ids, std::vector<std::uint8_t> removed)
{
    ids_ = std::move (ids);
    removed_ = std::move (removed);
    sortedIds.clear();
    sortedRows.clear();
    indexedRows = 0;
    indexNewRows();
}

std::size_t RowIds::memoryBytes() const
{
    return ids_.capacity() * sizeof (ItemId) + removed_.capacity() + sortedIds.capacity() * sizeof (ItemId)
         + sortedRows.capacity() * sizeof (std::uint32_t);
}

bool DeltaList::remove (ItemId id)
{
    const auto it = rowOfId.find (id);
    if (it == rowOfId.end())
        return false;
    removed_[it->second] = 1;
    ++nRemoved;
    rowOfId.erase (it);
    return true;
}

void DeltaList::clear()
{
    store.clear();
    removed_.clear();
    rowOfId = {};
    nRemoved = 0;
}

void DeltaList::search (const float* query, ItemId exclude, TopK& top) const
{
    for (std::size_t r = 0; r < store.rows(); ++r)
        if (! removed_[r] && store.id (r) != exclude)
            top.offer (store.id (r), dotHalf (query, store.row (r), store.dimension()));
}

std::size_t DeltaList::memoryBytes() const
{
    // The id map's size is estimated from its entries and buckets (libstdc++ node layout, approximate).
    return store.memoryBytes() + removed_.capacity() + rowOfId.bucket_count() * sizeof (void*)
         + rowOfId.size() * (sizeof (ItemId) + sizeof (std::size_t) + 2 * sizeof (void*));
}

} // namespace sv::similarity::detail

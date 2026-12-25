#pragma once
// Screen 07, "Order: Name": a sorted view of a folder's or collection's saved order that lists every row
// the saved order lists. Catalogue samples keep exactly the order the search engine gives them (its
// ORDER BY filename COLLATE NOCASE, with whatever it does for equal names): they are never compared
// here. The other rows (virtual samples, references not found after a restore) are placed among them by
// name under the same collation, after catalogue rows of the same name. Header-only; changes nothing.
#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt {

/** SQLite's NOCASE: bytes compared with ASCII A-Z folded to a-z; a prefix sorts first. */
inline int compareNoCase (std::string_view a, std::string_view b)
{
    auto fold = [] (char c) { return (unsigned char) (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); };
    const std::size_t n = std::min (a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
        if (fold (a[i]) != fold (b[i])) return fold (a[i]) < fold (b[i]) ? -1 : 1;
    return a.size() == b.size() ? 0 : a.size() < b.size() ? -1 : 1;
}

struct SortedViewRow
{
    std::string name;
    /** A catalogue sample: its position in the search engine's result. Nothing for any other row. */
    std::optional<std::size_t> engineRank;
};

/** The rows' indexes in the order of the sorted view. Every index appears once. */
inline std::vector<std::size_t> sortedViewOrder (const std::vector<SortedViewRow>& rows)
{
    std::vector<std::size_t> catalogue, others, order;
    for (std::size_t i = 0; i < rows.size(); ++i) (rows[i].engineRank ? catalogue : others).push_back (i);
    std::stable_sort (catalogue.begin(), catalogue.end(), [&] (std::size_t a, std::size_t b) { return *rows[a].engineRank < *rows[b].engineRank; });
    std::stable_sort (others.begin(), others.end(), [&] (std::size_t a, std::size_t b) { return compareNoCase (rows[a].name, rows[b].name) < 0; });
    order.reserve (rows.size());
    std::size_t c = 0;
    for (auto o : others)
    {
        while (c < catalogue.size() && compareNoCase (rows[catalogue[c]].name, rows[o].name) <= 0) order.push_back (catalogue[c++]);
        order.push_back (o);
    }
    while (c < catalogue.size()) order.push_back (catalogue[c++]);
    return order;
}

} // namespace sv::virt

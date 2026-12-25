#pragma once
// Fractional-index sort keys (doc 08: "reorder = rewrite one row"). A key is a base-62 fraction written
// with the digits 0-9A-Za-z, which sort in the same order as their bytes, so SQLite's default (BINARY)
// ordering of the sort_key column is the user's order. Generated keys never end in '0', so a key can
// always be found between two different generated keys.
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt::sortkey {

/** True when every character is a base-62 digit and the key is not empty. */
bool valid (std::string_view key);

/** A key strictly between lo and hi in byte order. An empty lo means "before everything", an empty hi
    "after everything". Nothing when no such key exists in the alphabet (lo >= hi, equal fractions such
    as "a" and "a0", or a key with characters outside the alphabet); the caller then rebalances. */
std::optional<std::string> between (std::string_view lo, std::string_view hi);

/** n increasing keys strictly between lo and hi (bounds as for between()), found by bisection so their
    length grows with log(n), not n. Nothing when between() fails anywhere. */
std::optional<std::vector<std::string>> betweenMany (std::string_view lo, std::string_view hi, std::size_t n);

/** n keys in increasing order, evenly spaced and as short as possible (for rebalancing a sibling list). */
std::vector<std::string> spread (std::size_t n);

} // namespace sv::virt::sortkey

#include <catch2/catch_test_macros.hpp>
#include "sv/virtual/SortKey.h"
#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace sk = sv::virt::sortkey;

TEST_CASE ("Sort keys: a key between two keys sorts strictly between them in byte order", "[organisation][sortkey]")
{
    CHECK (sk::between ("", "").value() == "V");
    CHECK (*sk::between ("", "V") < "V");
    CHECK (*sk::between ("V", "") > "V");
    CHECK (*sk::between ("a", "b") > "a");
    CHECK (*sk::between ("a", "b") < "b");
    CHECK (*sk::between ("a", "a1") > "a");
    CHECK (*sk::between ("a", "a1") < "a1");
    CHECK (*sk::between ("z", "") > "z");
    // Phase 1 keys (showcase data): "a0000", "a0001" and the plain "a" used for items.
    CHECK (*sk::between ("a0000", "a0001") > "a0000");
    CHECK (*sk::between ("a0000", "a0001") < "a0001");

    // No key exists: equal keys, reversed keys, equal fractions, foreign characters.
    CHECK_FALSE (sk::between ("a", "a"));
    CHECK_FALSE (sk::between ("b", "a"));
    CHECK_FALSE (sk::between ("a", "a0"));
    CHECK_FALSE (sk::between ("a-1", "b"));
    CHECK_FALSE (sk::between ("", "0"));
    CHECK_FALSE (sk::valid (""));
    CHECK_FALSE (sk::valid ("a b"));
}

TEST_CASE ("Sort keys: repeated insertion at random places keeps a strict order, and keys stay short", "[organisation][sortkey]")
{
    std::mt19937 g (12345);
    std::vector<std::string> keys;
    for (int i = 0; i < 3000; ++i)
    {
        std::uniform_int_distribution<std::size_t> at (0, keys.size());
        const std::size_t p = at (g);
        const std::string lo = p > 0 ? keys[p - 1] : std::string();
        const std::string hi = p < keys.size() ? keys[p] : std::string();
        auto k = sk::between (lo, hi);
        REQUIRE (k);
        REQUIRE (sk::valid (*k));
        REQUIRE (k->back() != '0');
        keys.insert (keys.begin() + (std::ptrdiff_t) p, *k);
    }
    CHECK (std::is_sorted (keys.begin(), keys.end()));
    CHECK (std::adjacent_find (keys.begin(), keys.end()) == keys.end());
    std::size_t longest = 0;
    for (auto& k : keys) longest = std::max (longest, k.size());
    CHECK (longest <= 12);   // random insertion: about log62(3000) plus a few digits

    // The worst case for midpoints: always inserting at the front adds a digit about every six
    // insertions (log2 62). The organiser rebalances a sibling list when a key passes 24 digits.
    std::string first = "V";
    for (int i = 0; i < 200; ++i) { auto k = sk::between ("", first); REQUIRE (k); REQUIRE (*k < first); first = *k; }
    CHECK (first.size() >= 30);
    CHECK (first.size() <= 42);
}

TEST_CASE ("Sort keys: many keys at once, and evenly spread keys for rebalancing", "[organisation][sortkey]")
{
    for (std::size_t n : { 1u, 2u, 7u, 61u, 62u, 63u, 1000u, 5000u })
    {
        auto s = sk::spread (n);
        REQUIRE (s.size() == n);
        CHECK (std::is_sorted (s.begin(), s.end()));
        CHECK (std::adjacent_find (s.begin(), s.end()) == s.end());
        for (auto& k : s) { CHECK (sk::valid (k)); CHECK (k.back() != '0'); }
        // Every gap still has room.
        for (std::size_t i = 0; i + 1 < s.size(); ++i) CHECK (sk::between (s[i], s[i + 1]));
    }
    auto many = sk::betweenMany ("a", "b", 1000);
    REQUIRE (many);
    REQUIRE (many->size() == 1000);
    CHECK (std::is_sorted (many->begin(), many->end()));
    CHECK (std::adjacent_find (many->begin(), many->end()) == many->end());
    CHECK (many->front() > "a");
    CHECK (many->back() < "b");
    std::size_t longest = 0;
    for (auto& k : *many) longest = std::max (longest, k.size());
    CHECK (longest <= 12);
    CHECK_FALSE (sk::betweenMany ("b", "a", 3));
    CHECK (sk::betweenMany ("", "", 0)->empty());
}

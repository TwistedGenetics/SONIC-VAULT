#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/SortedView.h"
#include "sv/search/Search.h"
#include "sv/library/Library.h"
#include <random>

using namespace sv::virt;
using orgtest::OrgDb;

// Screen 07 deviation 8: the sorted view ("Order: Name") of a saved order lists every row. The catalogue
// samples' order is the search engine's, taken as it is; SQLite itself is the reference for the collation.

TEST_CASE ("Sorted view: names compare as SQLite's NOCASE compares them", "[organisation][sortedview]")
{
    const std::vector<std::string> names { "amen.wav", "Amen.wav", "AMEN_2.wav", "amen", "Amen_Break_170.wav", "amen break.wav", "Zulu.wav", "_intro.wav", "909 kick.wav",
                                           "a", "B", "b", "", "\xC3\x84mbient.wav", "\xC3\xA4mbient.wav", "Reese_F#.wav", "reese_f.wav", "[x].wav", "~last.wav", "Z", "z~" };
    auto db = sv::db::Database::openInMemory();
    db->exec ("CREATE TABLE n (name TEXT)");
    for (auto& n : names) db->prepare ("INSERT INTO n (name) VALUES (?1)").bind (1, n).exec();
    int pairs = 0;
    for (auto& a : names)
        for (auto& b : names)
        {
            auto st = db->prepare ("SELECT CASE WHEN ?1 < ?2 COLLATE NOCASE THEN -1 WHEN ?1 > ?2 COLLATE NOCASE THEN 1 ELSE 0 END");
            st.bind (1, a).bind (2, b);
            REQUIRE (st.step());
            CAPTURE (a, b);
            CHECK (compareNoCase (a, b) == st.int32 (0));
            ++pairs;
        }
    CHECK (pairs == 441);
}

TEST_CASE ("Sorted view: catalogue rows keep the engine's order exactly; the other rows are placed among them by name", "[organisation][sortedview]")
{
    std::mt19937 rng (20261222);
    const char* stems[] = { "Amen", "amen", "Apache", "Bass", "bass", "Choir", "Dark", "Hoover", "Reese", "reese", "Sub", "Think", "Zulu" };
    int cases = 0, placed = 0;
    for (int round = 0; round < 200; ++round)
    {
        const bool engineSorted = round % 4 != 0;      // every fourth round the "engine" order is arbitrary: it is still kept
        std::vector<SortedViewRow> rows;
        const int n = (int) (rng() % 40);
        for (int i = 0; i < n; ++i) rows.push_back ({ std::string (stems[rng() % 13]) + "_" + std::to_string (rng() % 4) + ".wav", std::nullopt });
        std::vector<std::size_t> catalogue;
        for (std::size_t i = 0; i < rows.size(); ++i) if (rng() % 3 != 0) catalogue.push_back (i);
        auto engine = catalogue;
        if (engineSorted) std::stable_sort (engine.begin(), engine.end(), [&] (std::size_t a, std::size_t b) { return compareNoCase (rows[a].name, rows[b].name) < 0; });
        else std::shuffle (engine.begin(), engine.end(), rng);
        for (std::size_t r = 0; r < engine.size(); ++r) rows[engine[r]].engineRank = r;

        const auto order = sortedViewOrder (rows);
        ++cases;
        // Every row once.
        auto sorted = order; std::sort (sorted.begin(), sorted.end());
        std::vector<std::size_t> every (rows.size()); for (std::size_t i = 0; i < every.size(); ++i) every[i] = i;
        REQUIRE (sorted == every);
        // The catalogue rows, in the view's order, are the engine's result.
        std::vector<std::size_t> seen;
        for (auto i : order) if (rows[i].engineRank) seen.push_back (i);
        REQUIRE (seen == engine);
        // The other rows are in name order among themselves; when the engine's order is by name, so is the whole view.
        std::string last; bool first = true;
        for (auto i : order) if (! rows[i].engineRank) { if (! first) REQUIRE (compareNoCase (last, rows[i].name) <= 0); last = rows[i].name; first = false; ++placed; }
        if (engineSorted)
            for (std::size_t k = 1; k < order.size(); ++k) REQUIRE (compareNoCase (rows[order[k - 1]].name, rows[order[k]].name) <= 0);
        // A row that is not a catalogue sample comes after catalogue rows of the same name.
        for (std::size_t k = 1; k < order.size(); ++k)
            if (engineSorted && rows[order[k]].engineRank && ! rows[order[k - 1]].engineRank) REQUIRE (compareNoCase (rows[order[k - 1]].name, rows[order[k]].name) < 0);
    }
    CHECK (cases == 200);
    CHECK (placed > 1000);
    CHECK (sortedViewOrder ({}).empty());
}

TEST_CASE ("Sorted view: the search engine's results and order for a folder's catalogue samples are what they were", "[organisation][sortedview][search]")
{
    OrgDb t (true, 120);
    Organiser o (*t.db);
    NewNode n; n.kind = NodeKind::folder; n.name = "Breaks";
    const auto folder = *o.create (n);
    std::vector<ItemRef> refs;
    for (auto id : t.samples (60)) if (id % 2 == 0 || id % 5 == 0) refs.push_back ({ ItemRef::Kind::sample, id });
    ORG_REQUIRE_OK (o.addItems (folder, refs));
    const auto vocab = sv::library::Vocabulary::load (*t.db);
    sv::search::Engine engine (*t.db, vocab);
    sv::search::Query q;
    q.collectionNodeId = folder.value;
    q.music = sv::search::Query::Music::include;
    q.limit = 1 << 20;
    // The reference: the same rows ordered by SQLite, written here independently of the engine.
    std::vector<std::int64_t> reference;
    {
        auto st = t.db->prepare ("SELECT s.id FROM collection_items c JOIN sample_files s ON s.id = c.sample_id WHERE c.node_id = ?1 ORDER BY s.filename COLLATE NOCASE, s.id");
        st.bind (1, folder.value);
        while (st.step()) reference.push_back (st.int64 (0));
    }
    REQUIRE (reference.size() == refs.size());
    REQUIRE (reference.size() >= 30);
    std::vector<std::int64_t> ids;
    std::vector<SortedViewRow> rows;
    for (auto& r : engine.run (q)) { rows.push_back ({ r.filename, ids.size() }); ids.push_back (r.id); }
    // The same set, and in name order (rows of equal name may stand either way round: the engine's choice is kept).
    {
        auto a = ids, b = reference; std::sort (a.begin(), a.end()); std::sort (b.begin(), b.end());
        CHECK (a == b);
        for (std::size_t i = 1; i < rows.size(); ++i) CHECK (compareNoCase (rows[i - 1].name, rows[i].name) <= 0);
    }
    // With rows that are not catalogue samples added (as the view adds virtual samples and references not
    // found), the catalogue rows still stand in exactly the engine's order.
    rows.push_back ({ "AAA first.wav", std::nullopt });
    rows.push_back ({ rows[rows.size() / 2].name, std::nullopt });
    rows.push_back ({ "zzz last.wav", std::nullopt });
    const auto order = sortedViewOrder (rows);
    std::vector<std::int64_t> viewIds;
    for (auto i : order) if (rows[i].engineRank) viewIds.push_back (ids[*rows[i].engineRank]);
    CHECK (viewIds == ids);
    CHECK (order.size() == ids.size() + 3);
    CHECK (! rows[order.front()].engineRank);
    CHECK (! rows[order.back()].engineRank);
    // And the engine gives the same answer afterwards.
    std::vector<std::int64_t> again;
    for (auto& r : engine.run (q)) again.push_back (r.id);
    CHECK (again == ids);
}

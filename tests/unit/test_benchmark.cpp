// SV-R21: the search benchmark checks correctness, not only speed. Expected matches come from the
// generator's own record of what it wrote, not from the search engine.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "Synthetic.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/search/Search.h"

namespace {
std::unique_ptr<sv::db::Database> memoryDb()
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, std::filesystem::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    return db;
}
} // namespace

TEST_CASE ("Every benchmark query returns exactly the rows the synthetic data says it should (SV-R21)", "[search][benchmark]")
{
    auto db = memoryDb();
    const auto truth = svault::generateRows (*db, 20000, 1);
    // The ground truth can be recomputed without a database (svault bench-search uses it).
    const auto again = svault::syntheticTruth (20000, 1);
    REQUIRE (again.size() == truth.size());
    for (std::size_t i = 0; i < truth.size(); i += 997)
    {
        CHECK (again[i].slug == truth[i].slug);
        CHECK (again[i].bpm == truth[i].bpm);
        CHECK (again[i].durationMs == truth[i].durationMs);
        CHECK (again[i].favourite == truth[i].favourite);
    }
    const auto vocab = sv::library::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    auto cases = sv::search::standardBenchmarkCases();
    for (auto& c : cases)
    {
        const auto expected = svault::expectedMatches (truth, c.name);
        INFO (c.name);
        REQUIRE (expected >= 0);
        CHECK (expected > 0);                                  // no query may pass by returning nothing
        c.expectedMatches = expected;
    }
    for (const auto& r : sv::search::runBenchmark (e, vocab, cases, 2))
    {
        INFO (r.name << ": " << r.matches << " matches, expected " << r.expected.value_or (-1));
        CHECK (r.correct);
    }
    // A wrong expectation is reported as a failure, whatever the speed.
    cases[0].expectedMatches = 1;
    CHECK_FALSE (sv::search::runBenchmark (e, vocab, { cases[0] }, 1)[0].correct);
}

TEST_CASE ("Search: phrase plurals and named breaks (SV-R21)", "[search]")
{
    auto db = memoryDb();
    const auto vocab = sv::library::Vocabulary::load (*db);
    const auto drum = sv::search::parseQueryText (vocab, "drum loops");
    REQUIRE (drum.query.categories.size() == 1);
    CHECK (drum.query.categories[0] == vocab.bySlug ("category", "loop.drum")->taxonId);
    const auto amen = sv::search::parseQueryText (vocab, "amen");
    REQUIRE (amen.query.categories.size() == 1);
    CHECK (amen.query.categories[0] == vocab.bySlug ("category", "loop.break")->taxonId);
    CHECK (amen.query.text == "amen");                           // and the name must say "amen"
    const auto brk = sv::search::parseQueryText (vocab, "breaks");
    CHECK (brk.query.text.empty());                              // a plain category word is not also text
}

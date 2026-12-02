// SV-R21: the search benchmark checks correctness, not only speed. Expected matches come from the
// generator's own record of what it wrote, not from the search engine.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "Synthetic.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/search/Search.h"
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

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

// Status and content-type values are bound as parameters (5b3beec). The 100k benchmark's plans were
// checked unchanged by that on a SQLite without STAT4 only. The bundled SQLite (macOS and Windows
// builds) has STAT4, which plans with the values of a constraint: a bound value must get the same plan
// as the same value written into the SQL. Statements are prepared with sqlite3_prepare_v3, so SQLite
// plans again with the bound values. Checked here on a generated library whose statuses and types are
// skewed (rare and common values), after ANALYZE. The literal form is built only in this test, from the
// fixed values below. Prints one line per statement, so CI can show the plans.
namespace {
using PlanBinder = std::function<void (sv::db::Statement&)>;

/** EXPLAIN QUERY PLAN as indented lines: the plan tree, without the VDBE ids (which follow the text). */
std::vector<std::string> queryPlan (sv::db::Database& db, const std::string& sql, const PlanBinder& bind)
{
    auto st = db.prepare ("EXPLAIN QUERY PLAN " + sql);
    bind (st);
    std::map<std::int64_t, int> depth;
    std::vector<std::string> out;
    while (st.step())
    {
        const auto id = st.int64 (0), parent = st.int64 (1);
        const auto p = depth.find (parent);
        const int d = p == depth.end() ? 0 : p->second + 1;
        depth[id] = d;
        out.push_back (std::string ((std::size_t) d * 2, ' ') + st.text (3));
    }
    return out;
}

std::vector<std::int64_t> resultIds (sv::db::Database& db, const std::string& sql, const PlanBinder& bind)
{
    auto st = db.prepare (sql);
    bind (st);
    std::vector<std::int64_t> ids;
    while (st.step()) ids.push_back (st.int64 (0));
    return ids;
}

/** The engine's SQL with its value placeholders (?10 and up) replaced by the values as SQL literals. */
std::string withLiterals (const std::string& text, const std::vector<std::string>& params)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '?' && i + 1 < text.size() && std::isdigit ((unsigned char) text[i + 1]))
        {
            std::size_t j = i + 1;
            std::size_t n = 0;
            while (j < text.size() && std::isdigit ((unsigned char) text[j])) n = n * 10 + (std::size_t) (text[j++] - '0');
            if (n >= 10)
            {
                REQUIRE (n - 10 < params.size());
                out += '\'';
                for (char c : params[n - 10]) out += c == '\'' ? std::string ("''") : std::string (1, c);
                out += '\'';
                i = j - 1;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

std::string joined (const std::vector<std::string>& lines, const char* sep)
{
    std::string s;
    for (const auto& l : lines) s += (s.empty() ? "" : sep) + l;
    return s;
}
} // namespace

TEST_CASE ("Bound status and content-type values get the same query plan as the same values written as literals, with STAT4 where it is built in", "[search][benchmark][print-on-pass]")
{
    auto db = memoryDb();
    svault::generateRows (*db, 20000, 1);
    // Rare and common values, so that a plan could depend on the value.
    db->exec ("UPDATE sample_files SET status = CASE WHEN id % 997 = 0 THEN 'corrupt' WHEN id % 499 = 0 THEN 'unsupported'"
              " WHEN id % 211 = 0 THEN 'discovered' WHEN id % 101 = 0 THEN 'missing' WHEN id % 13 = 0 THEN 'offline' ELSE status END");
    db->exec ("UPDATE sample_files SET content_type = 'track' WHERE id % 307 = 0");
    db->exec ("UPDATE sample_files SET content_type = 'dj_mix' WHERE id % 401 = 0");
    db->exec ("UPDATE sample_files SET content_type_user = 'loop' WHERE id % 53 = 0");
    db->exec ("ANALYZE");
    const bool stat4 = db->scalarInt ("SELECT count(*) FROM pragma_compile_options WHERE compile_options = 'ENABLE_STAT4'") > 0;
    const auto stat4Rows = stat4 ? db->scalarInt ("SELECT count(*) FROM sqlite_stat4 WHERE tbl = 'sample_files' AND idx = 'idx_samples_status'") : 0;
    std::printf ("SQLite %s; STAT4 compiled in: %s; sqlite_stat4 samples for idx_samples_status: %lld\n", db->sqliteVersion().c_str(),
                 stat4 ? "yes" : "no", (long long) stat4Rows);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sqlite_stat1 WHERE tbl = 'sample_files' AND idx = 'idx_samples_status'") == 1);
    if (stat4) REQUIRE (stat4Rows > 0);              // where STAT4 is built in, it really has the values to plan with

    const auto vocab = sv::library::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    const auto libraryId = db->scalarInt ("SELECT id FROM libraries");
    const std::string folder = db->scalarText ("SELECT rel_path FROM folders WHERE rel_path <> '' ORDER BY id LIMIT 1");
    struct Case { const char* name; std::vector<std::string> statuses, types; std::string text; bool scoped = false; };
    const Case cases[] = {
        { "rare status", { "missing" }, {}, "" },
        { "common status", { "analysed" }, {}, "" },
        { "two rare statuses", { "missing", "corrupt" }, {}, "" },
        { "common and rare status", { "analysed", "discovered" }, {}, "" },
        { "rare type", {}, { "track" }, "" },
        { "common type", {}, { "loop" }, "" },
        { "two rare types", {}, { "track", "dj_mix" }, "" },
        { "status, type and text", { "analysed" }, { "loop" }, "amen" },
        { "status, type, library and folder", { "analysed", "missing" }, { "one_shot", "break" }, "", true },
    };
    int statusIndexPlans = 0;
    for (const auto& c : cases)
    {
        sv::search::Query q;
        q.statuses = c.statuses;
        q.contentTypes = c.types;
        q.text = c.text;
        if (c.scoped) { q.libraryId = libraryId; q.folderRelPath = folder; }
        const auto matches = e.count (q);
        q.expectedMatches = matches;                   // as the app and the benchmark do before fetching a page
        for (bool countOnly : { true, false })
        {
            const auto s = e.sqlWithParams (q, countOnly);
            REQUIRE_FALSE (s.params.empty());
            const std::string literal = withLiterals (s.text, s.params);
            const auto common = [&] (sv::db::Statement& st)
            {
                const auto fts = sv::search::ftsExpression (q.text);
                if (! fts.empty()) st.bind (1, fts);
                if (q.libraryId && q.folderRelPath && ! q.folderRelPath->empty()) st.bind (2, *q.folderRelPath);
            };
            const PlanBinder bound = [&] (sv::db::Statement& st) { common (st); for (std::size_t i = 0; i < s.params.size(); ++i) st.bind ((int) (10 + i), s.params[i]); };
            const auto boundPlan = queryPlan (*db, s.text, bound), literalPlan = queryPlan (*db, literal, common);
            const std::string label = std::string (c.name) + (countOnly ? " [count]" : " [page]");
            INFO (label << " (" << matches << " matches)\nbound plan:\n" << joined (boundPlan, "\n") << "\nliteral plan:\n" << joined (literalPlan, "\n"));
            CHECK (boundPlan == literalPlan);
            CHECK (resultIds (*db, s.text, bound) == resultIds (*db, literal, common));
            std::printf ("%-44s %-6s %s: %s\n", label.c_str(), std::to_string (matches).c_str(), boundPlan == literalPlan ? "same plan" : "PLANS DIFFER",
                         joined (boundPlan, " / ").c_str());
            for (const auto& l : boundPlan) statusIndexPlans += l.find ("idx_samples_status") != std::string::npos ? 1 : 0;
        }
        CHECK (matches > 0);
    }
    // The plans are not all the same full scan: the status index is chosen for some of them.
    CHECK (statusIndexPlans > 0);
}

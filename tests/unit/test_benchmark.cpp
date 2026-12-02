// SV-R21: the search benchmark checks correctness, not only speed. Expected matches come from the
// generator's own record of what it wrote, not from the search engine.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "Synthetic.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/search/Search.h"
#include <algorithm>
#include <cctype>
#include <chrono>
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

// Status and content-type values are bound as parameters (5b3beec). Their plans were first compared on
// a SQLite without STAT4. The bundled SQLite (every CI job) has STAT4, which plans with the values of a
// constraint; with sqlite3_prepare_v3 SQLite plans a statement again with its bound values when one of
// them could change the plan. This test checks the plan that actually runs:
//  - the engine's own count and run statements are traced when they finish (sqlite3_trace_v2, profile):
//    full-scan steps, times planned again ("re-prepared") and run time are read from the statement;
//  - a replica of each, prepared and bound as the engine does, is executed and then explained in place
//    (sqlite3_stmt_explain), which shows the plan of that executed statement with its bound values;
//  - the same for the statement with the values written as literals (built only here, from fixed values).
// The executed plans and the full-scan steps must be equal. Also printed, not checked: the same statement
// with a single status written as "= ?" instead of "IN (?)" (a candidate correction), and timings on the
// 100k generated library (figures of this machine: the sandbox or a hosted CI runner, not the reference Mac).
// The SQLite C API is declared here: sv_db exposes the connection (Database::handle) but not the header.
extern "C" {
const char* sqlite3_sql (sqlite3_stmt*);
sqlite3_stmt* sqlite3_next_stmt (sqlite3*, sqlite3_stmt*);
int sqlite3_stmt_status (sqlite3_stmt*, int op, int resetFlag);
int sqlite3_stmt_explain (sqlite3_stmt*, int mode);
int sqlite3_reset (sqlite3_stmt*);
int sqlite3_step (sqlite3_stmt*);
long long sqlite3_column_int64 (sqlite3_stmt*, int);
const unsigned char* sqlite3_column_text (sqlite3_stmt*, int);
int sqlite3_trace_v2 (sqlite3*, unsigned mask, int (*callback) (unsigned, void*, void*, void*), void* context);
int sqlite3_db_config (sqlite3*, int op, ...);
}

#if defined(__SANITIZE_ADDRESS__)
  #define SV_TEST_SANITIZED 1
#elif defined(__has_feature)
  #if __has_feature(address_sanitizer)
    #define SV_TEST_SANITIZED 1
  #endif
#endif

namespace {
using PlanBinder = std::function<void (sv::db::Statement&)>;
constexpr int stmtFullscanStep = 1, stmtReprepare = 5;   // SQLITE_STMTSTATUS_FULLSCAN_STEP, _REPREPARE
constexpr unsigned traceProfile = 0x02;                  // SQLITE_TRACE_PROFILE
constexpr int sqliteRow = 100;                           // SQLITE_ROW
constexpr int dbconfigEnableQpsg = 1007;                 // SQLITE_DBCONFIG_ENABLE_QPSG

/** What one finished statement did, from SQLite's own counters. */
struct Executed { long long fullscanSteps = -1, reprepared = -1; double ms = -1; };

/** The engine's statements, as they finish, by SQL text (the last execution of each). */
struct StatementTrace
{
    sv::db::Database& db;
    std::map<std::string, Executed> finished;
    explicit StatementTrace (sv::db::Database& d) : db (d) { sqlite3_trace_v2 (db.handle(), traceProfile, &StatementTrace::callback, this); }
    ~StatementTrace() { sqlite3_trace_v2 (db.handle(), 0, nullptr, nullptr); }
    static int callback (unsigned type, void* self, void* statement, void* nanos)
    {
        if (type != traceProfile) return 0;
        auto* st = (sqlite3_stmt*) statement;
        Executed x;
        x.fullscanSteps = sqlite3_stmt_status (st, stmtFullscanStep, 0);
        x.reprepared = sqlite3_stmt_status (st, stmtReprepare, 0);
        x.ms = (double) *(long long*) nanos / 1e6;
        if (const char* sql = sqlite3_sql (st)) static_cast<StatementTrace*> (self)->finished[sql] = x;
        return 0;
    }
};

/** The live statement of `db` whose text is `sql`. */
sqlite3_stmt* rawStatement (sv::db::Database& db, const std::string& sql)
{
    for (sqlite3_stmt* p = sqlite3_next_stmt (db.handle(), nullptr); p; p = sqlite3_next_stmt (db.handle(), p))
        if (const char* s = sqlite3_sql (p); s && sql == s) return p;
    return nullptr;
}

/** Plan rows as indented lines (the tree; VDBE ids left out), read from an EXPLAIN QUERY PLAN statement. */
std::vector<std::string> planRows (sqlite3_stmt* st)
{
    std::map<long long, int> depth;
    std::vector<std::string> out;
    while (sqlite3_step (st) == sqliteRow)
    {
        const auto id = sqlite3_column_int64 (st, 0), parent = sqlite3_column_int64 (st, 1);
        const auto p = depth.find (parent);
        const int d = p == depth.end() ? 0 : p->second + 1;
        depth[id] = d;
        const auto* text = sqlite3_column_text (st, 3);
        out.push_back (std::string ((std::size_t) d * 2, ' ') + (text ? (const char*) text : ""));
    }
    return out;
}

/** Prepares `sql` as the engine does (Database::prepare, sqlite3_prepare_v3), binds, runs it to the end,
    reads its counters, then explains that executed statement in place. */
struct Run { std::vector<std::int64_t> ids; Executed counters; std::vector<std::string> plan; };
Run executeAndExplain (sv::db::Database& db, const std::string& sql, const PlanBinder& bind)
{
    Run r;
    auto st = db.prepare (sql);
    bind (st);
    while (st.step()) r.ids.push_back (st.int64 (0));
    sqlite3_stmt* raw = rawStatement (db, sql);
    REQUIRE (raw != nullptr);
    r.counters.fullscanSteps = sqlite3_stmt_status (raw, stmtFullscanStep, 0);
    r.counters.reprepared = sqlite3_stmt_status (raw, stmtReprepare, 0);
    sqlite3_reset (raw);
    REQUIRE (sqlite3_stmt_explain (raw, 2) == 0);
    r.plan = planRows (raw);
    return r;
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

/** The candidate correction, for the probe only: one status written as "s.status = ?10". */
std::string singleStatusAsEquality (const std::string& text)
{
    const std::string in = "s.status IN (?10)";
    const auto at = text.find (in);
    return at == std::string::npos ? std::string() : text.substr (0, at) + "s.status = ?10" + text.substr (at + in.size());
}

std::string joined (const std::vector<std::string>& lines, const char* sep)
{
    std::string s;
    for (const auto& l : lines) s += (s.empty() ? "" : sep) + l;
    return s;
}

std::string trimmed (const std::string& s) { const auto a = s.find_first_not_of (' '); return a == std::string::npos ? s : s.substr (a); }

PlanBinder binderFor (const sv::search::Query& q, const std::vector<std::string>* params)
{
    return [q, params] (sv::db::Statement& st)
    {
        const auto fts = sv::search::ftsExpression (q.text);
        if (! fts.empty()) st.bind (1, fts);
        if (q.libraryId && q.folderRelPath && ! q.folderRelPath->empty()) st.bind (2, *q.folderRelPath);
        if (params) for (std::size_t i = 0; i < params->size(); ++i) st.bind ((int) (10 + i), (*params)[i]);
    };
}

/** Median and minimum, in ms, of `runs` executions of `sql` (prepare, bind, step to the end, finalize). */
std::pair<double, double> timed (sv::db::Database& db, const std::string& sql, const PlanBinder& bind, int runs)
{
    std::vector<double> ms;
    for (int i = 0; i < runs; ++i)
    {
        const auto t0 = std::chrono::steady_clock::now();
        auto st = db.prepare (sql);
        bind (st);
        std::int64_t n = 0;
        while (st.step()) ++n;
        ms.push_back (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
        CHECK (n >= 1);
    }
    std::sort (ms.begin(), ms.end());
    return { ms[ms.size() / 2], ms.front() };
}

/** Times count and page for "common status" and "common and rare status" in every form (printed only). */
void timeStatusQueries (sv::db::Database& db, const char* library)
{
#if defined(SV_TEST_SANITIZED)
    const char* build = "a sanitizer build (times not representative)";
#else
    const char* build = "an optimised build";
#endif
    struct Form { std::string name, sql; PlanBinder bind; std::vector<std::string> plan; std::vector<double> ms; };
    const auto vocab = sv::library::Vocabulary::load (db);
    sv::search::Engine e (db, vocab);
    std::printf ("\nTimes on %s, %s; median / minimum of 7 runs, ms; figures of this machine (the sandbox or a hosted CI runner), not the reference Mac\n", library, build);
    for (const auto& statuses : { std::vector<std::string> { "analysed" }, std::vector<std::string> { "analysed", "discovered" } })
        for (bool countOnly : { true, false })
        {
            sv::search::Query q;
            q.statuses = statuses;
            q.expectedMatches = e.count (q);
            const auto s = e.sqlWithParams (q, countOnly);
            const auto params = s.params;
            std::vector<Form> forms;
            forms.push_back ({ "bound (engine's SQL)", s.text, binderFor (q, &params), {}, {} });
            forms.push_back ({ "literal", withLiterals (s.text, s.params), binderFor (q, nullptr), {}, {} });
            if (const auto eq = singleStatusAsEquality (s.text); ! eq.empty()) forms.push_back ({ "probe \"= ?\"", eq, binderFor (q, &params), {}, {} });
            if (countOnly)
            {
                const std::string from = "FROM sample_files s WHERE";
                const auto lit = withLiterals (s.text, s.params);
                REQUIRE (lit.find (from) != std::string::npos);
                const auto head = lit.substr (0, lit.find (from)), tail = lit.substr (lit.find (from) + from.size());
                forms.push_back ({ "forced full scan", head + "FROM sample_files s NOT INDEXED WHERE" + tail, binderFor (q, nullptr), {}, {} });
                forms.push_back ({ "forced status index", head + "FROM sample_files s INDEXED BY idx_samples_status WHERE" + tail, binderFor (q, nullptr), {}, {} });
            }
            for (auto& f : forms) { f.plan = executeAndExplain (db, f.sql, f.bind).plan; (void) timed (db, f.sql, f.bind, 1); }
            for (int r = 0; r < 7; ++r)
                for (auto& f : forms) f.ms.push_back (timed (db, f.sql, f.bind, 1).first);
            std::printf ("%s%s, %lld matches:\n", statuses.size() == 1 ? "common status" : "common and rare status", countOnly ? " [count]" : " [page]", (long long) q.expectedMatches);
            for (auto& f : forms)
            {
                std::sort (f.ms.begin(), f.ms.end());
                std::printf ("  %-22s %8.2f / %8.2f   %s\n", f.name.c_str(), f.ms[f.ms.size() / 2], f.ms.front(), trimmed (f.plan.empty() ? std::string() : f.plan.front()).c_str());
            }
        }
}
} // namespace

TEST_CASE ("Bound status and content-type values get the same query plan as the same values written as literals, with STAT4 where it is built in", "[search][benchmark][print-on-pass]")
{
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
        // The query planner stability guarantee (QPSG) would stop SQLite planning with bound values at all.
        int qpsg = -1;
        sqlite3_db_config (db->handle(), dbconfigEnableQpsg, -1, &qpsg);
        const bool qpsgCompiled = db->scalarInt ("SELECT count(*) FROM pragma_compile_options WHERE compile_options = 'ENABLE_QPSG'") > 0;
        std::printf ("SQLite %s; STAT4 compiled in: %s; sqlite_stat4 samples for idx_samples_status: %lld; QPSG on this connection: %s (compiled in: %s)\n",
                     db->sqliteVersion().c_str(), stat4 ? "yes" : "no", (long long) stat4Rows, qpsg == 1 ? "on" : qpsg == 0 ? "off" : "unknown",
                     qpsgCompiled ? "yes" : "no");
        REQUIRE (db->scalarInt ("SELECT count(*) FROM sqlite_stat1 WHERE tbl = 'sample_files' AND idx = 'idx_samples_status'") == 1);
        if (stat4) REQUIRE (stat4Rows > 0);          // where STAT4 is built in, it really has the values to plan with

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
        std::printf ("statement                                    matches executed plans (bound = literal)  re-prepared  full-scan steps bound/literal  plan run with the bound values\n");
        int statusIndexPlans = 0;
        for (const auto& c : cases)
        {
            sv::search::Query q;
            q.statuses = c.statuses;
            q.contentTypes = c.types;
            q.text = c.text;
            if (c.scoped) { q.libraryId = libraryId; q.folderRelPath = folder; }
            const auto matches = e.count (q);
            q.expectedMatches = matches;               // as the app and the benchmark do before fetching a page
            for (bool countOnly : { true, false })
            {
                const auto s = e.sqlWithParams (q, countOnly);
                REQUIRE_FALSE (s.params.empty());
                const std::string label = std::string (c.name) + (countOnly ? " [count]" : " [page]");
                // The engine's own statement, as it runs.
                Executed engine;
                {
                    StatementTrace trace (*db);
                    if (countOnly) (void) e.count (q); else (void) e.run (q);
                    REQUIRE (trace.finished.count (s.text) == 1);
                    engine = trace.finished[s.text];
                }
                const auto bound = executeAndExplain (*db, s.text, binderFor (q, &s.params));
                const auto literal = executeAndExplain (*db, withLiterals (s.text, s.params), binderFor (q, nullptr));
                INFO (label << " (" << matches << " matches)\nexecuted plan, bound:\n" << joined (bound.plan, "\n") << "\nexecuted plan, literal:\n" << joined (literal.plan, "\n")
                      << "\nfull-scan steps: engine " << engine.fullscanSteps << ", bound replica " << bound.counters.fullscanSteps << ", literal " << literal.counters.fullscanSteps
                      << "; re-prepared: engine " << engine.reprepared << ", bound replica " << bound.counters.reprepared);
                CHECK (bound.counters.fullscanSteps == engine.fullscanSteps);   // the replica runs as the engine's statement does
                CHECK (bound.counters.reprepared == engine.reprepared);
                CHECK (bound.plan == literal.plan);                            // the plan that ran
                CHECK (engine.fullscanSteps == literal.counters.fullscanSteps);
                CHECK (bound.ids == literal.ids);
                std::printf ("%-44s %-7lld %-36s %-12lld %lld/%lld %s\n", label.c_str(), (long long) matches, bound.plan == literal.plan ? "same" : "DIFFER",
                             engine.reprepared, engine.fullscanSteps, literal.counters.fullscanSteps, joined (bound.plan, " /").c_str());
                if (bound.plan != literal.plan) std::printf ("%-44s %-7s %-36s %-12s %s %s\n", "", "", "  literal:", "", "", joined (literal.plan, " /").c_str());
                // Probe (printed, not checked): one status written as "= ?" instead of "IN (?)".
                if (const auto eq = singleStatusAsEquality (s.text); ! eq.empty())
                {
                    const auto probe = executeAndExplain (*db, eq, binderFor (q, &s.params));
                    std::printf ("%-44s %-7s probe \"= ?\": %-21s %-12lld %lld/%lld %s\n", "", "", probe.plan == literal.plan ? "same as literal" : "differs from literal",
                                 probe.counters.reprepared, probe.counters.fullscanSteps, literal.counters.fullscanSteps, joined (probe.plan, " /").c_str());
                    CHECK (probe.ids == literal.ids);
                }
                for (const auto& l : bound.plan) statusIndexPlans += l.find ("idx_samples_status") != std::string::npos ? 1 : 0;
            }
            CHECK (matches > 0);
        }
        // The plans are not all the same full scan: the status index is chosen for some of them.
        CHECK (statusIndexPlans > 0);
        timeStatusQueries (*db, "this 20,000-file library (statuses and types skewed)");
    }

    // Cost: the 100k generated library as `svault gen-rows --count 100000 --seed 1` makes it (every file
    // analysed), after ANALYZE; then the same library with the statuses and types skewed as above, after
    // ANALYZE again (where STAT4 can make a bound and a written value plan differently). Each form is
    // prepared, bound, run to the end and finalized; one warm-up, then seven runs, interleaved. For count,
    // the two plans forced (NOT INDEXED, INDEXED BY the status index) show what each plan costs on this
    // machine, with or without STAT4. Printed, not checked.
    {
        auto db = memoryDb();
        svault::generateRows (*db, 100000, 1);
        db->exec ("ANALYZE");
        timeStatusQueries (*db, "the 100k generated library (every file analysed)");
        db->exec ("UPDATE sample_files SET status = CASE WHEN id % 997 = 0 THEN 'corrupt' WHEN id % 499 = 0 THEN 'unsupported'"
                  " WHEN id % 211 = 0 THEN 'discovered' WHEN id % 101 = 0 THEN 'missing' WHEN id % 13 = 0 THEN 'offline' ELSE status END");
        db->exec ("UPDATE sample_files SET content_type = 'track' WHERE id % 307 = 0");
        db->exec ("UPDATE sample_files SET content_type = 'dj_mix' WHERE id % 401 = 0");
        db->exec ("UPDATE sample_files SET content_type_user = 'loop' WHERE id % 53 = 0");
        db->exec ("ANALYZE");
        timeStatusQueries (*db, "the same library with statuses and types skewed as above (about 90 % analysed)");
    }
}

#include "sv/search/SmartEvaluator.h"
#include "sv/db/Database.h"
#include "sv/library/NameParser.h"
#include <algorithm>
#include <chrono>

// sqlite3.h is private to sv_db; the one SQLite function used here is declared with its exact signature
// (SQLite's C API, stable since 3.6) and resolved from the SQLite library sv_db links.
struct sqlite3;
extern "C" void sqlite3_progress_handler (sqlite3*, int, int (*) (void*), void*);

namespace sv::search {

QueryInterrupt::QueryInterrupt (db::Database& db, std::function<bool()> stop) : database (db), stopNow (std::move (stop))
{
    sqlite3_progress_handler (database.handle(), 1000, &QueryInterrupt::callback, this);
}

QueryInterrupt::~QueryInterrupt() { sqlite3_progress_handler (database.handle(), 0, nullptr, nullptr); }

int QueryInterrupt::callback (void* self) { return static_cast<QueryInterrupt*> (self)->stopNow() ? 1 : 0; }

SmartEvaluator::SmartEvaluator (std::filesystem::path databaseFile) : file (std::move (databaseFile)) {}

SmartEvaluator::~SmartEvaluator()
{
    cancel();
    std::lock_guard<std::mutex> lock (jobsMutex);
    for (auto& j : jobs) if (j.valid()) j.wait();
}

std::uint64_t SmartEvaluator::start (const SmartQuery& q, std::vector<Query> narrowedBy, bool hideOffline, std::function<void (Result)> done)
{
    const auto mine = ++generation;
    std::lock_guard<std::mutex> lock (jobsMutex);
    // Finished jobs are forgotten here, so the list stays short.
    jobs.erase (std::remove_if (jobs.begin(), jobs.end(), [] (std::future<void>& f) { return f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }),
                jobs.end());
    jobs.push_back (std::async (std::launch::async, [this, q, narrowedBy = std::move (narrowedBy), hideOffline, mine, done = std::move (done)]
    {
        Result r;
        r.generation = mine;
        const auto t0 = std::chrono::steady_clock::now();
        try
        {
            auto db = db::Database::open (file, db::Database::Mode::readOnly);
            QueryInterrupt interrupt (*db, [this, mine] { return generation.load() != mine; });   // superseded: stop at once
            const auto vocab = library::Vocabulary::load (*db);
            Engine engine (*db, vocab);
            auto compiled = compile (q, *db, vocab);
            compiled.query.also = narrowedBy;
            compiled.query.hideOffline = hideOffline;
            if (! compiled.ok()) r.problem = compiled.problems.front();
            else if (generation.load() == mine) r.rows = resultRows (engine, compiled);
        }
        catch (const std::exception& e)
        {
            if (generation.load() != mine) return;                 // interrupted because a newer evaluation started
            r.problem = std::string ("the smart folder could not be read (") + e.what() + ")";
        }
        r.ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        if (generation.load() == mine && done) done (std::move (r));
    }));
    return mine;
}

void SmartEvaluator::cancel() { ++generation; }

} // namespace sv::search

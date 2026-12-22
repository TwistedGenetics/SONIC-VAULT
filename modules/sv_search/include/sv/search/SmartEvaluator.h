#pragma once
// Smart folders evaluated off the interface thread (Stream B; SV-R26: the interface never waits for a
// large scope). A smart folder that matches Any is the union of one search per rule, so listing or
// counting it reads every row of its scope (resultRows): on 100,000 rows that took about half a second in
// the sandbox. The evaluator runs it on a worker with its own read-only connection; start() returns at
// once, and the result is delivered on the worker unless a newer start() or cancel() superseded it.
#include "sv/search/SmartQuery.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::search {

/** While it exists, every statement on db stops (SQLite's progress handler, about every thousand virtual
    machine steps) as soon as stop() returns true; the statement then fails with an interrupt error. For a
    worker's own connection, so superseded work ends early and nobody waits for it on exit. */
class QueryInterrupt
{
public:
    QueryInterrupt (db::Database& db, std::function<bool()> stop);
    ~QueryInterrupt();
    QueryInterrupt (const QueryInterrupt&) = delete;
    QueryInterrupt& operator= (const QueryInterrupt&) = delete;
private:
    db::Database& database;
    std::function<bool()> stopNow;
    static int callback (void* self);
};

class SmartEvaluator
{
public:
    struct Result
    {
        std::uint64_t generation = 0;
        std::vector<Row> rows;             // every result, in the smart folder's order
        std::string problem;               // a rule that cannot be applied, or why the evaluation failed
        double ms = 0;                     // time on the worker
    };
    explicit SmartEvaluator (std::filesystem::path databaseFile);
    /** Stops the evaluations still running (QueryInterrupt) and waits for them; their results are dropped. */
    ~SmartEvaluator();
    SmartEvaluator (const SmartEvaluator&) = delete;
    SmartEvaluator& operator= (const SmartEvaluator&) = delete;

    /** Starts evaluating q and returns its generation without waiting. done runs on the worker thread,
        only if no newer start() or cancel() came first. */
    std::uint64_t start (const SmartQuery& q, std::function<void (Result)> done) { return start (q, {}, false, std::move (done)); }
    /** The same, narrowed by what is typed in the search field (Query::also) and without offline files. */
    std::uint64_t start (const SmartQuery& q, std::vector<Query> narrowedBy, bool hideOffline, std::function<void (Result)> done);
    /** Drops the result of whatever is running. */
    void cancel();
    /** The generation of the latest start() (0 before any). */
    std::uint64_t current() const { return generation.load(); }

private:
    std::filesystem::path file;
    std::atomic<std::uint64_t> generation { 0 };
    std::mutex jobsMutex;
    std::vector<std::future<void>> jobs;
};

} // namespace sv::search

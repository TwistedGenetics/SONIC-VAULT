#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/OrganisationWorker.h"
#include "sv/virtual/UndoSession.h"
#include <chrono>
#include <future>
#include <mutex>

using namespace sv::virt;

namespace {
double msSince (std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); }

// SV-R26's long-interval criterion for the interface (StallMonitor: intervals over 83 ms are long). The
// calls the interface makes must return within it; nothing here sets a new limit.
constexpr double interfaceLimitMs = 83.0;

template <typename T>
T waitFor (std::future<T>& f)
{
    REQUIRE (f.wait_for (std::chrono::minutes (5)) == std::future_status::ready);
    return f.get();
}
} // namespace

// SV-R26 (lead's item, 14 December): a restore of a large organisation runs on a worker with its own
// connection, reports its progress and can be stopped; the interface thread only starts it. 50,000
// references in 100 folders, as in the benchmark of 2 December (1.6 s for the restore there).
TEST_CASE ("SV-R26: checking, restoring, undoing and redoing a 50,000-item organisation run on a worker with progress; a cancelled restore changes nothing", "[organisation][backup][worker][ui]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    auto db = sv::db::openLibraryDatabase (file);
    orgtest::applyProposed (*db);
    svault::generateRows (*db, 5000, 31);
    Organiser o (*db);
    std::vector<std::int64_t> samples;
    { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id"); while (st.step()) samples.push_back (st.int64 (0)); }
    REQUIRE (samples.size() == 5000);
    std::vector<NodeId> sets;
    {
        NewNode g; g.kind = NodeKind::group; g.name = "Projects";
        const auto group = *o.create (g);
        for (int set = 0; set < 4; ++set)
        {
            NewNode sg; sg.kind = NodeKind::group; sg.name = "Set " + std::to_string (set + 1); sg.parent = group;
            sets.push_back (*o.create (sg));
            for (int f = set * 25; f < set * 25 + 25; ++f)
            {
                NewNode n; n.name = "Folder " + std::to_string (f); n.parent = sets.back();
                const auto folder = *o.create (n);
                std::vector<ItemRef> refs;
                for (int k = 0; k < 500; ++k) refs.push_back ({ ItemRef::Kind::sample, samples[(std::size_t) ((f * 37 + k) % 5000)] });
                ORG_REQUIRE_OK (o.addItems (folder, refs));
            }
        }
        ORG_REQUIRE_OK (o.saveSearch ("Reese", orgtest::textQuery ("reese")));
    }
    REQUIRE (db->scalarInt ("SELECT count(*) FROM collection_items") == 50000);
    const auto backupFile = dir.path / "Organisation.svorg.json";

    OrganisationWorker worker (file);

    // 1. The backup is written on the worker.
    {
        auto written = std::make_shared<std::promise<Result<void>>>();   // shared: the worker's callback may outlive this scope
        auto f = written->get_future();
        BackupOptions bo;
        const auto t0 = std::chrono::steady_clock::now();
        worker.backup (backupFile, bo, [written] (Result<void> r) { written->set_value (std::move (r)); });
        const double startMs = msSince (t0);
        CHECK (startMs < interfaceLimitMs);
        ORG_REQUIRE_OK (waitFor (f));
        REQUIRE (std::filesystem::exists (backupFile));
    }

    // 2. The check (read the file, match every reference) on the worker, with progress.
    RestorePlan plan;
    double checkStartMs = 0, checkWorkerMs = 0;
    {
        auto checked = std::make_shared<std::promise<Result<RestorePlan>>>();   // shared: the worker's callback may outlive this scope
        auto f = checked->get_future();
        std::mutex m;
        std::size_t lastDone = 0, lastTotal = 0, calls = 0;
        bool monotonic = true;
        const auto t0 = std::chrono::steady_clock::now();
        worker.check (backupFile, [&] (std::size_t d, std::size_t t)
                      { std::lock_guard<std::mutex> l (m); monotonic = monotonic && d >= lastDone; lastDone = d; lastTotal = t; ++calls; },
                      [checked] (Result<RestorePlan> r) { checked->set_value (std::move (r)); });
        checkStartMs = msSince (t0);
        auto r = waitFor (f);
        checkWorkerMs = msSince (t0);
        ORG_REQUIRE_OK (r);
        plan = std::move (*r);
        CHECK (checkStartMs < interfaceLimitMs);
        CHECK (plan.items.size() == 50000);
        CHECK (plan.byContent == 50000);
        CHECK (monotonic);
        CHECK (calls > 50);
        CHECK (lastTotal == 50000);
    }

    // Shared with the worker, never copied: a copy of this plan alone took 160 ms on the calling thread.
    const auto sharedPlan = std::make_shared<const RestorePlan> (std::move (plan));
    const std::string tablesBefore = orgtest::dumpTables (*db);
    const std::string treeBefore = orgtest::dumpTree (*db);
    const auto journalBefore = db->scalarInt ("SELECT count(*) FROM command_journal");
    RestoreOptions ro;
    ro.mode = RestoreMode::replace;
    ro.confirmReplace = true;
    ro.safetyBackup = dir.path / "safety.svorg.json";

    // 3. Cancelled part-way through the rows: nothing changes (one transaction, rolled back).
    {
        auto finished = std::make_shared<std::promise<Result<OrganisationWorker::Restored>>>();   // shared: the worker's callback may outlive this scope
        auto f = finished->get_future();
        std::size_t seenRows = 0;
        worker.restore (sharedPlan, ro, [&] (const RestoreProgress& p)
                        {
                            if (p.stage == RestoreProgress::Stage::rows && p.done >= 10000 && seenRows == 0) { seenRows = p.done; worker.cancel(); }
                        },
                        [finished] (Result<OrganisationWorker::Restored> r) { finished->set_value (std::move (r)); });
        auto r = waitFor (f);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::cancelled);
        CHECK (seenRows >= 10000);
        CHECK (orgtest::dumpTables (*db) == tablesBefore);
        CHECK (db->scalarInt ("SELECT count(*) FROM command_journal") == journalBefore);
        CHECK (db->checkIntegrity (false).ok);
    }

    // 4. The full restore on the worker: the stages in order and the same tree. Its change set is over the
    //    undo step bound (16 MiB, Organiser.h), so it is kept without an undo step; the safety backup holds
    //    what was there.
    double restoreStartMs = 0, restoreWorkerMs = 0;
    OrganisationWorker::Restored restored;
    {
        auto finished = std::make_shared<std::promise<Result<OrganisationWorker::Restored>>>();   // shared: the worker's callback may outlive this scope
        auto f = finished->get_future();
        std::vector<RestoreProgress::Stage> stages;
        std::size_t lastRows = 0;
        bool monotonic = true;
        const auto t0 = std::chrono::steady_clock::now();
        worker.restore (sharedPlan, ro, [&] (const RestoreProgress& p)
                        {
                            if (stages.empty() || stages.back() != p.stage) stages.push_back (p.stage);
                            if (p.stage == RestoreProgress::Stage::rows) { monotonic = monotonic && p.done >= lastRows; lastRows = p.done; }
                        },
                        [finished] (Result<OrganisationWorker::Restored> r) { finished->set_value (std::move (r)); });
        restoreStartMs = msSince (t0);
        CHECK (worker.running());
        auto r = waitFor (f);
        restoreWorkerMs = msSince (t0);
        ORG_REQUIRE_OK (r);
        restored = std::move (*r);
        CHECK (restoreStartMs < interfaceLimitMs);
        using S = RestoreProgress::Stage;
        CHECK (stages == std::vector<S> { S::safetyBackup, S::icons, S::rows, S::undoStep });
        CHECK (monotonic);
        CHECK (lastRows > 40000);
    }
    CHECK (restored.report.items == 50000);
    CHECK (restored.report.savedSearches == 1);
    CHECK_FALSE (restored.report.undoable);
    CHECK_FALSE (restored.journalId.has_value());
    CHECK (std::filesystem::exists (*restored.report.safetyBackup));
    CHECK (orgtest::dumpTree (*db) == treeBefore);              // replacing with its own backup: the same organisation
    CHECK_FALSE (o.undoTopId().has_value());                     // nothing to undo, nothing older to skip to

    // 5. A large step that is kept (removing a set of 25 folders, 12,500 references) is undone and redone on
    //    the worker; the interface's UndoSession adopts nothing twice and moves the step afterwards.
    UndoSession session (o, {});
    const std::string treeWithSet = orgtest::dumpTree (*db), tablesWithSet = orgtest::dumpTables (*db);
    // The replace gave every node a new row id (the same uuid): find the set again by its name.
    const NodeId set1 { db->scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Set 1' AND trashed_at IS NULL") };
    REQUIRE (set1.value > 0);
    ORG_REQUIRE_OK (session.organisation ([&] { return o.remove (set1); }));
    REQUIRE (o.lastStepUndoable());
    const auto step = session.nextUndoStep();
    REQUIRE (step.has_value());
    const std::string tablesWithout = orgtest::dumpTables (*db);
    auto onWorker = [&] (bool redo, double& startMs, double& totalMs)
    {
        auto applied = std::make_shared<std::promise<Result<void>>>();   // shared: the worker's callback may outlive this scope
        auto f = applied->get_future();
        const auto t0 = std::chrono::steady_clock::now();
        worker.undo (*step, redo, [applied] (Result<void> r) { applied->set_value (std::move (r)); });
        startMs = msSince (t0);
        auto r = waitFor (f);
        totalMs = msSince (t0);
        return r;
    };
    double undoStartMs = 0, undoWorkerMs = 0, redoStartMs = 0, redoWorkerMs = 0;
    {
        auto early = session.undoneElsewhere (*step);       // not undone yet: refused, nothing moves
        REQUIRE_FALSE (early.ok());
        CHECK (early.error().code == errc::conflict);
        CHECK (session.nextUndoStep() == step);
    }
    ORG_REQUIRE_OK (onWorker (false, undoStartMs, undoWorkerMs));
    CHECK (undoStartMs < interfaceLimitMs);
    CHECK (orgtest::dumpTables (*db) == tablesWithSet);
    ORG_REQUIRE_OK (session.undoneElsewhere (*step));
    CHECK (session.nextRedoStep() == step);
    CHECK_FALSE (worker.running());
    // A second undo of the same step is refused by the worker and changes nothing.
    {
        double a = 0, b = 0;
        auto again = onWorker (false, a, b);
        REQUIRE_FALSE (again.ok());
        CHECK (again.error().code == errc::conflict);
        CHECK (orgtest::dumpTables (*db) == tablesWithSet);
    }
    ORG_REQUIRE_OK (onWorker (true, redoStartMs, redoWorkerMs));
    CHECK (redoStartMs < interfaceLimitMs);
    ORG_REQUIRE_OK (session.redoneElsewhere (*step));
    CHECK (orgtest::dumpTables (*db) == tablesWithout);

    // For comparison, the same undo on the calling thread (what the interface no longer does for it).
    const auto t0 = std::chrono::steady_clock::now();
    ORG_REQUIRE_OK (session.undo());
    const double undoHereMs = msSince (t0);
    CHECK (orgtest::dumpTables (*db) == tablesWithSet);
    CHECK (orgtest::dumpTree (*db) == treeWithSet);
    CHECK (db->checkIntegrity (false).ok);
    WARN ("50,000 items (sandbox, not a benchmark): check started in " << checkStartMs << " ms, done after " << checkWorkerMs
          << " ms; restore started in " << restoreStartMs << " ms, done after " << restoreWorkerMs << " ms; removing 12,500 references, undo on the worker started in "
          << undoStartMs << " ms, done after " << undoWorkerMs << " ms; redo started in " << redoStartMs << " ms, done after " << redoWorkerMs
          << " ms; the same undo on the calling thread " << undoHereMs << " ms");

    // 6. One job at a time: a second start meanwhile is refused at once and starts nothing.
    {
        auto first = std::make_shared<std::promise<Result<RestorePlan>>>();   // shared: the worker's callback may outlive this scope
        auto f1 = first->get_future();
        worker.check (backupFile, {}, [first] (Result<RestorePlan> r) { first->set_value (std::move (r)); });
        auto second = std::make_shared<std::promise<Result<void>>>();   // shared: the worker's callback may outlive this scope
        auto f2 = second->get_future();
        worker.backup (dir.path / "second.svorg.json", BackupOptions {}, [second] (Result<void> r) { second->set_value (std::move (r)); });
        auto r2 = waitFor (f2);
        auto r1 = waitFor (f1);
        CHECK (r1.ok());
        if (! r2.ok()) CHECK (r2.error().code == errc::notAllowed);   // refused while the check ran (or the check had already ended)
    }
}

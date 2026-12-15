#include "sv/virtual/OrganisationWorker.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <chrono>

namespace sv::virt {

OrganisationWorker::OrganisationWorker (std::filesystem::path databaseFile) : file (std::move (databaseFile)) {}

OrganisationWorker::~OrganisationWorker()
{
    cancel();
    std::lock_guard<std::mutex> lock (mutex);
    for (auto& j : jobs) if (j.valid()) j.wait();
}

bool OrganisationWorker::running() const { return active.load(); }

void OrganisationWorker::cancel() { stopRequested = true; }

bool OrganisationWorker::launch (std::function<void()> job)
{
    bool idle = false;
    if (! active.compare_exchange_strong (idle, true)) return false;
    stopRequested = false;
    std::lock_guard<std::mutex> lock (mutex);
    // Finished jobs are forgotten (never a running one: a future's destructor would wait for it).
    jobs.erase (std::remove_if (jobs.begin(), jobs.end(), [] (std::future<void>& f) { return f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }),
                jobs.end());
    try { jobs.push_back (std::async (std::launch::async, std::move (job))); }
    catch (...) { active = false; throw; }
    return true;
}

namespace {
Error busy() { return fail (errc::notAllowed, "Another backup, check or restore is still running."); }
}

void OrganisationWorker::check (std::filesystem::path backupFile, std::function<void (std::size_t, std::size_t)> progress,
                                std::function<void (Result<RestorePlan>)> done)
{
    auto job = [this, backupFile = std::move (backupFile), progress, done]
    {
        Result<RestorePlan> result = fail (errc::database, "The check did not run.");
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            Organiser organiser (*conn);
            auto verified = readBackupFile (backupFile);
            if (! verified) result = verified.error();
            else if (stopRequested) result = fail (errc::cancelled, "The check was stopped.");
            else
                result = planRestore (organiser, *verified, [this, &progress] (std::size_t d, std::size_t t)
                {
                    if (progress) progress (d, t);
                    return ! stopRequested.load();
                });
        }
        catch (const std::exception& e) { result = fail (errc::database, e.what()); }
        active = false;
        if (done) done (std::move (result));
    };
    if (! launch (job) && done) done (busy());
}

void OrganisationWorker::restore (std::shared_ptr<const RestorePlan> plan, RestoreOptions options, std::function<void (const RestoreProgress&)> progress,
                                  std::function<void (Result<Restored>)> done)
{
    if (! plan) { if (done) done (fail (errc::invalidArgument, "No restore plan.")); return; }
    auto shared = std::move (plan);
    auto job = [this, shared, options, progress, done]() mutable
    {
        Result<Restored> result = fail (errc::database, "The restore did not run.");
        try
        {
            auto conn = db::Database::open (file);
            Organiser organiser (*conn);
            options.progress = [this, &progress] (const RestoreProgress& p)
            {
                if (progress) progress (p);
                return ! stopRequested.load();
            };
            auto report = virt::restore (organiser, *shared, options);
            if (! report) result = report.error();
            else
            {
                Restored r;
                r.report = std::move (*report);
                if (r.report.undoable) r.journalId = organiser.undoTopId();
                result = std::move (r);
            }
        }
        catch (const std::exception& e) { result = fail (errc::database, e.what()); }
        active = false;
        if (done) done (std::move (result));
    };
    if (! launch (job) && done) done (busy());
}

void OrganisationWorker::backup (std::filesystem::path target, BackupOptions options, std::function<void (Result<void>)> done)
{
    auto job = [this, target = std::move (target), options, done]
    {
        Result<void> result = fail (errc::database, "The backup did not run.");
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            Organiser organiser (*conn);
            result = writeBackupFile (organiser, target, options);
        }
        catch (const std::exception& e) { result = fail (errc::database, e.what()); }
        active = false;
        if (done) done (std::move (result));
    };
    if (! launch (job) && done) done (busy());
}

void OrganisationWorker::undo (std::int64_t journalId, bool redo, std::function<void (Result<void>)> done)
{
    auto job = [this, journalId, redo, done]
    {
        Result<void> result = fail (errc::database, "The step was not applied.");
        try
        {
            auto conn = db::Database::open (file);
            Organiser organiser (*conn);
            if ((redo ? organiser.redoTopId() : organiser.undoTopId()) != journalId)
                result = fail (errc::conflict, "Another change to the organisation is newer; nothing was changed.");
            else result = redo ? organiser.redo() : organiser.undo();
        }
        catch (const std::exception& e) { result = fail (errc::database, e.what()); }
        active = false;
        if (done) done (std::move (result));
    };
    if (! launch (job) && done) done (busy());
}

} // namespace sv::virt

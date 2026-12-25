#pragma once
// Whole-organisation work on a worker thread with its own database connection (SV-R26: the interface
// never waits for a large organisation). Checking a backup (reading it and matching every reference),
// restoring it and writing a backup take seconds at 50,000 items (stream doc, benchmark of 2 December:
// planRestore 931 ms, restore 1,647 ms, makeBackup 361 ms at 100k rows). The interface starts them here,
// shows their progress and can stop them; it adopts a restore's undo step afterwards
// (UndoSession::adoptOrganisationStep), because the journal is shared by every Organiser on the file.
#include "sv/virtual/Backup.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace sv::virt {

class OrganisationWorker
{
public:
    /** Each job opens its own connection to this library database file. */
    explicit OrganisationWorker (std::filesystem::path databaseFile);
    /** Asks a running job to stop (cancel()) and waits for it. */
    ~OrganisationWorker();
    OrganisationWorker (const OrganisationWorker&) = delete;
    OrganisationWorker& operator= (const OrganisationWorker&) = delete;

    /** Reads and checks a backup file and matches every reference (readBackupFile, planRestore) on a
        read-only connection. `progress` (references matched, total) and `done` run on the worker. */
    void check (std::filesystem::path backupFile, std::function<void (std::size_t done, std::size_t total)> progress,
                std::function<void (Result<RestorePlan>)> done);

    struct Restored
    {
        RestoreReport report;
        /** The command_journal id of the undo step the restore recorded, for
            UndoSession::adoptOrganisationStep; nothing when the step was too large to keep. */
        std::optional<std::int64_t> journalId;
    };
    /** restore() on a read-write connection of its own (options.progress is replaced by `progress`,
        which also carries cancel()). `progress` and `done` run on the worker. The plan is shared, not
        copied: at 50,000 references a copy alone took 160 ms on the calling thread (test of 14 December). */
    void restore (std::shared_ptr<const RestorePlan> plan, RestoreOptions options, std::function<void (const RestoreProgress&)> progress,
                  std::function<void (Result<Restored>)> done);

    /** writeBackupFile on a read-only connection; `done` runs on the worker. Not stopped by cancel(): a
        backup that was started is finished, so no partial file is left behind. */
    void backup (std::filesystem::path file, BackupOptions options, std::function<void (Result<void>)> done);

    /** Undoes (`redo` false) or redoes the organisation step with this journal id on a connection of its
        own (a restore's step takes seconds at 50,000 items); refused (errc::conflict), changing nothing,
        unless it is the step the journal would take next. Not stopped by cancel(). `done` runs on the
        worker; the interface then moves the step with UndoSession::undoneElsewhere / redoneElsewhere. */
    void undo (std::int64_t journalId, bool redo, std::function<void (Result<void>)> done);

    /** Asks the running check or restore to stop. A restore stops only before its undo step is recorded;
        then it returns errc::cancelled and nothing in the organisation changed. Returns at once. */
    void cancel();
    /** A job is running. One at a time: starting another meanwhile calls its `done` at once with
        errc::notAllowed and starts nothing. */
    bool running() const;

private:
    bool launch (std::function<void()> job);
    std::filesystem::path file;
    std::atomic<bool> stopRequested { false };
    /** A job is running: set when one starts, cleared by the job just before it calls `done`, so that
        `done` may start the next job at once. */
    std::atomic<bool> active { false };
    std::mutex mutex;
    std::vector<std::future<void>> jobs;      // finished ones are forgotten when the next starts
};

} // namespace sv::virt

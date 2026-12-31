#include "sv/db/Database.h"
#include <algorithm>
#include <thread>
#include <mutex>
#include <chrono>
#include <atomic>
#include "sv/core/Util.h"
#include <sqlite3.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace sv::db {

static void check (sqlite3* db, int rc, std::string_view what)
{
    if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW)
        throw Error (std::string (what) + ": " + (db ? sqlite3_errmsg (db) : sqlite3_errstr (rc)), (rc & 0xff) == SQLITE_ERROR ? Error::notCompiled : rc & 0xff);
}

/** Free compiled statements by their text, and the ones in use. Two uses of one text at a time get two statements. */
struct StatementStore
{
    std::unordered_map<std::string, std::vector<sqlite3_stmt*>> free;
    std::unordered_set<sqlite3_stmt*> used;
    // Database::deferInBatch
    std::vector<std::int64_t> laterRows;
    std::unordered_set<std::int64_t> laterSeen;
    Database::RowWork later = nullptr;
    bool finishing = false;
    bool open = true;
    std::size_t most = 0;                    // different texts kept; 0: all
    ~StatementStore() { close(); }
    void close() noexcept
    {
        open = false;
        // A statement someone still holds is stopped where it is, so it keeps no snapshot over the commit (left open, the
        // next write here fails as soon as another connection has written). Its holder finalises it.
        for (auto* s : used) sqlite3_reset (s);
        used.clear();
        for (auto& [sql, all] : free) for (auto* s : all) sqlite3_finalize (s);
        free.clear();
    }
};

Statement::Statement (sqlite3* d, std::string_view sql, std::shared_ptr<StatementStore> reuse, Database* o) : db (d), owner (o), home (std::move (reuse))
{
    if (home)
    {
        key = std::string (sql);
        if (auto it = home->free.find (key); it != home->free.end() && ! it->second.empty())
        {
            stmt = it->second.back();
            it->second.pop_back();
            home->used.insert (stmt);
            return;
        }
    }
    check (db, sqlite3_prepare_v3 (db, sql.data(), (int) sql.size(), SQLITE_PREPARE_PERSISTENT, &stmt, nullptr),
           "prepare: " + std::string (sql.substr (0, 120)));
    if (home && stmt) home->used.insert (stmt);
}
void Statement::release() noexcept
{
    auto* s = std::exchange (stmt, nullptr);
    if (! s) return;
    if (home && home->open)
    {
        home->used.erase (s);
        sqlite3_reset (s);                  // as finalising does: it no longer holds a snapshot or a lock
        sqlite3_clear_bindings (s);
        try
        {
            if (home->most == 0 || home->free.size() < home->most || home->free.count (key) != 0) { home->free[key].push_back (s); return; }
        }
        catch (...) {}
    }
    sqlite3_finalize (s);
}
Statement::~Statement() { release(); }
Statement::Statement (Statement&& o) noexcept : db (o.db), owner (o.owner), stmt (std::exchange (o.stmt, nullptr)), home (std::move (o.home)), key (std::move (o.key)) {}
Statement& Statement::operator= (Statement&& o) noexcept
{
    if (this != &o) { release(); db = o.db; owner = o.owner; stmt = std::exchange (o.stmt, nullptr); home = std::move (o.home); key = std::move (o.key); }
    return *this;
}
Statement& Statement::bind (int i, std::int64_t v) { check (db, sqlite3_bind_int64 (stmt, i, v), "bind"); return *this; }
Statement& Statement::bind (int i, double v) { check (db, sqlite3_bind_double (stmt, i, v), "bind"); return *this; }
Statement& Statement::bind (int i, std::string_view v)
{
    check (db, sqlite3_bind_text (stmt, i, v.data(), (int) v.size(), SQLITE_TRANSIENT), "bind"); return *this;
}
Statement& Statement::bindBlob (int i, const void* d, std::size_t n)
{
    check (db, sqlite3_bind_blob (stmt, i, d, (int) n, SQLITE_TRANSIENT), "bind"); return *this;
}
Statement& Statement::bindNull (int i) { check (db, sqlite3_bind_null (stmt, i), "bind"); return *this; }
bool Statement::step()
{
    if (owner && owner->sliceGuardWaits && ! sqlite3_stmt_busy (stmt) && ! sqlite3_stmt_readonly (stmt)) owner->lookForSliceTables();
    const int rc = sqlite3_step (stmt);
    if (rc == SQLITE_ROW) return true;
    if (rc == SQLITE_DONE) return false;
    const std::string msg = sqlite3_errmsg (db);
    sqlite3_reset (stmt);
    throw Error ("step: " + msg, rc & 0xff);
}

bool belongsToOneRow (const std::exception& e)
{
    if (const auto* d = dynamic_cast<const Error*> (&e))
        // SQLITE_ERROR from a statement that compiled is about a value (malformed JSON, integer overflow).
        return d->code == 0 || d->code == SQLITE_CONSTRAINT || d->code == SQLITE_MISMATCH || d->code == SQLITE_TOOBIG || d->code == SQLITE_ERROR;
    // Standard errors about a value: std::stoi of a damaged number and the like. Not std::bad_alloc, std::system_error.
    return dynamic_cast<const std::logic_error*> (&e) != nullptr || dynamic_cast<const std::range_error*> (&e) != nullptr;
}
void Statement::reset() { sqlite3_reset (stmt); sqlite3_clear_bindings (stmt); }
bool Statement::isNull (int c) const { return sqlite3_column_type (stmt, c) == SQLITE_NULL; }
std::int64_t Statement::int64 (int c) const { return sqlite3_column_int64 (stmt, c); }
double Statement::real (int c) const { return sqlite3_column_double (stmt, c); }
std::string Statement::text (int c) const
{
    const auto* p = sqlite3_column_text (stmt, c);
    return p ? std::string (reinterpret_cast<const char*> (p), (std::size_t) sqlite3_column_bytes (stmt, c)) : std::string();
}
std::vector<std::uint8_t> Statement::blob (int c) const
{
    const auto* p = static_cast<const std::uint8_t*> (sqlite3_column_blob (stmt, c));
    return p ? std::vector<std::uint8_t> (p, p + sqlite3_column_bytes (stmt, c)) : std::vector<std::uint8_t>();
}

static void applyPragmas (Database& d, bool readOnly)
{
    // Connection settings from the header of schema/sonic_vault.sql. The busy timeout comes first
    // (round 6): "journal_mode = WAL" needs a lock, and without a busy handler it failed at once with
    // SQLITE_BUSY_RECOVERY when another connection was busy (seen opening a scanner during edits).
    d.exec ("PRAGMA busy_timeout = 5000;");
    if (! readOnly) d.exec ("PRAGMA journal_mode = WAL;");
    d.exec ("PRAGMA synchronous = NORMAL; PRAGMA foreign_keys = ON;"
            "PRAGMA temp_store = MEMORY; PRAGMA mmap_size = 268435456;");
}

namespace { int backgroundBusyHandler (void*, int attempt); }

std::unique_ptr<Database> Database::open (const std::filesystem::path& f, Mode mode)
{
    std::unique_ptr<Database> d (new Database());
    d->file = f;
    const int flags = mode == Mode::readOnly ? SQLITE_OPEN_READONLY
                                             : (SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    const std::string name = pathToUtf8 (f);
    const int rc = sqlite3_open_v2 (name.c_str(), &d->db, flags | SQLITE_OPEN_NOMUTEX, nullptr);
    if (rc != SQLITE_OK)
    {
        const std::string msg = d->db ? sqlite3_errmsg (d->db) : sqlite3_errstr (rc);
        throw Error ("open " + name + ": " + msg);
    }
    sqlite3_extended_result_codes (d->db, 1);
    applyPragmas (*d, mode == Mode::readOnly);
    sqlite3_busy_handler (d->db, backgroundBusyHandler, nullptr);   // round 6: replaces busy_timeout's back-off
    if (mode == Mode::readWrite) guardSliceLinks (*d);              // every connection that can write (Review 09 section 3)
    return d;
}

std::unique_ptr<Database> Database::openInMemory()
{
    std::unique_ptr<Database> d (new Database());
    check (nullptr, sqlite3_open_v2 (":memory:", &d->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr), "open :memory:");
    d->exec ("PRAGMA foreign_keys = ON;");
    return d;
}

Database::~Database()
{
    if (kept) kept->close();                 // SQLite would keep the file open for them
    if (db) sqlite3_close_v2 (db);
}

void Database::keepStatements (std::size_t most)
{
    if (! kept) kept = std::make_shared<StatementStore>();
    kept->most = most;
}

bool Database::inTransaction() const { return db && sqlite3_get_autocommit (db) == 0; }

// ---- Interface priority for the write lock (SV-R26, round 6) -------------------------------------
namespace {
std::int64_t steadyMicros()
{
    using namespace std::chrono;
    return duration_cast<microseconds> (steady_clock::now().time_since_epoch()).count();
}
std::atomic<std::int64_t> interactiveWaitingAt { -1'000'000'000 };   // last time an interface write was waiting
std::mutex yieldMutex;
YieldStats yieldStats;

int backgroundBusyHandler (void*, int attempt)
{
    // Background connections (scanner, workers) poll as often as the interface's, so neither side
    // can lose every race for the lock to the other; the interface still goes first through
    // yieldToInteractiveWriters. A scan waits up to about 30 s rather than failing.
    if (attempt >= 30000) return 0;
    std::this_thread::sleep_for (std::chrono::milliseconds (1));
    return 1;
}

int interactiveBusyHandler (void*, int attempt)
{
    // Called by SQLite while the interface's connection waits for a lock: tell background writers,
    // wait 1 ms and try again, for at most about 5 s (the busy_timeout of other connections).
    interactiveWaitingAt.store (steadyMicros());
    if (attempt >= 5000) return 0;
    std::this_thread::sleep_for (std::chrono::milliseconds (1));
    interactiveWaitingAt.store (steadyMicros());
    return 1;
}
} // namespace

void Database::setInteractive()
{
    interactive = true;
    sqlite3_busy_handler (db, interactiveBusyHandler, nullptr);
    // D-42 (SV-R26): a commit on the interface's connection never runs a WAL checkpoint. A checkpoint
    // syncs the WAL, copies its pages into the database file and syncs that, all inside the COMMIT that
    // triggered it; on a slow disk that is the interface's wait. Background connections checkpoint
    // after their own commits, and the app checkpoints when idle on a worker. The app set this pragma
    // beside setInteractive() since round 6; the SV-R03 and SV-R26 tests, which call only
    // setInteractive(), did not, so their interface writes ran checkpoints the app's never do.
    exec ("PRAGMA wal_autocheckpoint = 0");
}

double yieldToInteractiveWriters()
{
    const auto start = steadyMicros();
    auto now = start;
    while (now - interactiveWaitingAt.load() < 20'000 && now - start < 250'000)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
        now = steadyMicros();
    }
    const double ms = (double) (now - start) / 1000.0;
    if (ms > 0.0 && now != start)
    {
        std::lock_guard<std::mutex> l (yieldMutex);
        ++yieldStats.count; yieldStats.totalMs += ms; yieldStats.maxMs = std::max (yieldStats.maxMs, ms);
    }
    return now == start ? 0.0 : ms;
}

YieldStats interactiveYieldStats()
{
    std::lock_guard<std::mutex> l (yieldMutex);
    return yieldStats;
}

void Database::lookForSliceTables()
{
    if (! sliceGuardWaits) return;
    const bool inside = inTransaction();
    sliceGuardWaits = false;                // for the statements in here
    try
    {
        // Set inside a transaction or a savepoint, the triggers go with its rollback: asked, not remembered.
        if (! inside || scalarInt ("SELECT count(*) FROM sqlite_temp_master WHERE type = 'trigger' AND name GLOB 'sv_slice_*'") != sliceGuardTriggers) guardSliceLinks (*this);
    }
    catch (...) { sliceGuardWaits = true; throw; }
    if (inside) sliceGuardWaits = true;
}

/** exec() on a connection that is older than the slice tables: one statement of the text may make them, and the next one write to them. */
void Database::execOneByOne (const std::string& sql)
{
    for (const char* at = sql.c_str(); *at != 0;)
    {
        sqlite3_stmt* one = nullptr;
        const char* const from = at;
        int rc = sqlite3_prepare_v2 (db, from, -1, &one, &at);
        if (rc == SQLITE_OK && one != nullptr)
        {
            try { if (! sqlite3_stmt_readonly (one)) lookForSliceTables(); }
            catch (...) { sqlite3_finalize (one); throw; }
            while ((rc = sqlite3_step (one)) == SQLITE_ROW) {}
            if (rc == SQLITE_DONE) rc = SQLITE_OK;
        }
        if (rc != SQLITE_OK)
        {
            const std::string msg = sqlite3_errmsg (db);
            const int extended = sqlite3_extended_errcode (db);
            sqlite3_finalize (one);
            throw Error ("exec: " + msg + " (" + std::string (sqlite3_errstr (extended)) + ", code " + std::to_string (extended) + ", in: " + std::string (from).substr (0, 60) + ")",
                         (rc & 0xff) == SQLITE_ERROR ? Error::notCompiled : rc & 0xff);
        }
        sqlite3_finalize (one);
    }
}

void Database::exec (std::string_view sql)
{
    char* err = nullptr;
    const std::string s (sql);
    if (sliceGuardWaits) { execOneByOne (s); return; }
    const int rc = sqlite3_exec (db, s.c_str(), nullptr, nullptr, &err);
    if (rc != SQLITE_OK)
    {
        std::string msg = err ? err : sqlite3_errmsg (db);
        sqlite3_free (err);
        // The statement's start and the extended result code make lock failures diagnosable.
        throw Error ("exec: " + msg + " (" + std::string (sqlite3_errstr (sqlite3_extended_errcode (db))) + ", code "
                     + std::to_string (sqlite3_extended_errcode (db)) + ", in: " + s.substr (0, 60) + ")",
                     (rc & 0xff) == SQLITE_ERROR ? Error::notCompiled : rc & 0xff);
    }
}

std::int64_t Database::lastInsertId() const { return sqlite3_last_insert_rowid (db); }
int Database::changes() const { return sqlite3_changes (db); }
std::int64_t Database::scalarInt (std::string_view sql, std::int64_t fallback)
{
    auto st = prepare (sql);
    return st.step() && ! st.isNull (0) ? st.int64 (0) : fallback;
}
std::string Database::scalarText (std::string_view sql)
{
    auto st = prepare (sql);
    return st.step() ? st.text (0) : std::string();
}
std::string Database::sqliteVersion() const { return sqlite3_libversion(); }

void Database::backupTo (const std::filesystem::path& target)
{
    std::filesystem::create_directories (target.parent_path());
    sqlite3* out = nullptr;
    const std::string name = pathToUtf8 (target);
    check (nullptr, sqlite3_open_v2 (name.c_str(), &out, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr), "open backup");
    sqlite3_backup* b = sqlite3_backup_init (out, "main", db, "main");
    if (! b) { const std::string m = sqlite3_errmsg (out); sqlite3_close (out); throw Error ("backup init: " + m); }
    const int rc = sqlite3_backup_step (b, -1);
    sqlite3_backup_finish (b);
    const int rc2 = sqlite3_errcode (out);
    sqlite3_close (out);
    if (rc != SQLITE_DONE || rc2 != SQLITE_OK)
    {
        // Stream 1, D-53 (for the lead's review: sv_db is the lead's): a backup that could not be completed is not left
        // behind. An empty or cut-off file with a backup's name would be taken for a backup.
        std::error_code ec;
        std::filesystem::remove (target, ec);
        std::filesystem::remove (std::filesystem::path (target.string() + "-journal"), ec);
        throw Error ("backup failed: " + std::string (sqlite3_errstr (rc != SQLITE_DONE ? rc : rc2)));
    }
}

IntegrityReport Database::checkIntegrity (bool quick)
{
    IntegrityReport r;
    auto st = prepare (quick ? "PRAGMA quick_check" : "PRAGMA integrity_check");
    while (st.step()) { const auto t = st.text (0); if (t != "ok") r.problems.push_back (t); }
    auto fk = prepare ("PRAGMA foreign_key_check");
    while (fk.step())
        r.problems.push_back ("foreign key violation in " + fk.text (0) + " rowid " + std::to_string (fk.int64 (1))
                              + " -> " + fk.text (2));
    r.ok = r.problems.empty();
    return r;
}

Transaction::Transaction (Database& d, bool immediate) : db (d)
{
    if (db.store) { partOfBatch = true; return; }
    nested = db.inTransaction();
    if (nested) { db.exec ("SAVEPOINT sv_nested"); return; }
    if (! db.isInteractive()) yieldToInteractiveWriters();
    db.exec (immediate ? "BEGIN IMMEDIATE" : "BEGIN");
    try { db.lookForSliceTables(); }        // for a connection that was opened before the library had its tables
    catch (...) { try { db.exec ("ROLLBACK"); } catch (...) {} throw; }
}
Transaction::~Transaction()
{
    if (done) return;
    if (partOfBatch) { db.batchFailed = true; return; }
    try { db.exec (nested ? "ROLLBACK TO sv_nested; RELEASE sv_nested" : "ROLLBACK"); } catch (...) {}
}
void Transaction::commit()
{
    if (! partOfBatch) db.exec (nested ? "RELEASE sv_nested" : "COMMIT");
    done = true;
}

Batch::Batch (Database& d) : db (d)
{
    if (db.store || db.inTransaction()) throw Error ("a batch must be the outermost transaction");
    whole = std::make_unique<Transaction> (db);
    db.batchFailed = false;
    db.store = std::make_shared<StatementStore>();
}
void Batch::end() noexcept
{
    if (! db.store) return;
    db.store->close();                      // a statement still in use is finalised by its owner
    db.store.reset();
}
bool Database::deferInBatch (std::int64_t row, RowWork work)
{
    if (! store || store->finishing || (store->later != nullptr && store->later != work)) return false;
    store->later = work;
    if (store->laterSeen.insert (row).second) store->laterRows.push_back (row);
    return true;
}
Batch::~Batch() { end(); }                  // then `whole` rolls back, unless committed
void Batch::commit()
{
    if (db.store && db.store->later != nullptr && ! db.batchFailed)
    {
        db.store->finishing = true;
        db.store->later (db, db.store->laterRows);
    }
    end();
    if (db.batchFailed) throw Error ("one part of the change could not be made, so none of it was");
    whole->commit();
}

} // namespace sv::db

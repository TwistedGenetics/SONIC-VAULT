#pragma once
// Thin RAII wrapper over SQLite (ADR-0002). One writer connection (the scanner's writer thread or the
// UI's edit path, serialised by the caller); any number of read connections (WAL).
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace sv::db {

struct Error : std::runtime_error
{
    using std::runtime_error::runtime_error;
    Error (const std::string& message, int sqliteCode) : std::runtime_error (message), code (sqliteCode) {}
    static constexpr int notCompiled = -1;  // the statement does not fit this schema, whatever the values
    int code = 0;                           // SQLite's primary result code; 0 = not an error of SQLite
};
/** Whether an error met while one row's data was written belongs to that row (a constraint, a trigger's refusal, a value that
    cannot be used), so that the others can go on. False for trouble of the whole database: full, I/O, corrupt, locked,
    read-only, out of memory, a statement that does not fit the schema, and anything not known to be harmless. */
bool belongsToOneRow (const std::exception& e);

/** Compiled statements kept for reuse: while a Batch is open, or for the connection's life (Database::keepStatements). */
struct StatementStore;

class Database;

class Statement
{
public:
    Statement() = default;
    Statement (sqlite3* db, std::string_view sql, std::shared_ptr<StatementStore> reuse = {}, Database* owner = nullptr);
    ~Statement();
    Statement (Statement&& o) noexcept;
    Statement& operator= (Statement&& o) noexcept;
    Statement (const Statement&) = delete;
    Statement& operator= (const Statement&) = delete;

    Statement& bind (int index, std::int64_t v);
    template <typename T, typename = std::enable_if_t<std::is_integral_v<T> && ! std::is_same_v<T, std::int64_t> && ! std::is_same_v<T, bool>>>
    Statement& bind (int index, T v) { return bind (index, (std::int64_t) v); }
    Statement& bind (int index, double v);
    Statement& bind (int index, std::string_view v);
    Statement& bind (int index, const char* v) { return bind (index, std::string_view (v)); }
    Statement& bindBlob (int index, const void* data, std::size_t size);
    Statement& bindNull (int index);
    template <typename T> Statement& bindOpt (int index, const std::optional<T>& v) { return v ? bind (index, *v) : bindNull (index); }

    /** true = a row is available; false = done. Throws on error. */
    bool step();
    void exec() { while (step()) {} reset(); }
    void reset();

    bool isNull (int col) const;
    std::int64_t int64 (int col) const;
    int int32 (int col) const { return (int) int64 (col); }
    double real (int col) const;
    std::string text (int col) const;
    std::vector<std::uint8_t> blob (int col) const;
    std::optional<double> optReal (int col) const { return isNull (col) ? std::nullopt : std::optional<double> (real (col)); }
    std::optional<std::int64_t> optInt (int col) const { return isNull (col) ? std::nullopt : std::optional<std::int64_t> (int64 (col)); }
    std::optional<std::string> optText (int col) const { return isNull (col) ? std::nullopt : std::optional<std::string> (text (col)); }

private:
    void release() noexcept;
    sqlite3* db = nullptr;
    Database* owner = nullptr;              // asked before a statement that writes begins (lookForSliceTables)
    sqlite3_stmt* stmt = nullptr;
    std::shared_ptr<StatementStore> home;   // where the compiled statement goes back to; none unless they are kept
    std::string key;                        // the text it is kept under there
};

/** The temporary triggers of guardSliceLinks(). */
inline constexpr std::int64_t sliceGuardTriggers = 5;

struct IntegrityReport
{
    bool ok = false;
    std::vector<std::string> problems;      // integrity_check and foreign_key_check findings
};

class Database
{
public:
    enum class Mode { readWrite, readOnly };
    /** Opens (and with readWrite, creates) the file and applies the connection pragmas from the schema header. */
    static std::unique_ptr<Database> open (const std::filesystem::path& file, Mode mode = Mode::readWrite);
    static std::unique_ptr<Database> openInMemory();
    ~Database();

    void exec (std::string_view sql);
    Statement prepare (std::string_view sql) { return Statement (db, sql, store ? store : kept, this); }
    std::int64_t lastInsertId() const;
    int changes() const;
    std::int64_t scalarInt (std::string_view sql, std::int64_t fallback = 0);
    std::string scalarText (std::string_view sql);

    /** Online backup to a new file (sqlite3_backup); safe while other connections read. */
    void backupTo (const std::filesystem::path& target);
    IntegrityReport checkIntegrity (bool quick);
    std::string sqliteVersion() const;
    const std::filesystem::path& path() const { return file; }
    sqlite3* handle() const { return db; }
    /** Inside a Batch: keeps `row` for `work`, which commit() runs once, on every row kept (each once, in the order first
        given), after all the other changes and in the same transaction; true. Outside a Batch: false, do it now.
        For work that only reads what the changes left, such as a sample's search text: SQLite writes the full-text index
        out before every statement that can abort, so index writes between other writes cost a write-out each. */
    using RowWork = void (*) (Database&, const std::vector<std::int64_t>&);
    bool deferInBatch (std::int64_t row, RowWork work);
    /** True while a transaction is open on this connection. */
    bool inTransaction() const;

    /** SV-R26 (round 6): marks this as the interface's connection. When one of its writes has to
        wait for the database lock, background transactions (scanner, metadata pass) hold back before
        starting their next transaction, so the interface gets the lock as soon as the current one
        commits instead of being starved by back-to-back background transactions. Waits are still
        limited to 5 s. Its commits never run a WAL checkpoint (wal_autocheckpoint = 0, D-42): the
        background connections checkpoint instead. */
    void setInteractive();
    bool isInteractive() const { return interactive; }
    /** D-74 (SV-R26): from now on this connection keeps the statements it compiled, at most `most` different texts, and prepare()
        gives a free one back for the same text. For a thread that writes many files in short transactions (the scanner): compiling
        the same statements again for every file was most of the time it held the write lock. Unlike a Batch it changes nothing
        else: a Transaction inside another is a savepoint of its own as before, and nothing is held back. */
    void keepStatements (std::size_t most = 256);

private:
    Database() = default;
    sqlite3* db = nullptr;
    std::filesystem::path file;
    bool interactive = false;
    friend class Batch;
    friend class Transaction;
    friend class Statement;
    void execOneByOne (const std::string& sql);
    /** Before anything is written on a connection that is older than the slice tables, in a transaction or not: are they there now? Then the rule is set
        first, and a rule that cannot be set stops the write. Costs one comparison on every other connection. */
    void lookForSliceTables();
    std::shared_ptr<StatementStore> store;   // only while a Batch is open
    std::shared_ptr<StatementStore> kept;    // from keepStatements() to the end
    bool sliceGuardWaits = false;            // the file had no slice markers when guardSliceLinks() looked
    friend void guardSliceLinks (Database&);
    friend void unguardSliceLinks (Database&);
    bool batchFailed = false;                // a Transaction inside the open Batch was not committed
};

/** Background writers call this before starting a write transaction: if an interactive connection
    has been waiting for the lock within the last 20 ms, it waits (at most 250 ms) until that has
    stopped. Transaction does this automatically on non-interactive connections. Returns the time
    spent waiting, in milliseconds. */
double yieldToInteractiveWriters();
/** Times background transactions held back for the interface, and in total (for reports and tests). */
struct YieldStats { std::int64_t count = 0; double totalMs = 0, maxMs = 0; };
YieldStats interactiveYieldStats();

/** RAII transaction. Rolls back unless commit() is called. Inside another transaction on the same
    connection it becomes a savepoint, so functions that make one change atomically can also be
    combined into a larger one (several samples edited together, SV-R24). */
class Transaction
{
public:
    explicit Transaction (Database& d, bool immediate = true);
    ~Transaction();
    void commit();
private:
    Database& db;
    bool done = false, nested = false, partOfBatch = false;
};

/** One transaction for the same small change made to many rows by functions written for one (edits of several samples,
    SV-R26). All or nothing: rolls back unless commit() is called. While it is open, on this connection:
     - prepare() gives back a statement compiled earlier for the same text, when that one is free, instead of compiling it
       again;
     - deferInBatch() holds work back to the end;
     - a Transaction inside it is part of it and makes no savepoint (each savepoint made the full-text index write out
       what it held, for every sample). So a part cannot be rolled back alone: if one is not committed, commit() of the
       batch throws and everything is rolled back. Do not use it round code that catches such a failure and goes on, or
       that leaves a Transaction uncommitted on purpose;
     - a statement still held when the batch ends is stopped: read its rows before.
    The SQL that runs, and what it stores, is the same. Must be the outermost transaction (throws otherwise). */
class Batch
{
public:
    explicit Batch (Database& d);
    ~Batch();
    void commit();
private:
    void end() noexcept;
    Database& db;
    std::unique_ptr<Transaction> whole;
};

// ---- Schema -------------------------------------------------------------------------------------
struct Migration { int version; std::string name; std::string sql; };
/** The migrations compiled into this build, in order. */
const std::vector<Migration>& builtinMigrations();
int schemaVersion (Database& db);

struct MigrationReport
{
    int fromVersion = 0, toVersion = 0;
    std::optional<std::filesystem::path> backup;   // taken before migrating an existing database
};
/** Applies pending migrations. Existing databases are backed up first (D-06: updates preserve data).
    Refuses to open a database whose applied migrations do not match this build's scripts, or one
    newer than this build. */
MigrationReport migrate (Database& db, const std::filesystem::path& backupFolder, int targetVersion = 1 << 30);
/** Tests only (D-30, migration 0008): called inside the upgrade's transaction after each migration's
    script has run and before it is recorded. Throwing from it fails the upgrade there, as a failure
    inside that migration would; the whole upgrade must then be rolled back. Empty to remove. */
void setMigrationHookForTests (std::function<void (int version)> hook);

/** Inserts the built-in taxonomy (schema/taxonomy.json) when the taxonomy table is empty. */
int seedTaxonomy (Database& db);

// ---- Row ids that are never given out again (SV-ENG-005, ADR-0036) ---------------------------------------
/** The tables whose ids are remembered outside the database's foreign keys (the undo histories, open windows): SQLite
    alone would give the highest id out again once its row is deleted. */
enum class KeptIds { samples, virtualSamples };
/** The id for the next row: above every id there is and above the floor in app_meta. Call it inside the transaction that
    inserts, and insert with that id. For many rows, call it once and count on from it. */
std::int64_t nextRowId (Database& db, KeptIds table);
/** Call before deleting rows, in the transaction that deletes them: no id used until now is given out again. */
void keepIdsBack (Database& db, KeptIds table);
/** Sets the floors a library does not have yet, from its rows and from the ids the organisation undo history names, so
    that a removal by an earlier build cannot let an old step meet a new file. Writes only when one is missing. */
void ensureIdFloors (Database& db);

// ---- Slice markers and recipe versions (ADR-0041, Review 09 section 3) ------------------------------------------
/** No slice marker may point to a sample whose current recipe is not one of schema 1.0 that reads (strictly, in full: sv_recipe's own reader is asked,
    not the version alone): an older app takes such a slice for a moved one and saves over it. SQLite itself refuses every statement on this connection that would make it so, with this text in the error.
    The triggers are temporary: they are not in the library's file and are no change of its schema. Database::open() and migrate() call this;
    for a file without slice markers, every write looks again whether it has them now, inside a transaction or not. */
inline constexpr const char* sliceLinkRefused = "A slice that a marker points to cannot use break to tempo by slices or a later kind of edit. Save it as a new sample instead";
void guardSliceLinks (Database& db);
/** Takes them away again, for a change of the schema: SQLite would check them while tables are being replaced. */
void unguardSliceLinks (Database& db);

/** Opens, migrates and seeds — what the app and the CLI call. */
std::unique_ptr<Database> openLibraryDatabase (const std::filesystem::path& file,
                                               MigrationReport* report = nullptr);

} // namespace sv::db

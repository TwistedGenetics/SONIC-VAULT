#pragma once
// Undo for organisation changes (Stream B). Every operation records the complete before and after
// image of each row it touches; undo writes the before images back and redo the after images. The
// change set is plain data: it serialises to JSON, so the app-wide undo journal (F-06,
// command_journal.payload_json / inverse_json) can store it when that journal is integrated.
//
// Applying a change set first checks that every row it will touch is exactly as the change set
// expects, and that no row outside it depends on a row it would delete. If anything differs (another
// operation or another part of the app changed the rows), nothing is applied and the result is
// ErrorCode::conflict.
#include "sv/virtual/Result.h"
#include "sv/core/Json.h"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sv::db { class Database; class Statement; }

namespace sv::virt {

/** One SQLite value with its storage class. */
struct Cell
{
    enum class Type { null, integer, real, text, blob } type = Type::null;
    std::int64_t i = 0;
    double r = 0;
    std::string s;          // text, or the bytes of a blob
    bool operator== (const Cell& o) const;
};

/** A row as (column, value) pairs in the table's column order. */
using RowImage = std::vector<std::pair<std::string, Cell>>;

struct RowChange
{
    std::string table;
    std::int64_t rowid = 0;
    std::optional<RowImage> before, after;    // absent = the row did not exist
};

struct ChangeSet
{
    std::string label;                        // "Rename folder \"Bass\""
    std::vector<RowChange> rows;
    bool empty() const { return rows.empty(); }

    json::Value toJson() const;
    /** Validates tables and shapes; nothing is checked against a database. */
    static Result<ChangeSet> fromJson (const json::Value& v);
};

/** The tables organisation changes may touch: icons, collection_nodes, saved_queries, collection_items,
    collection_pending_items, the pack_projects and export_jobs rows SQLite changes when a node is
    deleted, library folders' collapsed state only (folders), and virtual_samples rows the step itself
    created (D-09 independent copies). Anything else is refused. */
bool isOrganisationTable (std::string_view table);

/** Reads organisation rows, keeping one prepared statement per table. */
class RowReader
{
public:
    explicit RowReader (db::Database& database);
    ~RowReader();
    RowReader (const RowReader&) = delete;
    RowReader& operator= (const RowReader&) = delete;
    /** One row with every column; nothing when it does not exist. */
    std::optional<RowImage> read (std::string_view table, std::int64_t rowid);

private:
    struct Entry { std::vector<std::string> columns; std::unique_ptr<db::Statement> select; };
    db::Database& db;
    std::map<std::string, Entry> cache;
};

/** Reads one row; nothing when it does not exist. */
std::optional<RowImage> readRow (db::Database& db, std::string_view table, std::int64_t rowid);

/** Captures before images as rows are touched and after images at finish(). Touch every row that may
    change or disappear before changing it, and every inserted row (before or after inserting it: a row
    first seen after its insertion is recorded as new). */
class ChangeRecorder
{
public:
    explicit ChangeRecorder (db::Database& database) : db (database), reader (database) {}
    void touch (std::string_view table, std::int64_t rowid);
    void inserted (std::string_view table, std::int64_t rowid);
    /** A node, all its descendants, and their items, saved query and pending items. */
    void touchSubtree (std::int64_t nodeId);
    /** Re-reads every touched row; rows that did not change are dropped. */
    ChangeSet finish (std::string label);
    db::Database& database() { return db; }

private:
    db::Database& db;
    RowReader reader;
    std::map<std::pair<std::string, std::int64_t>, std::optional<RowImage>> before;
    std::vector<std::pair<std::string, std::int64_t>> order;
};

enum class Direction { revert, reapply };

/** Undo (revert: write the before images) or redo (reapply: write the after images) inside one
    transaction. Refuses with ErrorCode::conflict, changing nothing, when the current rows are not
    what the change set expects. */
Result<void> apply (db::Database& db, const ChangeSet& cs, Direction direction);

} // namespace sv::virt

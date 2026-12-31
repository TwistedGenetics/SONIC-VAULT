#pragma once
// Undo for organisation changes (Stream B). Every operation records the complete before and after
// image of each row it touches; undo writes the before images back and redo the after images. The
// change set is plain data: it serialises to JSON, so the app-wide undo journal (F-06,
// command_journal.payload_json / inverse_json) can store it when that journal is integrated.
//
// Applying a change set first checks that every row it will touch is exactly as the change set
// expects, and that no row outside it depends on a row it would delete. If anything differs (another
// operation or another part of the app changed the rows), nothing is applied and the result is
// errc::conflict.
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

/** Every row of a WITHOUT ROWID table that belongs to one virtual sample (they have no rowid to key a
    RowChange by): the slice markers of a sliced sample (virtual_slices) or the saved versions of a virtual
    sample (virtual_recipe_history). Rows in primary-key order; empty = none. Applying one replaces the
    group's rows as a whole. */
struct GroupChange
{
    std::string table;
    std::int64_t virtualId = 0;
    std::vector<RowImage> before, after;
};

struct ChangeSet
{
    std::string label;                        // "Rename folder \"Bass\""
    std::vector<RowChange> rows;
    std::vector<GroupChange> groups;          // slice commands (D-40) only
    bool empty() const { return rows.empty() && groups.empty(); }

    /** Version 1, or version 2 when the set holds groups, recipes or a new version of a virtual sample
        (slice commands): a build that predates them refuses such a step (newer_version) instead of
        applying part of it. */
    json::Value toJson() const;
    /** Validates tables and shapes; nothing is checked against a database. */
    static Result<ChangeSet> fromJson (const json::Value& v);
};

/** The tables organisation changes may touch: icons, collection_nodes, saved_queries, collection_items,
    collection_pending_items, the pack_projects and export_jobs rows SQLite changes when a node is
    deleted, library folders' collapsed state only (folders), and, for D-09 copies, D-40 slices and AV-7:
    virtual_samples rows the step itself created, or updated in their recipe version (recipe_id, the derived
    out_* columns, updated_at), their own metadata (name, rating, favourite, colour, notes) or their place in
    Recently deleted (trashed_at) only, and recipes rows the step created. Anything else is refused. */
bool isOrganisationTable (std::string_view table);
/** The WITHOUT ROWID tables recorded as GroupChange: virtual_slices (any change) and
    virtual_recipe_history (rows appended only). */
bool isGroupTable (std::string_view table);
/** Whether every row and group of cs keeps to the rules above (errc::damaged with the reason when not);
    nothing is checked against a database. apply() and fromJson() refuse what this refuses. */
Result<void> checkTableRules (const ChangeSet& cs);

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
    /** Every row of a group table that belongs to virtualId, in primary-key order. */
    std::vector<RowImage> readGroup (std::string_view table, std::int64_t virtualId);

private:
    struct Entry { std::vector<std::string> columns; std::unique_ptr<db::Statement> select; };
    Entry& entry (std::string_view table, bool group);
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
    /** Every row of a group table (isGroupTable) that belongs to virtualId: call before changing any. */
    void touchGroup (std::string_view table, std::int64_t virtualId);
    /** The group of a virtual sample the step created: it had no rows before (the caller checks that). */
    void insertedGroup (std::string_view table, std::int64_t virtualId);
    /** Re-reads every touched row and group; those that did not change are dropped. */
    ChangeSet finish (std::string label);
    db::Database& database() { return db; }

private:
    db::Database& db;
    RowReader reader;
    std::map<std::pair<std::string, std::int64_t>, std::optional<RowImage>> before;
    std::vector<std::pair<std::string, std::int64_t>> order;
    std::map<std::pair<std::string, std::int64_t>, std::vector<RowImage>> groupBefore;
    std::vector<std::pair<std::string, std::int64_t>> groupOrder;
};

/** Whether the current recipe of a virtual sample is one that a slice marker may point to: this version reads it and it is of schema 1.0
    (Review 09 section 3). errc::conflict with the reason otherwise. */
Result<void> linkedRecipeReads (db::Database& db, std::int64_t virtualId);

enum class Direction { revert, reapply };

/** Undo (revert: write the before images) or redo (reapply: write the after images) inside one
    transaction. Refuses with errc::conflict, changing nothing, when the current rows are not
    what the change set expects. */
Result<void> apply (db::Database& db, const ChangeSet& cs, Direction direction);

} // namespace sv::virt

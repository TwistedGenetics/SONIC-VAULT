#include "sv/virtual/ChangeSet.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace sv::virt {

namespace {
// Insert order (parents before the rows that reference them); deletes run in reverse.
const char* const tableOrder[] = { "icons", "virtual_samples", "collection_nodes", "saved_queries", "collection_items", "collection_pending_items", "pack_projects",
                                   "export_jobs", "folders" };

// Stream C's virtual samples take part only as rows a step itself created (D-09 independent copies):
// a change set may hold a virtual_samples row with no before image, and nothing else.
bool virtualChangeAllowed (const std::optional<RowImage>& before, const std::optional<RowImage>& after) { return ! before && after; }

// Phase 1's library folders take part only through their collapsed state: a change set may update
// that one column of an existing folder row and nothing else.
bool folderChangeAllowed (const std::optional<RowImage>& before, const std::optional<RowImage>& after);

int tableRank (std::string_view t)
{
    for (int i = 0; i < (int) std::size (tableOrder); ++i) if (t == tableOrder[i]) return i;
    return -1;
}

bool tableExists (db::Database& db, std::string_view table)
{
    auto st = db.prepare ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = ?1");
    st.bind (1, table);
    return st.step() && st.int64 (0) > 0;
}

std::vector<std::string> columns (db::Database& db, std::string_view table)
{
    std::vector<std::string> out;
    auto st = db.prepare ("SELECT name FROM pragma_table_info(?1) ORDER BY cid");
    st.bind (1, table);
    while (st.step()) out.push_back (st.text (0));
    return out;
}

std::string ident (std::string_view identifier) { return "\"" + std::string (identifier) + "\""; }

bool identifierOk (std::string_view s)
{
    if (s.empty() || s.size() > 64) return false;
    for (char c : s) if (! ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

void bindCell (db::Statement& st, int index, const Cell& c)
{
    switch (c.type)
    {
        case Cell::Type::null: st.bindNull (index); break;
        case Cell::Type::integer: st.bind (index, c.i); break;
        case Cell::Type::real: st.bind (index, c.r); break;
        case Cell::Type::text: st.bind (index, std::string_view (c.s)); break;
        case Cell::Type::blob: st.bindBlob (index, c.s.data(), c.s.size()); break;
    }
}

const Cell* find (const RowImage& row, std::string_view column)
{
    for (auto& [k, v] : row) if (k == column) return &v;
    return nullptr;
}

json::Value cellJson (const Cell& c)
{
    switch (c.type)
    {
        case Cell::Type::null: return {};
        case Cell::Type::integer:
            if (c.i > (std::int64_t) 9007199254740992LL || c.i < -(std::int64_t) 9007199254740992LL)
            { auto o = json::Value::object(); o.set ("integer", std::to_string (c.i)); return o; }
            return json::Value (c.i);
        case Cell::Type::real: { auto o = json::Value::object(); o.set ("real", c.r); return o; }
        case Cell::Type::text: return json::Value (c.s);
        case Cell::Type::blob:
        {
            auto o = json::Value::object();
            o.set ("blob", toHex (reinterpret_cast<const std::uint8_t*> (c.s.data()), c.s.size()));
            return o;
        }
    }
    return {};
}

std::optional<Cell> cellFromJson (const json::Value& v)
{
    Cell c;
    if (v.isNull()) return c;
    if (v.isString()) { c.type = Cell::Type::text; c.s = v.asString(); return c; }
    if (v.isNumber())
    {
        const double d = v.asNumber();
        if (d != std::floor (d) || std::abs (d) > 9007199254740992.0) return std::nullopt;
        c.type = Cell::Type::integer; c.i = (std::int64_t) d; return c;
    }
    if (v.isObject() && v.members().size() == 1)
    {
        const auto& [k, x] = v.members()[0];
        if (k == "real" && x.isNumber()) { c.type = Cell::Type::real; c.r = x.asNumber(); return c; }
        if (k == "integer" && x.isString())
        {
            try { std::size_t used = 0; c.i = std::stoll (x.asString(), &used); if (used != x.asString().size()) return std::nullopt; }
            catch (...) { return std::nullopt; }
            c.type = Cell::Type::integer; return c;
        }
        if (k == "blob" && x.isString() && x.asString().size() % 2 == 0)
        {
            const auto& h = x.asString();
            c.type = Cell::Type::blob;
            for (std::size_t i = 0; i < h.size(); i += 2)
            {
                auto nib = [] (char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1; };
                const int hi = nib (h[i]), lo = nib (h[i + 1]);
                if (hi < 0 || lo < 0) return std::nullopt;
                c.s += (char) (hi * 16 + lo);
            }
            return c;
        }
    }
    return std::nullopt;
}

json::Value imageJson (const std::optional<RowImage>& row)
{
    if (! row) return {};
    auto o = json::Value::object();
    for (auto& [k, v] : *row) o.set (k, cellJson (v));
    return o;
}

std::optional<std::optional<RowImage>> imageFromJson (const json::Value& v)
{
    if (v.isNull()) return std::optional<RowImage>();
    if (! v.isObject()) return std::nullopt;
    RowImage row;
    for (auto& [k, x] : v.members())
    {
        if (! identifierOk (k)) return std::nullopt;
        for (auto& [seen, _] : row) if (seen == k) return std::nullopt;
        auto c = cellFromJson (x);
        if (! c) return std::nullopt;
        row.emplace_back (k, *c);
    }
    return std::optional<RowImage> (std::move (row));
}

std::string describe (const RowChange& rc) { return rc.table + " row " + std::to_string (rc.rowid); }

bool folderChangeAllowed (const std::optional<RowImage>& before, const std::optional<RowImage>& after)
{
    if (! before || ! after || before->size() != after->size()) return false;
    for (std::size_t i = 0; i < before->size(); ++i)
    {
        if ((*before)[i].first != (*after)[i].first) return false;
        if ((*before)[i].first != "collapsed" && ! ((*before)[i].second == (*after)[i].second)) return false;
    }
    return true;
}
} // namespace

bool Cell::operator== (const Cell& o) const
{
    if (type != o.type) return false;
    switch (type)
    {
        case Type::null: return true;
        case Type::integer: return i == o.i;
        case Type::real: return r == o.r || (std::isnan (r) && std::isnan (o.r));
        case Type::text: case Type::blob: return s == o.s;
    }
    return false;
}

bool isOrganisationTable (std::string_view table) { return tableRank (table) >= 0; }

RowReader::RowReader (db::Database& database) : db (database) {}
RowReader::~RowReader() = default;

std::optional<RowImage> RowReader::read (std::string_view table, std::int64_t rowid)
{
    if (! isOrganisationTable (table)) throw db::Error ("not an organisation table: " + std::string (table));
    auto it = cache.find (std::string (table));
    if (it == cache.end())
    {
        Entry e;
        e.columns = columns (db, table);
        if (! e.columns.empty())
        {
            std::string sql = "SELECT ";
            for (std::size_t i = 0; i < e.columns.size(); ++i)
                sql += (i ? ", typeof(" : "typeof(") + ident (e.columns[i]) + "), " + ident (e.columns[i]);
            sql += " FROM " + ident (table) + " WHERE rowid = ?1";
            e.select = std::make_unique<db::Statement> (db.prepare (sql));
        }
        it = cache.emplace (std::string (table), std::move (e)).first;
    }
    auto& e = it->second;
    if (! e.select) return std::nullopt;
    auto& st = *e.select;
    st.reset();
    st.bind (1, rowid);
    if (! st.step()) { st.reset(); return std::nullopt; }
    RowImage row;
    row.reserve (e.columns.size());
    for (std::size_t i = 0; i < e.columns.size(); ++i)
    {
        const int at = (int) (2 * i);
        const std::string type = st.text (at);
        Cell c;
        if (type == "integer") { c.type = Cell::Type::integer; c.i = st.int64 (at + 1); }
        else if (type == "real") { c.type = Cell::Type::real; c.r = st.real (at + 1); }
        else if (type == "text") { c.type = Cell::Type::text; c.s = st.text (at + 1); }
        else if (type == "blob") { c.type = Cell::Type::blob; auto b = st.blob (at + 1); c.s.assign (b.begin(), b.end()); }
        row.emplace_back (e.columns[i], std::move (c));
    }
    st.reset();
    return row;
}

std::optional<RowImage> readRow (db::Database& db, std::string_view table, std::int64_t rowid)
{
    RowReader r (db);
    return r.read (table, rowid);
}

// ---- recording -------------------------------------------------------------------------------------
void ChangeRecorder::touch (std::string_view table, std::int64_t rowid)
{
    const auto key = std::make_pair (std::string (table), rowid);
    if (before.count (key)) return;
    before.emplace (key, reader.read (table, rowid));
    order.push_back (key);
}

void ChangeRecorder::inserted (std::string_view table, std::int64_t rowid)
{
    const auto key = std::make_pair (std::string (table), rowid);
    if (before.count (key)) return;
    before.emplace (key, std::nullopt);
    order.push_back (key);
}

void ChangeRecorder::touchSubtree (std::int64_t nodeId)
{
    std::vector<std::int64_t> nodes;
    {
        auto st = db.prepare ("WITH RECURSIVE sub(id) AS (SELECT ?1 UNION SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id) SELECT id FROM sub");
        st.bind (1, nodeId);
        while (st.step()) nodes.push_back (st.int64 (0));
    }
    const bool pending = tableExists (db, "collection_pending_items");
    for (auto id : nodes)
    {
        touch ("collection_nodes", id);
        auto items = db.prepare ("SELECT id FROM collection_items WHERE node_id = ?1");
        items.bind (1, id);
        while (items.step()) touch ("collection_items", items.int64 (0));
        auto sq = db.prepare ("SELECT id FROM saved_queries WHERE node_id = ?1");
        sq.bind (1, id);
        while (sq.step()) touch ("saved_queries", sq.int64 (0));
        if (pending)
        {
            auto p = db.prepare ("SELECT id FROM collection_pending_items WHERE node_id = ?1");
            p.bind (1, id);
            while (p.step()) touch ("collection_pending_items", p.int64 (0));
        }
        // Rows of other streams that SQLite changes when a node goes: pack projects are deleted with it
        // (CASCADE) and export jobs lose their source (SET NULL). Recording them lets undo restore them.
        auto pk = db.prepare ("SELECT node_id FROM pack_projects WHERE node_id = ?1");
        pk.bind (1, id);
        while (pk.step()) touch ("pack_projects", pk.int64 (0));
        auto ex = db.prepare ("SELECT id FROM export_jobs WHERE source_node_id = ?1");
        ex.bind (1, id);
        while (ex.step()) touch ("export_jobs", ex.int64 (0));
    }
}

ChangeSet ChangeRecorder::finish (std::string label)
{
    ChangeSet cs;
    cs.label = std::move (label);
    for (auto& key : order)
    {
        auto after = reader.read (key.first, key.second);
        const auto& b = before.at (key);
        if (b == after) continue;
        cs.rows.push_back ({ key.first, key.second, b, std::move (after) });
    }
    return cs;
}

// ---- JSON ------------------------------------------------------------------------------------------
json::Value ChangeSet::toJson() const
{
    auto o = json::Value::object();
    o.set ("format", "sonic-vault/organisation-change");
    o.set ("version", 1);
    o.set ("label", label);
    auto a = json::Value::array();
    for (auto& rc : rows)
    {
        auto r = json::Value::object();
        r.set ("table", rc.table);
        r.set ("rowid", rc.rowid);
        r.set ("before", imageJson (rc.before));
        r.set ("after", imageJson (rc.after));
        a.push (std::move (r));
    }
    o.set ("rows", std::move (a));
    return o;
}

Result<ChangeSet> ChangeSet::fromJson (const json::Value& v)
{
    auto bad = [] (std::string m) { return fail (errc::damaged, "change record: " + m); };
    if (! v.isObject() || v["format"].asString() != "sonic-vault/organisation-change") return bad ("not an organisation change");
    if (v["version"].asNumber (0) != 1) return fail (errc::newerVersion, "change record: unknown version");
    if (! v["label"].isString() || ! v["rows"].isArray()) return bad ("missing label or rows");
    ChangeSet cs;
    cs.label = v["label"].asString();
    for (auto& r : v["rows"].items())
    {
        if (! r.isObject() || ! r["table"].isString() || ! r["rowid"].isNumber()) return bad ("a row has no table or rowid");
        RowChange rc;
        rc.table = r["table"].asString();
        if (! isOrganisationTable (rc.table)) return bad ("table \"" + rc.table + "\" is not an organisation table");
        const double id = r["rowid"].asNumber();
        if (id != std::floor (id) || id < 1 || id > 9007199254740992.0) return bad ("bad rowid");   // never cast an out-of-range double
        rc.rowid = (std::int64_t) id;
        auto b = imageFromJson (r["before"]);
        auto a = imageFromJson (r["after"]);
        if (! b || ! a) return bad ("a row image is malformed");
        rc.before = std::move (*b);
        rc.after = std::move (*a);
        if (! rc.before && ! rc.after) return bad ("a row with neither a before nor an after image");
        if (rc.table == "folders" && ! folderChangeAllowed (rc.before, rc.after)) return bad ("a library folder may only change its collapsed state");
        if (rc.table == "virtual_samples" && ! virtualChangeAllowed (rc.before, rc.after)) return bad ("a virtual sample may only appear as one this step created");
        cs.rows.push_back (std::move (rc));
    }
    return cs;
}

// ---- applying --------------------------------------------------------------------------------------
namespace {
struct Step
{
    const RowChange* rc;
    const std::optional<RowImage>* target;
    const std::optional<RowImage>* expected;
};

// A row image holds every column its table had when the step was recorded (RowReader reads them all). A
// column the row has now but the image lacks was added by a later migration (for example migration 9's
// saved_queries.sort_key): it is not part of what the step recorded, so it is not compared. A column the
// image has but the row lacks means the table lost a column: never the same.
bool hasRecordedColumns (const RowImage& current, const RowImage& recorded)
{
    for (auto& [col, cell] : recorded)
        if (! find (current, col)) return false;
    return true;
}

bool sameOnRecordedColumns (const RowImage& current, const RowImage& recorded, std::string_view ignored)
{
    for (auto& [col, cell] : recorded)
    {
        if (col == ignored) continue;
        const Cell* c = find (current, col);
        if (! c || ! (*c == cell)) return false;
    }
    return true;
}

std::vector<std::string> changedColumns (const RowImage& a, const RowImage& b)
{
    std::vector<std::string> out;
    for (auto& [k, v] : a)
    {
        const Cell* o = find (b, k);
        if (! o || ! (*o == v)) out.push_back (k);
    }
    return out;
}

// Rows outside the change set that reference a row about to be deleted would be deleted (CASCADE)
// or changed (SET NULL) by SQLite behind the change set's back.
struct Reference { const char* table; const char* column; const char* target; };
const Reference references[] = {
    { "collection_nodes", "parent_id", "collection_nodes" },
    { "collection_items", "node_id", "collection_nodes" },
    { "saved_queries", "node_id", "collection_nodes" },
    { "collection_pending_items", "node_id", "collection_nodes" },
    { "pack_projects", "node_id", "collection_nodes" },
    { "export_jobs", "source_node_id", "collection_nodes" },
    { "collection_nodes", "icon_id", "icons" },
    { "folders", "icon_id", "icons" },
    { "collection_items", "virtual_id", "virtual_samples" },
    { "virtual_samples", "variation_of_id", "virtual_samples" },
    { "virtual_recipe_history", "virtual_id", "virtual_samples" },
    { "virtual_labels", "virtual_id", "virtual_samples" },
    { "virtual_tags", "virtual_id", "virtual_samples" },
    { "export_items", "virtual_id", "virtual_samples" },
    { "play_history", "virtual_id", "virtual_samples" },
};
} // namespace

Result<void> apply (db::Database& db, const ChangeSet& cs, Direction direction)
{
    for (auto& rc : cs.rows)
    {
        if (! isOrganisationTable (rc.table)) return fail (errc::damaged, "change touches a table that is not organisation data: " + rc.table);
        if (rc.table == "folders" && ! folderChangeAllowed (rc.before, rc.after))
            return fail (errc::damaged, "change does more to a library folder than set its collapsed state");
        if (rc.table == "virtual_samples" && ! virtualChangeAllowed (rc.before, rc.after))
            return fail (errc::damaged, "change touches a virtual sample it did not create");
    }
    std::map<std::pair<std::string, std::int64_t>, Step> byKey;
    std::vector<Step> steps;
    for (auto& rc : cs.rows)
    {
        Step s { &rc, direction == Direction::revert ? &rc.before : &rc.after, direction == Direction::revert ? &rc.after : &rc.before };
        if (! byKey.emplace (std::make_pair (rc.table, rc.rowid), s).second)
            return fail (errc::damaged, "change lists " + describe (rc) + " twice");
        steps.push_back (s);
    }
    const std::string what = direction == Direction::revert ? "undo" : "redo";
    auto conflict = [&] (const std::string& why) { return fail (errc::conflict, "Cannot " + what + " “" + cs.label + "”: " + why + ". Nothing was changed."); };

    try
    {
        db::Transaction t (db);
        RowReader reader (db);
        // 1. Every row must be exactly as expected.
        for (auto& s : steps)
        {
            if (! tableExists (db, s.rc->table)) return conflict ("the table " + s.rc->table + " does not exist in this database");
            const auto cur = reader.read (s.rc->table, s.rc->rowid);
            const auto& exp = *s.expected;
            const auto& tgt = *s.target;
            if (! exp) { if (cur) return conflict (describe (*s.rc) + " exists again"); continue; }
            if (! cur) return conflict (describe (*s.rc) + " no longer exists");
            if (tgt)
            {
                if (! hasRecordedColumns (*cur, *exp)) return conflict ("the columns of " + s.rc->table + " changed");
                for (auto& col : changedColumns (s.rc->before ? *s.rc->before : RowImage {}, s.rc->after ? *s.rc->after : RowImage {}))
                {
                    const Cell* c = find (*cur, col);
                    const Cell* e = find (*exp, col);
                    if (! c || ! e || ! (*c == *e)) return conflict (describe (*s.rc) + " was changed since (" + col + ")");
                }
            }
            else if (! hasRecordedColumns (*cur, *exp)) return conflict ("the columns of " + s.rc->table + " changed");
            else if (! sameOnRecordedColumns (*cur, *exp, "collapsed")) return conflict (describe (*s.rc) + " was changed since");
        }
        // 2. Nothing outside the change set may depend on a row it deletes.
        for (auto& s : steps)
        {
            if (*s.target) continue;
            for (auto& ref : references)
            {
                if (s.rc->table != ref.target || ! tableExists (db, ref.table)) continue;
                if (! isOrganisationTable (ref.table) || std::string_view (ref.table) == "virtual_samples")
                {
                    // Rows of tables the change set never records (some are WITHOUT ROWID): any of them is a conflict.
                    auto st = db.prepare (std::string ("SELECT count(*) FROM ") + ident (ref.table) + " WHERE " + ident (ref.column) + " = ?1");
                    st.bind (1, s.rc->rowid);
                    if (st.step() && st.int64 (0) > 0)
                        return conflict (std::string (ref.table) + " now refers to " + describe (*s.rc));
                    continue;
                }
                auto st = db.prepare (std::string ("SELECT rowid FROM ") + ident (ref.table) + " WHERE " + ident (ref.column) + " = ?1");
                st.bind (1, s.rc->rowid);
                while (st.step())
                {
                    const std::int64_t other = st.int64 (0);
                    auto it = byKey.find ({ ref.table, other });
                    bool handled = false;
                    if (it != byKey.end())
                    {
                        const auto& tgt = *it->second.target;
                        if (! tgt) handled = true;
                        else if (const Cell* c = find (*tgt, ref.column); c && ! (c->type == Cell::Type::integer && c->i == s.rc->rowid)) handled = true;
                    }
                    if (! handled)
                        return conflict (std::string (ref.table) + " row " + std::to_string (other) + " now refers to " + describe (*s.rc));
                }
            }
        }
        db.exec ("PRAGMA defer_foreign_keys = ON");
        // Order: updates (rows that point away from rows about to go are moved first, so deleting never
        // cascades into them), then deletes (so a restored row can take back a unique uuid), then inserts,
        // parents first. Foreign keys are checked at the end (deferred), so the order of references
        // between new rows does not matter.
        std::vector<Step> inserts, updates, deletes;
        for (auto& s : steps)
        {
            if (*s.target && ! *s.expected) inserts.push_back (s);
            else if (*s.target && *s.expected) updates.push_back (s);
            else deletes.push_back (s);
        }
        // 3. Updates: only the columns the change set changed.
        for (auto& s : updates)
        {
            const auto cols = changedColumns (*s.rc->before, *s.rc->after);
            if (cols.empty()) continue;
            std::string sql = "UPDATE " + ident (s.rc->table) + " SET ";
            for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? ", " : "") + ident (cols[i]) + " = ?" + std::to_string (i + 2);
            auto st = db.prepare (sql + " WHERE rowid = ?1");
            st.bind (1, s.rc->rowid);
            for (std::size_t i = 0; i < cols.size(); ++i) bindCell (st, (int) i + 2, *find (**s.target, cols[i]));
            st.exec();
        }
        auto rank = [] (const Step& s) { return tableRank (s.rc->table); };
        // 4. Deletes, children first.
        std::stable_sort (deletes.begin(), deletes.end(), [&] (const Step& a, const Step& b) { return rank (a) > rank (b); });
        for (auto& s : deletes)
        {
            auto st = db.prepare ("DELETE FROM " + ident (s.rc->table) + " WHERE rowid = ?1");
            st.bind (1, s.rc->rowid);
            st.exec();
        }
        // 5. Inserts, parents first.
        std::stable_sort (inserts.begin(), inserts.end(), [&] (const Step& a, const Step& b) { return rank (a) < rank (b); });
        auto parentOf = [] (const RowImage& r) -> std::optional<std::int64_t>
        {
            const Cell* p = find (r, "parent_id");
            if (p && p->type == Cell::Type::integer) return p->i;
            return std::nullopt;
        };
        auto insertRow = [&] (const Step& s)
        {
            const auto& row = **s.target;
            std::string sql = "INSERT INTO " + ident (s.rc->table) + " (rowid";
            std::string vals = "?1";
            for (std::size_t i = 0; i < row.size(); ++i) { sql += ", " + ident (row[i].first); vals += ", ?" + std::to_string (i + 2); }
            auto st = db.prepare (sql + ") VALUES (" + vals + ")");
            st.bind (1, s.rc->rowid);
            for (std::size_t i = 0; i < row.size(); ++i) bindCell (st, (int) i + 2, row[i].second);
            st.exec();
        };
        // Nodes wait for a parent that is itself still to be inserted; each pass inserts one more level.
        std::set<std::int64_t> waitingNodes;
        for (auto& s : inserts) if (s.rc->table == "collection_nodes") waitingNodes.insert (s.rc->rowid);
        std::vector<bool> done (inserts.size(), false);
        for (std::size_t left = inserts.size(); left > 0;)
        {
            std::size_t progress = 0;
            std::vector<std::int64_t> insertedNodes;
            for (std::size_t i = 0; i < inserts.size(); ++i)
            {
                if (done[i]) continue;
                const auto& s = inserts[i];
                const bool node = s.rc->table == "collection_nodes";
                if (node)
                {
                    const auto p = parentOf (**s.target);
                    if (p && *p != s.rc->rowid && waitingNodes.count (*p)) continue;
                }
                else if (! waitingNodes.empty() && rank (s) > tableRank ("collection_nodes")) continue;   // rows of nodes come after the nodes
                insertRow (s);
                done[i] = true;
                --left;
                ++progress;
                if (node) insertedNodes.push_back (s.rc->rowid);
            }
            for (auto id : insertedNodes) waitingNodes.erase (id);
            if (progress == 0) return conflict ("the recorded folders refer to each other in a loop");
        }
        // 6. Every row must now be the target.
        for (auto& s : steps)
        {
            const auto cur = reader.read (s.rc->table, s.rc->rowid);
            const auto& tgt = *s.target;
            bool ok = (! tgt && ! cur) || (tgt && cur && (*s.expected ? [&] {
                for (auto& col : changedColumns (*s.rc->before, *s.rc->after))
                { const Cell* c = find (*cur, col); const Cell* e = find (*tgt, col); if (! c || ! e || ! (*c == *e)) return false; }
                return true; }() : sameOnRecordedColumns (*cur, *tgt, {})));   // a column added by a later migration takes its default
            if (! ok) return conflict (describe (*s.rc) + " did not end as recorded");
        }
        std::set<std::string> touched;
        for (auto& s : steps) touched.insert (s.rc->table);
        for (auto& tb : touched)
        {
            auto fk = db.prepare ("SELECT count(*) FROM pragma_foreign_key_check(?1)");
            fk.bind (1, tb);
            if (fk.step() && fk.int64 (0) != 0) return conflict ("the result would leave a reference to a missing row in " + tb);
        }
        t.commit();
    }
    catch (const db::Error& e)
    {
        return fail (errc::database, "Cannot " + what + " “" + cs.label + "”: " + e.what());
    }
    return {};
}

} // namespace sv::virt

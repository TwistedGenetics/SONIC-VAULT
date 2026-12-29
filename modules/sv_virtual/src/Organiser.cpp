#include "sv/virtual/Organiser.h"
#include "Internal.h"
#include "sv/virtual/SortKey.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace sv::virt {

namespace {
const char* kindLabel (NodeKind k)
{
    switch (k)
    {
        case NodeKind::group: return "group";
        case NodeKind::folder: return "folder";
        case NodeKind::collection: return "collection";
        case NodeKind::smartFolder: return "smart folder";
        case NodeKind::songProject: return "song project";
        case NodeKind::packProject: return "pack project";
    }
    return "folder";
}

std::string quote (std::string_view s) { return "“" + std::string (s) + "”"; }

// Code points in valid UTF-8; -1 when the bytes are not valid UTF-8.
long utf8Length (std::string_view s)
{
    long n = 0;
    for (std::size_t i = 0; i < s.size();)
    {
        const auto c = (unsigned char) s[i];
        std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (len == 0 || i + len > s.size()) return -1;
        for (std::size_t k = 1; k < len; ++k) if (((unsigned char) s[i + k] >> 6) != 0x2) return -1;
        if (len == 2 && c < 0xC2) return -1;                                       // overlong
        if (len == 3 && c == 0xE0 && (unsigned char) s[i + 1] < 0xA0) return -1;
        if (len == 3 && c == 0xED && (unsigned char) s[i + 1] >= 0xA0) return -1;  // surrogates
        if (len == 4 && (c > 0xF4 || (c == 0xF0 && (unsigned char) s[i + 1] < 0x90) || (c == 0xF4 && (unsigned char) s[i + 1] >= 0x90))) return -1;
        i += len;
        ++n;
    }
    return n;
}

bool sampleExists (db::Database& db, const ItemRef& r)
{
    auto st = db.prepare (r.kind == ItemRef::Kind::sample ? "SELECT 1 FROM sample_files WHERE id = ?1" : "SELECT 1 FROM virtual_samples WHERE id = ?1");
    st.bind (1, r.id);
    return st.step();
}

struct Sibling { std::int64_t id; std::string key; };
struct VirtualCopyFailed { Error error; };
} // namespace

// ---- rules -----------------------------------------------------------------------------------------
Capabilities probeCapabilities (db::Database& db)
{
    Capabilities c;
    const std::string sql = db.scalarText ("SELECT COALESCE((SELECT sql FROM sqlite_master WHERE type = 'table' AND name = 'collection_nodes'), '')");
    c.collectionKind = sql.find ("'collection'") != std::string::npos;
    c.savedSearchOrder = db.scalarInt ("SELECT count(*) FROM pragma_table_info('saved_queries') WHERE name = 'sort_key'") > 0;
    c.pendingItems = db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'collection_pending_items'") > 0;
    return c;
}

bool childAllowed (std::optional<NodeKind> parent, NodeKind child)
{
    if (! parent) return true;
    switch (*parent)
    {
        case NodeKind::group: return true;
        case NodeKind::folder: return child != NodeKind::group;
        case NodeKind::songProject: return child == NodeKind::folder || child == NodeKind::collection || child == NodeKind::smartFolder;
        case NodeKind::packProject: return child == NodeKind::folder || child == NodeKind::collection;
        case NodeKind::collection: case NodeKind::smartFolder: return false;
    }
    return false;
}

bool holdsItems (NodeKind k)
{
    return k == NodeKind::folder || k == NodeKind::collection || k == NodeKind::songProject || k == NodeKind::packProject;
}

std::optional<std::string> normaliseColour (std::string_view c)
{
    if (c.size() != 7 || c[0] != '#') return std::nullopt;
    std::string out = "#";
    for (std::size_t i = 1; i < 7; ++i)
    {
        char ch = c[i];
        if (ch >= 'a' && ch <= 'f') ch = (char) (ch - 'a' + 'A');
        if (! ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F'))) return std::nullopt;
        out += ch;
    }
    return out;
}

bool validBuiltinIconKey (std::string_view key)
{
    std::string_view rest;
    for (std::string_view p : { std::string_view ("ui."), std::string_view ("category."), std::string_view ("genre.") })
        if (key.substr (0, p.size()) == p) rest = key.substr (p.size());
    if (rest.empty() || rest.size() > 64 || rest.front() == '.' || rest.back() == '.') return false;
    for (char c : rest) if (! ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return false;
    return true;
}

// ---- construction and reading ----------------------------------------------------------------------
Organiser::Organiser (db::Database& database) : db (database), caps (probeCapabilities (database)), sessionUuid (newUuid()) {}

Result<NodeInfo> Organiser::nodeUnchecked (NodeId id) const
{
    auto st = db.prepare ("SELECT n.uuid, n.parent_id, n.kind, n.name, n.description, n.colour, n.icon_id, i.kind, i.builtin_key, i.sha256,"
                          " n.collapsed, n.sort_key, n.tempo_bpm, n.key_text,"
                          " (SELECT count(*) FROM collection_nodes s WHERE s.parent_id IS n.parent_id AND s.trashed_at IS NULL"
                          "   AND (s.sort_key < n.sort_key OR (s.sort_key = n.sort_key AND s.id < n.id)))"
                          " FROM collection_nodes n LEFT JOIN icons i ON i.id = n.icon_id WHERE n.id = ?1 AND n.trashed_at IS NULL");
    st.bind (1, id.value);
    if (! st.step()) return fail (errc::notFound, "No folder or group with id " + std::to_string (id.value) + ".");
    NodeInfo n;
    n.id = id;
    n.uuid = st.text (0);
    if (auto p = st.optInt (1)) n.parent = NodeId { *p };
    const auto kind = nodeKindFromString (st.text (2));
    if (! kind) return fail (errc::damaged, "Node " + std::to_string (id.value) + " has a kind this version does not know: " + st.text (2));
    n.kind = *kind;
    n.name = st.text (3);
    n.description = st.optText (4);
    n.colour = st.optText (5);
    if (auto icon = st.optInt (6))
    {
        IconRef r;
        r.id = *icon;
        r.kind = st.text (7) == "custom" ? IconRef::Kind::custom : IconRef::Kind::builtin;
        r.key = r.kind == IconRef::Kind::custom ? st.text (9) : st.text (8);
        n.icon = r;
    }
    n.collapsed = st.int32 (10) != 0;
    n.sortKey = st.text (11);
    n.tempoBpm = st.optReal (12);
    n.keyText = st.optText (13);
    n.position = st.int32 (14);
    return n;
}

Result<NodeInfo> Organiser::node (NodeId id) const
{
    try { return nodeUnchecked (id); }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::vector<NodeId>> Organiser::children (std::optional<NodeId> parent) const
{
    try
    {
        if (parent) { auto p = nodeUnchecked (*parent); if (! p) return p.error(); }
        auto st = db.prepare ("SELECT id FROM collection_nodes WHERE parent_id IS ?1 AND trashed_at IS NULL ORDER BY sort_key, id");
        if (parent) st.bind (1, parent->value); else st.bindNull (1);
        std::vector<NodeId> out;
        while (st.step()) out.push_back ({ st.int64 (0) });
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

std::string NodeLabel::pathText() const
{
    std::string out;
    for (std::size_t i = 0; i < path.size(); ++i) out += (i ? " \u203A " : "") + path[i];
    return out;
}

std::string detail::siblingNameKey (std::string_view s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    std::string out (s.substr (a, b - a));
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    return out;
}

Result<NodeLabel> Organiser::label (NodeId id) const
{
    try
    {
        // The node and its ancestors, each with its qualifier among its siblings.
        auto qualified = [&] (std::int64_t nodeId, std::string& name, std::string& qualifier, std::optional<std::int64_t>& parent, std::string& uuid) -> bool
        {
            auto st = db.prepare ("SELECT name, parent_id, uuid FROM collection_nodes WHERE id = ?1 AND trashed_at IS NULL");
            st.bind (1, nodeId);
            if (! st.step()) return false;
            name = st.text (0);
            parent = st.isNull (1) ? std::nullopt : std::optional<std::int64_t> (st.int64 (1));
            uuid = st.text (2);
            auto sib = db.prepare ("SELECT id, name FROM collection_nodes WHERE parent_id IS ?1 AND trashed_at IS NULL ORDER BY sort_key, id");
            if (parent) sib.bind (1, *parent); else sib.bindNull (1);
            const auto mine = detail::siblingNameKey (name);
            int same = 0, place = 0;
            while (sib.step())
                if (detail::siblingNameKey (sib.text (1)) == mine) { ++same; if (sib.int64 (0) == nodeId) place = same; }
            qualifier = same > 1 ? "(" + std::to_string (place) + ")" : std::string();
            return true;
        };
        NodeLabel label;
        std::optional<std::int64_t> parent;
        if (! qualified (id.value, label.name, label.qualifier, parent, label.uuid))
            return fail (errc::notFound, "There is no folder with id " + std::to_string (id.value) + ".");
        std::set<std::int64_t> seen { id.value };
        while (parent)
        {
            if (! seen.insert (*parent).second || (int) seen.size() > maxDepth + 1) return fail (errc::damaged, "The folders containing this one refer to each other in a loop.");
            NodeLabel up;
            std::optional<std::int64_t> next;
            if (! qualified (*parent, up.name, up.qualifier, next, up.uuid)) break;
            label.path.insert (label.path.begin(), up.display());
            parent = next;
        }
        return label;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<int> Organiser::depth (NodeId id) const
{
    try
    {
        int d = 0;
        std::optional<std::int64_t> cur = id.value;
        std::set<std::int64_t> seen;
        while (cur)
        {
            if (! seen.insert (*cur).second) return fail (errc::damaged, "The folder tree contains a loop at node " + std::to_string (*cur) + ".");
            auto st = db.prepare ("SELECT parent_id FROM collection_nodes WHERE id = ?1");
            st.bind (1, *cur);
            if (! st.step()) return fail (errc::notFound, "No folder or group with id " + std::to_string (*cur) + ".");
            cur = st.optInt (0);
            ++d;
        }
        return d;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<int> Organiser::subtreeHeight (NodeId id) const
{
    auto st = db.prepare ("WITH RECURSIVE sub(id, d) AS (SELECT ?1, 1 UNION ALL SELECT c.id, sub.d + 1 FROM collection_nodes c JOIN sub ON c.parent_id = sub.id"
                          " WHERE sub.d <= ?2) SELECT max(d) FROM sub");
    st.bind (1, id.value).bind (2, maxDepth + 1);
    return st.step() ? st.int32 (0) : 1;
}

Result<std::vector<ItemInfo>> Organiser::items (NodeId id) const
{
    try
    {
        auto n = nodeUnchecked (id);
        if (! n) return n.error();
        auto st = db.prepare ("SELECT c.id, c.item_kind, c.sample_id, c.virtual_id, c.sort_key, c.display_name, c.added_at,"
                              " CASE WHEN c.virtual_id IS NULL THEN 1 ELSE (SELECT count(*) FROM collection_items x WHERE x.virtual_id = c.virtual_id) END"
                              " FROM collection_items c WHERE c.node_id = ?1 ORDER BY c.sort_key, c.id");
        st.bind (1, id.value);
        std::vector<ItemInfo> out;
        while (st.step())
        {
            ItemInfo i;
            i.itemId = st.int64 (0);
            i.node = id;
            const bool virt = st.text (1) == "virtual";
            i.ref = { virt ? ItemRef::Kind::virtualSample : ItemRef::Kind::sample, virt ? st.int64 (3) : st.int64 (2) };
            i.sortKey = st.text (4);
            i.displayName = st.optText (5);
            i.addedAt = st.text (6);
            i.links = st.int32 (7);
            out.push_back (std::move (i));
        }
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<int> Organiser::virtualReferences (std::int64_t virtualId) const
{
    try
    {
        auto st = db.prepare ("SELECT count(*) FROM collection_items WHERE virtual_id = ?1");
        st.bind (1, virtualId);
        return st.step() ? st.int32 (0) : 0;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::int64_t> Organiser::copyVirtual (ChangeRecorder& rec, std::int64_t virtualId)
{
    if (! virtualCopier)
        return fail (errc::unsupported, "An independent copy of a virtual sample needs the recipe store (Stream C). Create a linked reference instead, or copy it again when the recipe store is available.");
    RowReader reader (db);
    const auto original = reader.read ("virtual_samples", virtualId);
    if (! original) return fail (errc::notFound, "No virtual sample with id " + std::to_string (virtualId) + ".");
    const auto highest = db.scalarInt ("SELECT COALESCE(max(id), 0) FROM virtual_samples");
    const auto highestRecipe = db.scalarInt ("SELECT COALESCE(max(id), 0) FROM recipes");
    // The copy's saved versions are recorded as created with it: none may exist yet.
    if (db.prepare ("SELECT 1 FROM virtual_recipe_history WHERE virtual_id > ?1 LIMIT 1").bind (1, highest).step())
        return fail (errc::conflict, "Saved versions exist for a virtual sample that does not; nothing was changed.");
    const auto historyBefore = db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (virtualId));
    auto made = virtualCopier->independentCopy (db, virtualId);
    if (! made) return made.error();
    // The copy must be one new row, with at most its first saved version and one new recipe, and the original
    // must be exactly as it was (its row and its saved versions).
    if (*made <= highest || ! reader.read ("virtual_samples", *made)
        || db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE id > " + std::to_string (highest)) != 1)
        return fail (errc::conflict, "The recipe store did not create exactly one new virtual sample; nothing was changed.");
    if (reader.read ("virtual_samples", virtualId) != original
        || db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (virtualId)) != historyBefore)
        return fail (errc::conflict, "The recipe store changed the original virtual sample while copying it; nothing was changed.");
    if (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (*made)) > 1)
        return fail (errc::conflict, "The recipe store gave the copy more than its first saved version; nothing was changed.");
    {
        auto st = db.prepare ("SELECT id FROM recipes WHERE id > ?1");
        st.bind (1, highestRecipe);
        std::vector<std::int64_t> added;
        while (st.step()) added.push_back (st.int64 (0));
        const auto used = db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (*made));
        if (added.size() > 1 || (added.size() == 1 && added[0] != used))
            return fail (errc::conflict, "The recipe store stored recipes the copy does not use; nothing was changed.");
        if (added.size() == 1) rec.inserted ("recipes", added[0]);
    }
    rec.inserted ("virtual_samples", *made);
    rec.insertedGroup ("virtual_recipe_history", *made);
    return *made;
}

Result<std::vector<PendingItem>> Organiser::pendingItems (NodeId id) const
{
    if (! caps.pendingItems) return std::vector<PendingItem> {};
    try
    {
        auto st = db.prepare ("SELECT id, sort_key, reference_json, reason FROM collection_pending_items WHERE node_id = ?1 ORDER BY sort_key, id");
        st.bind (1, id.value);
        std::vector<PendingItem> out;
        while (st.step()) out.push_back ({ st.int64 (0), id, st.text (1), st.text (2), st.text (3) });
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<search::SmartQuery> Organiser::smartQuery (NodeId id) const
{
    try
    {
        auto n = nodeUnchecked (id);
        if (! n) return n.error();
        if (n->kind != NodeKind::smartFolder) return fail (errc::notAllowed, quote (n->name) + " is not a smart folder.");
        auto st = db.prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
        st.bind (1, id.value);
        if (! st.step()) return fail (errc::damaged, "The smart folder " + quote (n->name) + " has no stored rules.");
        auto p = search::parseSmartQuery (st.text (0));
        if (! p.query) return fail (p.newerVersion ? errc::newerVersion : errc::damaged, "The rules of " + quote (n->name) + " cannot be read: " + p.error + ".");
        return *p.query;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::vector<SavedSearch>> Organiser::savedSearches() const
{
    try
    {
        auto st = db.prepare (caps.savedSearchOrder
            ? "SELECT id, name, query_json, COALESCE(sort_key, '') FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id"
            : "SELECT id, name, query_json, '' FROM saved_queries WHERE node_id IS NULL ORDER BY name COLLATE NOCASE, id");
        std::vector<SavedSearch> out;
        while (st.step())
        {
            auto p = search::parseSmartQuery (st.text (2));
            if (! p.query) return fail (p.newerVersion ? errc::newerVersion : errc::damaged,
                                        "The saved search " + quote (st.text (1)) + " cannot be read: " + p.error + ".");
            out.push_back ({ st.int64 (0), st.text (1), *p.query, st.text (3) });
        }
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

std::optional<NodeId> Organiser::findByUuid (std::string_view uuid) const
{
    auto st = db.prepare ("SELECT id FROM collection_nodes WHERE uuid = ?1 AND trashed_at IS NULL");
    st.bind (1, uuid);
    if (! st.step()) return std::nullopt;
    return NodeId { st.int64 (0) };
}

// ---- recording -------------------------------------------------------------------------------------
Result<void> Organiser::record (std::string label, const std::function<Result<void> (ChangeRecorder&)>& fn)
{
    unnamed.reset();
    if (batchRecorder)
    {
        // Inside batch(): the batch's transaction and recorder; this operation alone rolls back on an error.
        try
        {
            db::Transaction t (db);
            auto r = fn (*batchRecorder);
            if (! r) return r;
            t.commit();
            return {};
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
    }
    try
    {
        db::Transaction t (db);
        ChangeRecorder rec (db);
        auto r = fn (rec);
        if (! r) return r;
        auto cs = rec.finish (std::move (label));
        bool undoable = lastUndoable;
        if (! cs.empty())
        {
            // The step goes into the journal in the same transaction as the change. A new step ends
            // the redo history; the oldest steps beyond the step and byte bounds are dropped.
            db.prepare ("DELETE FROM command_journal WHERE command = ?1 AND undone = 1").bind (1, journalCommand).exec();
            const std::string payload = json::write (cs.toJson());
            undoable = payload.size() <= stepByteLimit;
            if (! undoable)
            {
                // Too large to keep: applied without an undo step, and the older organisation steps go
                // too, so Undo cannot skip over this change to an earlier one.
                db.prepare ("DELETE FROM command_journal WHERE command = ?1").bind (1, journalCommand).exec();
            }
            else
            {
                db.prepare ("INSERT INTO command_journal (session_uuid, command, payload_json, inverse_json, at, undone) VALUES (?1, ?2, ?3, ?4, ?5, 0)")
                    .bind (1, sessionUuid).bind (2, journalCommand).bind (3, payload)
                    .bind (4, "{\"inverse\":\"payload_json applied with its before and after images exchanged\"}").bind (5, nowIso()).exec();
                db.prepare ("DELETE FROM command_journal WHERE command = ?1 AND id NOT IN"
                            " (SELECT id FROM command_journal WHERE command = ?1 ORDER BY id DESC LIMIT ?2)")
                    .bind (1, journalCommand).bind (2, (std::int64_t) undoLimit).exec();
                // Bytes, newest first: every step after the running total passes the bound is dropped.
                db.prepare ("DELETE FROM command_journal WHERE id IN (SELECT id FROM (SELECT id, SUM(length(CAST(payload_json AS BLOB)))"
                            " OVER (ORDER BY id DESC) AS total FROM command_journal WHERE command = ?1) WHERE total > ?2)")
                    .bind (1, journalCommand).bind (2, (std::int64_t) journalByteLimit).exec();
            }
        }
        t.commit();
        lastUndoable = undoable;
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::batch (std::string label, const std::function<Result<void>()>& fn)
{
    if (batchRecorder) return fn();                     // a batch inside a batch joins the outer one
    return record (std::move (label), [&] (ChangeRecorder& rec) -> Result<void>
    {
        batchRecorder = &rec;
        struct Reset { ChangeRecorder*& p; ~Reset() { p = nullptr; } } reset { batchRecorder };
        return fn();
    });
}

namespace {
struct JournalRow { std::int64_t id = 0; std::string payload; };

std::optional<JournalRow> journalTop (db::Database& db, bool undone)
{
    auto st = db.prepare (undone ? "SELECT id, payload_json FROM command_journal WHERE command = ?1 AND undone = 1 ORDER BY id ASC LIMIT 1"
                                 : "SELECT id, payload_json FROM command_journal WHERE command = ?1 AND undone = 0 ORDER BY id DESC LIMIT 1");
    st.bind (1, journalCommand);
    if (! st.step()) return std::nullopt;
    return JournalRow { st.int64 (0), st.text (1) };
}

Result<ChangeSet> parseStep (const JournalRow& row)
{
    auto v = json::parse (row.payload);
    if (! v) return fail (errc::damaged, "The undo history entry " + std::to_string (row.id) + " cannot be read (not JSON).");
    auto cs = ChangeSet::fromJson (*v);
    if (! cs) return fail (cs.error().code, "The undo history entry " + std::to_string (row.id) + " cannot be read: " + cs.error().message);
    return cs;
}

std::string topLabel (db::Database& db, bool undone)
{
    auto st = db.prepare (undone ? "SELECT json_extract(payload_json, '$.label') FROM command_journal WHERE command = ?1 AND undone = 1 ORDER BY id ASC LIMIT 1"
                                 : "SELECT json_extract(payload_json, '$.label') FROM command_journal WHERE command = ?1 AND undone = 0 ORDER BY id DESC LIMIT 1");
    st.bind (1, journalCommand);
    return st.step() && ! st.isNull (0) ? st.text (0) : std::string();
}
} // namespace

bool Organiser::canUndo() const
{
    try { return journalTop (db, false).has_value(); } catch (const db::Error&) { return false; }
}
bool Organiser::canRedo() const
{
    try { return journalTop (db, true).has_value(); } catch (const db::Error&) { return false; }
}
std::string Organiser::undoLabel() const
{
    try { return topLabel (db, false); } catch (const db::Error&) { return {}; }
}
std::string Organiser::redoLabel() const
{
    try { return topLabel (db, true); } catch (const db::Error&) { return {}; }
}
std::size_t Organiser::undoCount() const
{
    try
    {
        auto st = db.prepare ("SELECT count(*) FROM command_journal WHERE command = ?1 AND undone = 0");
        st.bind (1, journalCommand);
        return st.step() ? (std::size_t) st.int64 (0) : 0;
    }
    catch (const db::Error&) { return 0; }
}

Result<ChangeSet> Organiser::step (std::int64_t journalId) const
{
    try
    {
        auto st = db.prepare ("SELECT id, payload_json FROM command_journal WHERE command = ?1 AND id = ?2");
        st.bind (1, journalCommand).bind (2, journalId);
        if (! st.step()) return fail (errc::notFound, "The undo history has no step " + std::to_string (journalId) + ".");
        return parseStep ({ st.int64 (0), st.text (1) });
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<ChangeSet> Organiser::lastChange() const
{
    try
    {
        auto top = journalTop (db, false);
        if (! top) return fail (errc::nothingToUndo, "There is nothing to undo.");
        return parseStep (*top);
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::undo()
{
    try
    {
        db::Transaction t (db);
        auto top = journalTop (db, false);
        if (! top) return fail (errc::nothingToUndo, "There is nothing to undo.");
        auto cs = parseStep (*top);
        if (! cs) return cs.error();
        if (auto r = apply (db, *cs, Direction::revert); ! r) return r;
        db.prepare ("UPDATE command_journal SET undone = 1 WHERE id = ?1").bind (1, top->id).exec();
        t.commit();
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::redo()
{
    try
    {
        db::Transaction t (db);
        auto top = journalTop (db, true);
        if (! top) return fail (errc::nothingToUndo, "There is nothing to redo.");
        auto cs = parseStep (*top);
        if (! cs) return cs.error();
        if (auto r = apply (db, *cs, Direction::reapply); ! r) return r;
        db.prepare ("UPDATE command_journal SET undone = 0 WHERE id = ?1").bind (1, top->id).exec();
        t.commit();
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

std::optional<std::int64_t> Organiser::undoTopId() const
{
    try { if (auto t = journalTop (db, false)) return t->id; } catch (const db::Error&) {}
    return std::nullopt;
}
std::optional<std::int64_t> Organiser::redoTopId() const
{
    try { if (auto t = journalTop (db, true)) return t->id; } catch (const db::Error&) {}
    return std::nullopt;
}
Result<void> Organiser::clearRedo()
{
    try
    {
        db.prepare ("DELETE FROM command_journal WHERE command = ?1 AND undone = 1").bind (1, journalCommand).exec();
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::discardLastUndo()
{
    try
    {
        auto top = journalTop (db, false);
        if (! top) return fail (errc::nothingToUndo, "There is nothing to undo.");
        db.prepare ("DELETE FROM command_journal WHERE id = ?1").bind (1, top->id).exec();
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

// ---- helpers ---------------------------------------------------------------------------------------
Result<void> Organiser::checkName (std::string_view name) const
{
    const auto len = utf8Length (name);
    if (len < 0) return fail (errc::invalidArgument, "The name is not valid text (UTF-8).");
    if (trim (name).empty()) return fail (errc::invalidArgument, "A name cannot be empty.");
    if ((std::size_t) len > maxNameLength) return fail (errc::invalidArgument, "A name can be up to " + std::to_string (maxNameLength) + " characters.");
    for (unsigned char c : name) if (c < 0x20 || c == 0x7F) return fail (errc::invalidArgument, "A name cannot contain control characters.");
    return {};
}

static std::vector<Sibling> siblingsOf (db::Database& db, std::optional<NodeId> parent, std::optional<NodeId> moving)
{
    auto st = db.prepare ("SELECT id, sort_key FROM collection_nodes WHERE parent_id IS ?1 AND trashed_at IS NULL ORDER BY sort_key, id");
    if (parent) st.bind (1, parent->value); else st.bindNull (1);
    std::vector<Sibling> out;
    while (st.step()) if (! moving || st.int64 (0) != moving->value) out.push_back ({ st.int64 (0), st.text (1) });
    return out;
}

// Keys for `count` new entries at `position` among `sibs` (ordered); rewrites every sibling's key
// when no key fits between the neighbours (equal or foreign keys from older data).
static std::vector<std::string> keysAt (std::vector<Sibling>& sibs, std::size_t position, std::size_t count,
                                        const std::function<void (const Sibling&, const std::string&)>& rewrite)
{
    position = std::min (position, sibs.size());
    const std::string lo = position > 0 ? sibs[position - 1].key : std::string();
    const std::string hi = position < sibs.size() ? sibs[position].key : std::string();
    // Keys grow when one keeps inserting at the same place (about a digit per six insertions at the
    // front); past maxKeyLength the whole list is rewritten with short keys instead.
    constexpr std::size_t maxKeyLength = 24;
    if (auto keys = sortkey::betweenMany (lo, hi, count))
        if (std::all_of (keys->begin(), keys->end(), [] (const std::string& k) { return k.size() <= maxKeyLength; })) return *keys;
    auto all = sortkey::spread (sibs.size() + count);
    std::vector<std::string> fresh;
    for (std::size_t i = 0, k = 0; i < sibs.size() + count; ++i)
    {
        if (i >= position && i < position + count) { fresh.push_back (all[i]); continue; }
        rewrite (sibs[k], all[i]);
        sibs[k].key = all[i];
        ++k;
    }
    return fresh;
}

Result<std::string> Organiser::keyForPosition (std::optional<NodeId> parent, std::optional<std::size_t> position, std::optional<NodeId> moving, ChangeRecorder& rec)
{
    auto sibs = siblingsOf (db, parent, moving);
    auto keys = keysAt (sibs, position.value_or (sibs.size()), 1, [&] (const Sibling& s, const std::string& k)
    {
        rec.touch ("collection_nodes", s.id);
        db.prepare ("UPDATE collection_nodes SET sort_key = ?1 WHERE id = ?2").bind (1, k).bind (2, s.id).exec();
    });
    return keys.front();
}

static std::vector<std::string> itemKeys (db::Database& db, NodeId node, std::optional<std::size_t> position, std::size_t count,
                                          const std::set<std::int64_t>& moving, ChangeRecorder& rec)
{
    auto st = db.prepare ("SELECT id, sort_key FROM collection_items WHERE node_id = ?1 ORDER BY sort_key, id");
    st.bind (1, node.value);
    std::vector<Sibling> sibs;
    while (st.step()) if (! moving.count (st.int64 (0))) sibs.push_back ({ st.int64 (0), st.text (1) });
    return keysAt (sibs, position.value_or (sibs.size()), count, [&] (const Sibling& s, const std::string& k)
    {
        rec.touch ("collection_items", s.id);
        db.prepare ("UPDATE collection_items SET sort_key = ?1 WHERE id = ?2").bind (1, k).bind (2, s.id).exec();
    });
}

Result<void> Organiser::updateNode (NodeId id, std::string label, const std::function<void (db::Statement&)>& bind, const char* setSql)
{
    return record (std::move (label), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("collection_nodes", id.value);
        auto st = db.prepare (std::string ("UPDATE collection_nodes SET ") + setSql + " WHERE id = ?1");
        st.bind (1, id.value);
        bind (st);
        st.exec();
        return {};
    });
}

// ---- nodes -----------------------------------------------------------------------------------------
Result<NodeId> Organiser::create (const NewNode& n)
{
    if (n.kind == NodeKind::smartFolder) return fail (errc::notAllowed, "A smart folder needs its rules: use createSmartFolder.");
    if (n.kind == NodeKind::collection && ! caps.collectionKind)
        return fail (errc::schemaUnsupported, "Collections need the organisation update to the library database (proposed schema change B-organisation).");
    if (auto r = checkName (n.name); ! r) return r.error();
    std::optional<std::string> colour;
    if (n.colour) { colour = normaliseColour (*n.colour); if (! colour) return fail (errc::invalidArgument, "A colour is written #RRGGBB."); }
    if (n.description && n.description->size() > maxDescriptionLength) return fail (errc::invalidArgument, "The description is too long.");
    if (n.tempoBpm && (! std::isfinite (*n.tempoBpm) || *n.tempoBpm <= 0 || *n.tempoBpm > 999)) return fail (errc::invalidArgument, "The tempo must be between 0 and 999 BPM.");
    try
    {
        std::optional<NodeKind> parentKind;
        if (n.parent)
        {
            auto p = nodeUnchecked (*n.parent);
            if (! p) return p.error();
            parentKind = p->kind;
            auto d = depth (*n.parent);
            if (! d) return d.error();
            if (*d + 1 > maxDepth) return fail (errc::depthLimit, "Folders can be nested up to " + std::to_string (maxDepth) + " levels deep.");
        }
        if (! childAllowed (parentKind, n.kind))
            return fail (errc::notAllowed, std::string ("A ") + kindLabel (n.kind) + " cannot go inside a " + kindLabel (*parentKind) + ".");
        if (n.iconId && db.prepare ("SELECT 1 FROM icons WHERE id = ?1").bind (1, *n.iconId).step() == false)
            return fail (errc::notFound, "No icon with id " + std::to_string (*n.iconId) + ".");
        NodeId created;
        auto r = record (std::string ("New ") + kindLabel (n.kind) + " " + quote (n.name), [&] (ChangeRecorder& rec) -> Result<void>
        {
            auto key = keyForPosition (n.parent, n.position, std::nullopt, rec);
            if (! key) return key.error();
            const auto now = nowIso();
            auto st = db.prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, description, colour, icon_id, collapsed, sort_key, tempo_bpm, key_text, created_at, updated_at)"
                                  " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 0, ?8, ?9, ?10, ?11, ?11)");
            st.bind (1, newUuid());
            if (n.parent) st.bind (2, n.parent->value); else st.bindNull (2);
            st.bind (3, toString (n.kind)).bind (4, n.name).bindOpt (5, n.description).bindOpt (6, colour).bindOpt (7, n.iconId).bind (8, *key)
              .bindOpt (9, n.tempoBpm).bindOpt (10, n.keyText).bind (11, now);
            st.exec();
            created = { db.lastInsertId() };
            rec.inserted ("collection_nodes", created.value);
            return {};
        });
        if (! r) return r.error();
        unnamed = created;
        return created;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::rename (NodeId id, std::string_view name)
{
    if (auto r = checkName (name); ! r) return r;
    auto n = node (id);
    if (! n) return n.error();
    if (n->name == name) return {};
    return record (std::string ("Rename ") + kindLabel (n->kind) + " " + quote (n->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("collection_nodes", id.value);
        const auto now = nowIso();
        db.prepare ("UPDATE collection_nodes SET name = ?1, updated_at = ?2 WHERE id = ?3").bind (1, name).bind (2, now).bind (3, id.value).exec();
        if (n->kind == NodeKind::smartFolder)
        {
            auto sq = db.prepare ("SELECT id FROM saved_queries WHERE node_id = ?1");
            sq.bind (1, id.value);
            if (sq.step())
            {
                const auto qid = sq.int64 (0);
                rec.touch ("saved_queries", qid);
                db.prepare ("UPDATE saved_queries SET name = ?1, updated_at = ?2 WHERE id = ?3").bind (1, name).bind (2, now).bind (3, qid).exec();
            }
        }
        return {};
    });
}

Result<void> Organiser::nameNew (NodeId id, std::string_view name)
{
    if (auto r = checkName (name); ! r) return r;
    const auto info = node (id);
    if (! info) return info.error();
    if (info->name == name) return {};
    if (unnamed != id || batchRecorder || redoTopId() || info->kind == NodeKind::smartFolder) return rename (id, name);     // a smart folder's saved search has the name too
    auto cs = lastChange();
    if (! cs) return rename (id, name);
    try
    {
        const auto step = undoTopId();
        const auto made = std::find_if (cs->rows.begin(), cs->rows.end(), [&] (const RowChange& r) { return r.table == "collection_nodes" && r.rowid == id.value && ! r.before && r.after; });
        // A row that changed since without a step of its own: the step stays as it is.
        if (! step || made == cs->rows.end() || readRow (db, "collection_nodes", id.value) != made->after) return rename (id, name);
        db::Transaction t (db);
        db.prepare ("UPDATE collection_nodes SET name = ?1, updated_at = ?2 WHERE id = ?3").bind (1, name).bind (2, nowIso()).bind (3, id.value).exec();
        made->after = readRow (db, "collection_nodes", id.value);
        const auto kind = std::string (kindLabel (info->kind));
        if (cs->label == "New " + kind + " " + quote (info->name)) cs->label = "New " + kind + " " + quote (name);
        db.prepare ("UPDATE command_journal SET payload_json = ?1 WHERE id = ?2").bind (1, json::write (cs->toJson())).bind (2, *step).exec();
        t.commit();
        unnamed.reset();                             // named: what is typed later is a step of its own
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::setDescription (NodeId id, std::optional<std::string> description)
{
    if (description && description->size() > maxDescriptionLength) return fail (errc::invalidArgument, "The description is too long.");
    if (description && utf8Length (*description) < 0) return fail (errc::invalidArgument, "The description is not valid text (UTF-8).");
    auto n = node (id);
    if (! n) return n.error();
    if (n->description == description) return {};
    return updateNode (id, "Describe " + quote (n->name), [&] (db::Statement& st) { st.bindOpt (2, description).bind (3, nowIso()); },
                       "description = ?2, updated_at = ?3");
}

Result<void> Organiser::setColour (NodeId id, std::optional<std::string> colour)
{
    std::optional<std::string> c;
    if (colour) { c = normaliseColour (*colour); if (! c) return fail (errc::invalidArgument, "A colour is written #RRGGBB."); }
    auto n = node (id);
    if (! n) return n.error();
    if (n->colour == c) return {};
    return updateNode (id, (c ? "Colour " : "Remove the colour of ") + quote (n->name), [&] (db::Statement& st) { st.bindOpt (2, c).bind (3, nowIso()); },
                       "colour = ?2, updated_at = ?3");
}

Result<void> Organiser::setIcon (NodeId id, std::optional<std::int64_t> iconId)
{
    auto n = node (id);
    if (! n) return n.error();
    try
    {
        if (iconId && ! db.prepare ("SELECT 1 FROM icons WHERE id = ?1").bind (1, *iconId).step())
            return fail (errc::notFound, "No icon with id " + std::to_string (*iconId) + ".");
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if ((n->icon ? std::optional<std::int64_t> (n->icon->id) : std::nullopt) == iconId) return {};
    return updateNode (id, (iconId ? "Change the icon of " : "Remove the icon of ") + quote (n->name),
                       [&] (db::Statement& st) { st.bindOpt (2, iconId).bind (3, nowIso()); }, "icon_id = ?2, updated_at = ?3");
}

Result<void> Organiser::writeCollapsed (const char* table, const std::vector<std::int64_t>& ids, bool collapsed, std::string label)
{
    if (ids.empty()) return {};
    const std::string sql = std::string ("UPDATE ") + table + " SET collapsed = ?1 WHERE id = ?2";
    if (! collapseUndoable)
    {
        try
        {
            db::Transaction t (db);
            for (auto id : ids) db.prepare (sql).bind (1, collapsed ? 1 : 0).bind (2, id).exec();
            t.commit();
            return {};
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
    }
    return record (std::move (label), [&] (ChangeRecorder& rec) -> Result<void>
    {
        for (auto id : ids)
        {
            rec.touch (table, id);
            db.prepare (sql).bind (1, collapsed ? 1 : 0).bind (2, id).exec();
        }
        return {};
    });
}

Result<void> Organiser::setCollapsed (NodeId id, bool collapsed)
{
    auto n = node (id);
    if (! n) return n.error();
    if (n->collapsed == collapsed) return {};
    return writeCollapsed ("collection_nodes", { id.value }, collapsed, (collapsed ? "Collapse " : "Expand ") + quote (n->name));
}

Result<void> Organiser::setCollapsedRecursive (NodeId id, bool collapsed)
{
    auto n = node (id);
    if (! n) return n.error();
    std::vector<std::int64_t> ids;
    try
    {
        auto st = db.prepare ("WITH RECURSIVE sub(id) AS (SELECT ?1 UNION SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id)"
                              " SELECT n.id FROM collection_nodes n JOIN sub ON sub.id = n.id WHERE n.collapsed <> ?2 AND n.trashed_at IS NULL ORDER BY n.id");
        st.bind (1, id.value).bind (2, collapsed ? 1 : 0);
        while (st.step()) ids.push_back (st.int64 (0));
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return writeCollapsed ("collection_nodes", ids, collapsed, (collapsed ? "Collapse everything in " : "Expand everything in ") + quote (n->name));
}

Result<bool> Organiser::toggleCollapsed (CollapseTarget target)
{
    switch (target.kind)
    {
        case CollapseTarget::Kind::node:
        {
            auto n = node ({ target.id });
            if (! n) return n.error();
            if (auto r = setCollapsed ({ target.id }, ! n->collapsed); ! r) return r.error();
            return ! n->collapsed;
        }
        case CollapseTarget::Kind::folder:
        {
            auto c = folderCollapsed (target.id);
            if (! c) return c.error();
            if (auto r = setFolderCollapsed (target.id, ! *c); ! r) return r.error();
            return ! *c;
        }
        case CollapseTarget::Kind::library:
        {
            auto c = libraryCollapsed (target.id);
            if (! c) return c.error();
            if (auto r = setLibraryCollapsed (target.id, ! *c); ! r) return r.error();
            return ! *c;
        }
    }
    return fail (errc::invalidArgument, "Unknown sidebar row.");
}

Result<bool> Organiser::folderCollapsed (std::int64_t folderId) const
{
    try
    {
        auto st = db.prepare ("SELECT collapsed FROM folders WHERE id = ?1");
        st.bind (1, folderId);
        if (! st.step()) return fail (errc::notFound, "No library folder with id " + std::to_string (folderId) + ".");
        return st.int32 (0) != 0;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::setFolderCollapsed (std::int64_t folderId, bool collapsed)
{
    auto cur = folderCollapsed (folderId);
    if (! cur) return cur.error();
    if (*cur == collapsed) return {};
    std::string name;
    try { auto st = db.prepare ("SELECT name FROM folders WHERE id = ?1"); st.bind (1, folderId); if (st.step()) name = st.text (0); }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return writeCollapsed ("folders", { folderId }, collapsed, (collapsed ? "Collapse " : "Expand ") + quote (name));
}

namespace {
Result<std::pair<std::int64_t, std::string>> libraryRoot (db::Database& db, std::int64_t libraryId)
{
    auto st = db.prepare ("SELECT f.id, l.name FROM folders f JOIN libraries l ON l.id = f.library_id WHERE f.library_id = ?1 AND f.rel_path = ''");
    st.bind (1, libraryId);
    if (! st.step()) return fail (errc::notFound, "No library with id " + std::to_string (libraryId) + " (or it has not been scanned yet).");
    return std::make_pair (st.int64 (0), st.text (1));
}
} // namespace

Result<bool> Organiser::libraryCollapsed (std::int64_t libraryId) const
{
    try
    {
        auto root = libraryRoot (db, libraryId);
        if (! root) return root.error();
        return folderCollapsed (root->first);
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::setLibraryCollapsed (std::int64_t libraryId, bool collapsed)
{
    Result<std::pair<std::int64_t, std::string>> root = fail (errc::database, "");
    try { root = libraryRoot (db, libraryId); } catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (! root) return root.error();
    auto cur = folderCollapsed (root->first);
    if (! cur) return cur.error();
    if (*cur == collapsed) return {};
    return writeCollapsed ("folders", { root->first }, collapsed, (collapsed ? "Collapse " : "Expand ") + quote (root->second));
}

Result<void> Organiser::move (NodeId id, std::optional<NodeId> parent, std::optional<std::size_t> position)
{
    try
    {
        auto n = nodeUnchecked (id);
        if (! n) return n.error();
        std::optional<NodeKind> parentKind;
        int parentDepth = 0;
        if (parent)
        {
            if (*parent == id) return fail (errc::cycle, "A folder cannot go inside itself.");
            auto p = nodeUnchecked (*parent);
            if (! p) return p.error();
            // Walk up from the new parent: meeting the node means it would go inside its own descendant.
            std::optional<std::int64_t> cur = parent->value;
            std::set<std::int64_t> seen;
            while (cur)
            {
                if (*cur == id.value) return fail (errc::cycle, "A folder cannot go inside its own sub-folder.");
                if (! seen.insert (*cur).second) return fail (errc::damaged, "The folder tree contains a loop.");
                auto st = db.prepare ("SELECT parent_id FROM collection_nodes WHERE id = ?1");
                st.bind (1, *cur);
                cur = st.step() ? st.optInt (0) : std::nullopt;
                ++parentDepth;
            }
            parentKind = p->kind;
        }
        if (! childAllowed (parentKind, n->kind))
            return fail (errc::notAllowed, std::string ("A ") + kindLabel (n->kind) + " cannot go inside a " + kindLabel (*parentKind) + ".");
        auto height = subtreeHeight (id);
        if (! height) return height.error();
        if (parentDepth + *height > maxDepth)
            return fail (errc::depthLimit, "Folders can be nested up to " + std::to_string (maxDepth) + " levels deep; this move would make " + std::to_string (parentDepth + *height) + ".");
        // Position is the node's index among its new siblings after the move. The same place changes nothing.
        if (n->parent == parent)
        {
            const auto others = siblingsOf (db, parent, id);
            if (std::min (position.value_or (others.size()), others.size()) == (std::size_t) n->position) return {};
        }
        const std::string label = (n->parent == parent ? "Reorder " : "Move ") + quote (n->name);
        return record (label, [&] (ChangeRecorder& rec) -> Result<void>
        {
            auto key = keyForPosition (parent, position, id, rec);
            if (! key) return key.error();
            rec.touch ("collection_nodes", id.value);
            auto st = db.prepare ("UPDATE collection_nodes SET parent_id = ?1, sort_key = ?2, updated_at = ?3 WHERE id = ?4");
            if (parent) st.bind (1, parent->value); else st.bindNull (1);
            st.bind (2, *key).bind (3, nowIso()).bind (4, id.value).exec();
            return {};
        });
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::remove (NodeId id)
{
    auto n = node (id);
    if (! n) return n.error();
    try
    {   // In a damaged database a folder may be inside itself. Undo cannot make a loop again, so what is in it would be gone for good.
        auto loop = db.prepare ("WITH RECURSIVE up(id) AS (SELECT parent_id FROM collection_nodes WHERE id = ?1 UNION SELECT n.parent_id FROM collection_nodes n JOIN up ON n.id = up.id)"
                                " SELECT 1 FROM up WHERE id = ?1");
        loop.bind (1, id.value);
        if (loop.step()) return fail (errc::damaged, "The folders containing this one refer to each other in a loop. Deleting it could not be undone, so nothing was changed.");
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return record (std::string ("Delete ") + kindLabel (n->kind) + " " + quote (n->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touchSubtree (id.value);
        std::vector<std::int64_t> virtuals;
        {
            auto st = db.prepare ("WITH RECURSIVE sub(id) AS (SELECT ?1 UNION SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id)"
                                  " SELECT DISTINCT virtual_id FROM collection_items WHERE virtual_id IS NOT NULL AND node_id IN (SELECT id FROM sub)");
            st.bind (1, id.value);
            while (st.step()) virtuals.push_back (st.int64 (0));
        }
        db.prepare ("DELETE FROM collection_nodes WHERE id = ?1").bind (1, id.value).exec();
        // doc 10 §2 (owner question B-4, answer (b), provisional): the virtual samples only this folder used move to
        // Recently deleted in the same step (never deleted; Put Back restores them). A slice its marker still points at
        // stays: the sliced sample reaches it in the editor.
        const bool markers = db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'virtual_slices'") > 0;
        const auto now = nowIso();
        for (auto v : virtuals)
        {
            if (db.prepare ("SELECT 1 FROM collection_items WHERE virtual_id = ?1").bind (1, v).step()) continue;
            if (markers && db.prepare ("SELECT 1 FROM virtual_slices WHERE slice_virtual_id = ?1").bind (1, v).step()) continue;
            if (! db.prepare ("SELECT 1 FROM virtual_samples WHERE id = ?1 AND trashed_at IS NULL").bind (1, v).step()) continue;
            rec.touch ("virtual_samples", v);
            db.prepare ("UPDATE virtual_samples SET trashed_at = ?1 WHERE id = ?2").bind (1, now).bind (2, v).exec();
        }
        return {};
    });
}

Result<NodeId> Organiser::duplicate (NodeId id, VirtualCopy virtualSamples)
{
    auto n = node (id);
    if (! n) return n.error();
    if (virtualSamples == VirtualCopy::independent && ! virtualCopier)
    {
        try
        {
            auto st = db.prepare ("WITH RECURSIVE sub(id) AS (SELECT ?1 UNION SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id)"
                                  " SELECT count(*) FROM collection_items WHERE virtual_id IS NOT NULL AND node_id IN (SELECT id FROM sub)");
            st.bind (1, id.value);
            if (st.step() && st.int64 (0) > 0)
                return fail (errc::unsupported, "This folder holds virtual samples; copying them independently needs the recipe store (Stream C). Duplicate with linked references instead.");
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
    }
    std::map<std::int64_t, std::int64_t> virtualCopies;      // inside one duplicate, shared references stay shared
    NodeId copy;
    auto r = record (std::string ("Duplicate ") + kindLabel (n->kind) + " " + quote (n->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        const auto now = nowIso();
        // One node at a time, from a list of what is left: the depth of the tree costs no stack, and a loop in a damaged
        // database is met as a node seen before.
        struct Left { std::int64_t source; std::optional<std::int64_t> parent; std::string key, name; };
        std::vector<Left> left;
        std::set<std::int64_t> seen;
        auto copyNode = [&] (std::int64_t src, std::optional<std::int64_t> parent, const std::string& key, const std::string& name) -> std::int64_t
        {
            auto ins = db.prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, description, colour, icon_id, collapsed, sort_key, tempo_bpm, key_text, created_at, updated_at)"
                                   " SELECT ?1, ?2, kind, ?3, description, colour, icon_id, collapsed, ?4, tempo_bpm, key_text, ?5, ?5 FROM collection_nodes WHERE id = ?6");
            ins.bind (1, newUuid());
            if (parent) ins.bind (2, *parent); else ins.bindNull (2);
            ins.bind (3, name).bind (4, key).bind (5, now).bind (6, src).exec();
            const auto nid = db.lastInsertId();
            rec.inserted ("collection_nodes", nid);
            auto items = db.prepare ("SELECT id FROM collection_items WHERE node_id = ?1 ORDER BY sort_key, id");
            items.bind (1, src);
            std::vector<std::int64_t> itemIds;
            while (items.step()) itemIds.push_back (items.int64 (0));
            for (auto iid : itemIds)
            {
                auto itemRow = db.prepare ("SELECT virtual_id FROM collection_items WHERE id = ?1");
                itemRow.bind (1, iid);
                std::optional<std::int64_t> virtualId;
                if (itemRow.step()) virtualId = itemRow.optInt (0);
                std::optional<std::int64_t> newVirtual = virtualId;
                if (virtualId && virtualSamples == VirtualCopy::independent)
                {
                    auto it = virtualCopies.find (*virtualId);
                    if (it == virtualCopies.end())
                    {
                        auto made = copyVirtual (rec, *virtualId);
                        if (! made) throw VirtualCopyFailed { made.error() };
                        it = virtualCopies.emplace (*virtualId, *made).first;
                    }
                    newVirtual = it->second;
                }
                auto insItem = db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, virtual_id, sort_key, display_name, added_at)"
                                           " SELECT ?1, item_kind, sample_id, ?4, sort_key, display_name, ?2 FROM collection_items WHERE id = ?3");
                insItem.bind (1, nid).bind (2, now).bind (3, iid);
                if (newVirtual) insItem.bind (4, *newVirtual); else insItem.bindNull (4);
                insItem.exec();
                rec.inserted ("collection_items", db.lastInsertId());
            }
            auto sq = db.prepare ("SELECT id FROM saved_queries WHERE node_id = ?1");
            sq.bind (1, src);
            if (sq.step())
            {
                const auto qid = sq.int64 (0);
                db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) SELECT ?1, ?2, query_json, ?3, ?3 FROM saved_queries WHERE id = ?4")
                    .bind (1, nid).bind (2, name).bind (3, now).bind (4, qid).exec();
                rec.inserted ("saved_queries", db.lastInsertId());
            }
            if (caps.pendingItems)
            {
                auto p = db.prepare ("SELECT id FROM collection_pending_items WHERE node_id = ?1");
                p.bind (1, src);
                std::vector<std::int64_t> pend;
                while (p.step()) pend.push_back (p.int64 (0));
                for (auto pid : pend)
                {
                    db.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at)"
                                " SELECT ?1, sort_key, reference_json, reason, ?2, last_checked_at FROM collection_pending_items WHERE id = ?3")
                        .bind (1, nid).bind (2, now).bind (3, pid).exec();
                    rec.inserted ("collection_pending_items", db.lastInsertId());
                }
            }
            auto pk = db.prepare ("SELECT 1 FROM pack_projects WHERE node_id = ?1");
            pk.bind (1, src);
            if (pk.step())
            {
                db.prepare ("INSERT INTO pack_projects (node_id, pack_name, manufacturer, version, description, genre, artwork_rel_path, naming_template,"
                            " numbering_json, export_settings_json, updated_at) SELECT ?1, pack_name, manufacturer, version, description, genre, artwork_rel_path,"
                            " naming_template, numbering_json, export_settings_json, ?2 FROM pack_projects WHERE node_id = ?3")
                    .bind (1, nid).bind (2, now).bind (3, src).exec();
                rec.inserted ("pack_projects", nid);
            }
            auto kids = db.prepare ("SELECT id, sort_key, name FROM collection_nodes WHERE parent_id = ?1 AND trashed_at IS NULL ORDER BY sort_key, id");
            kids.bind (1, src);
            std::vector<Left> children;
            while (kids.step()) children.push_back ({ kids.int64 (0), nid, kids.text (1), kids.text (2) });
            left.insert (left.end(), std::make_move_iterator (children.rbegin()), std::make_move_iterator (children.rend()));
            return nid;
        };
        auto key = keyForPosition (n->parent, (std::size_t) n->position + 1, std::nullopt, rec);
        if (! key) return key.error();
        std::string name = n->name + " copy";
        if (utf8Length (name) > (long) maxNameLength) name = n->name;
        try
        {
            seen.insert (id.value);
            copy = { copyNode (id.value, n->parent ? std::optional<std::int64_t> (n->parent->value) : std::nullopt, *key, name) };
            while (! left.empty())
            {
                const auto next = std::move (left.back());
                left.pop_back();
                if (! seen.insert (next.source).second) return fail (errc::damaged, "The folder tree contains a loop at node " + std::to_string (next.source) + ".");
                copyNode (next.source, next.parent, next.key, next.name);
            }
        }
        catch (const VirtualCopyFailed& f) { return f.error; }
        return {};
    });
    if (! r) return r.error();
    return copy;
}

Result<std::int64_t> Organiser::builtinIcon (std::string_view key)
{
    if (! validBuiltinIconKey (key)) return fail (errc::invalidArgument, "Not a built-in icon name: " + std::string (key));
    try
    {
        auto st = db.prepare ("SELECT id FROM icons WHERE builtin_key = ?1");
        st.bind (1, key);
        if (st.step()) return st.int64 (0);
        // Reference data like the taxonomy: created once, not an undo step.
        db.prepare ("INSERT INTO icons (kind, builtin_key, created_at) VALUES ('builtin', ?1, ?2)").bind (1, key).bind (2, nowIso()).exec();
        return db.lastInsertId();
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

// ---- items -----------------------------------------------------------------------------------------
Result<AddItemsReport> Organiser::addItems (NodeId nodeId, const std::vector<ItemRef>& refs, std::optional<std::size_t> position)
{
    auto n = node (nodeId);
    if (! n) return n.error();
    if (! holdsItems (n->kind)) return fail (errc::notAllowed, n->kind == NodeKind::smartFolder
        ? "A smart folder fills itself from its rules; samples cannot be added to it."
        : std::string ("A ") + kindLabel (n->kind) + " holds folders, not samples.");
    AddItemsReport report;
    try
    {
        std::set<ItemRef> present, queued;
        auto st = db.prepare ("SELECT item_kind, sample_id, virtual_id FROM collection_items WHERE node_id = ?1");
        st.bind (1, nodeId.value);
        while (st.step())
            present.insert (st.text (0) == "virtual" ? ItemRef { ItemRef::Kind::virtualSample, st.int64 (2) } : ItemRef { ItemRef::Kind::sample, st.int64 (1) });
        std::vector<ItemRef> toAdd;
        for (auto& r : refs)
        {
            if (! sampleExists (db, r))
                return fail (errc::notFound, std::string (r.kind == ItemRef::Kind::sample ? "No sample" : "No virtual sample") + " with id " + std::to_string (r.id) + ".");
            if (present.count (r)) { report.alreadyPresent.push_back (r); continue; }
            if (queued.insert (r).second) toAdd.push_back (r);
        }
        if (toAdd.empty()) return report;
        auto res = record ("Add " + std::to_string (toAdd.size()) + (toAdd.size() == 1 ? " sample to " : " samples to ") + quote (n->name), [&] (ChangeRecorder& rec) -> Result<void>
        {
            const auto keys = itemKeys (db, nodeId, position, toAdd.size(), {}, rec);
            const auto now = nowIso();
            for (std::size_t i = 0; i < toAdd.size(); ++i)
            {
                const bool virt = toAdd[i].kind == ItemRef::Kind::virtualSample;
                auto ins = db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, virtual_id, sort_key, added_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)");
                ins.bind (1, nodeId.value).bind (2, virt ? "virtual" : "original");
                if (virt) ins.bindNull (3).bind (4, toAdd[i].id); else ins.bind (3, toAdd[i].id).bindNull (4);
                ins.bind (5, keys[i]).bind (6, now).exec();
                report.added.push_back (db.lastInsertId());
                rec.inserted ("collection_items", report.added.back());
            }
            return {};
        });
        if (! res) return res.error();
        return report;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::removeItems (const std::vector<std::int64_t>& itemIds)
{
    if (itemIds.empty()) return {};
    try
    {
        for (auto id : itemIds)
            if (! db.prepare ("SELECT 1 FROM collection_items WHERE id = ?1").bind (1, id).step())
                return fail (errc::notFound, "No item with id " + std::to_string (id) + ".");
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return record ("Remove " + std::to_string (itemIds.size()) + (itemIds.size() == 1 ? " sample" : " samples"), [&] (ChangeRecorder& rec) -> Result<void>
    {
        for (auto id : itemIds)
        {
            rec.touch ("collection_items", id);
            db.prepare ("DELETE FROM collection_items WHERE id = ?1").bind (1, id).exec();
        }
        return {};
    });
}

Result<void> Organiser::makeIndependent (std::int64_t itemId)
{
    std::int64_t virtualId = 0;
    std::string name;
    try
    {
        auto st = db.prepare ("SELECT c.virtual_id, v.name, (SELECT count(*) FROM collection_items o WHERE o.virtual_id = c.virtual_id)"
                              " FROM collection_items c JOIN virtual_samples v ON v.id = c.virtual_id WHERE c.id = ?1");
        st.bind (1, itemId);
        if (! st.step())
        {
            if (db.prepare ("SELECT 1 FROM collection_items WHERE id = ?1").bind (1, itemId).step())
                return fail (errc::notAllowed, "Only a virtual sample can be made independent.");
            return fail (errc::notFound, "No item with id " + std::to_string (itemId) + ".");
        }
        virtualId = st.int64 (0);
        name = st.text (1);
        if (st.int64 (2) < 2) return fail (errc::notAllowed, quote (name) + " is used in one place only: it is already independent.");
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return record ("Make " + quote (name) + " independent", [&] (ChangeRecorder& rec) -> Result<void>
    {
        auto made = copyVirtual (rec, virtualId);
        if (! made) return made.error();
        rec.touch ("collection_items", itemId);
        db.prepare ("UPDATE collection_items SET virtual_id = ?1 WHERE id = ?2").bind (1, *made).bind (2, itemId).exec();
        return {};
    });
}

Result<void> Organiser::removePendingItems (const std::vector<std::int64_t>& pendingIds)
{
    if (pendingIds.empty()) return {};
    if (! caps.pendingItems) return fail (errc::schemaUnsupported, "This library has no references waiting from a restored backup.");
    try
    {
        for (auto id : pendingIds)
            if (! db.prepare ("SELECT 1 FROM collection_pending_items WHERE id = ?1").bind (1, id).step())
                return fail (errc::notFound, "No reference from a backup with id " + std::to_string (id) + ".");
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    const auto n = pendingIds.size();
    return record ("Remove " + std::to_string (n) + (n == 1 ? " sample not found after restore" : " samples not found after restore"),
                   [&] (ChangeRecorder& rec) -> Result<void>
    {
        for (auto id : pendingIds)
        {
            rec.touch ("collection_pending_items", id);
            db.prepare ("DELETE FROM collection_pending_items WHERE id = ?1").bind (1, id).exec();
        }
        return {};
    });
}

Result<void> Organiser::moveItems (const std::vector<std::int64_t>& itemIds, NodeId target, std::optional<std::size_t> position, bool copy,
                                   VirtualCopy virtualSamples)
{
    auto t = node (target);
    if (! t) return t.error();
    if (! holdsItems (t->kind)) return fail (errc::notAllowed, t->kind == NodeKind::smartFolder
        ? "A smart folder fills itself from its rules; samples cannot be added to it."
        : std::string ("A ") + kindLabel (t->kind) + " holds folders, not samples.");
    struct Moving { std::int64_t id; std::int64_t node; ItemRef ref; std::optional<std::string> name; };
    std::vector<Moving> moving;
    try
    {
        std::set<std::int64_t> seen;
        for (auto id : itemIds)
        {
            if (! seen.insert (id).second) continue;
            auto st = db.prepare ("SELECT node_id, item_kind, sample_id, virtual_id, display_name FROM collection_items WHERE id = ?1");
            st.bind (1, id);
            if (! st.step()) return fail (errc::notFound, "No item with id " + std::to_string (id) + ".");
            const bool virt = st.text (1) == "virtual";
            moving.push_back ({ id, st.int64 (0), { virt ? ItemRef::Kind::virtualSample : ItemRef::Kind::sample, virt ? st.int64 (3) : st.int64 (2) }, st.optText (4) });
        }
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (moving.empty()) return {};
    // D-09: copying a virtual sample makes an independent one unless a linked reference is asked for.
    const bool independent = copy && virtualSamples == VirtualCopy::independent;
    if (independent && ! virtualCopier
        && std::any_of (moving.begin(), moving.end(), [] (const Moving& m) { return m.ref.kind == ItemRef::Kind::virtualSample; }))
        return fail (errc::unsupported, "An independent copy of a virtual sample needs the recipe store (Stream C). Create a linked reference instead, or copy it again when the recipe store is available.");
    const bool reorderOnly = ! copy && std::all_of (moving.begin(), moving.end(), [&] (const Moving& m) { return m.node == target.value; });
    const std::string label = copy ? "Copy " + std::to_string (moving.size()) + (moving.size() == 1 ? " sample to " : " samples to ") + quote (t->name)
                            : reorderOnly ? std::string ("Reorder samples in ") + quote (t->name)
                            : "Move " + std::to_string (moving.size()) + (moving.size() == 1 ? " sample to " : " samples to ") + quote (t->name);
    return record (label, [&] (ChangeRecorder& rec) -> Result<void>
    {
        // What the target already holds, apart from the items being moved within it.
        std::set<std::int64_t> movingIds;
        for (auto& m : moving) movingIds.insert (m.id);
        std::set<ItemRef> present;
        auto st = db.prepare ("SELECT id, item_kind, sample_id, virtual_id FROM collection_items WHERE node_id = ?1");
        st.bind (1, target.value);
        while (st.step())
            if (copy || ! movingIds.count (st.int64 (0)))
                present.insert (st.text (1) == "virtual" ? ItemRef { ItemRef::Kind::virtualSample, st.int64 (3) } : ItemRef { ItemRef::Kind::sample, st.int64 (2) });
        std::vector<Moving> placed;
        for (auto& m : moving)
        {
            // An independent copy is a new virtual sample, so it is never "already there".
            if (independent && m.ref.kind == ItemRef::Kind::virtualSample) { placed.push_back (m); continue; }
            if (present.count (m.ref))
            {
                if (! copy)    // the target has it already: moving just takes it out of the source
                {
                    rec.touch ("collection_items", m.id);
                    db.prepare ("DELETE FROM collection_items WHERE id = ?1").bind (1, m.id).exec();
                }
                continue;
            }
            present.insert (m.ref);
            placed.push_back (m);
        }
        // Positions count the target's items without the ones being moved, as seen while dragging.
        std::set<std::int64_t> excluded = copy ? std::set<std::int64_t> {} : movingIds;
        const auto keys = itemKeys (db, target, position, placed.size(), excluded, rec);
        const auto now = nowIso();
        for (std::size_t i = 0; i < placed.size(); ++i)
        {
            const auto& m = placed[i];
            if (copy)
            {
                const bool virt = m.ref.kind == ItemRef::Kind::virtualSample;
                std::int64_t refId = m.ref.id;
                if (virt && independent)
                {
                    auto made = copyVirtual (rec, m.ref.id);
                    if (! made) return made.error();
                    refId = *made;
                }
                auto ins = db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, virtual_id, sort_key, display_name, added_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)");
                ins.bind (1, target.value).bind (2, virt ? "virtual" : "original");
                if (virt) ins.bindNull (3).bind (4, refId); else ins.bind (3, m.ref.id).bindNull (4);
                ins.bind (5, keys[i]).bindOpt (6, m.name).bind (7, now).exec();
                rec.inserted ("collection_items", db.lastInsertId());
            }
            else
            {
                rec.touch ("collection_items", m.id);
                db.prepare ("UPDATE collection_items SET node_id = ?1, sort_key = ?2 WHERE id = ?3").bind (1, target.value).bind (2, keys[i]).bind (3, m.id).exec();
            }
        }
        return {};
    });
}

Result<void> Organiser::setItemDisplayName (std::int64_t itemId, std::optional<std::string> name)
{
    if (name) { if (auto r = checkName (*name); ! r) return r; }
    try
    {
        auto st = db.prepare ("SELECT display_name FROM collection_items WHERE id = ?1");
        st.bind (1, itemId);
        if (! st.step()) return fail (errc::notFound, "No item with id " + std::to_string (itemId) + ".");
        if (st.optText (0) == name) return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return record (name ? "Rename sample " + quote (*name) : std::string ("Remove a sample's name"), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("collection_items", itemId);
        db.prepare ("UPDATE collection_items SET display_name = ?1 WHERE id = ?2").bindOpt (1, name).bind (2, itemId).exec();
        return {};
    });
}

// ---- smart folders and saved searches --------------------------------------------------------------
Result<NodeId> Organiser::createSmartFolder (std::string_view name, std::optional<NodeId> parent, const search::SmartQuery& q, std::optional<std::size_t> position)
{
    if (auto r = checkName (name); ! r) return r.error();
    // The stored form must read back as the same rules.
    const std::string json = json::write (search::toJson (q));
    auto back = search::parseSmartQuery (json);
    if (! back.query || ! (*back.query == q)) return fail (errc::invalidArgument, "These rules cannot be stored: " + (back.query ? std::string ("they do not read back unchanged") : back.error) + ".");
    try
    {
        std::optional<NodeKind> parentKind;
        if (parent)
        {
            auto p = nodeUnchecked (*parent);
            if (! p) return p.error();
            parentKind = p->kind;
            auto d = depth (*parent);
            if (! d) return d.error();
            if (*d + 1 > maxDepth) return fail (errc::depthLimit, "Folders can be nested up to " + std::to_string (maxDepth) + " levels deep.");
        }
        if (! childAllowed (parentKind, NodeKind::smartFolder))
            return fail (errc::notAllowed, std::string ("A smart folder cannot go inside a ") + kindLabel (*parentKind) + ".");
        NodeId created;
        auto r = record ("New smart folder " + quote (name), [&] (ChangeRecorder& rec) -> Result<void>
        {
            auto key = keyForPosition (parent, position, std::nullopt, rec);
            if (! key) return key.error();
            const auto now = nowIso();
            auto st = db.prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, collapsed, sort_key, created_at, updated_at) VALUES (?1, ?2, 'smart_folder', ?3, 0, ?4, ?5, ?5)");
            st.bind (1, newUuid());
            if (parent) st.bind (2, parent->value); else st.bindNull (2);
            st.bind (3, name).bind (4, *key).bind (5, now).exec();
            created = { db.lastInsertId() };
            rec.inserted ("collection_nodes", created.value);
            db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?4)")
                .bind (1, created.value).bind (2, name).bind (3, json).bind (4, now).exec();
            rec.inserted ("saved_queries", db.lastInsertId());
            return {};
        });
        if (! r) return r.error();
        return created;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> Organiser::setSmartQuery (NodeId id, const search::SmartQuery& q)
{
    auto n = node (id);
    if (! n) return n.error();
    if (n->kind != NodeKind::smartFolder) return fail (errc::notAllowed, quote (n->name) + " is not a smart folder.");
    const std::string json = json::write (search::toJson (q));
    auto back = search::parseSmartQuery (json);
    if (! back.query || ! (*back.query == q)) return fail (errc::invalidArgument, "These rules cannot be stored.");
    return record ("Change the rules of " + quote (n->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        const auto now = nowIso();
        auto sq = db.prepare ("SELECT id FROM saved_queries WHERE node_id = ?1");
        sq.bind (1, id.value);
        if (sq.step())
        {
            const auto qid = sq.int64 (0);
            rec.touch ("saved_queries", qid);
            db.prepare ("UPDATE saved_queries SET query_json = ?1, updated_at = ?2 WHERE id = ?3").bind (1, json).bind (2, now).bind (3, qid).exec();
        }
        else
        {
            db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?4)")
                .bind (1, id.value).bind (2, n->name).bind (3, json).bind (4, now).exec();
            rec.inserted ("saved_queries", db.lastInsertId());
        }
        return {};
    });
}

static std::vector<Sibling> savedSearchSiblings (db::Database& db, std::optional<std::int64_t> moving)
{
    auto st = db.prepare ("SELECT id, COALESCE(sort_key, '') FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id");
    std::vector<Sibling> out;
    while (st.step()) if (! moving || st.int64 (0) != *moving) out.push_back ({ st.int64 (0), st.text (1) });
    return out;
}

Result<std::int64_t> Organiser::saveSearch (std::string_view name, const search::SmartQuery& q, std::optional<std::size_t> position)
{
    if (auto r = checkName (name); ! r) return r.error();
    if (position && ! caps.savedSearchOrder) return fail (errc::schemaUnsupported, "Ordering saved searches needs the organisation update to the library database.");
    const std::string json = json::write (search::toJson (q));
    auto back = search::parseSmartQuery (json);
    if (! back.query || ! (*back.query == q)) return fail (errc::invalidArgument, "This search cannot be stored.");
    std::int64_t created = 0;
    auto r = record ("Save search " + quote (name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        const auto now = nowIso();
        if (caps.savedSearchOrder)
        {
            auto sibs = savedSearchSiblings (db, std::nullopt);
            const auto keys = keysAt (sibs, position.value_or (sibs.size()), 1, [&] (const Sibling& s, const std::string& k)
            {
                rec.touch ("saved_queries", s.id);
                db.prepare ("UPDATE saved_queries SET sort_key = ?1 WHERE id = ?2").bind (1, k).bind (2, s.id).exec();
            });
            db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at, sort_key) VALUES (NULL, ?1, ?2, ?3, ?3, ?4)")
                .bind (1, name).bind (2, json).bind (3, now).bind (4, keys.front()).exec();
        }
        else
            db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (NULL, ?1, ?2, ?3, ?3)")
                .bind (1, name).bind (2, json).bind (3, now).exec();
        created = db.lastInsertId();
        rec.inserted ("saved_queries", created);
        return {};
    });
    if (! r) return r.error();
    return created;
}

namespace {
Result<std::string> savedSearchName (db::Database& db, std::int64_t id)
{
    auto st = db.prepare ("SELECT name FROM saved_queries WHERE id = ?1 AND node_id IS NULL");
    st.bind (1, id);
    if (! st.step()) return fail (errc::notFound, "No saved search with id " + std::to_string (id) + ".");
    return st.text (0);
}
} // namespace

Result<void> Organiser::renameSavedSearch (std::int64_t id, std::string_view name)
{
    if (auto r = checkName (name); ! r) return r;
    Result<std::string> old = fail (errc::database, "");
    try { old = savedSearchName (db, id); } catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (! old) return old.error();
    if (*old == name) return {};
    return record ("Rename saved search " + quote (*old), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("saved_queries", id);
        db.prepare ("UPDATE saved_queries SET name = ?1, updated_at = ?2 WHERE id = ?3").bind (1, name).bind (2, nowIso()).bind (3, id).exec();
        return {};
    });
}

Result<void> Organiser::setSavedSearchQuery (std::int64_t id, const search::SmartQuery& q)
{
    Result<std::string> old = fail (errc::database, "");
    try { old = savedSearchName (db, id); } catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (! old) return old.error();
    const std::string json = json::write (search::toJson (q));
    auto back = search::parseSmartQuery (json);
    if (! back.query || ! (*back.query == q)) return fail (errc::invalidArgument, "This search cannot be stored.");
    return record ("Change saved search " + quote (*old), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("saved_queries", id);
        db.prepare ("UPDATE saved_queries SET query_json = ?1, updated_at = ?2 WHERE id = ?3").bind (1, json).bind (2, nowIso()).bind (3, id).exec();
        return {};
    });
}

Result<void> Organiser::moveSavedSearch (std::int64_t id, std::size_t position)
{
    if (! caps.savedSearchOrder) return fail (errc::schemaUnsupported, "Ordering saved searches needs the organisation update to the library database.");
    Result<std::string> old = fail (errc::database, "");
    try { old = savedSearchName (db, id); } catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (! old) return old.error();
    return record ("Reorder saved search " + quote (*old), [&] (ChangeRecorder& rec) -> Result<void>
    {
        // Position is the saved search's index after the move.
        auto all = savedSearchSiblings (db, std::nullopt);
        std::size_t current = 0;
        for (std::size_t i = 0; i < all.size(); ++i) if (all[i].id == id) current = i;
        auto sibs = savedSearchSiblings (db, id);
        if (std::min (position, sibs.size()) == current) return {};
        const auto keys = keysAt (sibs, position, 1, [&] (const Sibling& s, const std::string& k)
        {
            rec.touch ("saved_queries", s.id);
            db.prepare ("UPDATE saved_queries SET sort_key = ?1 WHERE id = ?2").bind (1, k).bind (2, s.id).exec();
        });
        rec.touch ("saved_queries", id);
        db.prepare ("UPDATE saved_queries SET sort_key = ?1 WHERE id = ?2").bind (1, keys.front()).bind (2, id).exec();
        return {};
    });
}

Result<void> Organiser::deleteSavedSearch (std::int64_t id)
{
    Result<std::string> old = fail (errc::database, "");
    try { old = savedSearchName (db, id); } catch (const db::Error& e) { return fail (errc::database, e.what()); }
    if (! old) return old.error();
    return record ("Delete saved search " + quote (*old), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("saved_queries", id);
        db.prepare ("DELETE FROM saved_queries WHERE id = ?1").bind (1, id).exec();
        return {};
    });
}

} // namespace sv::virt

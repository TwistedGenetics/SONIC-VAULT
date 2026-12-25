#include "sv/virtual/Backup.h"
#include "Internal.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/SortKey.h"
#include "sv/library/NameParser.h"
#include "sv/search/SmartQuery.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace sv::virt {

namespace fs = std::filesystem;
using json::Value;

using namespace detail;


// ---- writing ---------------------------------------------------------------------------------------
namespace {
/** A stored reference with every member the format lists (absent optional ones as null, others dropped), or
    nothing when it does not say which file or virtual sample it means. */
std::optional<Value> wholeReference (const Value& r)
{
    if (! r.isObject()) return std::nullopt;
    auto out = Value::object();
    if (r["kind"].asString() == "virtual")
    {
        if (! r["virtualUuid"].isString() || r["virtualUuid"].asString().empty()) return std::nullopt;
        out.set ("kind", "virtual");
        out.set ("virtualUuid", r["virtualUuid"]);
        out.set ("name", r["name"].isString() ? r["name"] : Value());
        auto source = r["source"].isObject() ? wholeReference (r["source"]) : std::nullopt;
        out.set ("source", source && (*source)["kind"].asString() == "original" ? *source : Value());
        return out;
    }
    if (r["kind"].asString() != "original") return std::nullopt;
    if (! r["relPath"].isString() || ! r["filename"].isString() || r["relPath"].asString().empty() || r["filename"].asString().empty()) return std::nullopt;
    out.set ("kind", "original");
    out.set ("contentHash", r["contentHash"].isString() && isHex (r["contentHash"].asString(), 32) ? r["contentHash"] : Value());
    out.set ("library", r["library"].isString() ? r["library"] : Value());
    out.set ("relPath", r["relPath"]);
    out.set ("filename", r["filename"]);
    out.set ("sizeBytes", r["sizeBytes"].isNumber() ? r["sizeBytes"] : Value());
    return out;
}
}

Result<json::Value> makeBackup (Organiser& o, const BackupOptions& options)
{
    auto& db = o.database();
    const auto caps = o.capabilities();
    try
    {
        db::Transaction t (db, false);       // one consistent read
        auto doc = Value::object();
        doc.set ("format", backupFormat);
        doc.set ("version", backupVersionText);
        doc.set ("createdAt", nowIso());
        doc.set ("createdBy", options.createdBy);
        doc.set ("schemaVersion", (std::int64_t) db.scalarInt ("SELECT COALESCE(max(version), 0) FROM schema_migrations"));

        // Icons used by nodes, with local ids.
        std::map<std::int64_t, std::string> iconIds;
        auto icons = Value::array();
        {
            auto st = db.prepare ("SELECT DISTINCT i.id, i.kind, i.builtin_key, i.sha256, i.width, i.height, i.original_name FROM icons i"
                                  " JOIN collection_nodes n ON n.icon_id = i.id ORDER BY i.id");
            while (st.step())
            {
                const std::string local = "i" + std::to_string (iconIds.size() + 1);
                iconIds[st.int64 (0)] = local;
                auto ic = Value::object();
                ic.set ("id", local);
                const bool custom = st.text (1) == "custom";
                ic.set ("builtin", custom ? Value() : Value (st.text (2)));
                ic.set ("sha256", custom ? Value (st.text (3)) : Value());
                ic.set ("width", st.isNull (4) ? Value() : Value (st.int64 (4)));
                ic.set ("height", st.isNull (5) ? Value() : Value (st.int64 (5)));
                ic.set ("originalName", st.isNull (6) ? Value() : Value (st.text (6)));
                Value png;
                if (custom && options.embedCustomIcons && ! options.iconFolder.empty())
                {
                    std::ifstream in (options.iconFolder / (st.text (3) + ".png"), std::ios::binary);
                    if (in)
                    {
                        std::ostringstream s;
                        s << in.rdbuf();
                        if (sha256Hex (s.str()) == st.text (3)) png = Value (base64 (s.str()));
                    }
                }
                ic.set ("png", png);
                icons.push (std::move (ic));
            }
        }

        std::set<std::string> libraryUuids;
        auto nodes = Value::array();
        // The children of each node, then those of its first child, and so on; from a list, so that depth costs no stack.
        std::vector<std::optional<std::int64_t>> left { std::nullopt };
        while (! left.empty())
        {
            const auto parent = left.back();
            left.pop_back();
            auto st = db.prepare ("SELECT n.id, n.uuid, p.uuid, n.kind, n.name, n.description, n.colour, n.icon_id, n.collapsed, n.sort_key, n.tempo_bpm, n.key_text,"
                                  " n.created_at, n.updated_at, n.trashed_at FROM collection_nodes n LEFT JOIN collection_nodes p ON p.id = n.parent_id"
                                  " WHERE n.parent_id IS ?1 ORDER BY n.sort_key, n.id");
            if (parent) st.bind (1, *parent); else st.bindNull (1);
            std::vector<std::int64_t> kids;
            while (st.step())
            {
                const auto id = st.int64 (0);
                auto n = Value::object();
                n.set ("uuid", st.text (1));
                n.set ("parent", st.isNull (2) ? Value() : Value (st.text (2)));
                n.set ("kind", st.text (3));
                n.set ("name", st.text (4));
                n.set ("description", optText (st.optText (5)));
                n.set ("colour", optText (st.optText (6)));
                n.set ("icon", st.isNull (7) ? Value() : Value (iconIds.at (st.int64 (7))));
                n.set ("collapsed", st.int32 (8) != 0);
                n.set ("sortKey", st.text (9));
                n.set ("tempoBpm", optNum (st.optReal (10)));
                n.set ("key", optText (st.optText (11)));
                n.set ("createdAt", st.text (12));
                n.set ("updatedAt", st.text (13));
                n.set ("trashedAt", optText (st.optText (14)));
                Value query;
                auto q = db.prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
                q.bind (1, id);
                if (q.step())
                {
                    auto parsed = json::parse (q.text (0));
                    if (! parsed) throw db::Error ("the rules of smart folder “" + st.text (4) + "” are not valid JSON");
                    query = *parsed;
                }
                n.set ("query", query);
                auto items = Value::array();
                auto it = db.prepare ("SELECT c.item_kind, s.content_hash, l.uuid, s.rel_path, s.filename, s.size_bytes, v.uuid, v.name,"
                                      " c.sort_key, c.display_name, c.added_at,"
                                      " vs.content_hash, vl.uuid, vs.rel_path, vs.filename, vs.size_bytes"
                                      " FROM collection_items c LEFT JOIN sample_files s ON s.id = c.sample_id LEFT JOIN libraries l ON l.id = s.library_id"
                                      " LEFT JOIN virtual_samples v ON v.id = c.virtual_id LEFT JOIN sample_files vs ON vs.id = v.source_sample_id"
                                      " LEFT JOIN libraries vl ON vl.id = vs.library_id WHERE c.node_id = ?1 ORDER BY c.sort_key, c.id");
                it.bind (1, id);
                while (it.step())
                {
                    Value ref;
                    if (it.text (0) == "virtual")
                    {
                        ref = Value::object();
                        ref.set ("kind", "virtual");
                        ref.set ("virtualUuid", it.text (6));
                        ref.set ("name", optText (it.optText (7)));
                        ref.set ("source", it.isNull (13) ? Value() : originalRef (it, 11));
                        if (! it.isNull (12)) libraryUuids.insert (it.text (12));
                    }
                    else
                    {
                        ref = originalRef (it, 1);
                        if (! it.isNull (2)) libraryUuids.insert (it.text (2));
                    }
                    auto item = Value::object();
                    item.set ("reference", ref);
                    item.set ("sortKey", it.text (8));
                    item.set ("displayName", optText (it.optText (9)));
                    item.set ("addedAt", it.text (10));
                    item.set ("pending", Value());
                    items.push (std::move (item));
                }
                if (caps.pendingItems)
                {
                    auto p = db.prepare ("SELECT reference_json, reason, sort_key, created_at FROM collection_pending_items WHERE node_id = ?1 ORDER BY sort_key, id");
                    p.bind (1, id);
                    while (p.step())
                    {
                        auto ref = json::parse (p.text (0));
                        if (! ref) throw db::Error ("a pending item is not valid JSON");
                        // Written whole, as readBackup requires it: a stored reference that lacks a member a
                        // reference may leave empty (no content hash, no size) gets it as null.
                        auto whole = wholeReference (*ref);
                        if (! whole) throw db::Error ("a reference kept as not found names no file (" + p.text (0).substr (0, 120) + ")");
                        auto item = Value::object();
                        item.set ("reference", *whole);
                        item.set ("sortKey", p.text (2));
                        item.set ("displayName", Value());
                        item.set ("addedAt", p.text (3));
                        item.set ("pending", p.text (1));
                        items.push (std::move (item));
                    }
                }
                n.set ("items", std::move (items));
                nodes.push (std::move (n));
                kids.push_back (id);
            }
            left.insert (left.end(), kids.rbegin(), kids.rend());
        }

        auto libs = Value::array();
        for (auto& u : libraryUuids)
        {
            auto st = db.prepare ("SELECT name FROM libraries WHERE uuid = ?1");
            st.bind (1, u);
            auto l = Value::object();
            l.set ("uuid", u);
            l.set ("name", st.step() ? Value (st.text (0)) : Value());
            libs.push (std::move (l));
        }

        auto saved = Value::array();
        {
            auto st = db.prepare (caps.savedSearchOrder
                ? "SELECT name, query_json, sort_key, created_at, updated_at FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id"
                : "SELECT name, query_json, NULL, created_at, updated_at FROM saved_queries WHERE node_id IS NULL ORDER BY name COLLATE NOCASE, id");
            while (st.step())
            {
                auto parsed = json::parse (st.text (1));
                if (! parsed) throw db::Error ("the saved search “" + st.text (0) + "” is not valid JSON");
                auto s = Value::object();
                s.set ("name", st.text (0));
                s.set ("query", *parsed);
                s.set ("sortKey", optText (st.optText (2)));
                s.set ("createdAt", st.text (3));
                s.set ("updatedAt", st.text (4));
                saved.push (std::move (s));
            }
        }
        doc.set ("libraries", std::move (libs));
        doc.set ("icons", std::move (icons));
        doc.set ("nodes", std::move (nodes));
        doc.set ("savedSearches", std::move (saved));
        auto integrity = Value::object();
        integrity.set ("algorithm", backupIntegrityAlgorithm);
        integrity.set ("value", digest (doc));
        doc.set (backupIntegrityMember, std::move (integrity));
        return doc;
    }
    catch (const db::Error& e) { return fail (errc::database, std::string ("Cannot back up the organisation: ") + e.what()); }
}

std::string backupText (const json::Value& document)
{
    std::string o;
    pretty (o, document, 0);
    return o + "\n";
}

Result<void> writeBackupFile (Organiser& o, const fs::path& file, const BackupOptions& options)
{
    if (insideLibrary (o.database(), file.parent_path().empty() ? fs::path (".") : file.parent_path()))
        return fail (errc::notAllowed, "A backup cannot be saved inside a sample library; choose another folder.");
    auto doc = makeBackup (o, options);
    if (! doc) return doc.error();
    const std::string text = backupText (*doc);
    // A file is saved only if it passes the check a restore starts with: never a backup that cannot be read back.
    if (auto check = readBackup (text); ! check)
        return fail (errc::damaged, "The backup was not saved: it did not pass its own check (" + check.error().message + ")");
    std::error_code ec;
    const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write (text.data(), (std::streamsize) text.size());
        out.flush();
        if (! out) { fs::remove (temp, ec); return fail (errc::io, "Cannot write " + pathToUtf8 (file)); }
    }
    fs::rename (temp, file, ec);
    if (ec) { fs::remove (temp, ec); return fail (errc::io, "Cannot save " + pathToUtf8 (file) + ": " + ec.message()); }
    return {};
}

// ---- reading ---------------------------------------------------------------------------------------
Result<VerifiedBackup> readBackup (std::string_view text)
{
    json::ParseError pe;
    auto parsed = json::parse (text, &pe);
    if (! parsed) return fail (errc::damaged, "This file is not an organisation backup (it is not valid JSON: " + pe.message + " at character " + std::to_string (pe.offset) + ").");
    const Value& doc = *parsed;
    if (! doc.isObject() || doc["format"].asString() != backupFormat) return fail (errc::damaged, "This file is not a Sonic Vault organisation backup.");
    // Version first: a newer format may check its integrity differently.
    const auto& ver = doc["version"].asString();
    int major = -1, minor = -1;
    if (std::sscanf (ver.c_str(), "%d.%d", &major, &minor) != 2 || major < 0 || minor < 0 || ver != std::to_string (major) + "." + std::to_string (minor))
        return fail (errc::damaged, "The backup's version is unreadable, so it may be damaged.");
    if (! canReadBackupVersion (major, minor))
    {
        if (major > backupMajor || (major == backupMajor && minor > backupMinor))
            return fail (errc::newerVersion, "This backup uses organisation-backup " + ver + "; this version of Sonic Vault reads " + std::string (backupVersionText)
                                             + ". Update Sonic Vault, then restore it.");
        return fail (errc::damaged, "This backup's version (" + ver + ") is not one Sonic Vault has written.");
    }
    const auto& integrity = doc[backupIntegrityMember];
    if (! integrity.isObject() || integrity["algorithm"].asString() != backupIntegrityAlgorithm || ! isHex (integrity["value"].asString(), 64))
        return fail (errc::damaged, "The backup has no valid checksum, so it cannot be checked.");
    std::string dup;
    if (hasDuplicateKeys (doc, dup)) return fail (errc::damaged, "The backup is damaged: it names \"" + dup + "\" twice in one place.");
    if (digest (doc) != integrity["value"].asString())
        return fail (errc::damaged, "The file is damaged: its contents don't match the checksum written when it was made, so it may be incomplete or edited.");

    auto bad = [] (const std::string& why) { return fail (errc::damaged, "The backup's structure is invalid: " + why + "."); };
    Checker c;
    if (! c.members (doc, "the document", { "format", "version", "createdAt", "createdBy", "schemaVersion", "libraries", "icons", "nodes", "savedSearches", "integrity" }))
        return bad (c.error);
    if (! c.members (integrity, "integrity", { "algorithm", "value" })) return bad (c.error);
    if (! c.text (doc["createdAt"], "createdAt") || ! c.text (doc["createdBy"], "createdBy") || ! c.number (doc["schemaVersion"], "schemaVersion")) return bad (c.error);
    if (! doc["libraries"].isArray() || ! doc["icons"].isArray() || ! doc["nodes"].isArray() || ! doc["savedSearches"].isArray())
        return bad ("libraries, icons, nodes and savedSearches must be lists");

    VerifiedBackup vb;
    auto& s = vb.summary;
    s.version = ver;
    s.createdAt = doc["createdAt"].asString();
    s.createdBy = doc["createdBy"].asString();
    for (auto& l : doc["libraries"].items())
        if (! c.members (l, "a library", { "uuid", "name" }) || ! c.text (l["uuid"], "a library's uuid") || ! c.text (l["name"], "a library's name", true)) return bad (c.error);
    std::set<std::string> iconIds;
    for (auto& ic : doc["icons"].items())
    {
        if (! c.members (ic, "an icon", { "id", "builtin", "sha256", "width", "height", "originalName", "png" })) return bad (c.error);
        if (! c.text (ic["id"], "an icon's id") || ! iconIds.insert (ic["id"].asString()).second) return bad ("icon ids must be unique text");
        const bool builtin = ic["builtin"].isString(), custom = ic["sha256"].isString();
        if (builtin == custom) return bad ("an icon must be either built-in or custom");
        if (builtin && ! validBuiltinIconKey (ic["builtin"].asString())) return bad ("\"" + ic["builtin"].asString() + "\" is not a built-in icon name");
        if (custom && ! isHex (ic["sha256"].asString(), 64)) return bad ("a custom icon's sha256 must be 64 lower-case hex digits");
        if (! c.number (ic["width"], "an icon's width", true) || ! c.number (ic["height"], "an icon's height", true) || ! c.text (ic["originalName"], "an icon's name", true)
            || ! c.text (ic["png"], "an icon's png", true)) return bad (c.error);
        if (ic["png"].isString())
        {
            if (! custom) return bad ("a built-in icon cannot carry PNG data");
            auto bytes = unbase64 (ic["png"].asString());
            if (! bytes) return bad ("an icon's PNG data is not valid base64");
            if (sha256Hex (*bytes) != ic["sha256"].asString()) return bad ("an icon's PNG data does not match its sha256");
            ++s.embeddedIcons;
        }
        if (custom) ++s.customIcons;
    }
    if (auto r = validateNodes (doc["nodes"], iconIds, s, [] (const Value& ref, const std::string& what, Checker& ch) { return ch.reference (ref, what); }); ! r)
        return r.error();
    for (auto& sq : doc["savedSearches"].items())
    {
        if (! c.members (sq, "a saved search", { "name", "query", "sortKey", "createdAt", "updatedAt" })) return bad (c.error);
        if (! sq["name"].isString() || trim (sq["name"].asString()).empty()) return bad ("a saved search has no name");
        if (! c.text (sq["sortKey"], "a saved search's sortKey", true) || ! c.text (sq["createdAt"], "a saved search's createdAt") || ! c.text (sq["updatedAt"], "a saved search's updatedAt"))
            return bad (c.error);
        auto q = search::smartQueryFromJson (sq["query"]);
        if (! q.query)
            return fail (q.newerVersion ? errc::newerVersion : errc::damaged, "The saved search “" + sq["name"].asString() + "” in the backup cannot be read: " + q.error + ".");
        ++s.savedSearches;
    }
    vb.document = doc;
    return vb;
}

Result<VerifiedBackup> readBackupFile (const fs::path& file)
{
    std::error_code ec;
    const auto size = fs::file_size (file, ec);
    if (ec) return fail (errc::io, "Cannot read " + pathToUtf8 (file) + ": " + ec.message());
    if (size > maxBackupBytes) return fail (errc::tooLarge, "The file is larger than any organisation backup Sonic Vault writes; it was not read.");
    std::ifstream in (file, std::ios::binary);
    if (! in) return fail (errc::io, "Cannot open " + pathToUtf8 (file));
    std::string text ((std::size_t) size, '\0');
    in.read (text.data(), (std::streamsize) size);
    if ((std::uintmax_t) in.gcount() != size) return fail (errc::io, "Cannot read all of " + pathToUtf8 (file));
    return readBackup (text);
}

// ---- planning and restoring ------------------------------------------------------------------------
Result<RestorePlan> planRestore (Organiser& o, const VerifiedBackup& backup, const std::function<bool (std::size_t, std::size_t)>& progress)
{
    auto& db = o.database();
    RestorePlan plan;
    plan.backup = backup;
    std::size_t total = 0, done = 0;
    if (progress)
    {
        for (auto& n : backup.document["nodes"].items()) total += n["items"].items().size();
        if (! progress (0, total)) return fail (errc::cancelled, "The check was stopped.");
    }
    try
    {
        const auto vocab = library::Vocabulary::load (db);
        for (auto& n : backup.document["nodes"].items())
        {
            if (progress && ! progress (done, total)) return fail (errc::cancelled, "The check was stopped.");
            done += n["items"].items().size();
            std::size_t index = 0;
            std::map<std::pair<int, std::int64_t>, std::size_t> used;    // a sample matched twice in one node stays pending the second time
            for (auto& item : n["items"].items())
            {
                ItemMatch m = matchReference (db, item["reference"], true);
                m.nodeUuid = n["uuid"].asString();
                m.index = index++;
                m.sortKey = item["sortKey"].asString();
                if (m.ref)
                {
                    const auto key = std::make_pair ((int) m.ref->kind, m.ref->id);
                    if (used.count (key)) { m.how = ItemMatch::How::unresolved; m.ref.reset(); m.reason = "matches the same sample as another item in this folder"; }
                    else used[key] = m.index;
                }
                switch (m.how)
                {
                    case ItemMatch::How::content: ++plan.byContent; break;
                    case ItemMatch::How::path: ++plan.byPath; break;
                    case ItemMatch::How::pathContentChanged: ++plan.changed; break;
                    case ItemMatch::How::otherLibraryPath: ++plan.otherLibrary; break;
                    case ItemMatch::How::virtualSample: ++plan.virtualSamples; break;
                    case ItemMatch::How::unresolved: ++plan.unresolved; break;
                    case ItemMatch::How::audio: case ItemMatch::How::nameAndSize: ++plan.byContent; break;   // not produced for C7 references
                }
                plan.items.push_back (std::move (m));
            }
            if (n["kind"].asString() == "smart_folder")
            {
                auto compiled = search::compile (*search::smartQueryFromJson (n["query"]).query, db, vocab);
                for (auto& p : compiled.problems) plan.warnings.push_back ("Smart folder “" + n["name"].asString() + "”: " + p + ".");
            }
        }
        std::set<std::int64_t> linked, deleted, putBack;
        for (auto& m : plan.items)
            if (m.ref && m.ref->kind == ItemRef::Kind::virtualSample && *o.virtualReferences (m.ref->id) > 0) linked.insert (m.ref->id);
        for (auto& m : plan.items)
            if (m.ref && m.recentlyDeletedAt)
            {
                deleted.insert (m.ref->id);
                if (*m.recentlyDeletedAt > backup.summary.createdAt) putBack.insert (m.ref->id);
            }
        plan.virtualInRecentlyDeleted = (int) deleted.size();
        plan.virtualPutBack = (int) putBack.size();
        if (plan.virtualPutBack > 0)
            plan.warnings.push_back (std::to_string (plan.virtualPutBack) + (plan.virtualPutBack == 1 ? " virtual sample was" : " virtual samples were")
                                     + " moved to Recently Deleted after this backup was made; restoring puts " + (plan.virtualPutBack == 1 ? "it" : "them") + " back.");
        plan.linkedVirtual = (int) linked.size();
        if (plan.linkedVirtual > 0)
            plan.warnings.push_back (std::to_string (plan.linkedVirtual) + " virtual samples in the backup are already used by folders here; adding the backup as a new group"
                                     " makes them linked references (D-09). Replacing the organisation does not.");
        if (! o.capabilities().collectionKind && backup.summary.collections > 0)
            plan.warnings.push_back ("The backup has collections, which this library database cannot hold until it is updated (proposed schema change B-organisation).");
        for (auto& ic : backup.document["icons"].items())
        {
            if (! ic["sha256"].isString() || ic["png"].isString()) continue;
            auto st = db.prepare ("SELECT 1 FROM icons WHERE sha256 = ?1");
            st.bind (1, ic["sha256"].asString());
            if (! st.step())
                plan.warnings.push_back ("The icon “" + (ic["originalName"].isString() ? ic["originalName"].asString() : ic["sha256"].asString())
                                         + "” is not in the backup or in Sonic Vault; folders keep a reference to it and show it once it is imported again.");
        }
        return plan;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<RestoreReport> restore (Organiser& o, const RestorePlan& plan, const RestoreOptions& options)
{
    auto& db = o.database();
    const auto caps = o.capabilities();
    const auto& doc = plan.backup.document;
    RestoreReport report;
    // Everything that can refuse is checked before anything changes.
    if (plan.backup.summary.collections > 0 && ! caps.collectionKind)
        return fail (errc::schemaUnsupported, "This backup has collections; this library database needs the organisation update (proposed schema change B-organisation) before it can hold them.");
    if (plan.unresolved > 0 && ! caps.pendingItems && ! options.acceptUnresolved)
        return fail (errc::unresolved, std::to_string (plan.unresolved) + (plan.unresolved == 1 ? " sample in the backup was" : " samples in the backup were")
                                            + " not found, and this library database cannot keep them for later. Nothing was changed.");
    if (options.mode == RestoreMode::replace && ! options.confirmReplace)
        return fail (errc::notAllowed, "Replacing the whole organisation needs an explicit confirmation. Nothing was changed.");
    if (options.mode == RestoreMode::replace && ! options.safetyBackup)
        return fail (errc::invalidArgument, "Replacing the organisation always takes a safety backup first, and no file was given for it. Nothing was changed.");
    if (options.mode == RestoreMode::addAsGroup && plan.backup.summary.deepest + 1 > maxDepth)
        return fail (errc::depthLimit, "Added inside a new group, the backup's folders would be nested deeper than " + std::to_string (maxDepth) + " levels.");

    // Progress (SV-R26): stages, then every few hundred rows; a false answer stops before anything is kept.
    std::size_t totalRows = 0;
    for (auto& n : doc["nodes"].items()) totalRows += 1 + n["items"].items().size();
    auto report_ = [&] (RestoreProgress::Stage stage, std::size_t done) { return ! options.progress || options.progress ({ stage, done, totalRows }); };
    auto stopped = [] { return fail (errc::cancelled, "The restore was stopped. Nothing was changed."); };
    if (options.safetyBackup)
    {
        if (! report_ (RestoreProgress::Stage::safetyBackup, 0)) return stopped();
        BackupOptions bo;
        bo.iconFolder = options.iconFolder;
        bo.createdBy = "Sonic Vault (before restoring a backup)";
        if (auto w = writeBackupFile (o, *options.safetyBackup, bo); ! w)
            return fail (w.error().code, "The current organisation could not be backed up first, so nothing was restored: " + w.error().message);
        report.safetyBackup = options.safetyBackup;
    }
    // Embedded custom icons: checked and re-encoded like an imported PNG, stored as app data
    // (content-addressed files; an undo of the restore leaves them, which is harmless). A backup made
    // before icons were stored canonically holds the original bytes: its sha256 maps to the canonical one.
    std::map<std::string, std::string> canonicalSha;
    if (! report_ (RestoreProgress::Stage::icons, 0)) return stopped();
    for (auto& ic : doc["icons"].items())
    {
        if (! ic["png"].isString()) continue;
        const auto bytes = unbase64 (ic["png"].asString());
        auto canonical = png::canonicalise (*bytes, options.iconLimits);
        if (! canonical) { report.warnings.push_back ("An icon in the backup was not restored: " + canonical.error().message); continue; }
        if (options.iconFolder.empty()) { report.warnings.push_back ("An icon in the backup was not stored: no icon folder was given."); continue; }
        const auto sha = sha256Hex (canonical->png);
        try
        {
            auto stored = storeIconFile (db, canonical->png, sha, options.iconFolder);
            if (! stored) { report.warnings.push_back ("An icon in the backup was not stored: " + stored.error().message); continue; }
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
        canonicalSha[ic["sha256"].asString()] = sha;
        ++report.iconsStored;
    }
    auto storedSha = [&] (const std::string& sha) { auto it = canonicalSha.find (sha); return it == canonicalSha.end() ? sha : it->second; };

    std::map<std::string, std::vector<const ItemMatch*>> matchesByNode;
    for (auto& m : plan.items) matchesByNode[m.nodeUuid].push_back (&m);
    const std::string label = options.mode == RestoreMode::replace ? "Restore organisation" : "Add organisation from a backup";
    auto r = o.record (label, [&] (ChangeRecorder& rec) -> Result<void>
    {
        const auto now = nowIso();
        // New rows get ids above every current id: SQLite would otherwise reuse the ids of the rows
        // the restore deletes, and one undo step would then hold the same row as both old and new.
        std::map<std::string, std::int64_t> nextId;
        for (const char* table : { "collection_nodes", "collection_items", "saved_queries", "collection_pending_items" })
            if (std::string (table) != "collection_pending_items" || caps.pendingItems)
                nextId[table] = db.scalarInt (std::string ("SELECT COALESCE(max(rowid), 0) + 1 FROM ") + table);
        auto take = [&] (const char* table) { return nextId.at (table)++; };
        if (options.mode == RestoreMode::replace)
        {
            std::vector<std::int64_t> roots;
            { auto st = db.prepare ("SELECT id FROM collection_nodes WHERE parent_id IS NULL"); while (st.step()) roots.push_back (st.int64 (0)); }
            for (auto id : roots) { rec.touchSubtree (id); db.prepare ("DELETE FROM collection_nodes WHERE id = ?1").bind (1, id).exec(); }
            std::vector<std::int64_t> saved;
            { auto st = db.prepare ("SELECT id FROM saved_queries WHERE node_id IS NULL"); while (st.step()) saved.push_back (st.int64 (0)); }
            for (auto id : saved) { rec.touch ("saved_queries", id); db.prepare ("DELETE FROM saved_queries WHERE id = ?1").bind (1, id).exec(); }
        }
        // Icons.
        std::map<std::string, std::int64_t> iconMap;
        for (auto& ic : doc["icons"].items())
        {
            const bool builtin = ic["builtin"].isString();
            const std::string key = builtin ? ic["builtin"].asString() : storedSha (ic["sha256"].asString());
            auto st = db.prepare (builtin ? "SELECT id FROM icons WHERE builtin_key = ?1" : "SELECT id FROM icons WHERE sha256 = ?1");
            st.bind (1, key);
            if (st.step()) { iconMap[ic["id"].asString()] = st.int64 (0); continue; }
            auto ins = db.prepare ("INSERT INTO icons (kind, builtin_key, sha256, width, height, original_name, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)");
            ins.bind (1, builtin ? "builtin" : "custom");
            if (builtin) ins.bind (2, key).bindNull (3); else ins.bindNull (2).bind (3, key);
            if (auto w = exactInteger (ic["width"])) ins.bind (4, *w); else ins.bindNull (4);
            if (auto h = exactInteger (ic["height"])) ins.bind (5, *h); else ins.bindNull (5);
            if (ic["originalName"].isString()) ins.bind (6, ic["originalName"].asString()); else ins.bindNull (6);
            ins.bind (7, now).exec();
            iconMap[ic["id"].asString()] = db.lastInsertId();
            rec.inserted ("icons", iconMap[ic["id"].asString()]);
        }
        // The group the backup goes into.
        std::optional<std::int64_t> group;
        if (options.mode == RestoreMode::addAsGroup)
        {
            auto key = o.sortKeyAt (std::nullopt, std::nullopt, rec);
            if (! key) return key.error();
            const std::string name = options.groupName.empty() ? "Restored " + now.substr (0, 10) : options.groupName;
            group = take ("collection_nodes");
            db.prepare ("INSERT INTO collection_nodes (id, uuid, parent_id, kind, name, collapsed, sort_key, created_at, updated_at) VALUES (?5, ?1, NULL, 'group', ?2, 0, ?3, ?4, ?4)")
                .bind (1, newUuid()).bind (2, name).bind (3, *key).bind (4, now).bind (5, *group).exec();
            rec.inserted ("collection_nodes", *group);
            report.group = NodeId { *group };
            ++report.nodes;
        }
        // Nodes, parents first (the document's order), with their rules and items.
        std::map<std::string, std::int64_t> ids;
        std::size_t rowsDone = 0;
        if (! report_ (RestoreProgress::Stage::rows, 0)) return stopped();
        auto row = [&] { return ++rowsDone % 256 != 0 || report_ (RestoreProgress::Stage::rows, rowsDone); };
        for (auto& n : doc["nodes"].items())
        {
            if (! row()) return stopped();
            const std::string uuid = n["uuid"].asString();
            std::optional<std::int64_t> parent = n["parent"].isNull() ? group : std::optional<std::int64_t> (ids.at (n["parent"].asString()));
            const auto id = take ("collection_nodes");
            auto ins = db.prepare ("INSERT INTO collection_nodes (id, uuid, parent_id, kind, name, description, colour, icon_id, collapsed, sort_key, tempo_bpm, key_text,"
                                   " created_at, updated_at, trashed_at) VALUES (?15, ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14)");
            ins.bind (15, id);
            ins.bind (1, options.mode == RestoreMode::replace ? uuid : newUuid());
            if (parent) ins.bind (2, *parent); else ins.bindNull (2);
            ins.bind (3, n["kind"].asString()).bind (4, n["name"].asString());
            if (n["description"].isString()) ins.bind (5, n["description"].asString()); else ins.bindNull (5);
            if (n["colour"].isString()) ins.bind (6, n["colour"].asString()); else ins.bindNull (6);
            if (n["icon"].isString()) ins.bind (7, iconMap.at (n["icon"].asString())); else ins.bindNull (7);
            ins.bind (8, n["collapsed"].asBool() ? 1 : 0).bind (9, n["sortKey"].asString());
            if (n["tempoBpm"].isNumber()) ins.bind (10, n["tempoBpm"].asNumber()); else ins.bindNull (10);
            if (n["key"].isString()) ins.bind (11, n["key"].asString()); else ins.bindNull (11);
            ins.bind (12, n["createdAt"].asString()).bind (13, n["updatedAt"].asString());
            if (n["trashedAt"].isString()) ins.bind (14, n["trashedAt"].asString()); else ins.bindNull (14);
            ins.exec();
            rec.inserted ("collection_nodes", id);
            ids[uuid] = id;
            ++report.nodes;
            if (! n["query"].isNull())
            {
                const auto qid = take ("saved_queries");
                db.prepare ("INSERT INTO saved_queries (id, node_id, name, query_json, created_at, updated_at) VALUES (?6, ?1, ?2, ?3, ?4, ?5)")
                    .bind (1, id).bind (2, n["name"].asString()).bind (3, json::write (n["query"])).bind (4, n["createdAt"].asString()).bind (5, n["updatedAt"].asString())
                    .bind (6, qid).exec();
                rec.inserted ("saved_queries", qid);
            }
            const auto& items = n["items"].items();
            const auto& matches = matchesByNode[uuid];
            for (std::size_t k = 0; k < items.size(); ++k)
            {
                if (! row()) return stopped();
                const auto& item = items[k];
                const ItemMatch* m = k < matches.size() ? matches[k] : nullptr;
                if (! m || m->index != k) return fail (errc::invalidArgument, "The restore plan does not belong to this backup.");
                if (m->ref)
                {
                    const bool virt = m->ref->kind == ItemRef::Kind::virtualSample;
                    const auto iid = take ("collection_items");
                    auto ii = db.prepare ("INSERT INTO collection_items (id, node_id, item_kind, sample_id, virtual_id, sort_key, display_name, added_at) VALUES (?8, ?1, ?2, ?3, ?4, ?5, ?6, ?7)");
                    ii.bind (8, iid).bind (1, id).bind (2, virt ? "virtual" : "original");
                    if (virt) ii.bindNull (3).bind (4, m->ref->id); else ii.bind (3, m->ref->id).bindNull (4);
                    ii.bind (5, item["sortKey"].asString());
                    if (item["displayName"].isString()) ii.bind (6, item["displayName"].asString()); else ii.bindNull (6);
                    ii.bind (7, item["addedAt"].asString()).exec();
                    rec.inserted ("collection_items", iid);
                    ++report.items;
                    continue;
                }
                report.unresolved.push_back (*m);
                if (caps.pendingItems)
                {
                    const auto pid = take ("collection_pending_items");
                    db.prepare ("INSERT INTO collection_pending_items (id, node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?6, ?1, ?2, ?3, ?4, ?5, ?5)")
                        .bind (1, id).bind (2, item["sortKey"].asString()).bind (3, json::write (item["reference"]))
                        .bind (4, item["pending"].isString() && m->reason.empty() ? item["pending"].asString() : m->reason).bind (5, now).bind (6, pid).exec();
                    rec.inserted ("collection_pending_items", pid);
                    ++report.pending;
                }
            }
        }
        // Virtual samples moved to Recently deleted after the backup was made come back with their references
        // (RestorePlan::virtualPutBack); undoing the restore moves them there again.
        {
            std::set<std::int64_t> back;
            for (auto& m : plan.items)
                if (m.ref && m.ref->kind == ItemRef::Kind::virtualSample && m.recentlyDeletedAt && *m.recentlyDeletedAt > plan.backup.summary.createdAt) back.insert (m.ref->id);
            for (auto v : back)
            {
                if (! db.prepare ("SELECT 1 FROM virtual_samples WHERE id = ?1 AND trashed_at IS NOT NULL").bind (1, v).step()) continue;
                rec.touch ("virtual_samples", v);
                db.prepare ("UPDATE virtual_samples SET trashed_at = NULL WHERE id = ?1").bind (1, v).exec();
                ++report.virtualPutBack;
            }
        }
        // Saved searches, in the backup's order, after any the database keeps.
        std::vector<std::string> keys;
        const auto& saved = doc["savedSearches"].items();
        if (caps.savedSearchOrder && ! saved.empty())
        {
            std::string last;
            { auto st = db.prepare ("SELECT COALESCE(max(sort_key), '') FROM saved_queries WHERE node_id IS NULL"); if (st.step()) last = st.text (0); }
            const bool keep = options.mode == RestoreMode::replace && std::all_of (saved.begin(), saved.end(), [] (const Value& v) { return v["sortKey"].isString(); });
            if (keep) for (auto& v : saved) keys.push_back (v["sortKey"].asString());
            else
            {
                auto fresh = sortkey::betweenMany (sortkey::valid (last) ? last : std::string(), "", saved.size());
                keys = fresh ? *fresh : sortkey::spread (saved.size());
            }
        }
        for (std::size_t k = 0; k < saved.size(); ++k)
        {
            const auto& v = saved[k];
            const auto sid = take ("saved_queries");
            auto ins = db.prepare (caps.savedSearchOrder
                ? "INSERT INTO saved_queries (id, node_id, name, query_json, created_at, updated_at, sort_key) VALUES (?6, NULL, ?1, ?2, ?3, ?4, ?5)"
                : "INSERT INTO saved_queries (id, node_id, name, query_json, created_at, updated_at) VALUES (?6, NULL, ?1, ?2, ?3, ?4)");
            ins.bind (1, v["name"].asString()).bind (2, json::write (v["query"])).bind (3, v["createdAt"].asString()).bind (4, v["updatedAt"].asString()).bind (6, sid);
            if (caps.savedSearchOrder) ins.bind (5, keys[k]);
            ins.exec();
            rec.inserted ("saved_queries", sid);
            ++report.savedSearches;
        }
        // The last chance to stop: after this the undo step is recorded and the change is kept.
        if (! report_ (RestoreProgress::Stage::undoStep, totalRows)) return stopped();
        return {};
    });
    if (! r) return r.error();
    report.undoable = o.lastStepUndoable();
    report.warnings.insert (report.warnings.end(), plan.warnings.begin(), plan.warnings.end());
    return report;
}

Result<int> resolvePending (Organiser& o)
{
    if (! o.capabilities().pendingItems) return 0;
    auto& db = o.database();
    int matched = 0;
    auto r = o.record ("Match samples from a restored backup", [&] (ChangeRecorder& rec) -> Result<void>
    {
        struct Row { std::int64_t id, node; std::string key, ref, reason; };
        std::vector<Row> rows;
        { auto st = db.prepare ("SELECT id, node_id, sort_key, reference_json, reason FROM collection_pending_items ORDER BY node_id, sort_key, id");
          while (st.step()) rows.push_back ({ st.int64 (0), st.int64 (1), st.text (2), st.text (3), st.text (4) }); }
        const auto now = nowIso();
        for (auto& row : rows)
        {
            auto ref = json::parse (row.ref);
            if (! ref) continue;                       // kept as it is; it cannot be read, so it is never matched
            auto m = matchReference (db, *ref);
            if (! m.ref) continue;
            const bool virt = m.ref->kind == ItemRef::Kind::virtualSample;
            auto dup = db.prepare (virt ? "SELECT 1 FROM collection_items WHERE node_id = ?1 AND virtual_id = ?2" : "SELECT 1 FROM collection_items WHERE node_id = ?1 AND sample_id = ?2");
            dup.bind (1, row.node).bind (2, m.ref->id);
            if (dup.step()) continue;                  // the folder already has it: keep the pending row for the person to decide
            auto ii = db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, virtual_id, sort_key, added_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)");
            ii.bind (1, row.node).bind (2, virt ? "virtual" : "original");
            if (virt) ii.bindNull (3).bind (4, m.ref->id); else ii.bind (3, m.ref->id).bindNull (4);
            ii.bind (5, row.key).bind (6, now).exec();
            rec.inserted ("collection_items", db.lastInsertId());
            rec.touch ("collection_pending_items", row.id);
            db.prepare ("DELETE FROM collection_pending_items WHERE id = ?1").bind (1, row.id).exec();
            ++matched;
        }
        return {};
    });
    if (! r) return r.error();
    return matched;
}

} // namespace sv::virt

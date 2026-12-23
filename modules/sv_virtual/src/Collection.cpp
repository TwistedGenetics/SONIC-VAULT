#include "sv/virtual/Collection.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Zip.h"
#include "Internal.h"
#include "sv/library/NameParser.h"
#include "sv/search/SmartQuery.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

namespace sv::virt {

namespace fs = std::filesystem;
using json::Value;
using namespace detail;

namespace {
std::string versionText() { return std::to_string (collectionMajor) + "." + std::to_string (collectionMinor); }

Value integrityOf (const Value& doc)
{
    auto i = Value::object();
    i.set ("algorithm", "sha256");
    i.set ("value", digest (doc));
    return i;
}

// A source reference turned into a C7 original reference (for pending items and resolvePending).
Value c7Original (const Value& src)
{
    auto o = Value::object();
    o.set ("kind", "original");
    o.set ("contentHash", src["contentHash"]);
    o.set ("library", src["library"].isObject() ? src["library"]["uuid"] : Value());
    o.set ("relPath", src["relPath"]);
    o.set ("filename", src["filename"]);
    o.set ("sizeBytes", src["sizeBytes"]);
    return o;
}

struct Candidate { std::int64_t id; std::string library, relPath; bool hashed; };

std::vector<Candidate> find (db::Database& db, const std::string& where, const std::function<void (db::Statement&)>& bind)
{
    auto st = db.prepare ("SELECT s.id, l.uuid, s.rel_path, s.content_hash IS NOT NULL FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                          " WHERE s.status <> 'trashed' AND " + where + " ORDER BY s.id");
    bind (st);
    std::vector<Candidate> out;
    while (st.step()) out.push_back ({ st.int64 (0), st.text (1), st.text (2), st.int32 (3) != 0 });
    return out;
}

// Content hash, then audio hash, then library and path, then a unique file name and size.
ItemMatch matchSource (db::Database& db, const Value& src)
{
    ItemMatch m;
    m.reference = c7Original (src);
    const std::string lib = src["library"].isObject() ? src["library"]["uuid"].asString() : std::string();
    const std::string rel = src["relPath"].asString();
    m.description = src["filename"].asString() + " (" + rel + ")";
    auto prefer = [&] (const std::vector<Candidate>& cs) -> const Candidate&
    {
        for (auto& c : cs) if (c.library == lib && c.relPath == rel) return c;
        for (auto& c : cs) if (c.relPath == rel) return c;
        return cs.front();
    };
    for (const char* column : { "content_hash", "audio_hash" })
    {
        const auto& h = src[std::string (column) == "content_hash" ? "contentHash" : "audioHash"];
        if (! h.isString()) continue;
        const auto bytes = unhex (h.asString());
        auto cs = find (db, std::string ("s.") + column + " = ?1", [&] (db::Statement& st) { st.bindBlob (1, bytes->data(), bytes->size()); });
        if (cs.empty()) continue;
        const auto& c = prefer (cs);
        m.ref = ItemRef { ItemRef::Kind::sample, c.id };
        m.how = std::string (column) == "content_hash" ? ItemMatch::How::content : ItemMatch::How::audio;
        if (m.how == ItemMatch::How::audio) m.reason = "found by its audio; the file's bytes differ (metadata or format)";
        else if (! (c.library == lib && c.relPath == rel)) m.reason = "found by content at " + c.relPath;
        return m;
    }
    if (! lib.empty())
    {
        auto cs = find (db, "l.uuid = ?1 AND s.rel_path = ?2", [&] (db::Statement& st) { st.bind (1, lib).bind (2, rel); });
        if (! cs.empty())
        {
            m.ref = ItemRef { ItemRef::Kind::sample, cs.front().id };
            // Not found by content above, so a hashed file here has different bytes.
            m.how = src["contentHash"].isString() && cs.front().hashed ? ItemMatch::How::pathContentChanged : ItemMatch::How::path;
            if (m.how == ItemMatch::How::pathContentChanged) m.reason = "the file at this path has changed since the export";
            return m;
        }
    }
    if (const auto size = exactInteger (src["sizeBytes"]))
    {
        auto cs = find (db, "s.filename = ?1 AND s.size_bytes = ?2",
                        [&] (db::Statement& st) { st.bind (1, src["filename"].asString()).bind (2, *size); });
        if (cs.size() == 1)
        {
            m.ref = ItemRef { ItemRef::Kind::sample, cs.front().id };
            m.how = ItemMatch::How::nameAndSize;
            m.reason = "found by file name and size at " + cs.front().relPath;
            return m;
        }
        if (cs.size() > 1) { m.reason = std::to_string (cs.size()) + " files have this name and size; not guessed"; return m; }
    }
    m.reason = "no sample with this content, audio, path, or name and size is in the catalogue";
    return m;
}

bool isUuidish (const Value& v) { return v.isString() && ! v.asString().empty() && v.asString().size() <= 64; }
} // namespace

// ---- export ----------------------------------------------------------------------------------------
Result<std::string> exportCollection (Organiser& o, NodeId rootId, const CollectionExportOptions& options)
{
    auto& db = o.database();
    auto rootInfo = o.node (rootId);
    if (! rootInfo) return rootInfo.error();
    try
    {
        db::Transaction t (db, false);          // one consistent read
        auto doc = Value::object();
        doc.set ("format", collectionContentFormat);
        doc.set ("version", versionText());
        doc.set ("schemaVersion", (std::int64_t) db.scalarInt ("SELECT COALESCE(max(version), 0) FROM schema_migrations"));
        doc.set ("root", rootInfo->uuid);

        std::map<std::int64_t, std::string> iconIds, sourceIds, virtualIds;
        std::set<std::string> recipeHashes;
        auto icons = Value::array(), nodes = Value::array(), sources = Value::array(), virtuals = Value::array(), recipes = Value::array();
        std::map<std::string, std::string> iconFiles;   // sha -> bytes

        auto iconRef = [&] (std::int64_t iconId) -> std::string
        {
            if (auto it = iconIds.find (iconId); it != iconIds.end()) return it->second;
            auto st = db.prepare ("SELECT kind, builtin_key, sha256, width, height, original_name FROM icons WHERE id = ?1");
            st.bind (1, iconId);
            if (! st.step()) throw db::Error ("an icon is missing");
            const std::string local = "i" + std::to_string (iconIds.size() + 1);
            iconIds[iconId] = local;
            const bool custom = st.text (0) == "custom";
            auto ic = Value::object();
            ic.set ("id", local);
            ic.set ("builtin", custom ? Value() : Value (st.text (1)));
            ic.set ("sha256", custom ? Value (st.text (2)) : Value());
            ic.set ("width", st.isNull (3) ? Value() : Value (st.int64 (3)));
            ic.set ("height", st.isNull (4) ? Value() : Value (st.int64 (4)));
            ic.set ("originalName", st.isNull (5) ? Value() : Value (st.text (5)));
            Value file;
            if (custom && options.embedCustomIcons && ! options.iconFolder.empty())
            {
                std::ifstream in (options.iconFolder / (st.text (2) + ".png"), std::ios::binary);
                if (in)
                {
                    std::ostringstream s;
                    s << in.rdbuf();
                    if (sha256Hex (s.str()) == st.text (2)) { iconFiles[st.text (2)] = s.str(); file = Value ("icons/" + st.text (2) + ".png"); }
                }
            }
            ic.set ("file", file);
            icons.push (std::move (ic));
            return local;
        };
        auto sourceOf = [&] (std::int64_t sampleId) -> std::string
        {
            if (auto it = sourceIds.find (sampleId); it != sourceIds.end()) return it->second;
            auto st = db.prepare ("SELECT s.uuid, s.filename, s.size_bytes, s.content_hash, s.audio_hash, l.uuid, l.name, s.rel_path,"
                                  " v.last_mount_path, l.root_rel_path, u.rating, u.favourite, u.notes, u.sample_id"
                                  " FROM sample_files s JOIN libraries l ON l.id = s.library_id JOIN volumes v ON v.id = l.volume_id"
                                  " LEFT JOIN sample_user u ON u.sample_id = s.id WHERE s.id = ?1");
            st.bind (1, sampleId);
            if (! st.step()) throw db::Error ("a sample referenced by the collection is missing");
            const std::string local = "s" + std::to_string (sourceIds.size() + 1);
            sourceIds[sampleId] = local;
            auto src = Value::object();
            src.set ("id", local);
            src.set ("sampleUuid", st.text (0));
            src.set ("filename", st.text (1));
            src.set ("sizeBytes", st.int64 (2));
            src.set ("contentHash", st.isNull (3) ? Value() : Value (hexOf (st.blob (3))));
            src.set ("audioHash", st.isNull (4) ? Value() : Value (hexOf (st.blob (4))));
            auto lib = Value::object();
            lib.set ("uuid", st.text (5));
            lib.set ("name", st.text (6));
            src.set ("library", lib);
            src.set ("relPath", st.text (7));
            fs::path original = utf8ToPath (st.isNull (8) ? std::string() : st.text (8));
            if (! st.text (9).empty()) original /= utf8ToPath (st.text (9));
            original /= utf8ToPath (st.text (7));
            src.set ("originalPath", pathToUtf8 (original));
            Value user;
            if (options.includeUserMetadata && ! st.isNull (13))
            {
                user = Value::object();
                user.set ("rating", st.isNull (10) ? Value() : Value (st.int64 (10)));
                user.set ("favourite", ! st.isNull (11) && st.int64 (11) != 0);
                user.set ("notes", st.isNull (12) ? Value() : Value (st.text (12)));
            }
            src.set ("user", user);
            sources.push (std::move (src));
            return local;
        };
        auto virtualOf = [&] (std::int64_t virtualId) -> std::string
        {
            if (auto it = virtualIds.find (virtualId); it != virtualIds.end()) return it->second;
            auto st = db.prepare ("SELECT v.uuid, v.name, v.source_sample_id, r.hash, r.schema_version, r.render_version, r.json, v.rating, v.favourite, v.colour, v.notes"
                                  " FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
            st.bind (1, virtualId);
            if (! st.step()) throw db::Error ("a virtual sample referenced by the collection is missing");
            const std::string local = "v" + std::to_string (virtualIds.size() + 1);
            virtualIds[virtualId] = local;
            const std::string recipeHash = hexOf (st.blob (3));
            auto v = Value::object();
            v.set ("id", local);
            v.set ("uuid", st.text (0));
            v.set ("name", st.text (1));
            v.set ("source", sourceOf (st.int64 (2)));
            v.set ("recipeHash", recipeHash);
            v.set ("rating", st.isNull (7) ? Value() : Value (st.int64 (7)));
            v.set ("favourite", st.int64 (8) != 0);
            v.set ("colour", st.isNull (9) ? Value() : Value (st.text (9)));
            v.set ("notes", st.isNull (10) ? Value() : Value (st.text (10)));
            virtuals.push (std::move (v));
            if (recipeHashes.insert (recipeHash).second)
            {
                auto r = Value::object();
                r.set ("hash", recipeHash);
                r.set ("schemaVersion", st.text (4));
                r.set ("renderVersion", st.text (5));
                r.set ("json", st.text (6));
                recipes.push (std::move (r));
            }
            return local;
        };

        const bool pendingTable = o.capabilities().pendingItems;
        std::function<void (std::int64_t, bool)> emit = [&] (std::int64_t id, bool isRoot)
        {
            auto st = db.prepare ("SELECT n.uuid, p.uuid, n.kind, n.name, n.description, n.colour, n.icon_id, n.collapsed, n.sort_key, n.tempo_bpm, n.key_text,"
                                  " n.created_at, n.updated_at, n.trashed_at FROM collection_nodes n LEFT JOIN collection_nodes p ON p.id = n.parent_id WHERE n.id = ?1");
            st.bind (1, id);
            if (! st.step()) throw db::Error ("a node disappeared during the export");
            auto n = Value::object();
            n.set ("uuid", st.text (0));
            n.set ("parent", isRoot || st.isNull (1) ? Value() : Value (st.text (1)));
            n.set ("kind", st.text (2));
            n.set ("name", st.text (3));
            n.set ("description", optText (st.optText (4)));
            n.set ("colour", optText (st.optText (5)));
            n.set ("icon", st.isNull (6) ? Value() : Value (iconRef (st.int64 (6))));
            n.set ("collapsed", st.int32 (7) != 0);
            n.set ("sortKey", st.text (8));
            n.set ("tempoBpm", optNum (st.optReal (9)));
            n.set ("key", optText (st.optText (10)));
            n.set ("createdAt", st.text (11));
            n.set ("updatedAt", st.text (12));
            n.set ("trashedAt", optText (st.optText (13)));
            Value query;
            auto q = db.prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
            q.bind (1, id);
            if (q.step())
            {
                auto parsed = json::parse (q.text (0));
                if (! parsed) throw db::Error ("the rules of a smart folder are not valid JSON");
                query = *parsed;
            }
            n.set ("query", query);
            auto items = Value::array();
            auto it = db.prepare ("SELECT item_kind, sample_id, virtual_id, sort_key, display_name, added_at FROM collection_items WHERE node_id = ?1 ORDER BY sort_key, id");
            it.bind (1, id);
            while (it.step())
            {
                auto ref = Value::object();
                if (it.text (0) == "virtual") { ref.set ("kind", "virtualSample"); ref.set ("id", virtualOf (it.int64 (2))); }
                else { ref.set ("kind", "source"); ref.set ("id", sourceOf (it.int64 (1))); }
                auto item = Value::object();
                item.set ("reference", ref);
                item.set ("sortKey", it.text (3));
                item.set ("displayName", optText (it.optText (4)));
                item.set ("addedAt", it.text (5));
                item.set ("pending", Value());
                items.push (std::move (item));
            }
            if (pendingTable)
            {
                auto p = db.prepare ("SELECT reference_json, reason, sort_key, created_at FROM collection_pending_items WHERE node_id = ?1 ORDER BY sort_key, id");
                p.bind (1, id);
                while (p.step())
                {
                    auto ref = json::parse (p.text (0));
                    if (! ref) throw db::Error ("a pending item is not valid JSON");
                    auto item = Value::object();
                    item.set ("reference", *ref);
                    item.set ("sortKey", p.text (2));
                    item.set ("displayName", Value());
                    item.set ("addedAt", p.text (3));
                    item.set ("pending", p.text (1));
                    items.push (std::move (item));
                }
            }
            n.set ("items", std::move (items));
            nodes.push (std::move (n));
        };
        // Parents before children: each node's children are listed after the node, level by level.
        // A loop in a damaged database is met as a node seen before.
        std::vector<std::int64_t> left { rootId.value };
        std::set<std::int64_t> seen { rootId.value };
        emit (rootId.value, true);
        while (! left.empty())
        {
            const auto parent = left.back();
            left.pop_back();
            auto st = db.prepare ("SELECT id FROM collection_nodes WHERE parent_id = ?1 ORDER BY sort_key, id");
            st.bind (1, parent);
            std::vector<std::int64_t> kids;
            while (st.step()) kids.push_back (st.int64 (0));
            for (auto k : kids)
            {
                if (! seen.insert (k).second) return fail (errc::damaged, "The folder tree contains a loop at node " + std::to_string (k) + ".");
                emit (k, false);
            }
            left.insert (left.end(), kids.rbegin(), kids.rend());
        }

        doc.set ("icons", std::move (icons));
        doc.set ("nodes", std::move (nodes));
        doc.set ("sources", std::move (sources));
        doc.set ("virtualSamples", std::move (virtuals));
        doc.set ("recipes", std::move (recipes));
        std::string content;
        pretty (content, doc, 0);
        content += "\n";

        std::vector<zip::Entry> entries;
        auto manifest = Value::object();
        manifest.set ("format", collectionFormat);
        manifest.set ("version", versionText());
        manifest.set ("createdAt", nowIso());
        manifest.set ("createdBy", options.createdBy);
        auto files = Value::array();
        auto addFile = [&] (const std::string& name, const std::string& data)
        {
            auto f = Value::object();
            f.set ("name", name);
            f.set ("bytes", (std::int64_t) data.size());
            f.set ("sha256", sha256Hex (data));
            files.push (std::move (f));
            entries.push_back ({ name, data });
        };
        addFile ("collection.json", content);
        for (auto& [sha, bytes] : iconFiles) addFile ("icons/" + sha + ".png", bytes);
        manifest.set ("files", std::move (files));
        manifest.set ("integrity", integrityOf (manifest));
        std::string manifestText;
        pretty (manifestText, manifest, 0);
        entries.insert (entries.begin(), zip::Entry { "manifest.json", manifestText + "\n" });
        return zip::write (entries);
    }
    catch (const db::Error& e) { return fail (errc::database, std::string ("Cannot export the collection: ") + e.what()); }
}

Result<void> writeCollectionFile (Organiser& o, NodeId root, const fs::path& file, const CollectionExportOptions& options)
{
    if (insideLibrary (o.database(), file.parent_path().empty() ? fs::path (".") : file.parent_path()))
        return fail (errc::notAllowed, "A collection cannot be saved inside a sample library; choose another folder.");
    auto bytes = exportCollection (o, root, options);
    if (! bytes) return bytes.error();
    std::error_code ec;
    const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write (bytes->data(), (std::streamsize) bytes->size());
        out.flush();
        if (! out) { fs::remove (temp, ec); return fail (errc::io, "Cannot write " + pathToUtf8 (file)); }
    }
    fs::rename (temp, file, ec);
    if (ec) { fs::remove (temp, ec); return fail (errc::io, "Cannot save " + pathToUtf8 (file) + ": " + ec.message()); }
    return {};
}

// ---- reading ---------------------------------------------------------------------------------------
Result<VerifiedCollection> readCollection (std::string_view archive)
{
    auto entries = zip::read (archive);
    if (! entries) return fail (entries.error().code, "This collection cannot be read: " + entries.error().message);
    auto bad = [] (const std::string& why) { return fail (errc::damaged, "The collection is damaged: " + why + "."); };
    std::map<std::string, const zip::Entry*> byName;
    for (auto& e : *entries) byName[e.name] = &e;
    auto mIt = byName.find ("manifest.json");
    if (mIt == byName.end()) return fail (errc::damaged, "This is not a Sonic Vault collection (it has no manifest).");
    json::ParseError pe;
    auto manifest = json::parse (mIt->second->data, &pe);
    if (! manifest || ! manifest->isObject() || (*manifest)["format"].asString() != collectionFormat)
        return fail (errc::damaged, "This is not a Sonic Vault collection.");
    const auto& ver = (*manifest)["version"].asString();
    int major = -1, minor = -1;
    if (std::sscanf (ver.c_str(), "%d.%d", &major, &minor) != 2 || ver != std::to_string (major) + "." + std::to_string (minor))
        return bad ("its version is unreadable");
    if (major > collectionMajor || (major == collectionMajor && minor > collectionMinor))
        return fail (errc::newerVersion, "This collection uses format " + ver + "; this version of Sonic Vault reads " + versionText() + ". Update Sonic Vault, then import it.");
    if (major < collectionMajor) return bad ("its version (" + ver + ") is not one Sonic Vault has written");
    std::string dup;
    if (hasDuplicateKeys (*manifest, dup)) return bad ("its manifest names \"" + dup + "\" twice");
    const auto& integrity = (*manifest)["integrity"];
    if (! integrity.isObject() || integrity["algorithm"].asString() != "sha256" || ! isHex (integrity["value"].asString(), 64)) return bad ("its manifest has no valid checksum");
    if (digest (*manifest) != integrity["value"].asString())
        return bad ("its manifest does not match the checksum written when it was made, so it may be incomplete or edited");
    Checker c;
    if (! c.members (*manifest, "the manifest", { "format", "version", "createdAt", "createdBy", "files", "integrity" })) return bad (c.error);
    if (! c.members (integrity, "the manifest's integrity", { "algorithm", "value" })) return bad (c.error);
    if (! c.text ((*manifest)["createdAt"], "createdAt") || ! c.text ((*manifest)["createdBy"], "createdBy") || ! (*manifest)["files"].isArray()) return bad (c.error.empty() ? "files must be a list" : c.error);
    // Every listed file is present with the listed size and hash, and nothing else is in the archive.
    std::set<std::string> listed { "manifest.json" };
    VerifiedCollection vc;
    for (auto& f : (*manifest)["files"].items())
    {
        if (! c.members (f, "a manifest file", { "name", "bytes", "sha256" }) || ! c.text (f["name"], "a file name") || ! c.number (f["bytes"], "a file size")) return bad (c.error);
        const std::string name = f["name"].asString();
        if (! listed.insert (name).second) return bad ("its manifest lists “" + name + "” twice");
        auto it = byName.find (name);
        if (it == byName.end()) return bad ("“" + name + "” is missing");
        if ((double) it->second->data.size() != f["bytes"].asNumber() || sha256Hex (it->second->data) != f["sha256"].asString())
            return bad ("“" + name + "” does not match its checksum");
        if (name != "collection.json")
        {
            const bool icon = name.size() == 6 + 64 + 4 && name.compare (0, 6, "icons/") == 0 && name.compare (70, 4, ".png") == 0 && isHex (name.substr (6, 64), 64);
            if (! icon) return bad ("it contains an unexpected entry “" + name + "”");
            if (sha256Hex (it->second->data) != name.substr (6, 64)) return bad ("the icon “" + name + "” does not match its name");
            vc.iconFiles[name.substr (6, 64)] = it->second->data;
        }
    }
    for (auto& [name, _] : byName) if (! listed.count (name)) return bad ("it contains an entry its manifest does not list (“" + name + "”)");
    if (! listed.count ("collection.json")) return bad ("it has no collection.json");

    auto content = json::parse (byName.at ("collection.json")->data, &pe);
    if (! content) return bad ("collection.json is not valid JSON");
    const Value& doc = *content;
    if (hasDuplicateKeys (doc, dup)) return bad ("collection.json names \"" + dup + "\" twice");
    if (! c.members (doc, "collection.json", { "format", "version", "schemaVersion", "root", "icons", "nodes", "sources", "virtualSamples", "recipes" })) return bad (c.error);
    if (doc["format"].asString() != collectionContentFormat || doc["version"].asString() != ver) return bad ("collection.json is not the content this manifest describes");
    if (! c.number (doc["schemaVersion"], "schemaVersion") || ! isUuidish (doc["root"])) return bad (c.error.empty() ? "root must be a node id" : c.error);
    for (const char* list : { "icons", "nodes", "sources", "virtualSamples", "recipes" })
        if (! doc[list].isArray()) return bad (std::string (list) + " must be a list");

    std::set<std::string> iconIds;
    for (auto& ic : doc["icons"].items())
    {
        if (! c.members (ic, "an icon", { "id", "builtin", "sha256", "width", "height", "originalName", "file" })) return bad (c.error);
        if (! c.text (ic["id"], "an icon's id") || ! iconIds.insert (ic["id"].asString()).second) return bad ("icon ids must be unique text");
        const bool builtin = ic["builtin"].isString(), custom = ic["sha256"].isString();
        if (builtin == custom) return bad ("an icon must be either built-in or custom");
        if (builtin && ! validBuiltinIconKey (ic["builtin"].asString())) return bad ("\"" + ic["builtin"].asString() + "\" is not a built-in icon name");
        if (custom && ! isHex (ic["sha256"].asString(), 64)) return bad ("a custom icon's sha256 must be 64 lower-case hex digits");
        if (! c.number (ic["width"], "an icon's width", true) || ! c.number (ic["height"], "an icon's height", true) || ! c.text (ic["originalName"], "an icon's name", true)
            || ! c.text (ic["file"], "an icon's file", true)) return bad (c.error);
        if (ic["file"].isString() && (! custom || ic["file"].asString() != "icons/" + ic["sha256"].asString() + ".png" || ! vc.iconFiles.count (ic["sha256"].asString())))
            return bad ("an icon refers to a file the archive does not have");
        if (custom) ++vc.summary.nodes.customIcons;
        if (ic["file"].isString()) ++vc.summary.nodes.embeddedIcons;
    }
    std::set<std::string> sourceIds, virtualIds, recipeHashes;
    for (auto& src : doc["sources"].items())
    {
        if (! c.members (src, "a source", { "id", "sampleUuid", "filename", "sizeBytes", "contentHash", "audioHash", "library", "relPath", "originalPath", "user" })) return bad (c.error);
        if (! c.text (src["id"], "a source's id") || ! sourceIds.insert (src["id"].asString()).second) return bad ("source ids must be unique text");
        if (! c.text (src["sampleUuid"], "a source's sampleUuid", true) || ! c.text (src["filename"], "a source's filename") || ! c.number (src["sizeBytes"], "a source's size", true)
            || ! c.text (src["relPath"], "a source's relPath") || ! c.text (src["originalPath"], "a source's originalPath", true)) return bad (c.error);
        for (const char* h : { "contentHash", "audioHash" })
            if (! src[h].isNull() && ! (src[h].isString() && isHex (src[h].asString(), 32))) return bad (std::string ("a source's ") + h + " must be 32 lower-case hex digits or null");
        if (! src["library"].isNull())
            if (! c.members (src["library"], "a source's library", { "uuid", "name" }) || ! c.text (src["library"]["uuid"], "a library uuid") || ! c.text (src["library"]["name"], "a library name", true))
                return bad (c.error);
        if (! src["user"].isNull())
        {
            const auto& u = src["user"];
            if (! c.members (u, "a source's user metadata", { "rating", "favourite", "notes" }) || ! c.number (u["rating"], "a rating", true) || ! c.text (u["notes"], "notes", true)
                || ! u["favourite"].isBool()) return bad (c.error.empty() ? "favourite must be true or false" : c.error);
            ++vc.summary.withUserMetadata;
        }
    }
    for (auto& r : doc["recipes"].items())
    {
        if (! c.members (r, "a recipe", { "hash", "schemaVersion", "renderVersion", "json" })) return bad (c.error);
        if (! isHex (r["hash"].asString(), 64) || ! recipeHashes.insert (r["hash"].asString()).second) return bad ("recipe hashes must be unique, 64 lower-case hex digits");
        if (! c.text (r["schemaVersion"], "a recipe's schemaVersion") || ! c.text (r["renderVersion"], "a recipe's renderVersion") || ! c.text (r["json"], "a recipe's json")) return bad (c.error);
        if (! json::parse (r["json"].asString())) return bad ("a recipe is not valid JSON");
    }
    for (auto& v : doc["virtualSamples"].items())
    {
        if (! c.members (v, "a virtual sample", { "id", "uuid", "name", "source", "recipeHash", "rating", "favourite", "colour", "notes" })) return bad (c.error);
        if (! c.text (v["id"], "a virtual sample's id") || ! virtualIds.insert (v["id"].asString()).second) return bad ("virtual sample ids must be unique text");
        if (! isUuidish (v["uuid"]) || ! c.text (v["name"], "a virtual sample's name") || ! sourceIds.count (v["source"].asString()) || ! recipeHashes.count (v["recipeHash"].asString()))
            return bad ("a virtual sample refers to a missing source or recipe");
        if (! c.number (v["rating"], "a rating", true) || ! v["favourite"].isBool() || ! c.text (v["colour"], "a colour", true) || ! c.text (v["notes"], "notes", true))
            return bad (c.error.empty() ? "favourite must be true or false" : c.error);
    }
    // The tree: exactly one root, the one named by "root"; items refer to sources or virtual samples,
    // or (pending items) carry a C7 reference.
    auto checkRef = [&] (const Value& ref, const std::string& what, Checker& ch) -> bool
    {
        const auto kind = ref["kind"].asString();
        if (kind == "source" || kind == "virtualSample")
        {
            if (! ch.members (ref, what, { "kind", "id" })) return false;
            const auto& ids = kind == "source" ? sourceIds : virtualIds;
            if (! ids.count (ref["id"].asString())) { ch.error = what + " refers to a missing " + kind; return false; }
            return true;
        }
        return ch.reference (ref, what);
    };
    if (auto r = validateNodes (doc["nodes"], iconIds, vc.summary.nodes, checkRef); ! r)
        return fail (r.error().code, "The collection cannot be read: " + r.error().message);
    int roots = 0;
    for (auto& n : doc["nodes"].items())
    {
        if (n["parent"].isNull())
        {
            ++roots;
            if (n["uuid"].asString() != doc["root"].asString()) return bad ("its top node is not the one it names");
            vc.summary.rootName = n["name"].asString();
            vc.summary.rootKind = *nodeKindFromString (n["kind"].asString());
        }
        for (auto& item : n["items"].items())
        {
            const auto kind = item["reference"]["kind"].asString();
            if ((kind == "source" || kind == "virtualSample") == item["pending"].isString()) return bad ("a pending item must carry a full reference, and only a pending item may");
        }
    }
    if (roots != 1) return bad ("it must have exactly one top node");
    vc.summary.version = ver;
    vc.summary.createdAt = (*manifest)["createdAt"].asString();
    vc.summary.createdBy = (*manifest)["createdBy"].asString();
    vc.summary.sources = (int) sourceIds.size();
    vc.summary.virtualSamples = (int) virtualIds.size();
    vc.summary.recipes = (int) recipeHashes.size();
    vc.document = doc;
    return vc;
}

Result<VerifiedCollection> readCollectionFile (const fs::path& file)
{
    std::error_code ec;
    const auto size = fs::file_size (file, ec);
    if (ec) return fail (errc::io, "Cannot read " + pathToUtf8 (file) + ": " + ec.message());
    if (size > zip::Limits {}.maxArchiveBytes) return fail (errc::tooLarge, "The file is larger than any collection Sonic Vault writes; it was not read.");
    std::ifstream in (file, std::ios::binary);
    if (! in) return fail (errc::io, "Cannot open " + pathToUtf8 (file));
    std::string bytes ((std::size_t) size, '\0');
    in.read (bytes.data(), (std::streamsize) size);
    if ((std::uintmax_t) in.gcount() != size) return fail (errc::io, "Cannot read all of " + pathToUtf8 (file));
    return readCollection (bytes);
}

// ---- import ----------------------------------------------------------------------------------------
Result<CollectionImportPlan> planCollectionImport (Organiser& o, const VerifiedCollection& vc)
{
    auto& db = o.database();
    CollectionImportPlan plan;
    plan.collection = vc;
    const auto& doc = vc.document;
    try
    {
        std::map<std::string, const Value*> sources, virtuals;
        for (auto& s : doc["sources"].items()) sources[s["id"].asString()] = &s;
        for (auto& v : doc["virtualSamples"].items()) virtuals[v["id"].asString()] = &v;
        std::map<std::string, ItemMatch> sourceMatches;          // each source is matched once
        const auto vocab = library::Vocabulary::load (db);
        for (auto& n : doc["nodes"].items())
        {
            std::size_t index = 0;
            std::set<std::pair<int, std::int64_t>> used;
            for (auto& item : n["items"].items())
            {
                const auto& ref = item["reference"];
                const auto kind = ref["kind"].asString();
                ItemMatch m;
                if (kind == "source")
                {
                    const auto id = ref["id"].asString();
                    auto it = sourceMatches.find (id);
                    if (it == sourceMatches.end()) it = sourceMatches.emplace (id, matchSource (db, *sources.at (id))).first;
                    m = it->second;
                }
                else if (kind == "virtualSample")
                {
                    const Value& v = *virtuals.at (ref["id"].asString());
                    auto c7 = Value::object();
                    c7.set ("kind", "virtual");
                    c7.set ("virtualUuid", v["uuid"]);
                    c7.set ("name", v["name"]);
                    c7.set ("source", c7Original (*sources.at (v["source"].asString())));
                    m.reference = c7;
                    m.description = v["name"].asString();
                    auto st = db.prepare ("SELECT id FROM virtual_samples WHERE uuid = ?1 AND trashed_at IS NULL");
                    st.bind (1, v["uuid"].asString());
                    if (st.step()) { m.how = ItemMatch::How::virtualSample; m.ref = ItemRef { ItemRef::Kind::virtualSample, st.int64 (0) }; }
                    else m.reason = "this virtual sample is not in this library database; creating it needs the recipe store (Stream C), so it is kept with the archive's recipe";
                }
                else
                {
                    m = matchReference (db, ref);           // a pending item from the exporting database
                    if (! m.ref && m.reason.empty()) m.reason = item["pending"].asString();
                }
                m.nodeUuid = n["uuid"].asString();
                m.index = index++;
                m.sortKey = item["sortKey"].asString();
                if (m.ref)
                {
                    const auto key = std::make_pair ((int) m.ref->kind, m.ref->id);
                    if (! used.insert (key).second) { m.how = ItemMatch::How::unresolved; m.ref.reset(); m.reason = "matches the same sample as another item in this folder"; }
                }
                switch (m.how)
                {
                    case ItemMatch::How::content: ++plan.byContent; break;
                    case ItemMatch::How::audio: ++plan.byAudio; break;
                    case ItemMatch::How::path: case ItemMatch::How::otherLibraryPath: ++plan.byPath; break;
                    case ItemMatch::How::pathContentChanged: ++plan.changed; break;
                    case ItemMatch::How::nameAndSize: ++plan.byNameAndSize; break;
                    case ItemMatch::How::virtualSample: ++plan.virtualSamples; break;
                    case ItemMatch::How::unresolved: ++plan.unresolved; break;
                }
                plan.items.push_back (std::move (m));
            }
            if (n["kind"].asString() == "smart_folder")
            {
                auto compiled = search::compile (*search::smartQueryFromJson (n["query"]).query, db, vocab);
                for (auto& p : compiled.problems) plan.warnings.push_back ("Smart folder “" + n["name"].asString() + "”: " + p + ".");
            }
        }
        std::set<std::int64_t> linked;
        for (auto& m : plan.items)
            if (m.ref && m.ref->kind == ItemRef::Kind::virtualSample && *o.virtualReferences (m.ref->id) > 0) linked.insert (m.ref->id);
        plan.linkedVirtual = (int) linked.size();
        if (plan.linkedVirtual > 0)
            plan.warnings.push_back (std::to_string (plan.linkedVirtual) + " virtual samples in the collection are already used here; importing makes them linked references (D-09).");
        if (vc.summary.withUserMetadata > 0)
            plan.warnings.push_back (std::to_string (vc.summary.withUserMetadata) + " samples carry ratings, favourites or notes from the exporting library; they are shown, not applied.");
        return plan;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<CollectionImportReport> importCollection (Organiser& o, const CollectionImportPlan& plan, const CollectionImportOptions& options)
{
    auto& db = o.database();
    const auto caps = o.capabilities();
    const auto& vc = plan.collection;
    const auto& doc = vc.document;
    CollectionImportReport report;
    // Everything that can refuse is checked before anything changes.
    if (vc.summary.nodes.collections > 0 && ! caps.collectionKind)
        return fail (errc::schemaUnsupported, "This collection contains collections; this library database needs the organisation update (proposed schema change B-organisation) first.");
    if (plan.unresolved > 0 && ! caps.pendingItems && ! options.acceptUnresolved)
        return fail (errc::unresolved, std::to_string (plan.unresolved) + (plan.unresolved == 1 ? " sample in the collection was" : " samples in the collection were")
                                            + " not found, and this library database cannot keep them for later. Nothing was changed.");
    int parentDepth = 0;
    std::optional<NodeKind> parentKind;
    if (options.parent)
    {
        auto p = o.node (*options.parent);
        if (! p) return p.error();
        parentKind = p->kind;
        auto d = o.depth (*options.parent);
        if (! d) return d.error();
        parentDepth = *d;
    }
    if (! childAllowed (parentKind, vc.summary.rootKind))
        return fail (errc::notAllowed, "A " + std::string (toString (vc.summary.rootKind)) + " cannot go inside a " + std::string (toString (*parentKind)) + ".");
    if (parentDepth + vc.summary.nodes.deepest > maxDepth)
        return fail (errc::depthLimit, "Here, the collection's folders would be nested deeper than " + std::to_string (maxDepth) + " levels.");

    // Icons are checked and re-encoded like an imported PNG; the archive's sha256 maps to the stored
    // canonical file's (they differ for archives made before icons were stored canonically).
    std::map<std::string, std::string> canonicalSha;
    for (auto& [sha, bytes] : vc.iconFiles)
    {
        auto canonical = png::canonicalise (bytes, options.iconLimits);
        if (! canonical) { report.warnings.push_back ("An icon in the collection was not imported: " + canonical.error().message); continue; }
        if (options.iconFolder.empty()) { report.warnings.push_back ("An icon in the collection was not stored: no icon folder was given."); continue; }
        const auto storedAs = sha256Hex (canonical->png);
        try
        {
            auto stored = storeIconFile (db, canonical->png, storedAs, options.iconFolder);
            if (! stored) { report.warnings.push_back ("An icon in the collection was not stored: " + stored.error().message); continue; }
        }
        catch (const db::Error& e) { return fail (errc::database, e.what()); }
        canonicalSha[sha] = storedAs;
        ++report.iconsStored;
    }
    auto storedSha = [&] (const std::string& sha) { auto it = canonicalSha.find (sha); return it == canonicalSha.end() ? sha : it->second; };
    std::map<std::string, std::vector<const ItemMatch*>> matchesByNode;
    for (auto& m : plan.items) matchesByNode[m.nodeUuid].push_back (&m);
    auto r = o.record ("Import collection “" + vc.summary.rootName + "”", [&] (ChangeRecorder& rec) -> Result<void>
    {
        const auto now = nowIso();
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
        std::map<std::string, std::int64_t> ids;
        for (auto& n : doc["nodes"].items())
        {
            const std::string uuid = n["uuid"].asString();
            std::optional<std::int64_t> parent;
            std::string key = n["sortKey"].asString();
            if (n["parent"].isNull())
            {
                if (options.parent) parent = options.parent->value;
                auto k = o.sortKeyAt (options.parent, options.position, rec);
                if (! k) return k.error();
                key = *k;
            }
            else parent = ids.at (n["parent"].asString());
            auto ins = db.prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, description, colour, icon_id, collapsed, sort_key, tempo_bpm, key_text,"
                                   " created_at, updated_at, trashed_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?12, ?13)");
            ins.bind (1, newUuid());
            if (parent) ins.bind (2, *parent); else ins.bindNull (2);
            ins.bind (3, n["kind"].asString()).bind (4, n["name"].asString());
            if (n["description"].isString()) ins.bind (5, n["description"].asString()); else ins.bindNull (5);
            if (n["colour"].isString()) ins.bind (6, n["colour"].asString()); else ins.bindNull (6);
            if (n["icon"].isString()) ins.bind (7, iconMap.at (n["icon"].asString())); else ins.bindNull (7);
            ins.bind (8, n["collapsed"].asBool() ? 1 : 0).bind (9, key);
            if (n["tempoBpm"].isNumber()) ins.bind (10, n["tempoBpm"].asNumber()); else ins.bindNull (10);
            if (n["key"].isString()) ins.bind (11, n["key"].asString()); else ins.bindNull (11);
            ins.bind (12, now);
            // The imported root is never put in the trash: an archive whose root says "trashed" would otherwise
            // import invisibly while reporting success (found by libFuzzer, 14 December 2026). Nodes inside it
            // keep the state they had in the archive.
            if (n["trashedAt"].isString() && ! n["parent"].isNull()) ins.bind (13, n["trashedAt"].asString()); else ins.bindNull (13);
            ins.exec();
            const auto id = db.lastInsertId();
            rec.inserted ("collection_nodes", id);
            ids[uuid] = id;
            ++report.nodes;
            if (n["parent"].isNull()) report.root = NodeId { id };
            if (! n["query"].isNull())
            {
                db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?4)")
                    .bind (1, id).bind (2, n["name"].asString()).bind (3, json::write (n["query"])).bind (4, now).exec();
                rec.inserted ("saved_queries", db.lastInsertId());
            }
            const auto& items = n["items"].items();
            const auto& matches = matchesByNode[uuid];
            for (std::size_t k = 0; k < items.size(); ++k)
            {
                const auto& item = items[k];
                const ItemMatch* m = k < matches.size() ? matches[k] : nullptr;
                if (! m || m->index != k) return fail (errc::invalidArgument, "The import plan does not belong to this collection.");
                if (m->ref)
                {
                    const bool virt = m->ref->kind == ItemRef::Kind::virtualSample;
                    auto ii = db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, virtual_id, sort_key, display_name, added_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)");
                    ii.bind (1, id).bind (2, virt ? "virtual" : "original");
                    if (virt) ii.bindNull (3).bind (4, m->ref->id); else ii.bind (3, m->ref->id).bindNull (4);
                    ii.bind (5, item["sortKey"].asString());
                    if (item["displayName"].isString()) ii.bind (6, item["displayName"].asString()); else ii.bindNull (6);
                    ii.bind (7, now).exec();
                    rec.inserted ("collection_items", db.lastInsertId());
                    ++report.items;
                    continue;
                }
                report.unresolved.push_back (*m);
                if (caps.pendingItems)
                {
                    db.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?1, ?2, ?3, ?4, ?5, ?5)")
                        .bind (1, id).bind (2, item["sortKey"].asString()).bind (3, json::write (m->reference)).bind (4, m->reason).bind (5, now).exec();
                    rec.inserted ("collection_pending_items", db.lastInsertId());
                    ++report.pending;
                }
            }
        }
        return {};
    });
    if (! r) return r.error();
    report.userMetadataNotApplied = vc.summary.withUserMetadata;
    // Where the archive's user metadata differs from this library's, list it (nothing is changed).
    try
    {
        std::map<std::string, const json::Value*> sourceById, nodeByUuid;
        for (auto& src : doc["sources"].items()) sourceById[src["id"].asString()] = &src;
        for (auto& n : doc["nodes"].items()) nodeByUuid[n["uuid"].asString()] = &n;
        std::set<std::int64_t> seen;
        for (auto& m : plan.items)
        {
            if (! m.ref || m.ref->kind != ItemRef::Kind::sample) continue;
            auto node = nodeByUuid.find (m.nodeUuid);
            if (node == nodeByUuid.end() || m.index >= (*node->second)["items"].items().size()) continue;
            const auto& ref = (*node->second)["items"].items()[m.index]["reference"];
            if (ref["kind"].asString() != "source") continue;
            auto it = sourceById.find (ref["id"].asString());
            if (it == sourceById.end() || (*it->second)["user"].isNull() || ! seen.insert (m.ref->id).second) continue;
            const auto& u = (*it->second)["user"];
            auto st = db.prepare ("SELECT rating, favourite, notes FROM sample_user WHERE sample_id = ?1");
            st.bind (1, m.ref->id);
            const bool have = st.step();
            const std::string yourRating = have && ! st.isNull (0) ? std::to_string (st.int64 (0)) : "";
            const std::string yourFavourite = have && st.int64 (1) != 0 ? "yes" : "no";
            const std::string yourNotes = have && ! st.isNull (2) ? st.text (2) : "";
            const auto theirs = exactInteger (u["rating"]);
            const std::string theirRating = theirs ? std::to_string (*theirs) : u["rating"].isNumber() ? json::write (u["rating"]) : "";
            const std::string theirFavourite = u["favourite"].asBool() ? "yes" : "no";
            const std::string theirNotes = u["notes"].isString() ? u["notes"].asString() : "";
            if (yourRating != theirRating) report.userMetadataDifferences.push_back ({ m.ref->id, "rating", yourRating, theirRating });
            if (yourFavourite != theirFavourite) report.userMetadataDifferences.push_back ({ m.ref->id, "favourite", yourFavourite, theirFavourite });
            if (yourNotes != theirNotes) report.userMetadataDifferences.push_back ({ m.ref->id, "notes", yourNotes, theirNotes });
        }
    }
    catch (const db::Error& e) { report.warnings.push_back (std::string ("Differences in ratings and notes could not be listed: ") + e.what()); }
    report.warnings.insert (report.warnings.end(), plan.warnings.begin(), plan.warnings.end());
    return report;
}

} // namespace sv::virt

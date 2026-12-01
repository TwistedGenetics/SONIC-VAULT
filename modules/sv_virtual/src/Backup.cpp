#include "sv/virtual/Backup.h"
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

namespace {
// ---- small helpers ---------------------------------------------------------------------------------
const char* b64chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64 (std::string_view in)
{
    std::string out;
    out.reserve ((in.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 2 < in.size(); i += 3)
    {
        const unsigned v = ((unsigned char) in[i] << 16) | ((unsigned char) in[i + 1] << 8) | (unsigned char) in[i + 2];
        out += b64chars[(v >> 18) & 63]; out += b64chars[(v >> 12) & 63]; out += b64chars[(v >> 6) & 63]; out += b64chars[v & 63];
    }
    if (i + 1 == in.size())
    {
        const unsigned v = (unsigned char) in[i] << 16;
        out += b64chars[(v >> 18) & 63]; out += b64chars[(v >> 12) & 63]; out += "==";
    }
    else if (i + 2 == in.size())
    {
        const unsigned v = ((unsigned char) in[i] << 16) | ((unsigned char) in[i + 1] << 8);
        out += b64chars[(v >> 18) & 63]; out += b64chars[(v >> 12) & 63]; out += b64chars[(v >> 6) & 63]; out += '=';
    }
    return out;
}

std::optional<std::string> unbase64 (std::string_view in)
{
    if (in.size() % 4 != 0) return std::nullopt;
    auto val = [] (char c) -> int
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::string out;
    out.reserve (in.size() / 4 * 3);
    for (std::size_t i = 0; i < in.size(); i += 4)
    {
        int v[4];
        int pad = 0;
        for (int k = 0; k < 4; ++k)
        {
            const char c = in[i + (std::size_t) k];
            if (c == '=' && i + 4 == in.size() && k >= 2) { v[k] = 0; ++pad; continue; }
            if (pad) return std::nullopt;
            v[k] = val (c);
            if (v[k] < 0) return std::nullopt;
        }
        const unsigned n = ((unsigned) v[0] << 18) | ((unsigned) v[1] << 12) | ((unsigned) v[2] << 6) | (unsigned) v[3];
        out += (char) ((n >> 16) & 0xFF);
        if (pad < 2) out += (char) ((n >> 8) & 0xFF);
        if (pad < 1) out += (char) (n & 0xFF);
    }
    return out;
}

std::string hexOf (const std::vector<std::uint8_t>& b) { return toHex (b.data(), b.size()); }

std::optional<std::string> unhex (std::string_view h)
{
    if (h.size() % 2) return std::nullopt;
    std::string out;
    for (std::size_t i = 0; i < h.size(); i += 2)
    {
        auto nib = [] (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        const int a = nib (h[i]), b = nib (h[i + 1]);
        if (a < 0 || b < 0) return std::nullopt;
        out += (char) (a * 16 + b);
    }
    return out;
}

Value optText (const std::optional<std::string>& s) { return s ? Value (*s) : Value(); }
Value optNum (const std::optional<double>& d) { return d ? Value (*d) : Value(); }

void pretty (std::string& o, const Value& v, int indent)
{
    const std::string pad ((std::size_t) indent * 2, ' '), inner ((std::size_t) (indent + 1) * 2, ' ');
    if (v.isObject() && ! v.members().empty())
    {
        o += "{\n";
        bool first = true;
        for (auto& [k, x] : v.members())
        {
            if (! first) o += ",\n";
            first = false;
            o += inner + json::write (Value (k)) + ": ";
            pretty (o, x, indent + 1);
        }
        o += "\n" + pad + "}";
    }
    else if (v.isArray() && ! v.items().empty())
    {
        o += "[\n";
        bool first = true;
        for (auto& x : v.items()) { if (! first) o += ",\n"; first = false; o += inner; pretty (o, x, indent + 1); }
        o += "\n" + pad + "]";
    }
    else o += json::write (v);
}

Value withoutIntegrity (const Value& doc)
{
    auto out = Value::object();
    for (auto& [k, x] : doc.members()) if (k != "integrity") out.set (k, x);
    return out;
}

std::string digest (const Value& doc) { return sha256Hex (json::write (withoutIntegrity (doc), true)); }

bool isHex (std::string_view s, std::size_t len)
{
    if (s.size() != len) return false;
    for (char c : s) if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

bool hasDuplicateKeys (const Value& v, std::string& where)
{
    if (v.isObject())
    {
        std::set<std::string> seen;
        for (auto& [k, x] : v.members())
        {
            if (! seen.insert (k).second) { where = k; return true; }
            if (hasDuplicateKeys (x, where)) return true;
        }
    }
    else if (v.isArray()) for (auto& x : v.items()) if (hasDuplicateKeys (x, where)) return true;
    return false;
}

// ---- the item reference, written and matched ------------------------------------------------------
Value originalRef (db::Statement& st, int c)
{
    // columns from c: content_hash, library uuid, rel_path, filename, size_bytes
    auto o = Value::object();
    o.set ("kind", "original");
    o.set ("contentHash", st.isNull (c) ? Value() : Value (hexOf (st.blob (c))));
    o.set ("library", st.isNull (c + 1) ? Value() : Value (st.text (c + 1)));
    o.set ("relPath", st.text (c + 2));
    o.set ("filename", st.text (c + 3));
    o.set ("sizeBytes", st.isNull (c + 4) ? Value() : Value (st.int64 (c + 4)));
    return o;
}

struct Candidate { std::int64_t id; std::string library, relPath, filename; std::optional<std::string> hash; };

std::vector<Candidate> candidates (db::Database& db, const std::string& where, const std::function<void (db::Statement&)>& bind)
{
    auto st = db.prepare ("SELECT s.id, l.uuid, s.rel_path, s.filename, s.content_hash FROM sample_files s JOIN libraries l ON l.id = s.library_id"
                          " WHERE s.status <> 'trashed' AND " + where + " ORDER BY s.id");
    bind (st);
    std::vector<Candidate> out;
    while (st.step())
        out.push_back ({ st.int64 (0), st.text (1), st.text (2), st.text (3), st.isNull (4) ? std::nullopt : std::optional<std::string> (hexOf (st.blob (4))) });
    return out;
}

ItemMatch matchReference (db::Database& db, const Value& r)
{
    ItemMatch m;
    m.reference = r;
    if (r["kind"].asString() == "virtual")
    {
        m.description = r["name"].isString() ? r["name"].asString() : r["virtualUuid"].asString();
        auto st = db.prepare ("SELECT id FROM virtual_samples WHERE uuid = ?1 AND trashed_at IS NULL");
        st.bind (1, r["virtualUuid"].asString());
        if (st.step()) { m.how = ItemMatch::How::virtualSample; m.ref = ItemRef { ItemRef::Kind::virtualSample, st.int64 (0) }; }
        else m.reason = "the virtual sample is not in this library database";
        return m;
    }
    const std::string lib = r["library"].asString(), rel = r["relPath"].asString();
    const std::optional<std::string> hash = r["contentHash"].isString() ? std::optional<std::string> (r["contentHash"].asString()) : std::nullopt;
    m.description = r["filename"].asString() + " (" + rel + ")";
    auto pick = [&] (const std::vector<Candidate>& cs) -> const Candidate&
    {
        for (auto& c : cs) if (c.library == lib && c.relPath == rel) return c;
        for (auto& c : cs) if (c.relPath == rel) return c;
        for (auto& c : cs) if (c.filename == r["filename"].asString()) return c;
        return cs.front();
    };
    if (hash)
    {
        const auto bytes = unhex (*hash);
        auto cs = candidates (db, "s.content_hash = ?1", [&] (db::Statement& st) { st.bindBlob (1, bytes->data(), bytes->size()); });
        if (! cs.empty())
        {
            const auto& c = pick (cs);
            m.how = ItemMatch::How::content;
            m.ref = ItemRef { ItemRef::Kind::sample, c.id };
            if (! (c.library == lib && c.relPath == rel)) m.reason = "found by content at " + c.relPath;
            return m;
        }
    }
    auto same = candidates (db, "l.uuid = ?1 AND s.rel_path = ?2", [&] (db::Statement& st) { st.bind (1, lib).bind (2, rel); });
    if (! same.empty())
    {
        const auto& c = same.front();
        m.ref = ItemRef { ItemRef::Kind::sample, c.id };
        if (hash && c.hash && *c.hash != *hash) { m.how = ItemMatch::How::pathContentChanged; m.reason = "the file at this path has changed since the backup"; }
        else m.how = ItemMatch::How::path;
        return m;
    }
    auto anywhere = candidates (db, "s.rel_path = ?1", [&] (db::Statement& st) { st.bind (1, rel); });
    if (anywhere.size() == 1)
    {
        const auto& c = anywhere.front();
        m.ref = ItemRef { ItemRef::Kind::sample, c.id };
        if (hash && c.hash && *c.hash != *hash) { m.how = ItemMatch::How::pathContentChanged; m.reason = "found by path in another library, and its content has changed"; }
        else { m.how = ItemMatch::How::otherLibraryPath; m.reason = "found by path in another library"; }
        return m;
    }
    m.reason = anywhere.empty() ? "no sample with this content or path is in the catalogue"
                                : "found in " + std::to_string (anywhere.size()) + " libraries by path; not guessed";
    return m;
}

// ---- structure checks ------------------------------------------------------------------------------
struct Checker
{
    std::string error;
    bool members (const Value& v, const std::string& what, std::initializer_list<const char*> keys)
    {
        if (! v.isObject()) { error = what + " is not an object"; return false; }
        for (auto& [k, _] : v.members())
            if (std::find_if (keys.begin(), keys.end(), [&] (const char* x) { return k == x; }) == keys.end())
            { error = what + " has an unknown member \"" + k + "\""; return false; }
        for (auto* k : keys)
        {
            bool found = false;
            for (auto& [m, _] : v.members()) if (m == k) found = true;
            if (! found) { error = what + " is missing \"" + k + "\""; return false; }
        }
        return true;
    }
    bool text (const Value& v, const std::string& what, bool nullable = false)
    {
        if (v.isString() || (nullable && v.isNull())) return true;
        error = what + (nullable ? " must be text or null" : " must be text");
        return false;
    }
    bool number (const Value& v, const std::string& what, bool nullable = false)
    {
        if ((v.isNumber() && std::isfinite (v.asNumber())) || (nullable && v.isNull())) return true;
        error = what + (nullable ? " must be a number or null" : " must be a number");
        return false;
    }
    bool reference (const Value& r, const std::string& what)
    {
        const auto kind = r["kind"].asString();
        if (kind == "original")
        {
            if (! members (r, what, { "kind", "contentHash", "library", "relPath", "filename", "sizeBytes" })) return false;
            if (! r["contentHash"].isNull() && ! (r["contentHash"].isString() && isHex (r["contentHash"].asString(), 32)))
            { error = what + ": contentHash must be 32 lower-case hex digits or null"; return false; }
            return text (r["library"], what + ": library", true) && text (r["relPath"], what + ": relPath") && text (r["filename"], what + ": filename")
                && number (r["sizeBytes"], what + ": sizeBytes", true);
        }
        if (kind == "virtual")
        {
            if (! members (r, what, { "kind", "virtualUuid", "name", "source" })) return false;
            if (! text (r["virtualUuid"], what + ": virtualUuid") || ! text (r["name"], what + ": name", true)) return false;
            if (! r["source"].isNull() && ! reference (r["source"], what + ": source")) return false;
            return true;
        }
        error = what + " has an unknown kind \"" + kind + "\"";
        return false;
    }
};
} // namespace

// ---- writing ---------------------------------------------------------------------------------------
Result<json::Value> makeBackup (Organiser& o, const BackupOptions& options)
{
    auto& db = o.database();
    const auto caps = o.capabilities();
    try
    {
        db::Transaction t (db, false);       // one consistent read
        auto doc = Value::object();
        doc.set ("format", backupFormat);
        doc.set ("version", std::to_string (backupMajor) + "." + std::to_string (backupMinor));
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
        std::function<void (std::optional<std::int64_t>)> walk = [&] (std::optional<std::int64_t> parent)
        {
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
                kids.push_back (id);
            }
            for (auto k : kids) walk (k);
        };
        walk (std::nullopt);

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
        integrity.set ("algorithm", "sha256");
        integrity.set ("value", digest (doc));
        doc.set ("integrity", std::move (integrity));
        return doc;
    }
    catch (const db::Error& e) { return fail (ErrorCode::database, std::string ("Cannot back up the organisation: ") + e.what()); }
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
        return fail (ErrorCode::notAllowed, "A backup cannot be saved inside a sample library; choose another folder.");
    auto doc = makeBackup (o, options);
    if (! doc) return doc.error();
    const std::string text = backupText (*doc);
    std::error_code ec;
    const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write (text.data(), (std::streamsize) text.size());
        out.flush();
        if (! out) { fs::remove (temp, ec); return fail (ErrorCode::io, "Cannot write " + pathToUtf8 (file)); }
    }
    fs::rename (temp, file, ec);
    if (ec) { fs::remove (temp, ec); return fail (ErrorCode::io, "Cannot save " + pathToUtf8 (file) + ": " + ec.message()); }
    return {};
}

// ---- reading ---------------------------------------------------------------------------------------
Result<VerifiedBackup> readBackup (std::string_view text)
{
    json::ParseError pe;
    auto parsed = json::parse (text, &pe);
    if (! parsed) return fail (ErrorCode::damaged, "This file is not an organisation backup (it is not valid JSON: " + pe.message + " at character " + std::to_string (pe.offset) + ").");
    const Value& doc = *parsed;
    if (! doc.isObject() || doc["format"].asString() != backupFormat) return fail (ErrorCode::damaged, "This file is not a Sonic Vault organisation backup.");
    // Version first: a newer format may check its integrity differently.
    const auto& ver = doc["version"].asString();
    int major = -1, minor = -1;
    if (std::sscanf (ver.c_str(), "%d.%d", &major, &minor) != 2 || major < 0 || minor < 0 || ver != std::to_string (major) + "." + std::to_string (minor))
        return fail (ErrorCode::damaged, "The backup's version is unreadable, so it may be damaged.");
    if (major > backupMajor || (major == backupMajor && minor > backupMinor))
        return fail (ErrorCode::newerVersion, "This backup uses organisation-backup " + ver + "; this version of Sonic Vault reads " + std::to_string (backupMajor)
                                              + "." + std::to_string (backupMinor) + ". Update Sonic Vault, then restore it.");
    if (major < backupMajor) return fail (ErrorCode::damaged, "This backup's version (" + ver + ") is not one Sonic Vault has written.");
    const auto& integrity = doc["integrity"];
    if (! integrity.isObject() || integrity["algorithm"].asString() != "sha256" || ! isHex (integrity["value"].asString(), 64))
        return fail (ErrorCode::damaged, "The backup has no valid checksum, so it cannot be checked.");
    std::string dup;
    if (hasDuplicateKeys (doc, dup)) return fail (ErrorCode::damaged, "The backup is damaged: it names \"" + dup + "\" twice in one place.");
    if (digest (doc) != integrity["value"].asString())
        return fail (ErrorCode::damaged, "The file is damaged: its contents don't match the checksum written when it was made, so it may be incomplete or edited.");

    auto bad = [] (const std::string& why) { return fail (ErrorCode::damaged, "The backup's structure is invalid: " + why + "."); };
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
    std::map<std::string, std::pair<NodeKind, int>> seen;     // uuid -> kind, depth
    for (auto& n : doc["nodes"].items())
    {
        if (! c.members (n, "a node", { "uuid", "parent", "kind", "name", "description", "colour", "icon", "collapsed", "sortKey", "tempoBpm", "key",
                                        "createdAt", "updatedAt", "trashedAt", "query", "items" })) return bad (c.error);
        if (! c.text (n["uuid"], "a node's uuid") || n["uuid"].asString().empty()) return bad (c.error.empty() ? "a node has an empty uuid" : c.error);
        const std::string uuid = n["uuid"].asString();
        const std::string what = "node " + uuid;
        if (seen.count (uuid)) return bad ("node " + uuid + " appears twice");
        const auto kind = nodeKindFromString (n["kind"].asString());
        if (! kind) return bad (what + " has an unknown kind \"" + n["kind"].asString() + "\"");
        std::optional<NodeKind> parentKind;
        int depth = 1;
        if (! n["parent"].isNull())
        {
            if (! n["parent"].isString()) return bad (what + ": parent must be a uuid or null");
            auto it = seen.find (n["parent"].asString());
            if (it == seen.end()) return bad (what + " comes before its parent, or its parent is missing");   // also rules out cycles
            parentKind = it->second.first;
            depth = it->second.second + 1;
        }
        if (depth > maxDepth) return bad (what + " is nested deeper than " + std::to_string (maxDepth) + " levels");
        if (! childAllowed (parentKind, *kind)) return bad (what + ": a " + std::string (toString (*kind)) + " cannot be inside a " + std::string (toString (*parentKind)));
        const auto& name = n["name"];
        if (! name.isString() || trim (name.asString()).empty() || name.asString().size() > 4 * maxNameLength) return bad (what + " has no valid name");
        for (unsigned char ch : name.asString()) if (ch < 0x20 || ch == 0x7F) return bad (what + "'s name contains control characters");
        if (! c.text (n["description"], what + ": description", true) || ! c.text (n["key"], what + ": key", true)
            || ! c.number (n["tempoBpm"], what + ": tempoBpm", true) || ! c.text (n["createdAt"], what + ": createdAt") || ! c.text (n["updatedAt"], what + ": updatedAt")
            || ! c.text (n["trashedAt"], what + ": trashedAt", true)) return bad (c.error);
        if (! n["colour"].isNull() && ! (n["colour"].isString() && normaliseColour (n["colour"].asString()) == n["colour"].asString()))
            return bad (what + " has an invalid colour");
        if (! n["icon"].isNull() && ! (n["icon"].isString() && iconIds.count (n["icon"].asString()))) return bad (what + " refers to a missing icon");
        if (! n["collapsed"].isBool()) return bad (what + ": collapsed must be true or false");
        if (! n["sortKey"].isString() || n["sortKey"].asString().empty() || n["sortKey"].asString().size() > 256) return bad (what + " has no valid sort key");
        if (*kind == NodeKind::smartFolder)
        {
            auto q = search::smartQueryFromJson (n["query"]);
            if (! q.query)
                return fail (q.newerVersion ? ErrorCode::newerVersion : ErrorCode::damaged, "The smart folder “" + name.asString() + "” in the backup cannot be read: " + q.error + ".");
        }
        else if (! n["query"].isNull()) return bad (what + " has rules but is not a smart folder");
        if (! n["items"].isArray()) return bad (what + ": items must be a list");
        if (! holdsItems (*kind) && ! n["items"].items().empty()) return bad (what + " is a " + std::string (toString (*kind)) + " but holds samples");
        std::size_t index = 0;
        for (auto& item : n["items"].items())
        {
            const std::string iw = what + " item " + std::to_string (++index);
            if (! c.members (item, iw, { "reference", "sortKey", "displayName", "addedAt", "pending" })) return bad (c.error);
            if (! c.reference (item["reference"], iw)) return bad (c.error);
            if (! item["sortKey"].isString() || item["sortKey"].asString().empty()) return bad (iw + " has no valid sort key");
            if (! c.text (item["displayName"], iw + ": displayName", true) || ! c.text (item["addedAt"], iw + ": addedAt") || ! c.text (item["pending"], iw + ": pending", true))
                return bad (c.error);
            if (item["pending"].isString()) ++s.pendingItems; else ++s.items;
        }
        seen[uuid] = { *kind, depth };
        s.deepest = std::max (s.deepest, depth);
        switch (*kind)
        {
            case NodeKind::group: ++s.groups; break;
            case NodeKind::folder: ++s.folders; break;
            case NodeKind::collection: ++s.collections; break;
            case NodeKind::smartFolder: ++s.smartFolders; break;
            case NodeKind::songProject: ++s.songProjects; break;
            case NodeKind::packProject: ++s.packProjects; break;
        }
    }
    for (auto& sq : doc["savedSearches"].items())
    {
        if (! c.members (sq, "a saved search", { "name", "query", "sortKey", "createdAt", "updatedAt" })) return bad (c.error);
        if (! sq["name"].isString() || trim (sq["name"].asString()).empty()) return bad ("a saved search has no name");
        if (! c.text (sq["sortKey"], "a saved search's sortKey", true) || ! c.text (sq["createdAt"], "a saved search's createdAt") || ! c.text (sq["updatedAt"], "a saved search's updatedAt"))
            return bad (c.error);
        auto q = search::smartQueryFromJson (sq["query"]);
        if (! q.query)
            return fail (q.newerVersion ? ErrorCode::newerVersion : ErrorCode::damaged, "The saved search “" + sq["name"].asString() + "” in the backup cannot be read: " + q.error + ".");
        ++s.savedSearches;
    }
    vb.document = doc;
    return vb;
}

Result<VerifiedBackup> readBackupFile (const fs::path& file)
{
    std::error_code ec;
    const auto size = fs::file_size (file, ec);
    if (ec) return fail (ErrorCode::io, "Cannot read " + pathToUtf8 (file) + ": " + ec.message());
    if (size > maxBackupBytes) return fail (ErrorCode::tooLarge, "The file is larger than any organisation backup Sonic Vault writes; it was not read.");
    std::ifstream in (file, std::ios::binary);
    if (! in) return fail (ErrorCode::io, "Cannot open " + pathToUtf8 (file));
    std::string text ((std::size_t) size, '\0');
    in.read (text.data(), (std::streamsize) size);
    if ((std::uintmax_t) in.gcount() != size) return fail (ErrorCode::io, "Cannot read all of " + pathToUtf8 (file));
    return readBackup (text);
}

// ---- planning and restoring ------------------------------------------------------------------------
Result<RestorePlan> planRestore (Organiser& o, const VerifiedBackup& backup)
{
    auto& db = o.database();
    RestorePlan plan;
    plan.backup = backup;
    try
    {
        const auto vocab = library::Vocabulary::load (db);
        for (auto& n : backup.document["nodes"].items())
        {
            std::size_t index = 0;
            std::map<std::pair<int, std::int64_t>, std::size_t> used;    // a sample matched twice in one node stays pending the second time
            for (auto& item : n["items"].items())
            {
                ItemMatch m = matchReference (db, item["reference"]);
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
                }
                plan.items.push_back (std::move (m));
            }
            if (n["kind"].asString() == "smart_folder")
            {
                auto compiled = search::compile (*search::smartQueryFromJson (n["query"]).query, db, vocab);
                for (auto& p : compiled.problems) plan.warnings.push_back ("Smart folder “" + n["name"].asString() + "”: " + p + ".");
            }
        }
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
    catch (const db::Error& e) { return fail (ErrorCode::database, e.what()); }
}

Result<RestoreReport> restore (Organiser& o, const RestorePlan& plan, const RestoreOptions& options)
{
    auto& db = o.database();
    const auto caps = o.capabilities();
    const auto& doc = plan.backup.document;
    RestoreReport report;
    // Everything that can refuse is checked before anything changes.
    if (plan.backup.summary.collections > 0 && ! caps.collectionKind)
        return fail (ErrorCode::schemaUnsupported, "This backup has collections; this library database needs the organisation update (proposed schema change B-organisation) before it can hold them.");
    if (plan.unresolved > 0 && ! caps.pendingItems && ! options.acceptUnresolved)
        return fail (ErrorCode::unresolved, std::to_string (plan.unresolved) + (plan.unresolved == 1 ? " sample in the backup was" : " samples in the backup were")
                                            + " not found, and this library database cannot keep them for later. Nothing was changed.");
    if (options.mode == RestoreMode::addAsGroup && plan.backup.summary.deepest + 1 > maxDepth)
        return fail (ErrorCode::depthLimit, "Added inside a new group, the backup's folders would be nested deeper than " + std::to_string (maxDepth) + " levels.");

    if (options.safetyBackup)
    {
        BackupOptions bo;
        bo.iconFolder = options.iconFolder;
        bo.createdBy = "Sonic Vault (before restoring a backup)";
        if (auto w = writeBackupFile (o, *options.safetyBackup, bo); ! w)
            return fail (w.error().code, "The current organisation could not be backed up first, so nothing was restored: " + w.error().message);
    }
    // Embedded custom icons: checked like an imported PNG, stored as app data (content-addressed files;
    // an undo of the restore leaves them, which is harmless).
    std::map<std::string, bool> iconStored;
    for (auto& ic : doc["icons"].items())
    {
        if (! ic["png"].isString()) continue;
        const auto bytes = unbase64 (ic["png"].asString());
        auto img = png::decode (*bytes, options.iconLimits);
        if (! img) { report.warnings.push_back ("An icon in the backup was not restored: " + img.error().message); continue; }
        if (options.iconFolder.empty()) { report.warnings.push_back ("An icon in the backup was not stored: no icon folder was given."); continue; }
        try
        {
            auto stored = storeIconFile (db, *bytes, ic["sha256"].asString(), options.iconFolder);
            if (! stored) { report.warnings.push_back ("An icon in the backup was not stored: " + stored.error().message); continue; }
        }
        catch (const db::Error& e) { return fail (ErrorCode::database, e.what()); }
        iconStored[ic["sha256"].asString()] = true;
        ++report.iconsStored;
    }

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
            auto st = db.prepare (builtin ? "SELECT id FROM icons WHERE builtin_key = ?1" : "SELECT id FROM icons WHERE sha256 = ?1");
            st.bind (1, builtin ? ic["builtin"].asString() : ic["sha256"].asString());
            if (st.step()) { iconMap[ic["id"].asString()] = st.int64 (0); continue; }
            auto ins = db.prepare ("INSERT INTO icons (kind, builtin_key, sha256, width, height, original_name, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)");
            ins.bind (1, builtin ? "builtin" : "custom");
            if (builtin) ins.bind (2, ic["builtin"].asString()).bindNull (3); else ins.bindNull (2).bind (3, ic["sha256"].asString());
            if (ic["width"].isNumber()) ins.bind (4, (std::int64_t) ic["width"].asNumber()); else ins.bindNull (4);
            if (ic["height"].isNumber()) ins.bind (5, (std::int64_t) ic["height"].asNumber()); else ins.bindNull (5);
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
        for (auto& n : doc["nodes"].items())
        {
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
                const auto& item = items[k];
                const ItemMatch* m = k < matches.size() ? matches[k] : nullptr;
                if (! m || m->index != k) return fail (ErrorCode::invalidArgument, "The restore plan does not belong to this backup.");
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
        return {};
    });
    if (! r) return r.error();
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

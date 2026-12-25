#include "Internal.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace sv::virt::detail {

using json::Value;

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
    for (auto& [k, x] : doc.members()) if (k != contracts::backupIntegrityMember) out.set (k, x);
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

ItemMatch matchReference (db::Database& db, const Value& r, bool recentlyDeleted)
{
    ItemMatch m;
    m.reference = r;
    if (r["kind"].asString() == "virtual")
    {
        m.description = r["name"].isString() ? r["name"].asString() : r["virtualUuid"].asString();
        auto st = db.prepare ("SELECT id, trashed_at FROM virtual_samples WHERE uuid = ?1");
        st.bind (1, r["virtualUuid"].asString());
        if (! st.step()) m.reason = "the virtual sample is not in this library database";
        else if (! st.isNull (1) && ! recentlyDeleted) m.reason = "the virtual sample is in Recently deleted";
        else
        {
            m.how = ItemMatch::How::virtualSample;
            m.ref = ItemRef { ItemRef::Kind::virtualSample, st.int64 (0) };
            if (! st.isNull (1)) m.recentlyDeletedAt = st.text (1);
        }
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
bool Checker::members (const Value& v, const std::string& what, std::initializer_list<const char*> keys)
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

bool Checker::text (const Value& v, const std::string& what, bool nullable)
{
    if (v.isString() || (nullable && v.isNull())) return true;
    error = what + (nullable ? " must be text or null" : " must be text");
    return false;
}

std::optional<std::int64_t> exactInteger (const Value& v)
{
    if (! v.isNumber()) return std::nullopt;
    const double d = v.asNumber();
    if (! std::isfinite (d) || d != std::floor (d) || std::fabs (d) > 9007199254740992.0) return std::nullopt;
    return (std::int64_t) d;
}

bool Checker::number (const Value& v, const std::string& what, bool nullable)
{
    if ((v.isNumber() && std::isfinite (v.asNumber())) || (nullable && v.isNull())) return true;
    error = what + (nullable ? " must be a number or null" : " must be a number");
    return false;
}

bool Checker::reference (const Value& r, const std::string& what)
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

Result<void> validateNodes (const json::Value& nodesValue, const std::set<std::string>& iconIds, BackupSummary& s,
                            const std::function<bool (const json::Value& reference, const std::string& what, Checker& c)>& checkItemReference,
                            int extraDepth)
{
    auto bad = [] (const std::string& why) { return fail (errc::damaged, "The file's structure is invalid: " + why + "."); };
    Checker c;
    const auto& doc = nodesValue;
    std::map<std::string, std::pair<NodeKind, int>> seen;     // uuid -> kind, depth
    for (auto& n : doc.items())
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
        int depth = 1 + extraDepth;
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
                return fail (q.newerVersion ? errc::newerVersion : errc::damaged, "The smart folder “" + name.asString() + "” in the backup cannot be read: " + q.error + ".");
        }
        else if (! n["query"].isNull()) return bad (what + " has rules but is not a smart folder");
        if (! n["items"].isArray()) return bad (what + ": items must be a list");
        if (! holdsItems (*kind) && ! n["items"].items().empty()) return bad (what + " is a " + std::string (toString (*kind)) + " but holds samples");
        std::size_t index = 0;
        for (auto& item : n["items"].items())
        {
            const std::string iw = what + " item " + std::to_string (++index);
            if (! c.members (item, iw, { "reference", "sortKey", "displayName", "addedAt", "pending" })) return bad (c.error);
            if (! checkItemReference (item["reference"], iw, c)) return bad (c.error);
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
    return {};
}

} // namespace sv::virt::detail

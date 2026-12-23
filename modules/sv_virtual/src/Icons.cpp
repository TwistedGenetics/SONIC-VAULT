#include "sv/virtual/Icons.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <fstream>
#include <set>
#include <sstream>

namespace sv::virt {

namespace fs = std::filesystem;

bool insideLibrary (db::Database& db, const fs::path& path)
{
    std::error_code ec;
    const fs::path p = fs::weakly_canonical (path, ec);
    if (ec) return true;                              // cannot tell: refuse rather than risk writing into a library
    std::vector<library::LibraryRow> libraries;
    try { libraries = library::listLibraries (db); }
    catch (const db::Error&) { return true; }         // the same
    for (auto& l : libraries)
    {
        if (l.root.empty()) continue;
        const fs::path root = fs::weakly_canonical (l.root, ec);
        if (ec) continue;
        auto r = root.begin(), q = p.begin();
        for (; r != root.end() && q != p.end() && *r == *q; ++r, ++q) {}
        if (r == root.end() || (r != root.end() && r->empty() && std::next (r) == root.end())) return true;
    }
    return false;
}

namespace {
// Where icons may be stored: given, and never inside (or at) a registered library. Checked before a file is
// read or decoded, so the answer depends only on the destination.
Result<void> checkIconFolder (db::Database& db, const fs::path& iconFolder)
{
    if (iconFolder.empty()) return fail (errc::invalidArgument, "No folder was given for icons.");
    if (insideLibrary (db, iconFolder))
        return fail (errc::notAllowed, "Icons are kept in Sonic Vault's own data folder, never inside a sample library: " + pathToUtf8 (iconFolder));
    return {};
}

bool fileHasHash (const fs::path& f, const std::string& sha)
{
    std::ifstream in (f, std::ios::binary);
    if (! in) return false;
    std::ostringstream s;
    s << in.rdbuf();
    return sha256Hex (s.str()) == sha;
}
} // namespace

Result<fs::path> storeIconFile (db::Database& db, std::string_view bytes, const std::string& sha, const fs::path& iconFolder)
{
    if (auto where = checkIconFolder (db, iconFolder); ! where) return where.error();
    std::error_code ec;
    fs::create_directories (iconFolder, ec);
    if (ec) return fail (errc::io, "Cannot create the icon folder " + pathToUtf8 (iconFolder) + ": " + ec.message());
    const fs::path target = iconFolder / (sha + ".png");
    if (fs::exists (target, ec) && fileHasHash (target, sha)) return target;
    const fs::path temp = iconFolder / (sha + ".png.tmp-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write (bytes.data(), (std::streamsize) bytes.size());
        out.flush();
        if (! out) { fs::remove (temp, ec); return fail (errc::io, "Cannot write the icon to " + pathToUtf8 (iconFolder)); }
    }
    fs::rename (temp, target, ec);
    if (ec) { fs::remove (temp, ec); return fail (errc::io, "Cannot store the icon: " + ec.message()); }
    return target;
}

Result<IconImport> importIconBytes (Organiser& o, std::string_view bytes, const std::string& originalName, const fs::path& iconFolder, const png::Limits& limits)
{
    if (auto where = checkIconFolder (o.database(), iconFolder); ! where) return where.error();
    // Checked, then re-encoded: the stored file is always Sonic Vault's own canonical PNG (Review 02).
    auto canonical = png::canonicalise (bytes, limits);
    if (! canonical) return canonical.error();
    IconImport r;
    r.sha256 = sha256Hex (canonical->png);
    r.width = canonical->width;
    r.height = canonical->height;
    auto& db = o.database();
    try
    {
        auto stored = storeIconFile (db, canonical->png, r.sha256, iconFolder);
        if (! stored) return stored.error();
        r.storedAt = *stored;
        auto st = db.prepare ("SELECT id FROM icons WHERE sha256 = ?1");
        st.bind (1, r.sha256);
        if (st.step()) { r.iconId = st.int64 (0); r.alreadyImported = true; return r; }
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    auto rec = o.record ("Import icon “" + originalName + "”", [&] (ChangeRecorder& cr) -> Result<void>
    {
        db.prepare ("INSERT INTO icons (kind, sha256, width, height, original_name, created_at) VALUES ('custom', ?1, ?2, ?3, ?4, ?5)")
            .bind (1, r.sha256).bind (2, r.width).bind (3, r.height).bind (4, originalName).bind (5, nowIso()).exec();
        r.iconId = db.lastInsertId();
        cr.inserted ("icons", r.iconId);
        return {};
    });
    if (! rec) return rec.error();
    return r;
}

Result<IconImport> importIcon (Organiser& o, const fs::path& file, const fs::path& iconFolder, const png::Limits& limits)
{
    if (auto where = checkIconFolder (o.database(), iconFolder); ! where) return where.error();
    std::error_code ec;
    const auto size = fs::file_size (file, ec);
    if (ec) return fail (errc::io, "Cannot read " + pathToUtf8 (file.filename()) + ": " + ec.message());
    if (size > limits.maxFileBytes)
    {
        char buf[64];
        std::snprintf (buf, sizeof buf, "%.1f MB; icons can be up to %.1f MB.", (double) size / 1048576.0, (double) limits.maxFileBytes / 1048576.0);
        return fail (errc::tooLarge, pathToUtf8 (file.filename()) + " is " + buf);
    }
    std::ifstream in (file, std::ios::binary);
    if (! in) return fail (errc::io, "Cannot open " + pathToUtf8 (file.filename()));
    std::string bytes ((std::size_t) size, '\0');
    in.read (bytes.data(), (std::streamsize) size);
    if ((std::uintmax_t) in.gcount() != size) return fail (errc::io, "Cannot read all of " + pathToUtf8 (file.filename()));
    auto r = importIconBytes (o, bytes, pathToUtf8 (file.filename()), iconFolder, limits);
    if (! r && r.error().code != errc::io && r.error().code != errc::database && r.error().code != errc::notAllowed)
        return fail (r.error().code, pathToUtf8 (file.filename()) + ": " + r.error().message);
    return r;
}

Result<IconImport> assignIcon (Organiser& o, NodeId node, const fs::path& file, const fs::path& iconFolder, const png::Limits& limits)
{
    auto n = o.node (node);
    if (! n) return n.error();
    std::optional<IconImport> done;
    auto r = o.batch ("Change the icon of \u201c" + n->name + "\u201d", [&]() -> Result<void>
    {
        auto imported = importIcon (o, file, iconFolder, limits);
        if (! imported) return imported.error();
        done = *imported;
        return o.setIcon (node, imported->iconId);
    });
    if (! r) return r.error();
    return *done;
}

Result<std::vector<UnusedIcon>> unusedIcons (const Organiser& o)
{
    try
    {
        auto& db = o.database();
        std::vector<UnusedIcon> out;
        {
            auto st = db.prepare ("SELECT id, sha256, COALESCE(original_name, '') FROM icons i WHERE kind = 'custom'"
                                  " AND NOT EXISTS (SELECT 1 FROM collection_nodes n WHERE n.icon_id = i.id)"
                                  " AND NOT EXISTS (SELECT 1 FROM folders f WHERE f.icon_id = i.id) ORDER BY id");
            while (st.step()) out.push_back ({ st.int64 (0), st.text (1), st.text (2) });
        }
        if (out.empty()) return out;
        // What Undo and Redo would write: the icons themselves, and nodes that show them.
        std::set<std::int64_t> needed;
        auto history = db.prepare ("SELECT payload_json FROM command_journal WHERE command = ?1");
        history.bind (1, journalCommand);
        while (history.step())
        {
            const auto v = json::parse (history.text (0));
            auto cs = v ? ChangeSet::fromJson (*v) : Result<ChangeSet> (fail (errc::damaged, "not JSON"));
            if (! cs) return fail (cs.error().code, "The undo history cannot be read, so no icon can be called unused: " + cs.error().message);
            for (const auto& rc : cs->rows)
            {
                if (rc.table == "icons") needed.insert (rc.rowid);
                for (const auto* image : { &rc.before, &rc.after })
                    if (*image)
                        for (const auto& [column, cell] : **image)
                            if (column == "icon_id" && cell.type == Cell::Type::integer) needed.insert (cell.i);
            }
        }
        const bool pending = o.capabilities().pendingItems;
        std::erase_if (out, [&] (const UnusedIcon& i)
        {
            if (needed.count (i.id)) return true;
            if (! pending) return false;
            auto st = db.prepare ("SELECT 1 FROM collection_pending_items WHERE instr (reference_json, ?1) > 0 LIMIT 1");
            st.bind (1, i.sha256);
            return st.step();
        });
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

} // namespace sv::virt

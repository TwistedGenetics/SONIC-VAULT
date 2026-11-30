#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include "sv/platform/Platform.h"
#include "sv/core/Util.h"

namespace sv::library {
namespace fs = std::filesystem;

static std::int64_t upsertVolume (db::Database& db, const platform::VolumeInfo& v)
{
    std::optional<std::int64_t> id;
    if (v.uuid)
    {
        auto st = db.prepare ("SELECT id FROM volumes WHERE volume_uuid = ?1");
        st.bind (1, *v.uuid);
        if (st.step()) id = st.int64 (0);
    }
    if (! id)
    {
        auto st = db.prepare ("SELECT id FROM volumes WHERE volume_uuid IS NULL AND last_mount_path = ?1");
        st.bind (1, pathToUtf8 (v.mountPath));
        if (st.step()) id = st.int64 (0);
    }
    if (! id)
    {
        auto ins = db.prepare ("INSERT INTO volumes (volume_uuid, name, fs_type, is_removable, is_network, capacity_bytes, last_mount_path, state, last_seen_at)"
                               " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 'online', ?8)");
        ins.bindOpt (1, v.uuid).bind (2, v.name).bind (3, v.fsType).bind (4, v.removable ? 1 : 0).bind (5, v.network ? 1 : 0);
        if (v.capacityBytes) ins.bind (6, (std::int64_t) *v.capacityBytes); else ins.bindNull (6);
        ins.bind (7, pathToUtf8 (v.mountPath)).bind (8, nowIso()).exec();
        return db.lastInsertId();
    }
    db.prepare ("UPDATE volumes SET name = ?2, last_mount_path = ?3, state = 'online', last_seen_at = ?4 WHERE id = ?1")
        .bind (1, *id).bind (2, v.name).bind (3, pathToUtf8 (v.mountPath)).bind (4, nowIso()).exec();
    return *id;
}

std::int64_t registerLibrary (db::Database& db, const fs::path& rootIn, const std::string& nameIn)
{
    std::error_code ec;
    if (! fs::is_directory (rootIn, ec)) throw db::Error ("not a folder: " + pathToUtf8 (rootIn));
    const fs::path root = fs::canonical (rootIn, ec);
    auto vol = platform::volumeForPath (root);
    std::string rel = relativeUtf8 (root, vol.mountPath);
    // The stored location (mount path + relative path) must be exactly the folder asked for, never a
    // parent of it: a wrong mount path would otherwise widen the library to the whole volume.
    auto resolvesToRoot = [&]
    {
        std::error_code e;
        const fs::path stored = rel.empty() ? vol.mountPath : vol.mountPath / utf8ToPath (rel);
        return fs::equivalent (stored, root, e) && ! e;
    };
    if (! resolvesToRoot())
    {
        vol.mountPath = root.root_path();
        rel = relativeUtf8 (root, vol.mountPath);
        if (! resolvesToRoot()) throw db::Error ("cannot determine the volume of \"" + pathToUtf8 (root) + "\"");
    }
    db::Transaction t (db);
    const std::int64_t volumeId = upsertVolume (db, vol);

    auto st = db.prepare ("SELECT name, root_rel_path FROM libraries WHERE volume_id = ?1");
    st.bind (1, volumeId);
    while (st.step())
    {
        const std::string other = st.text (1);
        const bool same = other == rel;
        const bool inside = other.empty() || startsWith (rel, other + "/");
        const bool around = rel.empty() || startsWith (other, rel + "/");
        if (same || inside || around)
            throw db::Error ("\"" + pathToUtf8 (root) + "\" overlaps the registered library \"" + st.text (0) + "\"");
    }
    const std::string name = nameIn.empty() ? (root.has_filename() ? pathToUtf8 (root.filename()) : vol.name) : nameIn;
    db.prepare ("INSERT INTO libraries (uuid, name, volume_id, root_rel_path, state, added_at) VALUES (?1, ?2, ?3, ?4, 'online', ?5)")
        .bind (1, newUuid()).bind (2, name).bind (3, volumeId).bind (4, rel).bind (5, nowIso()).exec();
    const std::int64_t id = db.lastInsertId();
    db.prepare ("INSERT INTO folders (library_id, parent_id, name, rel_path, depth) VALUES (?1, NULL, ?2, '', 0)")
        .bind (1, id).bind (2, name).exec();
    t.commit();
    return id;
}

std::vector<LibraryRow> listLibraries (db::Database& db)
{
    std::vector<LibraryRow> out;
    auto st = db.prepare ("SELECT l.id, l.uuid, l.name, l.state, v.last_mount_path, l.root_rel_path, l.colour "
                          "FROM libraries l JOIN volumes v ON v.id = l.volume_id ORDER BY l.name COLLATE NOCASE");
    while (st.step())
    {
        LibraryRow r;
        r.id = st.int64 (0); r.uuid = st.text (1); r.name = st.text (2); r.state = st.text (3);
        r.root = utf8ToPath (st.text (4));
        if (! st.text (5).empty()) r.root /= utf8ToPath (st.text (5));
        r.colour = st.optText (6);
        std::error_code ec;
        r.online = fs::is_directory (r.root, ec);
        out.push_back (std::move (r));
    }
    return out;
}

int refreshVolumeStates (db::Database& db)
{
    // Candidate mount points: last known paths plus, on macOS, everything under /Volumes.
    std::vector<fs::path> candidates;
    { auto st = db.prepare ("SELECT DISTINCT last_mount_path FROM volumes"); while (st.step()) candidates.push_back (utf8ToPath (st.text (0))); }
#if defined(__APPLE__)
    std::error_code ec;
    for (auto& e : fs::directory_iterator ("/Volumes", ec)) candidates.push_back (e.path());
#endif
    std::vector<platform::VolumeInfo> mounted;
    for (auto& c : candidates) { std::error_code e2; if (fs::exists (c, e2)) mounted.push_back (platform::volumeForPath (c)); }

    int changes = 0;
    db::Transaction t (db);
    auto st = db.prepare ("SELECT id, volume_uuid, last_mount_path, state FROM volumes");
    struct V { std::int64_t id; std::optional<std::string> uuid; std::string path, state; };
    std::vector<V> vols;
    while (st.step()) vols.push_back ({ st.int64 (0), st.optText (1), st.text (2), st.text (3) });
    for (auto& v : vols)
    {
        std::optional<std::string> path;
        for (auto& m : mounted)
            if (v.uuid ? (m.uuid == v.uuid) : (pathToUtf8 (m.mountPath) == v.path)) { path = pathToUtf8 (m.mountPath); break; }
        const std::string state = path ? "online" : "offline";
        if (state != v.state || (path && *path != v.path))
        {
            ++changes;
            db.prepare ("UPDATE volumes SET state = ?2, last_mount_path = COALESCE(?3, last_mount_path), last_seen_at = CASE WHEN ?2 = 'online' THEN ?4 ELSE last_seen_at END WHERE id = ?1")
                .bind (1, v.id).bind (2, state).bindOpt (3, path).bind (4, nowIso()).exec();
        }
    }
    for (auto& l : listLibraries (db))
    {
        const std::string want = l.online ? (l.state == "offline" ? "online" : l.state) : "offline";
        if (want != l.state)
        {
            ++changes;
            db.prepare ("UPDATE libraries SET state = ?2 WHERE id = ?1").bind (1, l.id).bind (2, want).exec();
        }
    }
    t.commit();
    return changes;
}

} // namespace sv::library

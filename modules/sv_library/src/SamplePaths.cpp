// SV-R44 (D-30, ADR-0010): file-path resolution for catalogued files, and the upkeep of the Finder
// aliases and folder links recorded with each library (library_links, migration 0008). See SamplePaths.h.
#include "sv/library/SamplePaths.h"
#include "sv/library/Discovery.h"
#include "sv/library/Changes.h"
#include "sv/db/Database.h"
#include "sv/platform/Platform.h"
#include "sv/core/Util.h"
#include <optional>
#include <set>

namespace sv::library {
namespace fs = std::filesystem;

namespace {

std::function<void()> linkQueryHook;
/** Every question to the file system or the system goes through here (SV-R26 test hook). */
void asking() { if (linkQueryHook) linkQueryHook(); }

/** True when `rel` is `prefix` or lies under it (library-relative, '/' separators). */
bool under (const std::string& rel, const std::string& prefix)
{
    if (prefix.empty()) return true;
    return rel.size() >= prefix.size() && rel.compare (0, prefix.size(), prefix) == 0
           && (rel.size() == prefix.size() || rel[prefix.size()] == '/');
}

/** `rel` with the leading `prefix` (which it is under) replaced by `base`. */
fs::path rebase (const fs::path& base, const std::string& rel, const std::string& prefix)
{
    if (rel.size() <= prefix.size()) return base;
    return base / utf8ToPath (rel.substr (prefix.size() + 1));
}

const char* kindWords (const std::string& kind) { return kind == "finder_alias" ? "Finder alias" : "folder link"; }

std::string unavailableText (const std::string& kind, const std::string& volumeName)
{
    return std::string ("the drive ") + (volumeName.empty() ? std::string ("that holds the target") : "\"" + volumeName + "\", which holds the target")
           + " of the " + kindWords (kind) + " it was found through, is not connected";
}

std::string notFoundText (const std::string& kind, const std::string& volumeName)
{
    return std::string ("the target of the ") + kindWords (kind) + " it was found through was not found"
           + (volumeName.empty() ? std::string() : " on \"" + volumeName + "\"") + " (deleted, or moved to another drive)";
}

/** The id of the volume row for `v`, found by identity (else mount path) or added. A library's own
    volume row is never changed here (its recorded mount point is the base of the library's folder,
    kept by registration and the volume refresh); a row that holds only alias or link targets is
    brought up to date (connected, where it is now). */
std::int64_t findOrAddVolume (db::Database& db, const platform::VolumeInfo& v)
{
    std::optional<std::int64_t> id;
    if (v.uuid)
    {
        auto st = db.prepare ("SELECT id FROM volumes WHERE volume_uuid = ?1");
        st.bind (1, *v.uuid);
        if (st.step()) id = st.int64 (0);
    }
    else
    {
        auto st = db.prepare ("SELECT id FROM volumes WHERE volume_uuid IS NULL AND last_mount_path = ?1");
        st.bind (1, pathToUtf8 (v.mountPath));
        if (st.step()) id = st.int64 (0);
    }
    if (id)
    {
        db.prepare ("UPDATE volumes SET state = 'online', last_mount_path = ?2, last_seen_at = ?3, storage_kind = ?4, storage_evidence = ?5"
                    " WHERE id = ?1 AND NOT EXISTS (SELECT 1 FROM libraries WHERE volume_id = ?1)"
                    " AND (state <> 'online' OR last_mount_path <> ?2 OR storage_kind IS NOT ?4 OR storage_evidence IS NOT ?5)")
            .bind (1, *id).bind (2, pathToUtf8 (v.mountPath)).bind (3, nowIso()).bind (4, v.storageKind).bind (5, v.storageEvidence).exec();
        return *id;
    }
    auto ins = db.prepare ("INSERT INTO volumes (volume_uuid, name, fs_type, is_removable, is_network, capacity_bytes, last_mount_path, state, last_seen_at,"
                           " storage_kind, storage_evidence) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 'online', ?8, ?9, ?10)");
    ins.bindOpt (1, v.uuid).bind (2, v.name).bind (3, v.fsType).bind (4, v.removable ? 1 : 0).bind (5, v.network ? 1 : 0);
    if (v.capacityBytes) ins.bind (6, (std::int64_t) *v.capacityBytes); else ins.bindNull (6);
    ins.bind (7, pathToUtf8 (v.mountPath)).bind (8, nowIso()).bind (9, v.storageKind).bind (10, v.storageEvidence).exec();
    return db.lastInsertId();
}

/** The volume's name and whether the last volume refresh found it connected (database only). An
    unrecorded volume counts as connected: a target that is not found there is "not found". */
std::pair<bool, std::string> volumeConnected (db::Database& db, std::int64_t volumeId)
{
    if (volumeId == 0) return { true, {} };
    auto st = db.prepare ("SELECT state, name FROM volumes WHERE id = ?1");
    st.bind (1, volumeId);
    if (! st.step()) return { true, {} };
    return { st.text (0) != "offline", st.text (1) };
}

struct Recorded
{
    std::int64_t id = 0, libraryId = 0, volumeId = 0;
    std::string rel, kind, targetKind, state, reason, target;
    std::vector<std::uint8_t> bookmark;
};

/** Looks up (and caches by device) the volume that holds `target`. */
struct VolumeLookup
{
    std::map<std::uint64_t, platform::VolumeInfo> byDevice;
    std::optional<platform::VolumeInfo> of (const fs::path& target)
    {
        asking();
        const auto dev = platform::deviceOf (target);
        if (! dev) return std::nullopt;
        auto it = byDevice.find (*dev);
        if (it == byDevice.end())
        {
            asking();
            it = byDevice.emplace (*dev, platform::volumeForPath (target)).first;
        }
        return it->second;
    }
};

std::string canonicalUtf8 (const fs::path& p)
{
    asking();
    std::error_code ec;
    const auto c = fs::canonical (p, ec);
    return ec ? std::string() : pathToUtf8 (c);
}

} // namespace

void setLinkQueryHookForTests (std::function<void()> hook) { linkQueryHook = std::move (hook); }

const char* fileAccessCode (FileAccess a)
{
    switch (a)
    {
        case FileAccess::available: return "available";
        case FileAccess::libraryOffline: return "library_offline";
        case FileAccess::targetUnavailable: return "target_unavailable";
        case FileAccess::targetBroken: return "target_broken";
        case FileAccess::unknownSample: break;
    }
    return "unknown_sample";
}

fs::path SamplePath::revealPath() const
{
    if (available()) return path;
    if (! linkItemPath.empty()) return linkItemPath;
    return rel.empty() ? libraryRoot : libraryRoot / utf8ToPath (rel);
}

// ---- resolution (database only) ------------------------------------------------------------------
SamplePaths::SamplePaths (db::Database& d) : db (d) {}

const SamplePaths::Lib& SamplePaths::library (std::int64_t id)
{
    if (auto it = libs.find (id); it != libs.end()) return it->second;
    Lib l;
    auto st = db.prepare ("SELECT v.last_mount_path, l.root_rel_path, l.state, l.volume_id, v.name FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.id = ?1");
    st.bind (1, id);
    if (st.step())
    {
        l.found = true;
        l.root = utf8ToPath (st.text (0));
        if (! st.text (1).empty()) l.root /= utf8ToPath (st.text (1));
        l.online = st.text (2) != "offline";
        l.volumeId = st.int64 (3);
        l.volumeName = st.text (4);
        auto ks = db.prepare ("SELECT id, item_rel, kind, target_kind, target_path, COALESCE(target_volume_id, 0), state, COALESCE(reason, '')"
                              " FROM library_links WHERE library_id = ?1 ORDER BY length(item_rel), item_rel");
        ks.bind (1, id);
        while (ks.step())
        {
            Link k;
            k.id = ks.int64 (0); k.rel = ks.text (1); k.kind = ks.text (2); k.targetKind = ks.text (3);
            k.target = utf8ToPath (ks.text (4)); k.volumeId = ks.int64 (5); k.state = ks.text (6); k.reason = ks.text (7);
            l.links.push_back (std::move (k));
        }
    }
    return libs.emplace (id, std::move (l)).first->second;
}

SamplePath SamplePaths::file (std::int64_t libraryId, const std::string& rel)
{
    SamplePath p;
    p.libraryId = libraryId;
    p.rel = rel;
    const Lib& l = library (libraryId);
    if (! l.found) return p;
    p.libraryRoot = l.root;
    p.path = rel.empty() ? l.root : l.root / utf8ToPath (rel);
    p.volumeId = l.volumeId;
    p.access = FileAccess::available;

    // The aliases and links on this path, outermost first (each recorded with its own absolute target).
    std::vector<const Link*> on;
    for (const auto& k : l.links)
        if (under (rel, k.rel)) on.push_back (&k);
    // Where an alias or link item itself is: below the innermost alias above it, else in the library's folder.
    auto itemPath = [&] (const Link& k)
    {
        const Link* outer = nullptr;
        for (const auto* o : on)
            if (o != &k && o->kind == "finder_alias" && o->rel.size() < k.rel.size() && under (k.rel, o->rel)) outer = o;
        return outer ? rebase (outer->target, k.rel, outer->rel) : l.root / utf8ToPath (k.rel);
    };
    // The path is rewritten once, by the innermost alias (folder links stay in the path).
    const Link* alias = nullptr;
    for (const auto* k : on) if (k->kind == "finder_alias") alias = k;
    if (alias) p.path = rebase (alias->target, rel, alias->rel);
    if (! on.empty() && on.back()->volumeId != 0) p.volumeId = on.back()->volumeId;
    const Link* shown = alias ? alias : (on.empty() ? nullptr : on.back());

    if (! l.online)
    {
        p.access = FileAccess::libraryOffline;
        p.reason = "the drive " + (l.volumeName.empty() ? std::string() : "\"" + l.volumeName + "\" ") + "that holds this library is not connected";
    }
    else
        for (const auto* k : on)
            if (k->state != "available")
            {
                p.access = k->state == "unavailable" ? FileAccess::targetUnavailable : FileAccess::targetBroken;
                p.reason = ! k->reason.empty() ? k->reason
                         : k->state == "unavailable" ? unavailableText (k->kind, {}) : notFoundText (k->kind, {});
                shown = k;
                break;
            }
    if (shown)
    {
        p.linkId = shown->id;
        p.linkRel = shown->rel;
        p.linkKind = shown->kind;
        p.linkItemPath = itemPath (*shown);
    }
    return p;
}

SamplePath SamplePaths::sample (std::int64_t sampleId)
{
    auto st = db.prepare ("SELECT library_id, rel_path FROM sample_files WHERE id = ?1");
    st.bind (1, sampleId);
    if (! st.step()) { SamplePath p; p.sampleId = sampleId; return p; }
    auto p = file (st.int64 (0), st.text (1));
    p.sampleId = sampleId;
    return p;
}

std::map<std::int64_t, SamplePath> SamplePaths::samples (const std::vector<std::int64_t>& ids)
{
    std::map<std::int64_t, SamplePath> out;
    for (auto id : ids) if (! out.count (id)) out[id] = sample (id);
    return out;
}

SamplePath resolveSamplePath (db::Database& db, std::int64_t sampleId) { return SamplePaths (db).sample (sampleId); }

// ---- upkeep: after a scan's walk -----------------------------------------------------------------
int updateLibraryLinks (db::Database& db, std::int64_t libraryId, const fs::path&, const DiscoveryReport& report)
{
    std::map<std::string, Recorded> existing;
    {
        auto st = db.prepare ("SELECT id, item_rel, kind, target_kind, target_path, COALESCE(target_volume_id, 0), state, COALESCE(reason, '')"
                              " FROM library_links WHERE library_id = ?1");
        st.bind (1, libraryId);
        while (st.step())
        {
            Recorded r;
            r.id = st.int64 (0); r.libraryId = libraryId; r.rel = st.text (1); r.kind = st.text (2); r.targetKind = st.text (3);
            r.target = st.text (4); r.volumeId = st.int64 (5); r.state = st.text (6); r.reason = st.text (7);
            existing[r.rel] = r;
        }
    }
    if (existing.empty() && report.links.empty()) return 0;

    // 1. The volumes of the targets the walk reached: asked with no transaction open (SV-R26).
    VolumeLookup volumes;
    std::vector<std::pair<const DiscoveryReport::Link*, std::optional<platform::VolumeInfo>>> followed;
    for (const auto& k : report.links)
        if (k.followed) followed.emplace_back (&k, volumes.of (k.target));

    // 2. One short transaction writes; nothing in it asks the file system.
    const auto now = nowIso();
    int changes = 0;
    std::set<std::string> seen;
    db::Transaction t (db);
    auto upsert = db.prepare ("INSERT INTO library_links (library_id, item_rel, kind, target_kind, bookmark, target_path, target_volume_id, state, reason,"
                              " first_seen_at, last_seen_at, last_resolved_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 'available', NULL, ?8, ?8, ?8)"
                              " ON CONFLICT (library_id, item_rel) DO UPDATE SET kind = excluded.kind, target_kind = excluded.target_kind,"
                              " bookmark = excluded.bookmark, target_path = excluded.target_path, target_volume_id = excluded.target_volume_id,"
                              " state = 'available', reason = NULL, last_seen_at = excluded.last_seen_at, last_resolved_at = excluded.last_resolved_at");
    for (const auto& [k, volume] : followed)
    {
        seen.insert (k->rel);
        const std::string target = pathToUtf8 (k->target);
        std::optional<std::int64_t> volumeId;
        if (volume) volumeId = findOrAddVolume (db, *volume);
        upsert.bind (1, libraryId).bind (2, k->rel).bind (3, k->kind).bind (4, k->targetKind);
        if (k->kind == "finder_alias") upsert.bindBlob (5, k->bookmark.data(), k->bookmark.size()); else upsert.bindNull (5);
        upsert.bind (6, target).bindOpt (7, volumeId).bind (8, now).exec();
        auto e = existing.find (k->rel);
        if (e == existing.end() || e->second.state != "available" || e->second.target != target || e->second.kind != k->kind) ++changes;
    }
    for (const auto& k : report.links)
    {
        if (k.followed) continue;
        seen.insert (k.rel);
        auto e = existing.find (k.rel);
        if (e == existing.end()) continue;                 // never followed: nothing was catalogued through it
        const auto [connected, volumeName] = volumeConnected (db, e->second.volumeId);
        // An alias whose bookmark can no longer be read is broken whatever its target's drive.
        const bool unreadableAlias = e->second.kind == "finder_alias" && k.bookmark.empty();
        const std::string state = unreadableAlias || connected ? "broken" : "unavailable";
        const std::string reason = unreadableAlias ? std::string ("the Finder alias it was found through can no longer be read (") + k.detail + ")"
                                 : state == "unavailable" ? unavailableText (e->second.kind, volumeName) : notFoundText (e->second.kind, volumeName);
        auto up = db.prepare ("UPDATE library_links SET state = ?2, reason = ?3, last_resolved_at = ?4, bookmark = COALESCE(?5, bookmark) WHERE id = ?1");
        up.bind (1, e->second.id).bind (2, state).bind (3, reason).bind (4, now);
        if (! k.bookmark.empty()) up.bindBlob (5, k.bookmark.data(), k.bookmark.size()); else up.bindNull (5);
        up.exec();
        if (state != e->second.state || reason != e->second.reason) ++changes;
    }
    // Aliases and links no longer there (or now left out: a loop, into the library, a second way to the
    // same place), where the walk read everything: their records go; their files follow the normal
    // rules for missing files, keeping their metadata.
    for (const auto& [rel, e] : existing)
        if (! seen.count (rel) && ! report.underUnreadable (rel))
        {
            db.prepare ("DELETE FROM library_links WHERE id = ?1").bind (1, e.id).exec();
            ++changes;
        }
    t.commit();
    return changes;
}

// ---- upkeep: in the background, when volumes change ------------------------------------------------
int refreshLibraryLinks (db::Database& db, std::int64_t onlyLibrary)
{
    struct Lib { fs::path root; bool offline = false; std::vector<Recorded> links; };
    std::map<std::int64_t, Lib> libs;
    {
        auto st = db.prepare ("SELECT k.id, k.library_id, k.item_rel, k.kind, k.target_kind, k.bookmark, k.target_path, COALESCE(k.target_volume_id, 0),"
                              " k.state, COALESCE(k.reason, ''), v.last_mount_path, l.root_rel_path, l.state"
                              " FROM library_links k JOIN libraries l ON l.id = k.library_id JOIN volumes v ON v.id = l.volume_id"
                              " WHERE ?1 = 0 OR k.library_id = ?1"
                              " ORDER BY k.library_id, length(k.item_rel), k.item_rel");
        st.bind (1, onlyLibrary);
        while (st.step())
        {
            Recorded r;
            r.id = st.int64 (0); r.libraryId = st.int64 (1); r.rel = st.text (2); r.kind = st.text (3); r.targetKind = st.text (4);
            if (! st.isNull (5)) r.bookmark = st.blob (5);
            r.target = st.text (6); r.volumeId = st.int64 (7); r.state = st.text (8); r.reason = st.text (9);
            auto& l = libs[r.libraryId];
            if (l.root.empty())
            {
                l.root = utf8ToPath (st.text (10));
                if (! st.text (11).empty()) l.root /= utf8ToPath (st.text (11));
                l.offline = st.text (12) == "offline";
            }
            l.links.push_back (std::move (r));
        }
    }
    if (libs.empty()) return 0;                            // nothing recorded: no system call at all

    // The drives the last volume refresh found connected (database).
    std::map<std::int64_t, std::pair<bool, std::string>> volumes;
    { auto st = db.prepare ("SELECT id, state, name FROM volumes"); while (st.step()) volumes[st.int64 (0)] = { st.text (1) != "offline", st.text (2) }; }
    auto volumeOf = [&] (std::int64_t id) -> std::pair<bool, std::string>
    {
        if (auto it = volumes.find (id); it != volumes.end()) return it->second;
        return { true, {} };
    };

    // 1. Every question to the file system and the system, with no transaction open (SV-R26).
    struct Outcome
    {
        const Recorded* rec = nullptr;
        std::string state, reason, target;
        std::optional<std::vector<std::uint8_t>> bookmark;   // set when the alias file now holds another one
        std::optional<platform::VolumeInfo> volume;          // set when the target moved and its volume was asked
    };
    std::vector<Outcome> outcomes;
    VolumeLookup lookup;
    for (auto& [libraryId, l] : libs)
    {
        // A library whose own folder is away: its aliases cannot be read; its files are reported with
        // the library (offline), and their links are left as they were.
        if (l.offline) continue;
        asking();
        std::error_code ec;
        if (! fs::is_directory (l.root, ec)) continue;
        const std::string rootCanonical = canonicalUtf8 (l.root);
        std::vector<Outcome> done;                         // this library's, shortest first
        for (const auto& r : l.links)
        {
            // The item's place: below the innermost alias above it whose target was found in this pass.
            const Outcome* outerAlias = nullptr;
            bool outerAway = false;
            for (const auto& d : done)
                if (d.rec->rel.size() < r.rel.size() && under (r.rel, d.rec->rel))
                {
                    if (d.state != "available") outerAway = true;
                    else if (d.rec->kind == "finder_alias") outerAlias = &d;
                }
            if (outerAway) continue;                       // its files are reported with the outer one; left as it was
            const fs::path item = outerAlias ? rebase (utf8ToPath (outerAlias->target), r.rel, outerAlias->rec->rel) : l.root / utf8ToPath (r.rel);
            Outcome o;
            o.rec = &r;
            std::optional<fs::path> target;
            std::string why;
            asking();
            std::error_code e1;
            const auto ls = fs::symlink_status (item, e1);
            if (e1 || ! fs::exists (ls))
            {
                o.state = "broken";
                o.reason = std::string ("the ") + kindWords (r.kind) + " it was found through is no longer in the library's folder"
                           " (removed, moved or renamed); the next scan updates the library";
            }
            else if (r.kind == "finder_alias")
            {
                asking();
                auto bookmark = platform::finderAliasBookmark (item, &why);
                if (! bookmark)
                {
                    o.state = "broken";
                    o.reason = "the Finder alias it was found through can no longer be read (" + why + ")";
                }
                else
                {
                    if (*bookmark != r.bookmark) o.bookmark = *bookmark;   // the alias was pointed elsewhere
                    asking();
                    target = platform::resolveBookmark (*bookmark, &why);
                }
            }
            else
            {
                asking();
                std::error_code e2;
                if (fs::is_directory (item, e2)) target = item;
            }
            if (o.state.empty())
            {
                std::string canon;
                if (target)
                {
                    asking();
                    std::error_code e3;
                    const bool kindOk = r.targetKind == "file" ? fs::is_regular_file (*target, e3) : fs::is_directory (*target, e3);
                    if (kindOk) canon = canonicalUtf8 (*target);
                }
                if (canon.empty())
                {
                    const auto [connected, name] = volumeOf (r.volumeId);
                    o.state = connected ? "broken" : "unavailable";
                    o.reason = connected ? notFoundText (r.kind, name) : unavailableText (r.kind, name);
                }
                else if (! rootCanonical.empty() && under (canon, rootCanonical))
                {
                    // Never a second way into the library: the next scan finds those files at their own place.
                    o.state = "broken";
                    o.reason = std::string ("the ") + kindWords (r.kind) + " it was found through now leads into this library; the next scan finds those files at their own place";
                }
                else
                {
                    bool duplicate = false;
                    for (const auto& d : done)
                        if (d.state == "available" && (under (canon, d.target) || under (d.target, canon))) duplicate = true;
                    if (duplicate)
                    {
                        o.state = "broken";
                        o.reason = std::string ("the ") + kindWords (r.kind) + " it was found through now leads to the same place as another alias or link of this library";
                    }
                    else
                    {
                        o.state = "available";
                        o.target = canon;
                        if (canon != r.target || r.volumeId == 0) o.volume = lookup.of (utf8ToPath (canon));
                    }
                }
            }
            if (o.target.empty()) o.target = r.target;
            done.push_back (o);
        }
        for (auto& d : done) outcomes.push_back (std::move (d));
    }

    // 2. One short transaction writes.
    int changes = 0;
    const auto now = nowIso();
    db::Transaction t (db);
    for (const auto& o : outcomes)
    {
        const Recorded& r = *o.rec;
        std::int64_t volumeId = r.volumeId;
        if (o.volume) volumeId = findOrAddVolume (db, *o.volume);
        auto up = db.prepare ("UPDATE library_links SET state = ?2, reason = ?3, target_path = ?4, target_volume_id = ?5, last_resolved_at = ?6,"
                              " bookmark = COALESCE(?7, bookmark) WHERE id = ?1");
        up.bind (1, r.id).bind (2, o.state);
        if (o.state == "available") up.bindNull (3); else up.bind (3, o.reason);
        up.bind (4, o.target);
        if (volumeId != 0) up.bind (5, volumeId); else up.bindNull (5);
        up.bind (6, now);
        if (o.bookmark && ! o.bookmark->empty()) up.bindBlob (7, o.bookmark->data(), o.bookmark->size()); else up.bindNull (7);
        up.exec();
        if (o.state != r.state || o.target != r.target || (o.state != "available" && o.reason != r.reason)) ++changes;
    }
    t.commit();
    return changes;
}

// ---- at use: a target moved or renamed while its drive stays mounted (Review 02) --------------------
Revalidation revalidateSamplePath (db::Database& db, std::int64_t sampleId)
{
    Revalidation r;
    r.path = resolveSamplePath (db, sampleId);
    if (r.path.access == FileAccess::unknownSample || r.path.access == FileAccess::libraryOffline) return r;
    // Recorded size and modification time, to tell a file replaced at the same path.
    std::int64_t size = -1, mtime = -1;
    {
        auto st = db.prepare ("SELECT COALESCE(size_bytes, -1), COALESCE(mtime_ns, -1) FROM sample_files WHERE id = ?1");
        st.bind (1, sampleId);
        if (st.step()) { size = st.int64 (0); mtime = st.int64 (1); }
    }
    auto here = [&] (const fs::path& p)
    {
        asking();
        std::error_code ec;
        return fs::is_regular_file (p, ec);
    };
    r.checked = true;
    const bool throughLink = r.path.linkId != 0;
    if (! (r.path.available() && here (r.path.path)) && throughLink)
    {
        // Not where it was recorded (or recorded as away): look for this library's aliases and links
        // again (bookmarks follow a target moved or renamed on its volume), then resolve again.
        r.linksChanged = refreshLibraryLinks (db, r.path.libraryId);
        r.reresolved = true;
        r.path = resolveSamplePath (db, sampleId);
    }
    r.present = r.path.available() && here (r.path.path);
    if (r.present && size >= 0)
    {
        asking();
        std::error_code ec;
        const auto nowSize = (std::int64_t) fs::file_size (r.path.path, ec);
        r.changedSinceScan = ! ec && (nowSize != size || fileModificationTicks (r.path.path) != mtime);
    }
    return r;
}

} // namespace sv::library

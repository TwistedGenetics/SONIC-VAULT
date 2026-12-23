#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include <map>
#include "sv/library/Stages.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <cctype>
#include "sv/db/Database.h"
#include "sv/platform/Platform.h"
#include "sv/core/Util.h"
#include "sv/library/NameParser.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/analysis/Features.h"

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
        auto ins = db.prepare ("INSERT INTO volumes (volume_uuid, name, fs_type, is_removable, is_network, capacity_bytes, last_mount_path, state, last_seen_at,"
                               " storage_kind, storage_evidence) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 'online', ?8, ?9, ?10)");
        ins.bindOpt (1, v.uuid).bind (2, v.name).bind (3, v.fsType).bind (4, v.removable ? 1 : 0).bind (5, v.network ? 1 : 0);
        if (v.capacityBytes) ins.bind (6, (std::int64_t) *v.capacityBytes); else ins.bindNull (6);
        ins.bind (7, pathToUtf8 (v.mountPath)).bind (8, nowIso()).bind (9, v.storageKind).bind (10, v.storageEvidence).exec();
        return db.lastInsertId();
    }
    // SV-R38: the device facts are refreshed whenever the volume is seen, so a volume registered by an
    // earlier version (or before a driver change) does not keep an outdated description.
    db.prepare ("UPDATE volumes SET name = ?2, last_mount_path = ?3, state = 'online', last_seen_at = ?4, is_removable = ?5, is_network = ?6,"
                " storage_kind = ?7, storage_evidence = ?8 WHERE id = ?1")
        .bind (1, *id).bind (2, v.name).bind (3, pathToUtf8 (v.mountPath)).bind (4, nowIso()).bind (5, v.removable ? 1 : 0)
        .bind (6, v.network ? 1 : 0).bind (7, v.storageKind).bind (8, v.storageEvidence).exec();
    return *id;
}

/** Refuses a root that is, contains or lies inside another registered library on the same volume,
    so no file is indexed twice (SV-R19). */
static void checkNoOverlap (db::Database& db, std::int64_t volumeId, const std::string& rel, const fs::path& root, std::int64_t exceptId)
{
    auto st = db.prepare ("SELECT name, root_rel_path, id FROM libraries WHERE volume_id = ?1");
    st.bind (1, volumeId);
    while (st.step())
    {
        if (st.int64 (2) == exceptId) continue;
        const std::string other = st.text (1);
        const bool same = other == rel;
        const bool inside = other.empty() || startsWith (rel, other + "/");
        const bool around = rel.empty() || startsWith (other, rel + "/");
        if (same || inside || around)
            throw db::Error ("\"" + pathToUtf8 (root) + "\" overlaps the registered library \"" + st.text (0) + "\"");
    }
}

/** The volume and relative path that store `root` exactly (see registerLibrary). */
static std::pair<platform::VolumeInfo, std::string> locate (const fs::path& root)
{
    auto vol = platform::volumeForPath (root);
    std::string rel = relativeUtf8 (root, vol.mountPath);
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
    return { vol, rel };
}

std::int64_t registerLibrary (db::Database& db, const fs::path& rootIn, const std::string& nameIn)
{
    std::error_code ec;
    if (! fs::is_directory (rootIn, ec)) throw db::Error ("not a folder: " + pathToUtf8 (rootIn));
    const fs::path root = fs::canonical (rootIn, ec);
    auto [vol, rel] = locate (root);
    db::Transaction t (db);
    const std::int64_t volumeId = upsertVolume (db, vol);
    checkNoOverlap (db, volumeId, rel, root, 0);
    const std::string name = nameIn.empty() ? (root.has_filename() ? pathToUtf8 (root.filename()) : vol.name) : nameIn;
    db.prepare ("INSERT INTO libraries (uuid, name, volume_id, root_rel_path, state, added_at) VALUES (?1, ?2, ?3, ?4, 'online', ?5)")
        .bind (1, newUuid()).bind (2, name).bind (3, volumeId).bind (4, rel).bind (5, nowIso()).exec();
    const std::int64_t id = db.lastInsertId();
    db.prepare ("INSERT INTO folders (library_id, parent_id, name, rel_path, depth) VALUES (?1, NULL, ?2, '', 0)")
        .bind (1, id).bind (2, name).exec();
    t.commit();
    return id;
}

namespace { std::atomic<int> rootCheckDelayMs { 0 }; }
void setRootCheckDelayForTests (int milliseconds) { rootCheckDelayMs = std::max (0, milliseconds); }

bool rootOnline (const fs::path& root)
{
    if (const int delay = rootCheckDelayMs.load(); delay > 0) std::this_thread::sleep_for (std::chrono::milliseconds (delay));
    std::error_code ec;
    return fs::is_directory (root, ec);
}

std::vector<LibraryRow> listLibraries (db::Database& db, bool checkDisk)
{
    std::vector<LibraryRow> out;
    auto st = db.prepare ("SELECT l.id, l.uuid, l.name, l.state, v.last_mount_path, l.root_rel_path, l.colour, l.purpose, l.enabled "
                          "FROM libraries l JOIN volumes v ON v.id = l.volume_id ORDER BY l.name COLLATE NOCASE");
    while (st.step())
    {
        LibraryRow r;
        r.id = st.int64 (0); r.uuid = st.text (1); r.name = st.text (2); r.state = st.text (3);
        r.root = utf8ToPath (st.text (4));
        if (! st.text (5).empty()) r.root /= utf8ToPath (st.text (5));
        r.colour = st.optText (6);
        r.purpose = st.text (7);
        r.enabled = st.int32 (8) != 0;
        r.online = checkDisk ? rootOnline (r.root) : r.state != "offline";
        out.push_back (std::move (r));
    }
    return out;
}

namespace { std::function<void()> volumeQueryHook; }
void setVolumeQueryHookForTests (std::function<void()> hook) { volumeQueryHook = std::move (hook); }

int refreshVolumeStates (db::Database& db)
{
    // Every question to the file system and the operating system is asked first, with no transaction
    // open: the write lock is held only for the updates, so an edit in the interface never waits for
    // a drive (SV-R26: no I/O inside transactions; the round 10 library refresh had broken that).
    std::vector<fs::path> candidates;
    { auto st = db.prepare ("SELECT DISTINCT last_mount_path FROM volumes"); while (st.step()) candidates.push_back (utf8ToPath (st.text (0))); }
#if defined(__APPLE__)
    std::error_code ec;
    for (auto& e : fs::directory_iterator ("/Volumes", ec)) candidates.push_back (e.path());
#endif
    std::vector<platform::VolumeInfo> mounted;
    for (auto& c : candidates) { std::error_code e2; if (fs::exists (c, e2)) { if (volumeQueryHook) volumeQueryHook(); mounted.push_back (platform::volumeForPath (c)); } }
    struct V { std::int64_t id; std::optional<std::string> uuid; std::string path, state; };
    std::vector<V> vols;
    { auto st = db.prepare ("SELECT id, volume_uuid, last_mount_path, state FROM volumes"); while (st.step()) vols.push_back ({ st.int64 (0), st.optText (1), st.text (2), st.text (3) }); }
    // SV-R38 (round 10): the storage kind of each volume that holds a reachable library comes from
    // that library's own folder. Matching mount points by identity alone missed volumes whose
    // folders are reached through another path (on macOS, a library in the home folder lives on the
    // Data volume, whose identity differs from that of "/"), which left them "unknown" for good and
    // could mark them offline while their libraries were reachable.
    struct L { std::int64_t id, volumeId; std::string state; bool online; std::optional<platform::VolumeInfo> info; std::optional<std::string> recordedUuid; };
    std::vector<L> libs;
    {
        std::map<std::int64_t, bool> asked;
        for (auto& l : listLibraries (db))
        {
            L x { l.id, 0, l.state, l.online, std::nullopt, std::nullopt };
            auto lv = db.prepare ("SELECT l.volume_id, v.volume_uuid FROM libraries l JOIN volumes v ON v.id = l.volume_id WHERE l.id = ?1");
            lv.bind (1, l.id);
            if (lv.step()) { x.volumeId = lv.int64 (0); x.recordedUuid = lv.optText (1); }
            if (l.online && x.volumeId != 0 && ! asked.count (x.volumeId))
            {
                asked[x.volumeId] = true;
                if (volumeQueryHook) volumeQueryHook();
                x.info = platform::volumeForPath (l.root);
            }
            libs.push_back (std::move (x));
        }
    }

    int changes = 0;
    db::Transaction t (db);
    for (auto& v : vols)
    {
        std::optional<std::string> path;
        for (auto& m : mounted)
            if (v.uuid ? (m.uuid == v.uuid) : (pathToUtf8 (m.mountPath) == v.path))
            {
                path = pathToUtf8 (m.mountPath);
                // SV-R38: the storage kind as the system reports it now (not counted as a state change).
                db.prepare ("UPDATE volumes SET storage_kind = ?2, storage_evidence = ?3, is_removable = ?4, is_network = ?5 WHERE id = ?1"
                            " AND (storage_kind IS NOT ?2 OR storage_evidence IS NOT ?3 OR is_removable <> ?4 OR is_network <> ?5)")
                    .bind (1, v.id).bind (2, m.storageKind).bind (3, m.storageEvidence).bind (4, m.removable ? 1 : 0).bind (5, m.network ? 1 : 0).exec();
                break;
            }
        const std::string state = path ? "online" : "offline";
        if (state != v.state || (path && *path != v.path))
        {
            ++changes;
            db.prepare ("UPDATE volumes SET state = ?2, last_mount_path = COALESCE(?3, last_mount_path), last_seen_at = CASE WHEN ?2 = 'online' THEN ?4 ELSE last_seen_at END WHERE id = ?1")
                .bind (1, v.id).bind (2, state).bindOpt (3, path).bind (4, nowIso()).exec();
        }
    }
    for (auto& l : libs)
    {
        const std::string want = l.online ? (l.state == "offline" ? "online" : l.state) : "offline";
        if (want != l.state)
        {
            ++changes;
            db.prepare ("UPDATE libraries SET state = ?2 WHERE id = ?1").bind (1, l.id).bind (2, want).exec();
        }
        if (! l.info) continue;
        const auto& v = *l.info;
        std::string evidence = v.storageEvidence;
        if (l.recordedUuid && v.uuid && *v.uuid != *l.recordedUuid)
            evidence += "; the folder now reports another volume identity than the one recorded (a different or reformatted drive mounted at the same place?)";
        db.prepare ("UPDATE volumes SET storage_kind = ?2, storage_evidence = ?3, is_removable = ?4, is_network = ?5, state = 'online' WHERE id = ?1"
                    " AND (storage_kind IS NOT ?2 OR storage_evidence IS NOT ?3 OR is_removable <> ?4 OR is_network <> ?5 OR state <> 'online')")
            .bind (1, l.volumeId).bind (2, v.storageKind).bind (3, evidence).bind (4, v.removable ? 1 : 0).bind (5, v.network ? 1 : 0).exec();
    }
    t.commit();
    return changes;
}

std::map<std::int64_t, SampleFileLocation> locateSampleFiles (db::Database& db, const std::vector<std::int64_t>& sampleIds)
{
    std::map<std::int64_t, SampleFileLocation> out;
    std::map<std::uint64_t, platform::VolumeInfo> otherVolumes;     // one device query per volume
    // SV-R44: the file's own path, through the target of any Finder alias it was found through (the
    // path through the alias file cannot be opened, so such files were reported as not at their path).
    SamplePaths paths (db);
    auto st = db.prepare ("SELECT l.id, v.id, v.storage_kind FROM sample_files s JOIN libraries l ON l.id = s.library_id JOIN volumes v ON v.id = l.volume_id WHERE s.id = ?1");
    for (auto id : sampleIds)
    {
        if (out.count (id)) continue;
        st.reset();
        st.bind (1, id);
        if (! st.step()) continue;
        SampleFileLocation loc;
        loc.libraryId = st.int64 (0);
        loc.volumeId = st.int64 (1);
        loc.libraryStorage = st.text (2);
        const auto resolved = paths.sample (id);
        const fs::path root = resolved.libraryRoot, file = resolved.path;
        std::error_code ec;
        loc.reachable = fs::is_regular_file (file, ec);
        if (! loc.reachable)
        {
            loc.storageEvidence = "the file is not at the path the app opens it by";
            out[id] = loc;
            continue;
        }
        const auto fileDevice = platform::deviceOf (file), rootDevice = platform::deviceOf (root);
        loc.sameVolumeAsLibrary = fileDevice && rootDevice && *fileDevice == *rootDevice;
        if (loc.sameVolumeAsLibrary)
        {
            loc.storageKind = loc.libraryStorage;
            loc.storageEvidence = "on its library's volume";
        }
        else
        {
            const std::uint64_t key = fileDevice.value_or (0);
            auto it = otherVolumes.find (key);
            if (it == otherVolumes.end() || ! fileDevice)
            {
                const auto canon = fs::canonical (file, ec);
                it = otherVolumes.insert_or_assign (key, platform::volumeForPath (ec ? file : canon)).first;
            }
            loc.storageKind = it->second.storageKind;
            loc.storageEvidence = "on another volume than its library's folder (reached through a folder link or Finder alias): " + it->second.storageEvidence;
        }
        out[id] = loc;
    }
    return out;
}

// ---- library management (SV-R19) ---------------------------------------------------------------------
static void requireLibrary (db::Database& db, std::int64_t id)
{
    if (db.scalarInt ("SELECT count(*) FROM libraries WHERE id = " + std::to_string (id)) == 0)
        throw db::Error ("no library with id " + std::to_string (id));
}

void renameLibrary (db::Database& db, std::int64_t id, const std::string& nameIn)
{
    requireLibrary (db, id);
    std::string name = nameIn;
    while (! name.empty() && std::isspace ((unsigned char) name.back())) name.pop_back();
    while (! name.empty() && std::isspace ((unsigned char) name.front())) name.erase (name.begin());
    if (name.empty()) throw db::Error ("a library needs a name");
    db::Transaction t (db);
    db.prepare ("UPDATE libraries SET name = ?2 WHERE id = ?1").bind (1, id).bind (2, name).exec();
    db.prepare ("UPDATE folders SET name = ?2 WHERE library_id = ?1 AND depth = 0").bind (1, id).bind (2, name).exec();
    t.commit();
}

void setLibraryEnabled (db::Database& db, std::int64_t id, bool enabled)
{
    requireLibrary (db, id);
    db.prepare ("UPDATE libraries SET enabled = ?2 WHERE id = ?1").bind (1, id).bind (2, enabled ? 1 : 0).exec();
}

int reclassifyContent (db::Database& db, std::int64_t libraryId, bool c4IsMiddleC)
{
    MetadataFilter f;
    f.libraryId = libraryId;
    f.force = true;
    f.skipDisabled = false;
    return (int) updateMetadata (db, f, c4IsMiddleC);
}

void setLibraryPurpose (db::Database& db, std::int64_t id, const std::string& purpose, bool c4IsMiddleC, bool reclassifyNow)
{
    requireLibrary (db, id);
    if (purpose != "samples" && purpose != "reference" && purpose != "mixed") throw db::Error ("unknown library purpose: " + purpose);
    db::Transaction t (db);
    db.prepare ("UPDATE libraries SET purpose = ?2 WHERE id = ?1").bind (1, id).bind (2, purpose).exec();
    // The content type depends on the purpose: mark it outdated, so the next metadata pass (or the
    // one below) reclassifies every file of the library without decoding.
    db.prepare ("DELETE FROM analysis_stages WHERE stage = 'content_type' AND sample_id IN (SELECT id FROM sample_files WHERE library_id = ?1)").bind (1, id).exec();
    t.commit();
    if (reclassifyNow) reclassifyContent (db, id, c4IsMiddleC);
}

LibraryImpact libraryImpact (db::Database& db, std::int64_t id)
{
    requireLibrary (db, id);
    LibraryImpact m;
    const std::string lib = std::to_string (id);
    const std::string in = "(SELECT id FROM sample_files WHERE library_id = " + lib + ")";
    m.samples = db.scalarInt ("SELECT count(*) FROM sample_files WHERE library_id = " + lib);
    m.collectionItems = db.scalarInt ("SELECT count(*) FROM collection_items WHERE sample_id IN " + in
                                      + " OR virtual_id IN (SELECT id FROM virtual_samples WHERE source_sample_id IN " + in + ")");
    m.virtualSamples = db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE source_sample_id IN " + in);
    m.exportRecords = db.scalarInt ("SELECT count(*) FROM export_items WHERE sample_id IN " + in)
                    + db.scalarInt ("SELECT count(*) FROM file_operations WHERE sample_id IN " + in);
    m.userEdited = db.scalarInt ("SELECT count(DISTINCT sample_id) FROM sample_attributes WHERE source IN ('user_confirmed','user_override') AND sample_id IN " + in)
                 + db.scalarInt ("SELECT count(*) FROM sample_user WHERE sample_id IN " + in
                                 + " AND (rating > 0 OR favourite = 1 OR (notes IS NOT NULL AND notes <> ''))");
    return m;
}

void removeLibrary (db::Database& db, std::int64_t id, const std::filesystem::path& backupFirst)
{
    const auto m = libraryImpact (db, id);
    if (m.collectionItems > 0 || m.virtualSamples > 0 || m.exportRecords > 0)
        throw db::Error ("this library is still referenced by " + std::to_string (m.collectionItems) + " collection items, "
                         + std::to_string (m.virtualSamples) + " virtual samples and " + std::to_string (m.exportRecords)
                         + " export or file-operation records; disable it instead, or remove those references first");
    // A copy of the catalogue first, so a removal can be undone by restoring it (SV-R19). If the copy
    // fails, nothing is removed.
    if (! backupFirst.empty())
    {
        std::filesystem::create_directories (backupFirst.parent_path());
        db.backupTo (backupFirst);
    }
    // Only the index is removed. No file on disk is touched (I-1).
    db::Transaction t (db);
    db::keepIdsBack (db, db::KeptIds::samples);     // SV-ENG-005: no later file gets the id of one removed here
    db.prepare ("DELETE FROM sample_files WHERE library_id = ?1").bind (1, id).exec();     // features, evidence, tags cascade
    db.prepare ("DELETE FROM libraries WHERE id = ?1").bind (1, id).exec();                // folders, scan jobs cascade
    t.commit();
}

RelocationCheck relocateLibrary (db::Database& db, std::int64_t id, const fs::path& newRootIn, bool apply)
{
    requireLibrary (db, id);
    std::error_code ec;
    if (! fs::is_directory (newRootIn, ec)) throw db::Error ("not a folder: " + pathToUtf8 (newRootIn));
    const fs::path root = fs::canonical (newRootIn, ec);
    RelocationCheck c;
    // How many of the library's files are at the same relative paths under the new folder. A file
    // found through a Finder alias or folder link (SV-R44) counts when the outermost alias or link it
    // was found through is there: it moves with the folder, while its target stays where it is.
    std::vector<std::string> linkRels;
    { auto ks = db.prepare ("SELECT item_rel FROM library_links WHERE library_id = ?1 ORDER BY length(item_rel)"); ks.bind (1, id); while (ks.step()) linkRels.push_back (ks.text (0)); }
    auto st = db.prepare ("SELECT rel_path FROM sample_files WHERE library_id = ?1 ORDER BY random() LIMIT 200");
    st.bind (1, id);
    while (st.step())
    {
        ++c.checked;
        const std::string rel = st.text (0);
        std::string outer;
        for (const auto& k : linkRels)
            if (rel == k || (rel.size() > k.size() && rel.compare (0, k.size(), k) == 0 && rel[k.size()] == '/')) { outer = k; break; }
        if (! outer.empty()) { if (fs::exists (fs::symlink_status (root / utf8ToPath (outer), ec))) ++c.found; }
        else if (fs::is_regular_file (root / utf8ToPath (rel), ec)) ++c.found;
    }
    if (! apply) return c;
    if (c.checked > 0 && c.found * 2 < c.checked)
        throw db::Error ("only " + std::to_string (c.found) + " of " + std::to_string (c.checked) + " sampled files are in \"" + pathToUtf8 (root)
                         + "\"; this does not look like the same library");
    auto [vol, rel] = locate (root);
    db::Transaction t (db);
    const std::int64_t volumeId = upsertVolume (db, vol);
    checkNoOverlap (db, volumeId, rel, root, id);
    db.prepare ("UPDATE libraries SET volume_id = ?2, root_rel_path = ?3, state = 'online' WHERE id = ?1").bind (1, id).bind (2, volumeId).bind (3, rel).exec();
    t.commit();
    c.applied = true;
    return c;
}

void setUserContentType (db::Database& db, std::int64_t sampleId, std::optional<std::string> type, bool c4IsMiddleC)
{
    static const char* valid[] = { "one_shot", "break", "loop", "multisample", "track", "dj_mix", "long_recording", "unknown" };
    if (type && std::find (std::begin (valid), std::end (valid), *type) == std::end (valid)) throw db::Error ("unknown content type: " + *type);
    db.prepare ("UPDATE sample_files SET content_type_user = ?2 WHERE id = ?1").bind (1, sampleId).bindOpt (2, type).exec();
    // Labels follow the type at once (a track marked as a loop gets its name's labels back, and the
    // reverse), not at the next scan.
    MetadataFilter f;
    f.sampleId = sampleId;
    f.force = true;
    f.skipDisabled = false;
    updateMetadata (db, f, c4IsMiddleC);
}

} // namespace sv::library

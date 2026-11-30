#include "sv/library/Library.h"
#include <algorithm>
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

std::vector<LibraryRow> listLibraries (db::Database& db)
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

namespace {
/** Re-classifies analysed files (all, one library, or one sample) and re-resolves labels for any
    whose effective type (yours, else the automatic one) moved between music and sample. */
int reclassifyWhere (db::Database& db, std::int64_t libraryId, std::int64_t sampleId, bool forceResolve, bool c4IsMiddleC)
{
    const auto vocab = Vocabulary::load (db);
    auto st = db.prepare ("SELECT s.id, s.filename, s.rel_path, s.duration_ms, l.purpose,"
                          " (s.embedded_root_midi IS NOT NULL OR s.embedded_bpm IS NOT NULL OR s.embedded_loop IS NOT NULL),"
                          " COALESCE(s.content_type, ''), s.embedded_root_midi, s.embedded_bpm,"
                          " f.pitch_gate, f.detected_midi, f.f0_hz, f.f0_confidence, COALESCE(s.content_type_user, '')"
                          " FROM sample_files s JOIN libraries l ON l.id = s.library_id LEFT JOIN sample_features f ON f.sample_id = s.id"
                          " WHERE s.status = 'analysed' AND (?1 = 0 OR s.library_id = ?1) AND (?2 = 0 OR s.id = ?2)");
    st.bind (1, libraryId).bind (2, sampleId);
    struct Row
    {
        std::int64_t id; ContentTypeResult r; std::string effective; bool musicChanged; ParsedName parsed;
        audio::AudioInfo info; analysis::Features features;
    };
    std::vector<Row> rows;
    while (st.step())
    {
        const std::string filename = st.text (1), rel = st.text (2);
        const auto dot = filename.rfind ('.');
        const std::string stem = dot == std::string::npos ? filename : filename.substr (0, dot);
        const std::string folderRel = rel.find ('/') == std::string::npos ? std::string() : rel.substr (0, rel.rfind ('/'));
        const auto folders = folderRel.empty() ? std::vector<std::string>() : split (folderRel, '/');
        Row row { st.int64 (0), {}, {}, false, parseName (vocab, stem, folders), {}, {} };
        row.r = classifyContent ({ stem, &folders, st.isNull (3) ? -1.0 : (double) st.int64 (3), st.text (4), &row.parsed, st.int32 (5) != 0 });
        const std::string user = st.text (13);
        row.effective = user.empty() ? row.r.type : user;
        const std::string before = user.empty() ? st.text (6) : user;
        // Labels depend on whether the file is music; re-resolve only when that changed.
        row.musicChanged = forceResolve || isMusicContent (row.effective) != isMusicContent (before);
        if (row.musicChanged)
        {
            if (! st.isNull (7)) row.info.embeddedRootMidi = st.int32 (7);
            if (! st.isNull (8)) row.info.embeddedBpm = st.real (8);
            row.features.pitchGate = st.isNull (9) ? std::string() : st.text (9);
            if (! st.isNull (10)) row.features.detectedMidi = st.real (10);
            if (! st.isNull (11)) row.features.f0Hz = st.real (11);
            if (! st.isNull (12)) row.features.f0Confidence = st.real (12);
        }
        rows.push_back (std::move (row));
    }
    db::Transaction t (db);
    auto up = db.prepare ("UPDATE sample_files SET content_type = ?2, content_type_confidence = ?3, content_type_reason = ?4 WHERE id = ?1");
    int changed = 0;
    for (auto& r : rows)
    {
        up.bind (1, r.id).bind (2, r.r.type).bind (3, r.r.confidence).bind (4, r.r.reason).exec();
        if (r.musicChanged)
        {
            ResolveInput in { r.id, &r.parsed, &r.info, &r.features, c4IsMiddleC, r.effective };
            resolveSample (db, in);
            refreshSearchText (db, r.id);
            ++changed;
        }
    }
    t.commit();
    return changed;
}
} // namespace

int reclassifyContent (db::Database& db, std::int64_t libraryId, bool c4IsMiddleC)
{
    return reclassifyWhere (db, libraryId, 0, false, c4IsMiddleC);
}

void setLibraryPurpose (db::Database& db, std::int64_t id, const std::string& purpose, bool c4IsMiddleC)
{
    requireLibrary (db, id);
    if (purpose != "samples" && purpose != "reference" && purpose != "mixed") throw db::Error ("unknown library purpose: " + purpose);
    db.prepare ("UPDATE libraries SET purpose = ?2 WHERE id = ?1").bind (1, id).bind (2, purpose).exec();
    reclassifyContent (db, id, c4IsMiddleC);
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
    // How many of the library's files are at the same relative paths under the new folder.
    auto st = db.prepare ("SELECT rel_path FROM sample_files WHERE library_id = ?1 ORDER BY random() LIMIT 200");
    st.bind (1, id);
    while (st.step()) { ++c.checked; if (fs::is_regular_file (root / utf8ToPath (st.text (0)), ec)) ++c.found; }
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
    auto before = db.prepare ("SELECT COALESCE(content_type_user, content_type, '') FROM sample_files WHERE id = ?1");
    before.bind (1, sampleId);
    const std::string old = before.step() ? before.text (0) : std::string();
    db.prepare ("UPDATE sample_files SET content_type_user = ?2 WHERE id = ?1").bind (1, sampleId).bindOpt (2, type).exec();
    // Marking a track as a sample (or the reverse) brings back or removes its instrument labels now,
    // not at the next scan.
    auto after = db.prepare ("SELECT COALESCE(content_type_user, content_type, '') FROM sample_files WHERE id = ?1");
    after.bind (1, sampleId);
    const std::string now = after.step() ? after.text (0) : std::string();
    if (isMusicContent (old) != isMusicContent (now)) reclassifyWhere (db, 0, sampleId, true, c4IsMiddleC);
}

} // namespace sv::library

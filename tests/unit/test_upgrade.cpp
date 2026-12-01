// Round 4: upgrading a library made by an earlier build (SV-R13 reopened, SV-R14, SV-R16, SV-R22).
// The starting point is a database written by the first test build's own code (commit 85407a4;
// tests/fixtures/legacy, made by tools/repro/make_legacy_fixture.sh), not a new database: the
// defect only existed in upgraded libraries.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/library/Edits.h"
#include "sv/core/Hash.h"
#include "sv/library/Stages.h"
#include "sv/search/Search.h"
#include <map>
#include <iterator>
#include <fstream>

using namespace svtest;
namespace lib = sv::library;

namespace {

/** This build's schema version (the last migration). */
int currentSchema() { return sv::db::builtinMigrations().back().version; }

// The same list as tools/repro/legacy_fixture_85407a4.cpp (paths and lengths matter; the audio is
// regenerated here and the database is told the files are unchanged).
struct LegacyFile { const char* rel; double freq, seconds; };
const LegacyFile kLegacyFiles[] = {
    { "Reference/Nachtbraker - Woke EP/Nachtbraker - Woke.wav", 110, 307.25 },
    { "Reference/Randall - II Worlds EP/Randall - II Worlds.wav", 130, 330 },
    { "Reference/Tango/Future Followers EP (1995)/02 Tango - Future Followers.wav", 150, 410 },
    { "Reference/Wild Rythems - The Realm (Vinyl)/Wild Rythems - The Realm.wav", 170, 300 },
    { "Reference/DJ Nut Nut/DJ Nut Nut - Special Dedication.wav", 190, 320 },
    { "Reference/Bass Patrol/Bass Patrol - Where the Freak At.wav", 210, 290 },
    { "Reference/Boymerang/Boymerang - Soul Beat Runna.wav", 230, 380 },
    { "Samples/Bass/Reese/Dark_Reese_Bass_F#_174.wav", 46.25, 1.0 },
    { "Samples/Keys/Rhodes_EP_C3.wav", 130.81, 2.0 },
    { "Samples/Drums/Kicks/Kick_Punchy_01.wav", 55, 0.3 },
};
const char* kTracks[] = { "Nachtbraker - Woke.wav", "Randall - II Worlds.wav", "02 Tango - Future Followers.wav", "Wild Rythems - The Realm.wav",
                          "DJ Nut Nut - Special Dedication.wav", "Bass Patrol - Where the Freak At.wav", "Boymerang - Soul Beat Runna.wav" };

struct Legacy
{
    TempDir dir;
    fs::path root, dbFile;
    std::unique_ptr<sv::db::Database> db;
    std::int64_t libraryId = 0;

    /** Copies the fixture, regenerates its audio, upgrades the database, points the library at the
        new folder and records the files as unchanged (as on the owner's Mac). */
    explicit Legacy (const char* fixture = "library-85407a4.sqlite", bool addUserData = false)
    {
        root = dir.path / "Library";
        for (const auto& f : kLegacyFiles) writeWav (root / f.rel, sine (f.freq, 0.3, f.seconds, 4000), 4000, 1);
        const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
        fs::create_directories (root / "Reference" / "Broken");
        fs::copy_file (enc / "tone440.mp3", root / "Reference" / "Broken" / "Artist - Mixtape Side A.wav");
        {
            std::ifstream in (enc / "tone440.mp3", std::ios::binary);
            std::string b ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            std::ofstream o (root / "Reference" / "Broken" / "Artist - Cut Short.mp3", std::ios::binary);
            o.write (b.data(), (std::streamsize) (b.size() / 40));
        }
        dbFile = dir.path / "library.sqlite";
        fs::copy_file (sourceDir() / "tests" / "fixtures" / "legacy" / fixture, dbFile);
        if (addUserData)   // the same user data the schema 3 and 4 fixtures were given (schema 2 SQL)
        {
            auto raw = sv::db::Database::open (dbFile);
            std::ifstream in (sourceDir() / "tools" / "repro" / "fixture_user_data.sql");
            raw->exec (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
        }
        db = sv::db::openLibraryDatabase (dbFile);                      // the migrations the fixture lacks
        libraryId = db->scalarInt ("SELECT id FROM libraries");
        lib::relocateLibrary (*db, libraryId, root, true);
        auto st = db->prepare ("SELECT id, rel_path FROM sample_files");
        std::vector<std::pair<std::int64_t, std::string>> rows;
        while (st.step()) rows.emplace_back (st.int64 (0), st.text (1));
        for (auto& [id, rel] : rows)
        {
            const auto p = root / sv::utf8ToPath (rel);
            db->prepare ("UPDATE sample_files SET size_bytes = ?2, mtime_ns = ?3 WHERE id = ?1")
                .bind (1, id).bind (2, (std::int64_t) fs::file_size (p)).bind (3, (std::int64_t) fs::last_write_time (p).time_since_epoch().count()).exec();
        }
    }
    std::int64_t id (const std::string& filename)
    {
        auto st = db->prepare ("SELECT id FROM sample_files WHERE filename = ?1");
        st.bind (1, filename);
        return st.step() ? st.int64 (0) : 0;
    }
    std::int64_t activeCategories (std::int64_t sample)
    {
        auto st = db->prepare ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = ?1 AND t.kind = 'category' AND l.state = 'active'");
        st.bind (1, sample);
        return st.step() ? st.int64 (0) : 0;
    }
    lib::StageState stage (std::int64_t sample, const std::string& name, std::int64_t scanning = -1)
    {
        for (auto& s : lib::stageStatuses (*db, sample, scanning)) if (s.stage == name) return s.state;
        return lib::StageState::notApplicable;
    }
};

} // namespace

TEST_CASE ("Upgrading a library made by the first test build removes stale classifications and keeps user edits (SV-R13, SV-R22)", "[upgrade][library]")
{
    Legacy L;
    const auto nacht = L.id ("Nachtbraker - Woke.wav"), wild = L.id ("Wild Rythems - The Realm.wav"), reese = L.id ("Dark_Reese_Bass_F#_174.wav"),
               rhodes = L.id ("Rhodes_EP_C3.wav");
    REQUIRE (nacht > 0);

    // The defect as the owner saw it: folder-derived "Electric piano" (49 %) from name-parser/1.0.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (nacht)
                            + " AND t.slug = 'instrument.epiano' AND l.source = 'folder' AND l.state = 'active'") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM assertions WHERE producer = 'name-parser/1.0' AND superseded_at IS NULL") > 0);

    // After the upgrade, before anything is redone, older results are reported as such (SV-R16):
    // not "complete" because the file is marked analysed.
    CHECK (L.stage (nacht, "clipping") == lib::StageState::outdated);
    CHECK (L.stage (nacht, "clipping", 0) == lib::StageState::queued);          // while a scan of all libraries runs
    CHECK (L.stage (nacht, "content_type") == lib::StageState::notAnalysed);
    CHECK (L.stage (nacht, "pitch") == lib::StageState::complete);              // the pitch algorithm did not change
    CHECK (L.stage (L.id ("Artist - Cut Short.mp3"), "decode") == lib::StageState::outdated);   // a 'decode_open' from the first build
    CHECK (lib::outdatedMetadataCount (*L.db) == 12);

    // Metadata only: no audio decoded.
    const auto updated = lib::updateMetadata (*L.db, {}, false);
    CHECK (updated == 12);
    CHECK (lib::outdatedMetadataCount (*L.db) == 0);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM assertions WHERE producer = 'name-parser/1.0' AND superseded_at IS NULL") == 0);
    for (auto* t : kTracks)
    {
        INFO (t);
        CHECK (L.db->scalarText ("SELECT COALESCE(content_type_user, content_type) FROM sample_files WHERE id = " + std::to_string (L.id (t))) == "track");
        if (std::string (t) != "Wild Rythems - The Realm.wav") CHECK (L.activeCategories (L.id (t)) == 0);
    }
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE source = 'folder' AND taxon_id = (SELECT id FROM taxonomy WHERE slug = 'instrument.epiano')") == 0);

    // User edits made in the first build survive: a confirmed category (even on a track), a locked
    // root note, a rating and notes, a rejected label.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (wild)
                            + " AND t.slug = 'fx.texture' AND l.source = 'user_override' AND l.state = 'active' AND l.is_primary = 1") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = " + std::to_string (reese) + " AND attr_key = 'root_note' AND value_num = 30 AND locked = 1") == 1);
    CHECK (L.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (nacht)) == 5);
    CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = " + std::to_string (nacht)) == "play out at 174");
    CHECK (L.db->scalarText ("SELECT state FROM sample_labels WHERE sample_id = " + std::to_string (rhodes)
                             + " AND taxon_id = (SELECT id FROM taxonomy WHERE slug = 'instrument.epiano')") == "rejected");
    // Samples keep their labels.
    CHECK (L.activeCategories (reese) >= 1);
    CHECK (L.activeCategories (L.id ("Kick_Punchy_01.wav")) >= 1);

    // Ordinary searches leave the tracks out; "tracks" finds them.
    const auto vocab = lib::Vocabulary::load (*L.db);
    sv::search::Engine e (*L.db, vocab);
    for (auto* q : { "piano", "bass", "drum", "texture", "top" })
        for (auto& r : e.run (sv::search::parseQueryText (vocab, q).query))
        {
            INFO (q << " -> " << r.filename);
            CHECK (r.contentType != "track");
        }
    CHECK (e.count (sv::search::parseQueryText (vocab, "tracks").query) == 7);
    CHECK (e.count (sv::search::parseQueryText (vocab, "reese").query) >= 1);

    // SV-R20: browsing the library, a file whose length is not established reports -1 (shown as
    // "unreadable" or "pending"), never 0; measured files report their length.
    sv::search::Query browse;
    browse.libraryId = L.libraryId;
    bool sawUnreadable = false;
    for (auto& r : e.run (browse))
    {
        INFO (r.filename);
        if (r.filename == "Artist - Cut Short.mp3") { sawUnreadable = true; CHECK (r.durationMs == -1); CHECK (r.status == "corrupt"); }
        else if (r.status == "analysed") CHECK (r.durationMs > 0);
    }
    CHECK (sawUnreadable);
}

TEST_CASE ("An interrupted reclassification resumes, and measurements are redone only where their version changed (SV-R22, SV-R16, SV-R14)", "[upgrade][library][scan]")
{
    Legacy L;
    // An interrupted reclassification: one file done, then a run cancelled before it starts; the
    // next run does exactly the rest (stage versions are written with each file's labels).
    std::atomic<bool> cancel { false };
    std::atomic<std::int64_t> done { 0 }, total { 0 };
    lib::MetadataFilter first;
    first.sampleId = L.id ("Nachtbraker - Woke.wav");                        // a partial run: one file
    CHECK (lib::updateMetadata (*L.db, first, false, &cancel, &done, &total) == 1);
    CHECK (lib::outdatedMetadataCount (*L.db) == 11);
    cancel = true;
    CHECK (lib::updateMetadata (*L.db, {}, false, &cancel, &done, &total) == 0);   // cancelled before it starts
    CHECK (lib::outdatedMetadataCount (*L.db) == 11);
    CHECK (lib::updateMetadata (*L.db, {}, false) == 11);                    // resumes with the rest
    CHECK (lib::outdatedMetadataCount (*L.db) == 0);
    CHECK (lib::updateMetadata (*L.db, {}, false) == 0);                     // nothing left to do

    // The files are unchanged on disk, but their measurements are from features/1.0.0: a scan
    // re-measures them (it does not skip them as current) and retries the old failures.
    const auto outdated = lib::outdatedMeasurementCount (*L.db, true);
    CHECK (outdated == 12);
    lib::ScanOptions o; o.threads = 2; o.peaksDatabase = L.dir.path / "peaks.sqlite";
    {
        lib::Scanner s (L.dbFile, o);
        s.start(); s.wait();
        CHECK (s.lastError().empty());
        CHECK (s.progress().remeasured.load() == 10);                        // the 10 analysed files; the 2 failures are retried too
        CHECK (s.progress().metadataTotal.load() == 0);                      // classifications already current
    }
    CHECK (lib::outdatedMeasurementCount (*L.db, true) == 0);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_features f JOIN sample_files s ON s.id = f.sample_id WHERE s.status = 'analysed' AND f.clip_status IS NULL") == 0);
    CHECK (L.stage (L.id ("Nachtbraker - Woke.wav"), "clipping") == lib::StageState::complete);
    // SV-R14: the first build's 'decode_open' errors are gone. The MP3 inside a .wav now decodes;
    // the cut-short MP3 fails with a precise reason and the decoders that were tried.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_files WHERE error_code = 'decode_open'") == 0);
    CHECK (L.db->scalarText ("SELECT status FROM sample_files WHERE filename = 'Artist - Mixtape Side A.wav'") == "analysed");
    CHECK (L.db->scalarText ("SELECT status FROM sample_files WHERE filename = 'Artist - Cut Short.mp3'") == "corrupt");
    const auto detail = L.db->scalarText ("SELECT detail FROM analysis_stages WHERE stage = 'decode' AND sample_id = " + std::to_string (L.id ("Artist - Cut Short.mp3")));
    CHECK (detail.find ("tried:") != std::string::npos);
    CHECK (L.stage (L.id ("Artist - Cut Short.mp3"), "decode") == lib::StageState::failed);
    CHECK (L.stage (L.id ("Artist - Cut Short.mp3"), "clipping") == lib::StageState::failed);
    // Tracks still have no instrument labels after the full re-analysis.
    for (auto* t : kTracks) if (std::string (t) != "Wild Rythems - The Realm.wav") CHECK (L.activeCategories (L.id (t)) == 0);

    // A second scan finds everything current. Round 5 (SV-R25): the failure is not decoded again
    // either, because it is unchanged and failed with this build's decoders.
    {
        lib::Scanner s (L.dbFile, o);
        s.start(); s.wait();
        CHECK (s.progress().remeasured.load() == 0);
        CHECK (s.progress().skipped.load() == 12);
        CHECK (s.progress().failedUnchanged.load() == 1);
        CHECK (s.progress().failed.load() == 0);
    }

    // A scan cancelled part-way leaves consistent data; the next scan completes it.
    L.db->exec ("DELETE FROM analysis_stages WHERE stage = 'clipping'");
    {
        lib::ScanOptions one = o; one.threads = 1;
        lib::Scanner s (L.dbFile, one);
        s.start();
        s.cancel();
        s.wait();
    }
    CHECK (L.db->checkIntegrity (false).ok);
    { lib::Scanner s (L.dbFile, o); s.start(); s.wait(); }
    CHECK (lib::outdatedMeasurementCount (*L.db, true) == 0);
}

// Round 5: the owner's library is at schema 4, written by the round 4 build (aa4cf52). The fixture
// is the first build's database upgraded and fully scanned by aa4cf52's own code
// (tools/repro/make_schema4_fixture.sh). Opening it with this build must add migration 0005 with a
// backup, keep every user value, and leave nothing to re-analyse: no stage version changed in round
// 5, so no full rescan of the owner's library is needed.
TEST_CASE ("A schema 4 library from the round 4 build opens at the current schema, keeps user data and needs no re-analysis (round 5)", "[upgrade][library][scan]")
{
    {
        // The fixture really is schema 4 from aa4cf52.
        auto raw = sv::db::Database::open (sourceDir() / "tests" / "fixtures" / "legacy" / "library-aa4cf52-schema4.sqlite", sv::db::Database::Mode::readOnly);
        REQUIRE (raw->scalarInt ("SELECT max(version) FROM schema_migrations") == 4);
    }
    Legacy L ("library-aa4cf52-schema4.sqlite");
    CHECK (L.db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE name = 'warning_acknowledgements'") == 1);
    // A backup is written before migrating.
    CHECK (fs::exists (L.dir.path / "backups"));
    CHECK_FALSE (fs::is_empty (L.dir.path / "backups"));

    // User data as the round 4 build left it: a locked root note of your own, a rating and a note,
    // a label you rejected and a category you confirmed.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1 AND value_num = 30") == 1);
    CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
    CHECK (L.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = 6") == 5);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'rejected' AND source = 'user_override'") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'active' AND source = 'user_override'") == 1);

    // No measurement is outdated, so nothing is decoded again. Round 6 changed the content-type
    // rules (content-type/2.1: sample evidence in reference libraries, acapellas and stems), so the
    // classification-only metadata pass runs once: names, folders and types, no decoding.
    CHECK (lib::outdatedMeasurementCount (*L.db, true) == 0);
    const auto outdatedTypes = lib::outdatedMetadataCount (*L.db);
    CHECK (outdatedTypes == L.db->scalarInt ("SELECT count(*) FROM sample_files WHERE status <> 'missing'"));   // every file, once
    {
        lib::ScanOptions o; o.threads = 2;
        lib::Scanner s (L.dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().remeasured.load() == 0);
        CHECK (s.progress().metadataTotal.load() == outdatedTypes);
        CHECK (s.progress().failedUnchanged.load() == 1);                // the cut-short MP3: not decoded again (SV-R25)
        CHECK (s.progress().failed.load() == 0);
    }
    CHECK (lib::outdatedMetadataCount (*L.db) == 0);
    // The user values survive the scan as well.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1 AND value_num = 30") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'rejected' AND source = 'user_override'") == 1);
}

// Final Phase 1 corrective cycle: the owner's library is at schema 5, written by the acceptance build
// c7b7b5f7. The fixture is the first build's database upgraded and scanned by c7b7b5f7's own svault,
// with the kinds of user data only schema 5 holds (cleared category and root note, acknowledgement
// history, a content type set by you; tools/repro/fixture_user_data_schema5.sql). Opening it must add
// migration 0006 with a backup, keep all of it, and need no re-analysis: the waveform levels are made
// on demand and no measurement version changed; only the classification pass runs (SV-R33, SV-R34).
TEST_CASE ("A schema 5 library from the acceptance build opens at the current schema, keeps cleared fields and acknowledgement history, and needs no re-analysis", "[upgrade][library][scan]")
{
    {
        auto raw = sv::db::Database::open (sourceDir() / "tests" / "fixtures" / "legacy" / "library-c7b7b5f-schema5.sqlite", sv::db::Database::Mode::readOnly);
        REQUIRE (raw->scalarInt ("SELECT max(version) FROM schema_migrations") == 5);
    }
    Legacy L ("library-c7b7b5f-schema5.sqlite");
    CHECK (L.db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
    CHECK_FALSE (fs::is_empty (L.dir.path / "backups"));
    CHECK (L.db->scalarInt ("SELECT count(*) FROM attribute_defs WHERE key = 'pitch_class'") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM volumes WHERE storage_kind IN ('internal','external','network','unknown')")
           == L.db->scalarInt ("SELECT count(*) FROM volumes"));
    auto userData = [&]
    {
        CHECK (lib::categoryClearedByUser (*L.db, 3));
        CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = 3 AND l.state = 'active' AND t.kind = 'category'") == 0);
        CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = 2 AND attr_key = 'root_note' AND value_state = 'not_applicable' AND source = 'user_override'") == 1);
        CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1 AND value_num = 30") == 1);
        CHECK (L.db->scalarText ("SELECT content_type_user FROM sample_files WHERE id = 12") == "loop");
        const auto history = lib::acknowledgementHistory (*L.db, 1);
        CHECK (history.size() == 2);
        CHECK (L.db->scalarInt ("SELECT count(*) FROM warning_acknowledgements WHERE sample_id = 1 AND ended_at IS NULL AND verdict = 'intentional'") == 1);
        CHECK (L.db->scalarInt ("SELECT count(*) FROM warning_acknowledgements WHERE sample_id = 1 AND end_reason = 'replaced'") == 1);
        CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
        CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
    };
    userData();
    CHECK (lib::outdatedMeasurementCount (*L.db, true) == 0);
    const auto outdated = lib::outdatedMetadataCount (*L.db);
    CHECK (outdated == L.db->scalarInt ("SELECT count(*) FROM sample_files WHERE status <> 'missing'"));   // the classification pass, once
    {
        lib::ScanOptions o; o.threads = 2; o.peaksDatabase = L.dir.path / "peaks.sqlite";
        lib::Scanner s (L.dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().remeasured.load() == 0);
        CHECK (s.progress().metadataTotal.load() == outdated);
        CHECK (s.progress().failed.load() == 0);
    }
    CHECK (lib::outdatedMetadataCount (*L.db) == 0);
    userData();
    // The acknowledged finding still matches, so it does not need review.
    CHECK (L.db->scalarInt ("SELECT count(*) FROM warning_acknowledgement_state WHERE sample_id = 1 AND review_reason IS NULL") == 1);
    // SV-R34 on real upgraded data: "Dark_Reese_Bass_F#_174" has no octave in its name. Its root note
    // is yours (locked), so it is not touched; its pitch class is F# from the name and the measurement.
    CHECK (L.db->scalarInt ("SELECT value_num FROM sample_attributes WHERE sample_id = 1 AND attr_key = 'pitch_class'") == 6);
}

// Round 10: the owner's library is at schema 6, written by build 8a1adc45b0ef. The fixture is the
// schema 5 fixture upgraded and scanned by 8a1adc45b0ef's own svault (so it carries the schema 5 user
// data), with its volume row put in the state the SV-R38 follow-up points to: recorded under an
// identity that no mount point reports again, storage 'unknown' (tools/repro/fixture_user_data_schema6.sql,
// a constructed state, not owner data). Opening it must add migration 0007 with a backup and keep
// everything; the next scan must record the folder walk and identify the storage from the library's
// own folder, with the identity mismatch stated in the evidence, never guessing.
TEST_CASE ("A schema 6 library from build 8a1adc45b0ef opens at the current schema, keeps its user data, records the folder walk and identifies its storage (round 10)", "[upgrade][library][scan][storage]")
{
    {
        auto raw = sv::db::Database::open (sourceDir() / "tests" / "fixtures" / "legacy" / "library-8a1adc4-schema6.sqlite", sv::db::Database::Mode::readOnly);
        REQUIRE (raw->scalarInt ("SELECT max(version) FROM schema_migrations") == 6);
        REQUIRE (raw->scalarInt ("SELECT count(*) FROM volumes WHERE storage_kind = 'unknown' AND volume_uuid LIKE 'FIXTURE-%'") == 1);
    }
    Legacy L ("library-8a1adc4-schema6.sqlite");
    CHECK (L.db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
    bool backedUp = false;
    for (auto& e : fs::directory_iterator (L.dir.path / "backups"))
        backedUp = backedUp || e.path().filename().string().find ("-v6-") != std::string::npos;
    CHECK (backedUp);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM pragma_table_info('scan_jobs') WHERE name = 'discovery_json'") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM scan_jobs WHERE discovery_json IS NOT NULL") == 0);   // earlier scans have no record

    // The test moved the library to a new folder; put it back on the volume row the fixture recorded,
    // at the same place, as on the owner's Mac (a library in the home folder on the Data volume).
    const auto recorded = std::to_string (L.db->scalarInt ("SELECT id FROM volumes WHERE volume_uuid LIKE 'FIXTURE-%'"));
    L.db->exec ("UPDATE volumes SET last_mount_path = (SELECT v.last_mount_path FROM volumes v JOIN libraries l ON l.volume_id = v.id) WHERE id = " + recorded);
    L.db->exec ("UPDATE libraries SET volume_id = " + recorded);
    REQUIRE (L.db->scalarText ("SELECT storage_kind FROM volumes WHERE id = " + recorded) == "unknown");
    {
        lib::ScanOptions o; o.threads = 2; o.peaksDatabase = L.dir.path / "peaks.sqlite";
        lib::Scanner s (L.dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().remeasured.load() == 0);
        CHECK (s.progress().failed.load() == 0);
        CHECK (s.warnings().empty());
    }
    // SV-R38 follow-up: identified from the library's own folder, with what the system said.
    CHECK (L.db->scalarText ("SELECT state FROM volumes WHERE id = " + recorded) == "online");
    CHECK (L.db->scalarText ("SELECT storage_kind FROM volumes WHERE id = " + recorded) != "unknown");
    CHECK_FALSE (L.db->scalarText ("SELECT COALESCE(storage_evidence, '') FROM volumes WHERE id = " + recorded).empty());
#if defined(__APPLE__)
    CHECK (L.db->scalarText ("SELECT storage_kind FROM volumes WHERE id = " + recorded) == "internal");   // the test folder is on the startup disk
    CHECK (L.db->scalarText ("SELECT storage_evidence FROM volumes WHERE id = " + recorded).find ("another volume identity") != std::string::npos);
#endif
    // SV-R42: the walk is recorded, complete, and found every file.
    CHECK (L.db->scalarInt ("SELECT json_extract(discovery_json, '$.complete') FROM scan_jobs WHERE discovery_json IS NOT NULL ORDER BY id DESC LIMIT 1") == 1);
    CHECK (L.db->scalarInt ("SELECT json_extract(discovery_json, '$.audio_candidates') FROM scan_jobs WHERE discovery_json IS NOT NULL ORDER BY id DESC LIMIT 1")
           == L.db->scalarInt ("SELECT count(*) FROM sample_files"));
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    // The schema 5 user data is all still there.
    CHECK (lib::categoryClearedByUser (*L.db, 3));
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = 2 AND attr_key = 'root_note' AND value_state = 'not_applicable' AND source = 'user_override'") == 1);
    CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1 AND value_num = 30") == 1);
    CHECK (L.db->scalarText ("SELECT content_type_user FROM sample_files WHERE id = 12") == "loop");
    CHECK (lib::acknowledgementHistory (*L.db, 1).size() == 2);
    CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
    CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
}

// Round 6 (SV-R22): every released test-build schema upgrades to this build's schema keeping all user
// data, failed upgrades leave the library as it was, the backup taken before upgrading can be restored,
// and a newer library is refused without being changed.
TEST_CASE ("Libraries from every released test build upgrade with all user data kept (SV-R22, round 6)", "[upgrade][library][migration]")
{
    struct Fixture { const char* file; int schema; bool addUserData; };
    for (const auto& f : { Fixture { "library-85407a4.sqlite", 2, true }, Fixture { "library-d57332e-schema3.sqlite", 3, false },
                           Fixture { "library-aa4cf52-schema4.sqlite", 4, false }, Fixture { "library-c7b7b5f-schema5.sqlite", 5, false },
                           Fixture { "library-8a1adc4-schema6.sqlite", 6, false } })
    {
        DYNAMIC_SECTION ("schema " << f.schema << " (" << f.file << ")")
        {
            Legacy L (f.file, f.addUserData);
            CHECK (L.db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
            bool backedUp = false;
            for (auto& e : fs::directory_iterator (L.dir.path / "backups"))
                backedUp = backedUp || e.path().filename().string().find ("-v" + std::to_string (f.schema) + "-") != std::string::npos;
            CHECK (backedUp);
            // Manual metadata, ratings, notes, favourites, tags, labels you rejected or confirmed.
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1 AND value_num = 30") == 1);
            CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_user WHERE favourite = 1") == 2);
            CHECK (L.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = 1") == 4);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_tags WHERE sample_id = 1 AND source = 'user'") == 2);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'rejected' AND source = 'user_override'") == 1);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'active' AND source = 'user_override'") == 1);
            // Virtual collections: a song project with two originals and a virtual sample, its recipe.
            CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 2);
            CHECK (L.db->scalarText ("SELECT key_text FROM collection_nodes WHERE uuid = '22222222-2222-4222-8222-222222222222'") == "F minor");
            CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'original'") == 2);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual'") == 1);
            CHECK (L.db->scalarText ("SELECT r.json FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.name = 'Reese_E'") == R"({"source":1,"pitch_semitones":-2})");
            // Analysis versioning: after one scan nothing is outdated, and the user data still holds.
            {
                lib::ScanOptions o; o.threads = 2; o.peaksDatabase = L.dir.path / "peaks.sqlite";   // as the app scans
                lib::Scanner s (L.dbFile, o);
                s.start(); s.wait();
                REQUIRE (s.lastError().empty());
                if (f.schema >= 4) CHECK (s.progress().remeasured.load() == 0);   // no measurement changed since round 4
            }
            CHECK (lib::outdatedMetadataCount (*L.db) == 0);
            CHECK (lib::outdatedMeasurementCount (*L.db, true) == 0);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'root_note' AND source = 'user_override' AND locked = 1") == 1);
            // New kinds of data after the upgrade (cleared category, acknowledgement) survive a restart.
            const auto historyBefore = lib::acknowledgementHistory (*L.db, 1).size();
            CHECK (historyBefore == (f.schema >= 5 ? 2u : 0u));   // the schema 5 and 6 fixtures have a replaced and an active acknowledgement
            lib::clearUserCategory (*L.db, 3);
            lib::acknowledgeWarning (*L.db, 1, "clipping", "intentional", "clipping/2.0");
            L.db.reset();
            L.db = sv::db::openLibraryDatabase (L.dbFile);
            CHECK (lib::categoryClearedByUser (*L.db, 3));
            CHECK (lib::acknowledgementHistory (*L.db, 1).size() == historyBefore + 1);
        }
    }
}

TEST_CASE ("A failed upgrade leaves the library as it was; the backup restores; newer libraries are refused unchanged (SV-R22, round 6)", "[upgrade][migration]")
{
    TempDir dir;
    const auto src = sourceDir() / "tests" / "fixtures" / "legacy" / "library-aa4cf52-schema4.sqlite";
    const auto file = dir.path / "data" / "library.sqlite";
    fs::create_directories (file.parent_path());
    auto count = [] (const fs::path& f, const std::string& sql) { auto d = sv::db::Database::open (f, sv::db::Database::Mode::readOnly); return d->scalarInt (sql); };

    SECTION ("an upgrade that fails part-way is rolled back, and succeeds once the cause is gone")
    {
        fs::copy_file (src, file);
        // Something in the way of migration 0005 (an object it creates), as a damaged or hand-edited
        // file might have: the upgrade must fail as a whole.
        { auto raw = sv::db::Database::open (file); raw->exec ("CREATE TABLE warning_acknowledgements (x)"); }
        const auto samples = count (file, "SELECT count(*) FROM sample_files");
        CHECK_THROWS (sv::db::openLibraryDatabase (file));
        CHECK (count (file, "SELECT max(version) FROM schema_migrations") == 4);
        CHECK (count (file, "SELECT count(*) FROM sample_files") == samples);
        CHECK (count (file, "SELECT count(*) FROM collection_items") == 3);
        CHECK (count (file, "SELECT count(*) FROM pragma_table_info('scan_jobs') WHERE name = 'ended_by'") == 0);   // nothing half-applied
        CHECK_FALSE (fs::is_empty (file.parent_path() / "backups"));
        { auto raw = sv::db::Database::open (file); raw->exec ("DROP TABLE warning_acknowledgements"); }
        auto db = sv::db::openLibraryDatabase (file);
        CHECK (db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
    }

    SECTION ("the backup taken before upgrading restores the library as it was, and upgrades again")
    {
        fs::copy_file (src, file);
        { auto db = sv::db::openLibraryDatabase (file); db->exec ("DELETE FROM collection_items"); }   // a change after upgrading
        fs::path backup;
        for (auto& e : fs::directory_iterator (file.parent_path() / "backups")) backup = e.path();
        REQUIRE_FALSE (backup.empty());
        CHECK (count (backup, "SELECT max(version) FROM schema_migrations") == 4);
        fs::remove (file);
        fs::remove (fs::path (file.string() + "-wal"));
        fs::remove (fs::path (file.string() + "-shm"));
        fs::copy_file (backup, file);                                                // restore
        auto db = sv::db::openLibraryDatabase (file);
        CHECK (db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
        CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
    }

    SECTION ("a library from a newer build is refused and not changed")
    {
        fs::copy_file (src, file);
        { auto db = sv::db::openLibraryDatabase (file); }
        { auto raw = sv::db::Database::open (file); raw->exec ("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (" + std::to_string (currentSchema() + 1) + ", 'future', 'x', 'now')"); raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
        const auto before = sv::sha256Hex ([&] { std::ifstream in (file, std::ios::binary); return std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()); }());
        const auto backups = std::distance (fs::directory_iterator (file.parent_path() / "backups"), fs::directory_iterator());
        try { sv::db::openLibraryDatabase (file); FAIL ("a newer library was opened"); }
        catch (const std::exception& e) { CHECK (std::string (e.what()).find ("newer than this build") != std::string::npos); }
        const auto after = sv::sha256Hex ([&] { std::ifstream in (file, std::ios::binary); return std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()); }());
        CHECK (before == after);
        CHECK (std::distance (fs::directory_iterator (file.parent_path() / "backups"), fs::directory_iterator()) == backups);
    }
}

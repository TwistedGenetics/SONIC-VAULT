// Round 4: upgrading a library made by an earlier build (SV-R13 reopened, SV-R14, SV-R16, SV-R22).
// The starting point is a database written by the first test build's own code (commit 85407a4;
// tests/fixtures/legacy, made by tools/repro/make_legacy_fixture.sh), not a new database: the
// defect only existed in upgraded libraries.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include "sv/library/Edits.h"
#include "sv/core/Hash.h"
#include "sv/library/Stages.h"
#include "sv/search/Search.h"
#include <algorithm>
#include <map>
#include <set>
#include <iterator>
#include <fstream>
#include "FaultVfs.h"
#include <csignal>
#if ! defined(_WIN32)
 #include <sys/resource.h>
 #include <sys/stat.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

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
    TestAliases aliases;                    // SV-R44: the schema 7 fixture has a file found through a Finder alias
    fs::path root, dbFile, aliasTarget;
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
        // SV-R44 (schema 7 fixture): "Breaks alias/Apache.wav" was found through a Finder alias to a
        // folder outside the library. The alias and its target are made again here, as on the owner's Mac.
        aliasTarget = dir.path / "Elsewhere" / "Breaks";
        if (db->scalarInt ("SELECT count(*) FROM sample_files WHERE rel_path LIKE 'Breaks alias/%'") > 0)
        {
            writeWav (aliasTarget / "Apache.wav", sine (98, 0.3, 0.3, 4000), 4000, 1);
            REQUIRE (aliases.make (aliasTarget, root / "Breaks alias"));
        }
        lib::relocateLibrary (*db, libraryId, root, true);
        auto st = db->prepare ("SELECT id, rel_path FROM sample_files");
        std::vector<std::pair<std::int64_t, std::string>> rows;
        while (st.step()) rows.emplace_back (st.int64 (0), st.text (1));
        for (auto& [id, rel] : rows)
        {
            const auto p = rel.rfind ("Breaks alias/", 0) == 0 ? aliasTarget / sv::utf8ToPath (rel.substr (13)) : root / sv::utf8ToPath (rel);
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
                           Fixture { "library-8a1adc4-schema6.sqlite", 6, false }, Fixture { "library-532f7f9-schema7.sqlite", 7, false } })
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
            CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
            if (f.schema >= 7)
            {
                // SV-R44: the file found through the alias keeps its row, id and your data, and now
                // opens by the alias's target (recorded by the first scan after the upgrade).
                CHECK (L.db->scalarInt ("SELECT count(*) FROM library_links WHERE item_rel = 'Breaks alias' AND state = 'available'") == 1);
                const auto p = lib::resolveSamplePath (*L.db, 13);
                CHECK (p.rel == "Breaks alias/Apache.wav");
                CHECK (p.available());
                CHECK (fs::equivalent (p.path, L.aliasTarget / "Apache.wav"));
                CHECK (L.db->scalarText ("SELECT status FROM sample_files WHERE id = 13") == "analysed");
                CHECK (L.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = 13") == 5);
                CHECK (L.db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 13") == "found through an alias");
                CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_tags x JOIN tags t ON t.id = x.tag_id WHERE x.sample_id = 13 AND t.name = 'aliased' AND x.source = 'user'") == 1);
                CHECK (L.db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = 13 AND attr_key = 'bpm' AND source = 'user_override' AND locked = 1 AND value_num = 136") == 1);
                CHECK (L.db->scalarText ("SELECT content_type_user FROM sample_files WHERE id = 13") == "break");
            }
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

// ================================================================================================
// Migration 0008 (SV-R44, D-30): the table of Finder aliases and folder links. It must add only that
// table, from every released schema, with a backup first; a failure inside it must leave the library
// file exactly as it was; the backup must restore; a newer library must be refused unchanged.
// ================================================================================================
namespace {

std::string fileSha (const fs::path& f)
{
    std::ifstream in (f, std::ios::binary);
    return sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
}

/** Every row of every table (and every schema object's SQL), as text, except schema_migrations and the
    objects named in `skip`: what a migration that adds only its own objects must leave unchanged. */
std::map<std::string, std::string> snapshot (sv::db::Database& db, const std::set<std::string>& skip = {})
{
    std::map<std::string, std::string> out;
    std::vector<std::string> tables;
    {
        auto st = db.prepare ("SELECT type, name, tbl_name, COALESCE(sql, '') FROM sqlite_master ORDER BY name");
        while (st.step())
        {
            if (skip.count (st.text (1)) || skip.count (st.text (2)) || st.text (1) == "schema_migrations") continue;
            out["schema:" + st.text (1)] = st.text (0) + ":" + st.text (3);
            if (st.text (0) == "table" && st.text (1).rfind ("sqlite_", 0) != 0) tables.push_back (st.text (1));
        }
    }
    for (const auto& t : tables)
    {
        std::string cols;
        auto ci = db.prepare ("SELECT name FROM pragma_table_info(?1)");
        ci.bind (1, t);
        while (ci.step()) cols += (cols.empty() ? "" : " || '|' || ") + std::string ("quote(\"") + ci.text (0) + "\")";
        if (cols.empty()) continue;
        std::vector<std::string> rows;
        auto st = db.prepare ("SELECT " + cols + " FROM \"" + t + "\"");
        while (st.step()) rows.push_back (st.text (0));
        std::sort (rows.begin(), rows.end());
        std::string all;
        for (auto& r : rows) all += r + "\n";
        out["rows:" + t] = std::to_string (rows.size()) + ":" + sv::sha256Hex (all);
    }
    return out;
}

const std::set<std::string> k0008Objects { "library_links", "idx_library_links_volume" };

struct ReleasedFixture { const char* file; int schema; };
const ReleasedFixture kReleased[] = { { "library-85407a4.sqlite", 2 }, { "library-d57332e-schema3.sqlite", 3 }, { "library-aa4cf52-schema4.sqlite", 4 },
                                      { "library-c7b7b5f-schema5.sqlite", 5 }, { "library-8a1adc4-schema6.sqlite", 6 }, { "library-532f7f9-schema7.sqlite", 7 } };

/** A copy of a released fixture, opened once (WAL, as the app leaves it) and closed with nothing pending,
    so its bytes are what the app would find. The schema 2 fixture gets the same user data as elsewhere. */
fs::path copyFixture (const fs::path& dir, const ReleasedFixture& f)
{
    fs::create_directories (dir);
    const auto file = dir / "library.sqlite";
    fs::copy_file (sourceDir() / "tests" / "fixtures" / "legacy" / f.file, file);
    auto raw = sv::db::Database::open (file);
    if (f.schema == 2)
    {
        std::ifstream in (sourceDir() / "tools" / "repro" / "fixture_user_data.sql");
        raw->exec (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
    }
    raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
    return file;
}

int countRows (const fs::path& f, const std::string& sql) { auto d = sv::db::Database::open (f, sv::db::Database::Mode::readOnly); return (int) d->scalarInt (sql); }

} // namespace

TEST_CASE ("Migration 0008 adds only its table, with a backup first, from every released schema, and changes nothing that was there (SV-R44)", "[upgrade][migration]")
{
    // Independent of later built-in migrations (0009 onwards): 0008 is applied on its own, by migrating to
    // version 8 explicitly, and what it adds is asserted exactly. The whole chain to the newest schema is
    // tested below ("Every released schema (2 to 7) upgrades through every built-in migration ...").
    const auto& builtin = sv::db::builtinMigrations();
    REQUIRE (std::any_of (builtin.begin(), builtin.end(), [] (const sv::db::Migration& m) { return m.version == 8; }));
    REQUIRE (currentSchema() >= 8);
    for (const auto& f : kReleased)
    {
        DYNAMIC_SECTION ("schema " << f.schema << " (" << f.file << ")")
        {
            TempDir dir;
            const auto file = copyFixture (dir.path / "data", f);
            auto db = sv::db::Database::open (file);
            const auto backups = dir.path / "data" / "backups";
            // Up to schema 7 with the migrations that were released, then 0008 on its own.
            const auto to7 = sv::db::migrate (*db, backups, 7);
            CHECK (to7.toVersion == 7);
            const auto before = snapshot (*db);
            const auto samples = db->scalarInt ("SELECT count(*) FROM sample_files");
            const auto to8 = sv::db::migrate (*db, backups, 8);
            CHECK (to8.fromVersion == 7);
            CHECK (to8.toVersion == 8);
            REQUIRE (to8.backup);                                    // the backup taken before 0008
            CHECK (fs::exists (*to8.backup));
            CHECK (sv::pathToUtf8 (to8.backup->filename()).find ("-v7-") != std::string::npos);
            {
                auto b = sv::db::Database::open (*to8.backup, sv::db::Database::Mode::readOnly);
                CHECK (sv::db::schemaVersion (*b) == 7);
                CHECK (snapshot (*b) == before);                     // the backup is the library as it was
            }
            // Every row and every schema object that was there is unchanged; only 0008's objects are new.
            CHECK (snapshot (*db, k0008Objects) == before);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == samples);
            CHECK (db->scalarInt ("SELECT count(*) FROM library_links") == 0);
            CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'index' AND name = 'idx_library_links_volume'") == 1);
            CHECK (db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
            CHECK (db->checkIntegrity (false).ok);
            // Stream B's proposed 0009 rebuilds collection_nodes and changes saved_queries: 0008 refers to
            // neither, and adds no trigger or view a later table rebuild would have to carry.
            CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE tbl_name = 'library_links' AND type IN ('trigger', 'view')") == 0);
            CHECK (db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_list('library_links') WHERE \"table\" NOT IN ('libraries', 'volumes')") == 0);
            CHECK (db->scalarText ("SELECT sql FROM sqlite_master WHERE name = 'library_links'").find ("collection") == std::string::npos);
        }
    }
}

TEST_CASE ("A failure inside migration 0008 leaves the library file exactly as it was; the backup restores; a newer library is refused unchanged (SV-R44)", "[upgrade][migration]")
{
    TempDir dir;
    const ReleasedFixture schema7 = kReleased[5];
    REQUIRE (schema7.schema == 7);

    SECTION ("an object in the way of 0008's second statement: the table it had made is rolled back too")
    {
        const auto file = copyFixture (dir.path / "data", schema7);
        { auto raw = sv::db::Database::open (file); raw->exec ("CREATE INDEX idx_library_links_volume ON scan_jobs(id)"); raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
        const auto bytes = fileSha (file);
        CHECK_THROWS (sv::db::openLibraryDatabase (file));
        CHECK (fileSha (file) == bytes);                                         // byte for byte
        CHECK (countRows (file, "SELECT max(version) FROM schema_migrations") == 7);
        CHECK (countRows (file, "SELECT count(*) FROM sqlite_master WHERE name = 'library_links'") == 0);
        CHECK_FALSE (fs::is_empty (dir.path / "data" / "backups"));               // backed up before trying
        { auto raw = sv::db::Database::open (file); raw->exec ("DROP INDEX idx_library_links_volume"); }
        {
            // The cause gone, 0008 applies (to version 8 explicitly) and adds exactly its objects.
            auto db = sv::db::Database::open (file);
            const auto before = snapshot (*db);
            const auto to8 = sv::db::migrate (*db, dir.path / "data" / "backups", 8);
            CHECK (to8.fromVersion == 7);
            CHECK (to8.toVersion == 8);
            CHECK (snapshot (*db, k0008Objects) == before);
            CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE name IN ('library_links', 'idx_library_links_volume')") == 2);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_user WHERE sample_id = 13 AND rating = 5") == 1);
        }
        auto db = sv::db::openLibraryDatabase (file);                            // then the app's open: the newest schema
        CHECK (sv::db::schemaVersion (*db) == currentSchema());
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_user WHERE sample_id = 13 AND rating = 5") == 1);
    }

    SECTION ("a failure after every statement of 0008 ran, in an upgrade from schema 7 and in one from schema 2 through 3 to 8")
    {
        for (const auto& f : { kReleased[5], kReleased[0] })
        {
            const auto file = copyFixture (dir.path / ("from" + std::to_string (f.schema)), f);
            const auto bytes = fileSha (file);
            std::map<std::string, std::string> before;
            { auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly); before = snapshot (*ro); }
            int reached = 0;
            sv::db::setMigrationHookForTests ([&] (int v) { reached = std::max (reached, v); if (v == 8) throw sv::db::Error ("injected failure inside migration 0008"); });
            try { sv::db::openLibraryDatabase (file); FAIL ("the upgrade did not fail"); }
            catch (const std::exception& e) { CHECK (std::string (e.what()).find ("injected failure") != std::string::npos); }
            sv::db::setMigrationHookForTests ({});
            CHECK (reached == 8);                                                // 0008's script had run
            CHECK (fileSha (file) == bytes);                                     // and nothing of any migration remains
            {
                auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
                CHECK (sv::db::schemaVersion (*ro) == f.schema);
                CHECK (snapshot (*ro) == before);
            }
            // Recovery: the backup taken before the attempt is the library as it was, and upgrades.
            fs::path backup;
            for (auto& e : fs::directory_iterator (file.parent_path() / "backups")) backup = e.path();
            REQUIRE_FALSE (backup.empty());
            { auto b = sv::db::Database::open (backup, sv::db::Database::Mode::readOnly); CHECK (snapshot (*b) == before); }
            fs::remove (file);
            fs::remove (fs::path (file.string() + "-wal"));
            fs::remove (fs::path (file.string() + "-shm"));
            fs::copy_file (backup, file);
            {
                auto db = sv::db::Database::open (file);                            // to version 8 explicitly
                const auto to8 = sv::db::migrate (*db, file.parent_path() / "backups", 8);
                CHECK (to8.fromVersion == f.schema);
                CHECK (to8.toVersion == 8);
                CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE name IN ('library_links', 'idx_library_links_volume')") == 2);
                CHECK (db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
                CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
            }
            auto db = sv::db::openLibraryDatabase (file);                           // then the app's open: the newest schema
            CHECK (sv::db::schemaVersion (*db) == currentSchema());
            CHECK (db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 6") == "play out at 174");
            CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 3);
        }
    }

    SECTION ("after a successful upgrade, the backup restores the schema 7 library as it was, and upgrades again")
    {
        const auto file = copyFixture (dir.path / "data", schema7);
        std::map<std::string, std::string> before;
        { auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly); before = snapshot (*ro); }
        sv::db::MigrationReport r;
        { auto db = sv::db::openLibraryDatabase (file, &r); db->exec ("DELETE FROM sample_user WHERE sample_id = 13"); }   // a change after upgrading
        CHECK (r.fromVersion == 7);
        CHECK (r.toVersion == currentSchema());
        REQUIRE (r.backup);
        fs::remove (file);
        fs::remove (fs::path (file.string() + "-wal"));
        fs::remove (fs::path (file.string() + "-shm"));
        fs::copy_file (*r.backup, file);
        { auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly); CHECK (sv::db::schemaVersion (*ro) == 7); CHECK (snapshot (*ro) == before); }
        {
            auto db = sv::db::Database::open (file);                                // to version 8 explicitly: exactly 0008's objects
            CHECK (sv::db::migrate (*db, file.parent_path() / "backups", 8).toVersion == 8);
            CHECK (snapshot (*db, k0008Objects) == before);
        }
        auto db = sv::db::openLibraryDatabase (file);                               // then the app's open: the newest schema
        CHECK (sv::db::schemaVersion (*db) == currentSchema());
        CHECK (db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = 13") == "found through an alias");
    }

    SECTION ("a library from a newer build (one schema above the newest this build has) is refused and not changed")
    {
        const auto file = copyFixture (dir.path / "data", schema7);
        { auto db = sv::db::openLibraryDatabase (file); }
        const int newer = sv::db::builtinMigrations().back().version + 1;
        { auto raw = sv::db::Database::open (file); raw->exec ("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (" + std::to_string (newer) + ", 'future', 'x', 'now')"); raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
        const auto bytes = fileSha (file);
        const auto backups = std::distance (fs::directory_iterator (file.parent_path() / "backups"), fs::directory_iterator());
        try { sv::db::openLibraryDatabase (file); FAIL ("a newer library was opened"); }
        catch (const std::exception& e)
        {
            INFO (e.what());
            CHECK (std::string (e.what()).find ("schema version " + std::to_string (newer) + ", newer than this build (" + std::to_string (currentSchema()) + ")") != std::string::npos);
        }
        CHECK (fileSha (file) == bytes);
        CHECK (std::distance (fs::directory_iterator (file.parent_path() / "backups"), fs::directory_iterator()) == backups);
    }
}

// ================================================================================================
// The whole chain (the lead's rehearsal 2, 14 December 2026): every released schema upgrades through
// every migration this build has, to the newest, as the app opens it. Written so it holds as later
// migrations are added (0009 to 0012 and after): it names no version but the fixtures' own.
// ================================================================================================
namespace {

/** The rows a person made, in the columns every schema from `minSchema` on has. Later migrations may add
    columns or rebuild a table; they must leave these values as they were. */
struct UserTable { int minSchema; const char* table; const char* columns; const char* where; };
const UserTable kUserTables[] = {
    { 2, "sample_user", "sample_id,rating,favourite,colour,notes,licence_note,updated_at", "" },
    { 2, "tags", "id,name,colour", "" },
    { 2, "sample_tags", "sample_id,tag_id,source,confidence", "" },
    { 2, "sample_attributes", "sample_id,attr_key,value_text,value_num,value_state,source,confidence,locked,has_conflict,updated_at", "source LIKE 'user%' OR locked = 1" },
    { 2, "sample_labels", "sample_id,taxon_id,state,source,confidence,is_primary,locked,updated_at", "source LIKE 'user%' OR locked = 1" },
    { 2, "collection_nodes", "id,uuid,parent_id,kind,name,description,colour,icon_id,collapsed,sort_key,tempo_bpm,key_text,created_at,updated_at,trashed_at", "" },
    { 2, "collection_items", "id,node_id,item_kind,sample_id,virtual_id,sort_key,display_name,added_at", "" },
    { 2, "virtual_samples", "id,uuid,source_sample_id,recipe_id,name,variation_of_id,out_duration_ms,out_root_midi,out_bpm,out_channels,rating,favourite,colour,notes,created_at,updated_at,trashed_at", "" },
    { 2, "recipes", "id,hash,schema_version,render_version,json,created_at", "" },
    { 2, "saved_queries", "id,node_id,name,query_json,created_at,updated_at", "" },
    { 2, "libraries", "id,uuid,name,root_rel_path,monitor_changes,colour", "" },
    { 2, "folders", "id,colour,icon_id,collapsed", "" },
    { 3, "sample_files", "id,content_type_user", "content_type_user IS NOT NULL" },
    { 5, "warning_acknowledgements", "id,sample_id,warning,verdict,measured_with,finding,source_fingerprint,acknowledged_at,ended_at,end_reason", "" },
};

/** Those rows, as text (every value quoted, so NULL and '' differ), table by table, sorted. */
std::map<std::string, std::string> userRows (sv::db::Database& db, int schema)
{
    std::map<std::string, std::string> out;
    for (const auto& u : kUserTables)
    {
        if (schema < u.minSchema) continue;
        std::string expr, column;
        for (const char* c = u.columns;; ++c)
        {
            if (*c == ',' || *c == 0)
            {
                expr += (expr.empty() ? "" : " || '|' || ") + std::string ("quote(\"") + column + "\")";
                column.clear();
                if (*c == 0) break;
            }
            else column += *c;
        }
        const std::string where = *u.where ? std::string (" WHERE ") + u.where : std::string();
        std::vector<std::string> rows;
        auto st = db.prepare ("SELECT " + expr + " FROM \"" + u.table + "\"" + where);
        while (st.step()) rows.push_back (st.text (0));
        std::sort (rows.begin(), rows.end());
        std::string all = std::to_string (rows.size()) + " rows\n";
        for (auto& r : rows) all += r + "\n";
        out[u.table + where] = all;
    }
    return out;
}

} // namespace

TEST_CASE ("Every released schema (2 to 7) upgrades through every built-in migration to the newest: backup first, integrity and foreign keys clean, your rows unchanged (SV-R22, SV-R44)", "[upgrade][migration]")
{
    const int latest = currentSchema();
    std::string everyVersion;
    for (const auto& m : sv::db::builtinMigrations()) everyVersion += (everyVersion.empty() ? "" : ",") + std::to_string (m.version);
    for (const auto& f : kReleased)
    {
        DYNAMIC_SECTION ("schema " << f.schema << " (" << f.file << ") to " << latest)
        {
            TempDir dir;
            const auto file = copyFixture (dir.path / "data", f);
            std::map<std::string, std::string> before, yours;
            {
                auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
                REQUIRE (sv::db::schemaVersion (*ro) == f.schema);
                before = snapshot (*ro);
                yours = userRows (*ro, f.schema);
                // The fixtures carry user data (the schema 2 one gets it from fixture_user_data.sql), so
                // "unchanged" compares something.
                CHECK (ro->scalarInt ("SELECT count(*) FROM sample_user") > 0);
                CHECK (ro->scalarInt ("SELECT count(*) FROM sample_attributes WHERE source LIKE 'user%' OR locked = 1") > 0);
                CHECK (ro->scalarInt ("SELECT count(*) FROM collection_items") > 0);
            }
            sv::db::MigrationReport r;
            auto db = sv::db::openLibraryDatabase (file, &r);                   // the app's open: every migration it lacks
            CHECK (r.fromVersion == f.schema);
            CHECK (r.toVersion == latest);
            CHECK (db->scalarText ("SELECT group_concat(version) FROM (SELECT version FROM schema_migrations ORDER BY version)") == everyVersion);
            // The backup was made first: it is the library exactly as it was, at its own schema.
            REQUIRE (r.backup);
            CHECK (sv::pathToUtf8 (r.backup->filename()).find ("-v" + std::to_string (f.schema) + "-") != std::string::npos);
            {
                auto b = sv::db::Database::open (*r.backup, sv::db::Database::Mode::readOnly);
                CHECK (sv::db::schemaVersion (*b) == f.schema);
                CHECK (snapshot (*b) == before);
            }
            CHECK (db->scalarText ("PRAGMA integrity_check") == "ok");
            CHECK (db->scalarInt ("SELECT count(*) FROM pragma_integrity_check") == 1);
            CHECK (db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
            CHECK (userRows (*db, f.schema) == yours);
        }
    }
}

// ================================================================================================
// D-52/D-53 P0 (Stream 1): an existing library cannot be damaged by a migration.
//
// The runner (sv_db Migrations.cpp, migrate): refuses a newer or altered library before anything; copies the library to
// backups/<name>-v<N>-<time>.sqlite first; applies every pending script in ONE transaction; checks foreign keys; commits.
// These tests interrupt it in the ways a real machine does (the process killed inside each migration, the backup
// impossible, the disk full or failing at every single write of the database, a read-only volume) and prove each time:
// the library file is byte for byte what it was, or is the fully upgraded library; never something between; and the
// backup, when one was made, is the library as it was. The schema-7 fixture is the released Phase 1 schema.
// ================================================================================================
namespace {

const ReleasedFixture& schema7Fixture() { return kReleased[5]; }

std::vector<fs::path> backupsIn (const fs::path& dataDir)
{
    std::vector<fs::path> out;
    std::error_code ec;
    if (fs::is_directory (dataDir / "backups", ec))
        for (auto& e : fs::directory_iterator (dataDir / "backups")) out.push_back (e.path());
    std::sort (out.begin(), out.end());
    return out;
}

/** What the library was, before anything: its bytes, every row of every table, and the person's rows. */
struct Before
{
    std::string bytes;
    std::map<std::string, std::string> all, yours;
    explicit Before (const fs::path& file)
    {
        bytes = fileSha (file);
        auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
        all = snapshot (*ro);
        yours = userRows (*ro, 7);
    }
};

/** The library is exactly what it was: the same bytes, schema 7, every row, integrity clean (read without writing). */
void requireUntouched (const fs::path& file, const Before& b)
{
    CHECK (fileSha (file) == b.bytes);
    auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
    CHECK (ro->scalarInt ("SELECT max(version) FROM schema_migrations") == 7);
    CHECK (snapshot (*ro) == b.all);
    CHECK (ro->checkIntegrity (false).ok);
}

/** The library opens with this build afterwards and is the fully upgraded library, with the person's rows as they were. */
void requireUpgrades (const fs::path& file, const Before& b)
{
    auto db = sv::db::openLibraryDatabase (file);
    CHECK (db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
    CHECK (db->checkIntegrity (false).ok);
    CHECK (userRows (*db, 7) == b.yours);
}

/** Every backup present is a whole schema-7 library with every row the original had. */
void requireBackupsAreTheLibrary (const fs::path& dataDir, const Before& b, std::size_t atLeast)
{
    const auto backups = backupsIn (dataDir);
    CHECK (backups.size() >= atLeast);
    for (const auto& f : backups)
    {
        INFO ("backup " << f.filename().string());
        auto ro = sv::db::Database::open (f, sv::db::Database::Mode::readOnly);
        CHECK (ro->scalarInt ("SELECT max(version) FROM schema_migrations") == 7);
        CHECK (ro->checkIntegrity (false).ok);
        CHECK (snapshot (*ro) == b.all);
    }
}

} // namespace

#if ! defined(_WIN32)
TEST_CASE ("Migration safety: the process killed inside any migration leaves the schema-7 library byte for byte as it was, with its backup; the next start upgrades it (D-53)", "[upgrade][migration][safety]")
{
    // SIGKILL in a child process, inside the migration transaction, straight after each script from 8 to the newest has
    // run: no destructor, no rollback, no close. What is on disk is what a power cut at that moment leaves.
    for (int at = 8; at <= currentSchema(); ++at)
    {
        DYNAMIC_SECTION ("killed after the script of migration " << at << " ran, before the commit")
        {
            TempDir dir;
            const auto file = copyFixture (dir.path / "data", schema7Fixture());
            const Before before (file);
            const pid_t pid = fork();
            REQUIRE (pid >= 0);
            if (pid == 0)
            {
                sv::db::setMigrationHookForTests ([at] (int v) { if (v == at) kill (getpid(), SIGKILL); });
                try { auto db = sv::db::openLibraryDatabase (file); } catch (...) {}
                _exit (3);   // not reached when the hook fired
            }
            int status = 0;
            REQUIRE (waitpid (pid, &status, 0) == pid);
            REQUIRE (WIFSIGNALED (status));
            REQUIRE (WTERMSIG (status) == SIGKILL);

            // 1. The library's own file: the same bytes. (The interrupted transaction is only in the -wal file beside it,
            //    never committed.) Read without writing: schema 7, every row, integrity clean.
            requireUntouched (file, before);
            // 2. The backup made before the first script: the whole library as it was.
            requireBackupsAreTheLibrary (dir.path / "data", before, 1);
            // 3. The next start upgrades it completely, with your rows unchanged.
            requireUpgrades (file, before);
        }
    }
}

TEST_CASE ("Migration safety: a disk too full for the backup stops the upgrade before the library is touched; no partial backup is left (D-53)", "[upgrade][migration][safety]")
{
    // A real limit from the system, in a child process: no file may grow past 64 KiB (RLIMIT_FSIZE; the write fails with
    // EFBIG, as ENOSPC would). The backup of the 500 KiB library cannot be written.
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    const Before before (file);
    const pid_t pid = fork();
    REQUIRE (pid >= 0);
    if (pid == 0)
    {
        signal (SIGXFSZ, SIG_IGN);
        rlimit lim { 64 * 1024, 64 * 1024 };
        if (setrlimit (RLIMIT_FSIZE, &lim) != 0) _exit (4);
        int code = 5;                                           // 5: the upgrade went through (it must not)
        try { auto db = sv::db::openLibraryDatabase (file); }
        catch (const std::exception&) { code = 0; }             // refused with an error
        _exit (code);
    }
    int status = 0;
    REQUIRE (waitpid (pid, &status, 0) == pid);
    REQUIRE (WIFEXITED (status));
    CHECK (WEXITSTATUS (status) == 0);
    requireUntouched (file, before);
    for (const auto& b : backupsIn (dir.path / "data"))
    {
        // Whatever is in the backups folder must be a whole library: a cut-off file there would be taken for a backup.
        INFO ("left in backups: " << b.filename().string() << ", " << fs::file_size (b) << " bytes");
        auto ro = sv::db::Database::open (b, sv::db::Database::Mode::readOnly);
        CHECK (ro->checkIntegrity (false).ok);
        CHECK (snapshot (*ro) == before.all);
    }
    requireUpgrades (file, before);                             // with room again, it upgrades
}
#endif

TEST_CASE ("Migration safety: when the backup cannot be made, nothing is migrated and the library is byte for byte as it was (D-53)", "[upgrade][migration][safety]")
{
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    const Before before (file);

    SECTION ("the backups folder cannot be created (a file is in its place)")
    {
        { std::ofstream (dir.path / "data" / "backups") << "not a folder"; }
        CHECK_THROWS (sv::db::openLibraryDatabase (file));
        requireUntouched (file, before);
        fs::remove (dir.path / "data" / "backups");
        requireUpgrades (file, before);
    }
    SECTION ("the backup's first write fails: disk full")
    {
        {
            FaultVfs full ([] (const std::string& name) { return name.find ("backups") != std::string::npos; }, 1, SQLITE_FULL);
            CHECK_THROWS (sv::db::openLibraryDatabase (file));
            CHECK (full.failed() >= 1);
        }
        requireUntouched (file, before);
        for (const auto& b : backupsIn (dir.path / "data"))
        {
            INFO ("left in backups: " << b.filename().string() << ", " << fs::file_size (b) << " bytes");
            auto ro = sv::db::Database::open (b, sv::db::Database::Mode::readOnly);
            CHECK (snapshot (*ro) == before.all);               // nothing cut off may be left looking like a backup
        }
        requireUpgrades (file, before);
    }
    SECTION ("the backup fails half-way: a device error after 40 writes")
    {
        {
            FaultVfs failing ([] (const std::string& name) { return name.find ("backups") != std::string::npos; }, 41, SQLITE_IOERR_WRITE);
            CHECK_THROWS (sv::db::openLibraryDatabase (file));
            CHECK (failing.failed() >= 1);
        }
        requireUntouched (file, before);
        for (const auto& b : backupsIn (dir.path / "data"))
        {
            INFO ("left in backups: " << b.filename().string() << ", " << fs::file_size (b) << " bytes");
            auto ro = sv::db::Database::open (b, sv::db::Database::Mode::readOnly);
            CHECK (snapshot (*ro) == before.all);
        }
        requireUpgrades (file, before);
    }
}

TEST_CASE ("Migration safety: the disk full or failing at any write of the library during the upgrade leaves it as it was or fully upgraded, never between (D-53)", "[upgrade][migration][safety]")
{
    // The same upgrade again and again, each time with the library's own files (the database and its -wal) failing from
    // one write later: write 1, write 2, ... until an upgrade needs fewer writes than that and goes through. After each
    // attempt the library is read back with the ordinary file system.
    const auto ownFiles = [] (const std::string& name) { return name.find ("backups") == std::string::npos && name.find ("library.sqlite") != std::string::npos; };
    for (const int error : { SQLITE_FULL, SQLITE_IOERR_WRITE })
    {
        DYNAMIC_SECTION ((error == SQLITE_FULL ? "disk full" : "device error") << " at each write in turn")
        {
            long attempts = 0, refused = 0, completed = 0, writesOfACleanUpgrade = -1;
            for (long failFrom = 1; failFrom < 100000; ++failFrom)
            {
                TempDir dir;
                const auto file = copyFixture (dir.path / "data", schema7Fixture());
                const Before before (file);
                bool threw = false;
                long failedWrites = 0, writes = 0;
                {
                    FaultVfs fault (ownFiles, failFrom, error);
                    try { auto db = sv::db::openLibraryDatabase (file); }
                    catch (const std::exception&) { threw = true; }
                    failedWrites = fault.failed();
                    writes = fault.writes();
                }
                ++attempts;
                INFO ("failing from write " << failFrom << " (" << writes << " writes attempted, " << failedWrites << " failed)");
                // Read back without the fault: schema 7 with every row as it was, or the newest schema with your rows.
                int version = 0;
                {
                    auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
                    version = (int) ro->scalarInt ("SELECT max(version) FROM schema_migrations");
                    REQUIRE ((version == 7 || version == currentSchema()));
                    REQUIRE (ro->checkIntegrity (false).ok);
                    if (version == 7) REQUIRE (snapshot (*ro) == before.all);
                    else              REQUIRE (userRows (*ro, 7) == before.yours);
                }
                requireBackupsAreTheLibrary (dir.path / "data", before, 1);
                if (version == 7) { ++refused; REQUIRE (threw); }
                else ++completed;
                if (failedWrites == 0) { REQUIRE_FALSE (threw); REQUIRE (version == currentSchema()); writesOfACleanUpgrade = writes; break; }
                // With the disk working again, the library opens and is fully upgraded, your rows unchanged.
                auto db = sv::db::openLibraryDatabase (file);
                REQUIRE (db->scalarInt ("SELECT max(version) FROM schema_migrations") == currentSchema());
                REQUIRE (userRows (*db, 7) == before.yours);
            }
            WARN ((error == SQLITE_FULL ? "disk full" : "device error") << ": " << attempts << " upgrades attempted, failing from write 1 to " << attempts
                  << "; " << refused << " left the library at schema 7 with every row unchanged, " << completed
                  << " ended fully upgraded; a clean upgrade writes " << writesOfACleanUpgrade << " times to the library's files");
            CHECK (writesOfACleanUpgrade > 0);
            CHECK (refused > 0);
        }
    }
}

TEST_CASE ("Migration safety: a library on a read-only volume is refused and not changed: every write refused at SQLite's file layer (D-53)", "[upgrade][migration][safety]")
{
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    const Before before (file);
    {
        FaultVfs readOnly ([&] (const std::string& name) { return name.find (dir.path.filename().string()) != std::string::npos; }, 1, SQLITE_READONLY);
        CHECK_THROWS (sv::db::openLibraryDatabase (file));
        CHECK (readOnly.failed() >= 1);
    }
    requireUntouched (file, before);
    requireUpgrades (file, before);
}

#if ! defined(_WIN32)
TEST_CASE ("Migration safety: a library in a folder this user may not write to is refused and not changed: the system's own refusal (D-53)", "[upgrade][migration][safety]")
{
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    const Before before (file);
    {
        const auto data = dir.path / "data";
        chmod (file.c_str(), 0444);
        chmod (data.c_str(), 0555);
        struct Restore { fs::path d, f; ~Restore() { chmod (d.c_str(), 0755); chmod (f.c_str(), 0644); } } restore { data, file };
        if (access (data.c_str(), W_OK) == 0)
            SKIP ("this user may write anywhere (the tests run as root here): the system refuses nothing; the simulated section covers the path");
        CHECK_THROWS (sv::db::openLibraryDatabase (file));
        chmod (data.c_str(), 0755); chmod (file.c_str(), 0644);
        requireUntouched (file, before);
        requireUpgrades (file, before);
    }
}
#endif

TEST_CASE ("Migration safety: a library whose recorded migrations are not this build's is refused and not changed (D-53)", "[upgrade][migration][safety]")
{
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    { auto raw = sv::db::Database::open (file); raw->exec ("UPDATE schema_migrations SET checksum = 'altered' WHERE version = 6"); raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
    const auto bytes = fileSha (file);
    try { sv::db::openLibraryDatabase (file); FAIL ("an altered library was opened"); }
    catch (const std::exception& e) { CHECK (std::string (e.what()).find ("does not match this build") != std::string::npos); }
    CHECK (fileSha (file) == bytes);
    CHECK (backupsIn (dir.path / "data").empty());      // refused before anything, the backup included
}

// The runner reads the backup back before it migrates (ADR-0034). Two things are shown: reading it back writes nothing
// (the backup is byte for byte the copy SQLite's backup interface makes of that library, and no -wal or -shm file is
// left beside it), and a backup that does not pass stops the upgrade with the library untouched.
TEST_CASE ("Migration safety: reading the backup back before migrating writes nothing to it and leaves no file beside it (ADR-0034)", "[upgrade][migration][safety]")
{
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    { auto raw = sv::db::Database::open (file); raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
    // The copy the backup interface makes of this library, made here by the test and never read back.
    const auto reference = dir.path / "reference" / "copy.sqlite";
    { auto raw = sv::db::Database::open (file); raw->backupTo (reference); }
    const auto referenceBytes = fileSha (reference);
    const Before before (file);

    { auto db = sv::db::openLibraryDatabase (file); CHECK (sv::db::schemaVersion (*db) == currentSchema()); }
    const auto made = backupsIn (dir.path / "data");
    REQUIRE (made.size() == 1);                                   // the backup alone: no -wal, no -shm, no -journal
    CHECK (made[0].extension() == ".sqlite");
    CHECK (fileSha (made[0]) == referenceBytes);                  // read back, and still exactly what was written
    requireBackupsAreTheLibrary (dir.path / "data", before, 1);
}

TEST_CASE ("Migration safety: a backup that does not pass its check stops the upgrade; the library is byte for byte as it was and the backup is removed (ADR-0034)", "[upgrade][migration][safety]")
{
    // A library with a damaged page (an index of sample_files overwritten in the file, as a failing drive leaves one).
    // SQLite's backup interface copies pages without reading into them, so the backup is made, and is damaged in the same
    // place: the read-back's integrity check finds it. Nothing is migrated on top of a library whose backup is not sound.
    TempDir dir;
    const auto file = copyFixture (dir.path / "data", schema7Fixture());
    std::int64_t page = 0, pageSize = 0;
    {
        auto raw = sv::db::Database::open (file);
        raw->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
        page = raw->scalarInt ("SELECT rootpage FROM sqlite_master WHERE type = 'index' AND tbl_name = 'sample_files' AND rootpage > 1 ORDER BY rootpage DESC LIMIT 1");
        pageSize = raw->scalarInt ("PRAGMA page_size");
    }
    REQUIRE (page > 1);
    REQUIRE (pageSize >= 512);
    for (const char* side : { "-wal", "-shm" }) { std::error_code ec; fs::remove (fs::path (file.string() + side), ec); }
    {
        std::fstream f (file, std::ios::in | std::ios::out | std::ios::binary);
        REQUIRE (f.good());
        f.seekp ((std::streamoff) ((page - 1) * pageSize));
        const std::string junk ((std::size_t) pageSize, '\x5A');
        f.write (junk.data(), (std::streamsize) junk.size());
        REQUIRE (f.good());
    }
    const auto bytes = fileSha (file);
    std::string said;
    try { sv::db::openLibraryDatabase (file); FAIL ("a library whose backup fails its check was upgraded"); }
    catch (const std::exception& e) { said = e.what(); }
    INFO ("the refusal: " << said);
    CHECK (said.find ("could not be verified") != std::string::npos);
    CHECK (said.find ("nothing was changed") != std::string::npos);
    CHECK (fileSha (file) == bytes);                              // the library: not one byte
    CHECK (backupsIn (dir.path / "data").empty());                // no file with a backup's name that is not a sound backup
    auto ro = sv::db::Database::open (file, sv::db::Database::Mode::readOnly);
    CHECK (ro->scalarInt ("SELECT max(version) FROM schema_migrations") == 7);
}

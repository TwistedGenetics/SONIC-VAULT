// Round 5: reset, clear and set for your metadata (SV-R24), and warning acknowledgements (SV-R29).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/search/Search.h"
#include "PitchWarning.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cstdlib>
#include "Synthetic.h"
#include <sqlite3.h>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>

using namespace svtest;
namespace lib = sv::library;
using Mode = lib::UserFieldState::Mode;

namespace {
struct Fixture
{
    TempDir t;
    fs::path dbFile, root;
    std::unique_ptr<sv::db::Database> db;
    Fixture()
    {
        root = t.path / "Library";
        writeWav (root / "Samples" / "Bass" / "Dark_Reese_Bass_F#_174.wav", saw (46.25, 0.4, 1.0, 8000), 8000, 1);
        writeWav (root / "Samples" / "Keys" / "Rhodes_EP_C3.wav", sine (130.81, 0.4, 1.0, 8000), 8000, 1);
        writeWav (root / "Reference" / "DJ Nut Nut" / "DJ Nut Nut - Special Dedication.wav", sine (110, 0.3, 60.0, 4000), 4000, 1);
        dbFile = t.path / "library.sqlite";
        { auto d = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*d, root, "Library"); }
        scan();
        db = sv::db::openLibraryDatabase (dbFile);
    }
    void scan (bool full = false)
    {
        db.reset();
        lib::ScanOptions o; o.threads = 2; o.full = full;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        db = sv::db::openLibraryDatabase (dbFile);
    }
    std::int64_t id (const std::string& name) { return db->scalarInt ("SELECT id FROM sample_files WHERE filename = '" + name + "'"); }
    std::string primary (std::int64_t s)
    {
        return db->scalarText ("SELECT COALESCE((SELECT t.slug FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = "
                               + std::to_string (s) + " AND l.is_primary = 1 AND l.state = 'active' AND t.kind = 'category'), '')");
    }
    std::int64_t activeCategories (std::int64_t s)
    {
        return db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (s)
                              + " AND l.state = 'active' AND t.kind = 'category'");
    }
    std::int64_t taxon (const std::string& slug) { return db->scalarInt ("SELECT id FROM taxonomy WHERE slug = '" + slug + "'"); }
    std::optional<double> attr (std::int64_t s, const std::string& key)
    {
        auto st = db->prepare ("SELECT value_num FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2 AND value_state = 'known'");
        st.bind (1, s).bind (2, key);
        return st.step() ? st.optReal (0) : std::nullopt;
    }
    /** Everything that must not change when one field is reset or cleared. */
    std::string unrelated (std::int64_t s)
    {
        return db->scalarText ("SELECT COALESCE((SELECT rating || '|' || favourite || '|' || COALESCE(notes, '') FROM sample_user WHERE sample_id = " + std::to_string (s) + "), '')")
             + "/" + db->scalarText ("SELECT COALESCE(group_concat(g.name), '') FROM sample_tags x JOIN tags g ON g.id = x.tag_id WHERE x.sample_id = " + std::to_string (s));
    }
};
} // namespace

TEST_CASE ("A category can be set, cleared to none, and reset to automatic, each with its own provenance (SV-R24)", "[edits]")
{
    Fixture F;
    const auto reese = F.id ("Dark_Reese_Bass_F#_174.wav"), track = F.id ("DJ Nut Nut - Special Dedication.wav");
    REQUIRE (reese > 0);
    REQUIRE (track > 0);
    const std::string automatic = F.primary (reese);
    REQUIRE (automatic.rfind ("bass", 0) == 0);
    lib::setRating (*F.db, reese, 4); lib::addTag (*F.db, reese, "favourite pads"); lib::setNotes (*F.db, reese, "keep");
    const auto before = F.unrelated (reese);
    CHECK (lib::captureUserField (*F.db, reese, "category").mode == Mode::automatic);

    // The owner's case: a track given a category by hand, which could only be replaced.
    lib::setUserPrimaryCategory (*F.db, track, F.taxon ("loop.top"));
    CHECK (F.primary (track) == "loop.top");
    CHECK (lib::captureUserField (*F.db, track, "category").mode == Mode::manual);
    lib::clearUserCategory (*F.db, track);
    CHECK (F.primary (track).empty());
    CHECK (F.activeCategories (track) == 0);
    CHECK (lib::categoryClearedByUser (*F.db, track));
    CHECK (lib::captureUserField (*F.db, track, "category").mode == Mode::cleared);
    lib::resetUserCategory (*F.db, track, false);
    CHECK_FALSE (lib::categoryClearedByUser (*F.db, track));
    CHECK (F.primary (track).empty());                                           // automatic: a track has none
    CHECK (lib::captureUserField (*F.db, track, "category").mode == Mode::automatic);

    // A sample: manual, then none, which survives a full rescan, then automatic again.
    lib::setUserPrimaryCategory (*F.db, reese, F.taxon ("drums.kick"));
    CHECK (F.primary (reese) == "drums.kick");
    lib::clearUserCategory (*F.db, reese);
    CHECK (F.activeCategories (reese) == 0);
    F.scan (true);
    CHECK (F.activeCategories (reese) == 0);                                     // automation does not fill it in
    CHECK (lib::categoryClearedByUser (*F.db, reese));
    {
        // Not left in Review: "none" is your decision. Searches show it as cleared, not unclassified.
        const auto vocab = lib::Vocabulary::load (*F.db);
        sv::search::Engine e (*F.db, vocab);
        sv::search::Query review; review.needsReview = true; review.libraryId = std::nullopt;
        bool listed = false;
        for (auto& r : e.run (review)) listed = listed || r.id == reese;
        CHECK_FALSE (listed);
        sv::search::Query all; all.libraryId = F.db->scalarInt ("SELECT id FROM libraries");
        for (auto& r : e.run (all)) if (r.id == reese) CHECK (r.categoryCleared);
    }
    lib::resetUserCategory (*F.db, reese, false);
    CHECK (F.primary (reese) == automatic);
    CHECK_FALSE (lib::categoryClearedByUser (*F.db, reese));
    // Setting a category after "none" replaces the "none".
    lib::clearUserCategory (*F.db, reese);
    lib::setUserPrimaryCategory (*F.db, reese, F.taxon ("drums.kick"));
    CHECK_FALSE (lib::categoryClearedByUser (*F.db, reese));
    CHECK (F.primary (reese) == "drums.kick");
    // A label you rejected stays rejected through a reset.
    lib::rejectLabel (*F.db, reese, F.taxon ("bass.reese"));
    lib::resetUserCategory (*F.db, reese, false);
    CHECK (F.db->scalarText ("SELECT state FROM sample_labels WHERE sample_id = " + std::to_string (reese) + " AND taxon_id = " + std::to_string (F.taxon ("bass.reese"))) == "rejected");
    // Rating, tags and notes never changed.
    CHECK (F.unrelated (reese) == before);
}

TEST_CASE ("Root note, tempo and key can be reset to automatic, not only replaced or emptied (SV-R24)", "[edits]")
{
    Fixture F;
    const auto rhodes = F.id ("Rhodes_EP_C3.wav");
    const auto automaticRoot = F.attr (rhodes, "root_note");
    REQUIRE (automaticRoot);
    lib::setNotes (*F.db, rhodes, "pads");
    lib::setUserAttribute (*F.db, rhodes, "bpm", 120.0, std::nullopt, false);
    const auto before = F.unrelated (rhodes);

    // Manual.
    lib::setUserAttribute (*F.db, rhodes, "root_note", *automaticRoot + 2, std::nullopt, false);
    CHECK (F.attr (rhodes, "root_note") == *automaticRoot + 2);
    CHECK (lib::captureUserField (*F.db, rhodes, "root_note").mode == Mode::manual);
    // Cleared: no value, set by you; a full rescan leaves it empty.
    lib::clearUserAttribute (*F.db, rhodes, "root_note");
    CHECK_FALSE (F.attr (rhodes, "root_note"));
    CHECK (lib::captureUserField (*F.db, rhodes, "root_note").mode == Mode::cleared);
    F.scan (true);
    CHECK_FALSE (F.attr (rhodes, "root_note"));
    // Reset: the automatic value returns, not your earlier one.
    const auto offered = lib::automaticAttribute (*F.db, rhodes, "root_note");
    REQUIRE (offered);
    CHECK (offered->number == automaticRoot);
    lib::resetUserAttribute (*F.db, rhodes, "root_note", false);
    CHECK (F.attr (rhodes, "root_note") == automaticRoot);
    CHECK (lib::captureUserField (*F.db, rhodes, "root_note").mode == Mode::automatic);
    // The other fields: tempo still yours, notes kept.
    CHECK (F.attr (rhodes, "bpm") == 120.0);
    CHECK (F.unrelated (rhodes) == before);

    // Key: cleared, reset (no automatic key in Phase 1: it stays empty, as automatic).
    lib::setUserAttribute (*F.db, rhodes, "key", std::nullopt, std::string ("E"), false);
    lib::clearUserAttribute (*F.db, rhodes, "key");
    CHECK (lib::captureUserField (*F.db, rhodes, "key").mode == Mode::cleared);
    lib::resetUserAttribute (*F.db, rhodes, "key", false);
    CHECK (lib::captureUserField (*F.db, rhodes, "key").mode == Mode::automatic);
}

TEST_CASE ("Every edit can be undone exactly from its captured state (SV-R24)", "[edits]")
{
    Fixture F;
    const auto reese = F.id ("Dark_Reese_Bass_F#_174.wav");
    struct Step { std::string field; std::function<void()> change; };
    const std::vector<Step> steps {
        { "category", [&] { lib::setUserPrimaryCategory (*F.db, reese, F.taxon ("drums.kick")); } },
        { "category", [&] { lib::clearUserCategory (*F.db, reese); } },
        { "category", [&] { lib::resetUserCategory (*F.db, reese, false); } },
        { "root_note", [&] { lib::setUserAttribute (*F.db, reese, "root_note", 40.0, std::nullopt, true); } },
        { "root_note", [&] { lib::clearUserAttribute (*F.db, reese, "root_note"); } },
        { "root_note", [&] { lib::resetUserAttribute (*F.db, reese, "root_note", false); } },
        { "bpm", [&] { lib::setUserAttribute (*F.db, reese, "bpm", 172.0, std::nullopt, false); } },
        { "content_type", [&] { lib::setUserContentType (*F.db, reese, std::string ("loop")); } },
        { "content_type", [&] { lib::setUserContentType (*F.db, reese, std::nullopt); } },
        { "rating", [&] { lib::setRating (*F.db, reese, 5); } },
        { "favourite", [&] { lib::setFavourite (*F.db, reese, true); } },
        { "notes", [&] { lib::setNotes (*F.db, reese, "dark"); } },
        { "tags", [&] { lib::addTag (*F.db, reese, "reese"); lib::addTag (*F.db, reese, "neuro"); } },
    };
    for (const auto& s : steps)
    {
        INFO (s.field);
        const auto before = lib::captureUserField (*F.db, reese, s.field);
        const auto primaryBefore = F.primary (reese);
        s.change();
        const auto after = lib::captureUserField (*F.db, reese, s.field);
        lib::restoreUserField (*F.db, reese, before, false);                     // undo
        CHECK (lib::captureUserField (*F.db, reese, s.field) == before);
        if (s.field == "category") CHECK (F.primary (reese) == primaryBefore);
        lib::restoreUserField (*F.db, reese, after, false);                      // redo
        CHECK (lib::captureUserField (*F.db, reese, s.field) == after);
    }
}

TEST_CASE ("Acknowledging a warning keeps every measurement and its history (SV-R29, D-27)", "[edits]")
{
    Fixture F;
    const auto reese = F.id ("Dark_Reese_Bass_F#_174.wav");
    const auto features = [&] { return F.db->scalarText ("SELECT COALESCE(clip_status, '') || '|' || COALESCE(hard_clip_events, '') || '|' || COALESCE(peak_dbfs, '') || '|' || COALESCE(dc_offset, '')"
                                                         " FROM sample_features WHERE sample_id = " + std::to_string (reese)); };
    const auto measured = features();
    const auto finding = F.db->scalarText ("SELECT COALESCE(clip_status, 'not_measured') FROM sample_features WHERE sample_id = " + std::to_string (reese));
    CHECK_FALSE (lib::acknowledgement (*F.db, reese, "clipping"));
    lib::acknowledgeWarning (*F.db, reese, "clipping", "intentional", "clipping/2.0");
    auto a = lib::acknowledgement (*F.db, reese, "clipping");
    REQUIRE (a);
    CHECK (a->verdict == "intentional");
    CHECK (a->measuredWith == "clipping/2.0");
    CHECK (a->finding == finding);
    CHECK_FALSE (a->needsReview());
    CHECK (features() == measured);                                             // measurements untouched
    F.scan (true);                                                              // re-measured, file unchanged: still current
    a = lib::acknowledgement (*F.db, reese, "clipping");
    REQUIRE (a);
    CHECK_FALSE (a->needsReview());
    CHECK (features() == measured);

    // Changing your verdict replaces the acknowledgement; the earlier one stays in the history.
    lib::acknowledgeWarning (*F.db, reese, "clipping", "acceptable", "clipping/2.0");
    CHECK (lib::acknowledgement (*F.db, reese, "clipping")->verdict == "acceptable");
    // Withdrawing ends it; nothing is deleted.
    lib::removeAcknowledgement (*F.db, reese, "clipping");
    CHECK_FALSE (lib::acknowledgement (*F.db, reese, "clipping"));
    auto h = lib::acknowledgementHistory (*F.db, reese);
    REQUIRE (h.size() == 2);
    CHECK (h[0].verdict == "intentional");
    CHECK (h[0].endReason == "replaced");
    CHECK (h[1].verdict == "acceptable");
    CHECK (h[1].endReason == "withdrawn");
    CHECK_FALSE (h[1].endedAt.empty());

    // D-27: a different finding (as a new method version might produce) needs your review; the same
    // finding from a newer method version does not.
    lib::acknowledgeWarning (*F.db, reese, "clipping", "intentional", "clipping/2.0");
    F.db->exec ("UPDATE sample_features SET clip_status = 'full_scale_peak' WHERE sample_id = " + std::to_string (reese));
    a = lib::acknowledgement (*F.db, reese, "clipping");
    REQUIRE (a);
    CHECK (a->reviewReason == "finding_changed");
    F.db->exec ("UPDATE sample_features SET clip_status = '" + finding + "' WHERE sample_id = " + std::to_string (reese));
    F.db->exec ("UPDATE analysis_stages SET version = 'clipping/9.9' WHERE stage = 'clipping' AND sample_id = " + std::to_string (reese));
    a = lib::acknowledgement (*F.db, reese, "clipping");
    REQUIRE (a);
    CHECK_FALSE (a->needsReview());
    CHECK (a->measuredWith == "clipping/2.0");                                  // the version you acknowledged

    // D-27: when the source file changes, the acknowledgement needs your review, and it is kept.
    const auto file = F.root / "Samples" / "Bass" / "Dark_Reese_Bass_F#_174.wav";
    writeWav (file, saw (55.0, 0.9, 1.5, 8000), 8000, 1);
    F.scan();
    a = lib::acknowledgement (*F.db, reese, "clipping");
    REQUIRE (a);
    CHECK (a->reviewReason == "source_changed");
    CHECK (lib::acknowledgementHistory (*F.db, reese).size() == 3);
}

TEST_CASE ("Complete music is shown as music, never given instrument categories, and kept out of Review (SV-R28)", "[edits][search]")
{
    Fixture F;
    const auto track = F.id ("DJ Nut Nut - Special Dedication.wav"), reese = F.id ("Dark_Reese_Bass_F#_174.wav");
    const auto libraryId = F.db->scalarInt ("SELECT id FROM libraries");
    // A 60 s file named "Artist - Title" in a mixed library: you say it is a track.
    lib::setUserContentType (*F.db, track, std::string ("track"));
    CHECK (F.activeCategories (track) == 0);
    F.scan (true);
    CHECK (F.activeCategories (track) == 0);                                     // never an instrument category, even after a full rescan

    const auto vocab = lib::Vocabulary::load (*F.db);
    sv::search::Engine e (*F.db, vocab);
    const auto find = [&] (const sv::search::Query& q, std::int64_t id) -> std::optional<sv::search::Row>
    {
        for (auto& r : e.run (q)) if (r.id == id) return r;
        return std::nullopt;
    };
    sv::search::Query browse; browse.libraryId = libraryId;
    const auto shown = find (browse, track);
    REQUIRE (shown);
    CHECK (shown->isMusic);                                                      // the browser shows "Track", not "Unclassified"
    CHECK (shown->contentType == "track");
    CHECK (shown->categoryName.empty());
    CHECK_FALSE (shown->categoryCleared);
    const auto sample = find (browse, reese);
    REQUIRE (sample);
    CHECK_FALSE (sample->isMusic);

    // Review lists samples whose category is uncertain; music is not reviewed for instrument categories,
    // and the badge count is the list's own count.
    sv::search::Query review; review.needsReview = true;
    CHECK_FALSE (find (review, track));
    CHECK (e.count (review) == (std::int64_t) e.run (review).size());

    // A reference library: everything you have not typed as a sample is music, whatever its automatic type.
    lib::setUserContentType (*F.db, track, std::nullopt);
    lib::setLibraryPurpose (*F.db, libraryId, "reference");
    const auto reference = find (browse, track);
    REQUIRE (reference);
    CHECK (reference->isMusic);
    CHECK (F.activeCategories (track) == 0);
    CHECK_FALSE (find (review, track));

    // A category you set on a track yourself is yours and is kept (the reported "Top" was one).
    lib::setUserPrimaryCategory (*F.db, track, F.taxon ("loop.top"));
    F.scan (true);
    CHECK (F.primary (track) == "loop.top");
}

TEST_CASE ("The pitch warning respects your root note and key, and keeps detection and your values apart (SV-R30)", "[edits][ui]")
{
    using sv::gui::PitchFacts;
    using sv::gui::pitchWarningText;
    const std::string why = "the sound has no single stable pitch";

    // A sample with no root note found.
    PitchFacts s; s.why = why;
    const auto plain = pitchWarningText (s);
    REQUIRE (plain);
    CHECK (plain->find ("No root note") == 0);
    CHECK (plain->find ("automatic single-sound pitch detection") != std::string::npos);
    CHECK (plain->find ("key") == std::string::npos);                            // no claim about the key
    // The owner's case: a key you typed is shown as yours, never as missing.
    s.hasKey = true; s.keyManual = true; s.key = "F minor";
    const auto withKey = pitchWarningText (s);
    REQUIRE (withKey);
    CHECK (withKey->find ("Key F minor, set by you.") != std::string::npos);
    CHECK (withKey->find ("not assigned") == std::string::npos);
    // A root note you typed, or cleared, leaves nothing to warn about.
    PitchFacts root = s; root.hasRoot = true;
    CHECK_FALSE (pitchWarningText (root));
    PitchFacts cleared = s; cleared.rootCleared = true;
    CHECK_FALSE (pitchWarningText (cleared));

    // Complete music: a key (yours, or cleared by you) removes the warning; without one it names
    // key detection (Phase 4), not single-sound pitch detection, as what is missing.
    PitchFacts m; m.music = true; m.why = why;
    const auto music = pitchWarningText (m);
    REQUIRE (music);
    CHECK (music->find ("No key") == 0);
    CHECK (music->find ("Phase 4") != std::string::npos);
    m.hasKey = true; m.keyManual = true; m.key = "A minor";
    CHECK_FALSE (pitchWarningText (m));
    PitchFacts mc; mc.music = true; mc.keyCleared = true;
    CHECK_FALSE (pitchWarningText (mc));
}

TEST_CASE ("An explicitly empty category stays empty through restart, rescans, re-analysis, reclassification and backup (SV-R24)", "[edits][persistence]")
{
    Fixture F;
    // The DJ Nut Nut case: a "Top" category set by you on a track is cleared to "none, set by you".
    const auto track = F.id ("DJ Nut Nut - Special Dedication.wav");
    const auto reese = F.id ("Dark_Reese_Bass_F#_174.wav");
    lib::setUserPrimaryCategory (*F.db, track, F.taxon ("loop.top"));
    REQUIRE (F.primary (track) == "loop.top");
    lib::clearUserCategory (*F.db, track);
    lib::clearUserCategory (*F.db, reese);
    const auto isNone = [&] (sv::db::Database& d, std::int64_t id)
    {
        return lib::categoryClearedByUser (d, id)
            && d.scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (id)
                            + " AND t.kind = 'category' AND l.state = 'active'") == 0;
    };
    CHECK (isNone (*F.db, track));
    CHECK (isNone (*F.db, reese));

    // Restart: the connection closed and the database opened again (migrations checked again).
    F.db.reset();
    F.db = sv::db::openLibraryDatabase (F.dbFile);
    CHECK (isNone (*F.db, track));
    CHECK (isNone (*F.db, reese));
    // An incremental rescan, then a full re-analysis.
    F.scan (false);
    CHECK (isNone (*F.db, reese));
    F.scan (true);
    CHECK (isNone (*F.db, track));
    CHECK (isNone (*F.db, reese));
    // Reclassification when the name, folder and content-type rules change version (as after an
    // upgrade): the metadata pass runs, and "none" holds.
    F.db->exec ("UPDATE analysis_stages SET version = 'old' WHERE stage IN ('filename', 'folder', 'content_type')");
    REQUIRE (lib::outdatedMetadataCount (*F.db) > 0);
    F.scan (false);
    CHECK (lib::outdatedMetadataCount (*F.db) == 0);
    CHECK (isNone (*F.db, track));
    CHECK (isNone (*F.db, reese));
    // Backup (File > Back Up Database), then that backup opened as the library database (restoring it).
    const auto backup = F.t.path / "backup" / "library.sqlite";
    fs::create_directories (backup.parent_path());
    F.db->backupTo (backup);
    {
        auto restored = sv::db::openLibraryDatabase (backup);
        CHECK (isNone (*restored, track));
        CHECK (isNone (*restored, reese));
    }
    // Reset returns the automatic value: for the track, still no instrument category (music).
    lib::resetUserCategory (*F.db, track, false);
    CHECK_FALSE (lib::categoryClearedByUser (*F.db, track));
    CHECK (F.activeCategories (track) == 0);
    lib::resetUserCategory (*F.db, reese, false);
    CHECK_FALSE (lib::categoryClearedByUser (*F.db, reese));
    CHECK (F.primary (reese).rfind ("bass", 0) == 0);
}

TEST_CASE ("Edits applied to several samples in one transaction follow the same rules as single edits (SV-R24)", "[edits]")
{
    Fixture F;
    const auto ids = std::vector<std::int64_t> { F.id ("Dark_Reese_Bass_F#_174.wav"), F.id ("Rhodes_EP_C3.wav") };
    std::vector<lib::UserFieldState> before;
    for (auto id : ids) before.push_back (lib::captureUserField (*F.db, id, "category"));
    {
        sv::db::Transaction t (*F.db);
        for (auto id : ids) lib::clearUserCategory (*F.db, id);
        t.commit();
    }
    for (auto id : ids) CHECK (lib::captureUserField (*F.db, id, "category").mode == lib::UserFieldState::Mode::cleared);
    F.scan (true);
    for (auto id : ids) CHECK (lib::categoryClearedByUser (*F.db, id));
    for (std::size_t i = 0; i < ids.size(); ++i) lib::restoreUserField (*F.db, ids[i], before[i], false);
    for (auto id : ids) CHECK (lib::captureUserField (*F.db, id, "category").mode == lib::UserFieldState::Mode::automatic);
}

// ---- edits of many samples (SV-BETA-022 follow-up, SV-R26) ------------------------------------------------------

// Where the time of a batch edit goes. Not a test of a limit: hidden, run by name for the record
// (sv_tests "Batch edit measurement*"). SQLite's own profile gives each statement's count and execution time; what is left
// of the wall time is compiling statements and C++.
TEST_CASE ("Batch edit measurement: time per statement for a rating, a tag and a category on many samples, and their undo", "[.][measure][edits]")
{
    namespace lib = sv::library;
    const int n = std::getenv ("SV_BATCH_ROWS") ? std::atoi (std::getenv ("SV_BATCH_ROWS")) : 13012;
    svtest::TempDir dir;
    auto db = sv::db::openLibraryDatabase (dir.path / "library.sqlite");
    db->setInteractive();
    svault::generateRows (*db, n, 1);
    std::vector<std::int64_t> ids;
    { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id"); while (st.step()) ids.push_back (st.int64 (0)); }
    const auto bass = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'bass'");
    struct Cost { long long count = 0, ns = 0; };
    std::map<std::string, Cost> costs;
    sqlite3_trace_v2 (db->handle(), SQLITE_TRACE_PROFILE, [] (unsigned, void* ctx, void* stmt, void* ns)
    {
        auto& c = (*static_cast<std::map<std::string, Cost>*> (ctx))[sqlite3_sql (static_cast<sqlite3_stmt*> (stmt))];
        ++c.count; c.ns += *static_cast<sqlite3_int64*> (ns);
        return 0;
    }, &costs);
    auto timed = [&] (const char* what, const std::function<void()>& f)
    {
        costs.clear();
        const auto t0 = std::chrono::steady_clock::now();
        f();
        const double wall = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        std::vector<std::pair<std::string, Cost>> v (costs.begin(), costs.end());
        std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.second.ns > b.second.ns; });
        double inSql = 0; long long runs = 0;
        for (auto& [q, c] : v) { inSql += (double) c.ns / 1e6; runs += c.count; }
        std::printf ("%s: %.0f ms wall for %d samples; executing SQL %.0f ms in %lld statements; the rest (compiling, C++) %.0f ms\n", what, wall, (int) ids.size(), inSql, runs, wall - inSql);
        for (std::size_t i = 0; i < v.size() && i < 8; ++i) std::printf ("    %6.0f ms  %7lld x  %.110s\n", (double) v[i].second.ns / 1e6, v[i].second.count, v[i].first.c_str());
    };
    auto batch = [&] (const char* what, const std::string& field, const std::function<void (std::int64_t)>& change)
    {
        std::vector<lib::UserFieldState> before, after;
        timed (what, [&]
        {
            sv::db::Transaction t (*db);
            for (auto id : ids) { before.push_back (lib::captureUserField (*db, id, field)); change (id); after.push_back (lib::captureUserField (*db, id, field)); }
            t.commit();
        });
        timed ("  its undo", [&]
        {
            sv::db::Transaction t (*db);
            for (std::size_t i = 0; i < ids.size(); ++i) lib::restoreUserField (*db, ids[i], before[i], false);
            t.commit();
        });
        timed ("  its redo", [&]
        {
            sv::db::Transaction t (*db);
            for (std::size_t i = 0; i < ids.size(); ++i) lib::restoreUserField (*db, ids[i], after[i], false);
            t.commit();
        });
    };
    auto together = [&] (const char* what, const std::string& field, const std::function<void (std::int64_t)>& change)
    {
        std::vector<lib::UserFieldState> before, after;
        timed (what, [&]
        {
            sv::db::Batch t (*db);
            for (auto id : ids) { before.push_back (lib::captureUserField (*db, id, field)); change (id); after.push_back (lib::captureUserField (*db, id, field)); }
            t.commit();
        });
        timed ("  its undo", [&]
        {
            sv::db::Batch t (*db);
            std::vector<std::pair<std::int64_t, const lib::UserFieldState*>> states;
            for (std::size_t i = 0; i < ids.size(); ++i) states.emplace_back (ids[i], &before[i]);
            lib::restoreUserFields (*db, states, false);
            t.commit();
        });
        timed ("  its redo", [&]
        {
            sv::db::Batch t (*db);
            std::vector<std::pair<std::int64_t, const lib::UserFieldState*>> states;
            for (std::size_t i = 0; i < ids.size(); ++i) states.emplace_back (ids[i], &after[i]);
            lib::restoreUserFields (*db, states, false);
            t.commit();
        });
    };
    if (std::getenv ("SV_BATCH_OLD") != nullptr)
    {
        batch ("rating", "rating", [&] (std::int64_t id) { lib::setRating (*db, id, 3); });
        batch ("tag", "tags", [&] (std::int64_t id) { lib::addTag (*db, id, "measured"); });
        batch ("category", "category", [&] (std::int64_t id) { lib::setUserPrimaryCategory (*db, id, bass); });
    }
    together ("batch: rating", "rating", [&] (std::int64_t id) { lib::setRating (*db, id, 3); });
    together ("batch: tag", "tags", [&] (std::int64_t id) { lib::addTag (*db, id, "measured"); });
    together ("batch: category", "category", [&] (std::int64_t id) { lib::setUserPrimaryCategory (*db, id, bass); });
    sqlite3_trace_v2 (db->handle(), 0, nullptr, nullptr);
}

namespace {
// The edits of several samples as they were made before db::Batch, copied from commit 199787ca and not to be kept in step
// with the library: what the present path must give the same result as.
namespace oldpath {
void refreshSearchText (sv::db::Database& db, std::int64_t id) { lib::refreshSearchText (db, id); }     // unchanged since
void note (sv::db::Database& db, std::int64_t id, std::optional<std::int64_t> taxon, const std::string& value, const char* action)
{
    db.prepare ("INSERT INTO label_feedback (sample_id, subject, taxon_id, new_value, action, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)")
        .bind (1, id).bind (2, "label").bindOpt (3, taxon).bind (4, value).bind (5, action).bind (6, sv::nowIso()).exec();
}
const char* const category = "taxon_id IN (SELECT id FROM taxonomy WHERE kind = 'category')";
void setCategory (sv::db::Database& db, std::int64_t id, std::int64_t taxon)
{
    sv::db::Transaction t (db);
    db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category'").bind (1, id).exec();
    db.prepare (std::string ("UPDATE sample_labels SET is_primary = 0, updated_at = ?2 WHERE sample_id = ?1 AND is_primary = 1 AND ") + category).bind (1, id).bind (2, sv::nowIso()).exec();
    db.prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, locked, updated_at)"
                " VALUES (?1, ?2, 'active', 'user_override', 1.0, 1, 0, ?3)"
                " ON CONFLICT (sample_id, taxon_id) DO UPDATE SET state = 'active', source = 'user_override', confidence = 1.0,"
                " is_primary = 1, updated_at = excluded.updated_at")
        .bind (1, id).bind (2, taxon).bind (3, sv::nowIso()).exec();
    note (db, id, taxon, "primary", "override");
    refreshSearchText (db, id);
    t.commit();
}
void clearCategory (sv::db::Database& db, std::int64_t id)
{
    sv::db::Transaction t (db);
    db.prepare (std::string ("DELETE FROM sample_labels WHERE sample_id = ?1 AND state = 'active' AND ") + category).bind (1, id).exec();
    db.prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)"
                " VALUES (?1, 'category', NULL, NULL, 'not_applicable', 'user_override', 1.0, 0, 0, ?2)"
                " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_state = 'not_applicable', source = 'user_override', updated_at = excluded.updated_at")
        .bind (1, id).bind (2, sv::nowIso()).exec();
    note (db, id, std::nullopt, "none", "override");
    refreshSearchText (db, id);
    t.commit();
}
void resetCategory (sv::db::Database& db, std::int64_t id)
{
    {
        sv::db::Transaction t (db);
        db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category'").bind (1, id).exec();
        db.prepare (std::string ("DELETE FROM sample_labels WHERE sample_id = ?1 AND state = 'active' AND (source IN ('user_confirmed','user_override') OR locked = 1) AND ") + category)
            .bind (1, id).exec();
        note (db, id, std::nullopt, "automatic", "unlock");
        t.commit();
    }
    lib::MetadataFilter f;                    // one file at a time, as then
    f.sampleId = id; f.force = true; f.skipDisabled = false;
    lib::updateMetadata (db, f, false);
}
void restore (sv::db::Database& db, std::int64_t id, const lib::UserFieldState& s)
{
    if (s.field != "category") { lib::restoreUserField (db, id, s, false); return; }
    if (s.mode == Mode::manual && s.taxon) setCategory (db, id, *s.taxon);
    else if (s.mode == Mode::cleared) clearCategory (db, id);
    else resetCategory (db, id);
}
} // namespace oldpath

/** Every row of every table, and every word of the search index with where it stands, without the times of writing. */
std::map<std::string, std::vector<std::string>> everything (sv::db::Database& db)
{
    std::map<std::string, std::vector<std::string>> out;
    std::vector<std::string> tables;
    { auto st = db.prepare ("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' AND name NOT LIKE 'sample_fts%' ORDER BY name"); while (st.step()) tables.push_back (st.text (0)); }
    for (const auto& t : tables)
    {
        std::string row;
        { auto st = db.prepare ("SELECT name FROM pragma_table_info('" + t + "') ORDER BY cid");
          while (st.step()) { const auto c = st.text (0); if (c.size() > 3 && c.substr (c.size() - 3) == "_at" && c != "superseded_at") continue;
                              row += (row.empty() ? "" : " || '|' || ") + (c == "superseded_at" ? std::string ("(superseded_at IS NOT NULL)") : "quote(\"" + c + "\")"); } }
        auto st = db.prepare ("SELECT " + row + " FROM \"" + t + "\" ORDER BY 1");
        auto& v = out[t];
        while (st.step()) v.push_back (st.text (0));
    }
    db.exec ("CREATE VIRTUAL TABLE IF NOT EXISTS temp.words USING fts5vocab (main, sample_fts, instance)");
    auto st = db.prepare ("SELECT term || '|' || doc || '|' || col || '|' || offset FROM temp.words ORDER BY 1");
    auto& v = out["(search index)"];
    while (st.step()) v.push_back (st.text (0));
    return out;
}
void requireSame (sv::db::Database& a, sv::db::Database& b)
{
    const auto x = everything (a), y = everything (b);
    REQUIRE (x.size() == y.size());
    for (const auto& [table, rows] : x)
    {
        INFO ("table " << table << ": " << rows.size() << " rows on the old path, " << y.at (table).size() << " on the new");
        const auto d = std::mismatch (rows.begin(), rows.end(), y.at (table).begin(), y.at (table).end());
        INFO ("first difference: old " << (d.first == rows.end() ? "(end)" : *d.first) << "\n                  new " << (d.second == y.at (table).end() ? "(end)" : *d.second));
        CHECK ((d.first == rows.end() && d.second == y.at (table).end()));
    }
}
} // namespace

TEST_CASE ("Batch edits store exactly what editing one sample after another stored: edit, undo and redo, row by row, with your, locked, rejected and cleared values (SV-R26, SV-BETA-022)", "[edits][batch]")
{
    // Undo reads the names again whatever state the library is in, and what it finds depends on the library's purpose.
    const std::string libraryIs = GENERATE (as<std::string>(), "online", "offline", "disabled", "reference");
    INFO ("the library is " << libraryIs);
    TempDir dir;
    const auto fileA = dir.path / "old.sqlite", fileB = dir.path / "new.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (fileA);
        svault::generateRows (*db, 600, 3);
        std::vector<std::int64_t> ids;
        { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id"); while (st.step()) ids.push_back (st.int64 (0)); }
        std::vector<std::int64_t> cats;
        { auto st = db->prepare ("SELECT id FROM taxonomy WHERE kind = 'category' ORDER BY id"); while (st.step()) cats.push_back (st.int64 (0)); }
        // Evidence of this build's name reading for all of them, then every kind of value a person or a rule protects.
        lib::MetadataFilter all; all.force = true; all.skipDisabled = false;
        lib::updateMetadata (*db, all, false);
        for (std::size_t i = 0; i < ids.size(); ++i)
        {
            const auto id = ids[i];
            const auto cat = cats[(i * 7) % cats.size()];
            switch (i % 10)
            {
                case 0: lib::setUserPrimaryCategory (*db, id, cat); break;
                case 1: lib::clearUserCategory (*db, id); break;
                case 2: { auto st = db->prepare ("SELECT taxon_id FROM sample_labels WHERE sample_id = ?1 AND state = 'active' LIMIT 1"); st.bind (1, id);
                          if (st.step()) { const auto t = st.int64 (0); st.reset(); lib::rejectLabel (*db, id, t); } break; }
                case 3: lib::setUserPrimaryCategory (*db, id, cat);        // a locked label is the person's: nothing else in the library locks one
                        db->exec ("UPDATE sample_labels SET locked = 1 WHERE is_primary = 1 AND sample_id = " + std::to_string (id)); break;
                case 4: lib::addTag (*db, id, "already"); lib::setRating (*db, id, 5); break;
                case 5: lib::setNotes (*db, id, "mine, bass"); lib::setFavourite (*db, id, true); break;
                case 6: lib::setUserAttribute (*db, id, "bpm", 171.0, std::nullopt, true); break;
                case 7: lib::setUserAttribute (*db, id, "root_note", std::nullopt, std::nullopt, false); break;
                default: break;
            }
        }
        db->exec (libraryIs == "disabled" ? std::string ("UPDATE libraries SET enabled = 0") : libraryIs == "reference" ? std::string ("UPDATE libraries SET purpose = 'reference'")
                                                                                             : "UPDATE libraries SET state = '" + libraryIs + "'");
        db->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
    }
    fs::copy_file (fileA, fileB);
    auto a = sv::db::openLibraryDatabase (fileA), b = sv::db::openLibraryDatabase (fileB);
    requireSame (*a, *b);
    std::vector<std::int64_t> ids;                       // not all of them: the others must not change on either path
    { auto st = a->prepare ("SELECT id FROM sample_files WHERE id % 3 <> 0 ORDER BY filename, id"); while (st.step()) ids.push_back (st.int64 (0)); }
    const auto taxon = a->scalarInt ("SELECT id FROM taxonomy WHERE kind = 'category' AND slug = 'bass'");
    REQUIRE (taxon > 0);
    int savepoints = 0, vocabularies = 0;
    std::pair<int*, int*> counts { &savepoints, &vocabularies };
    sqlite3_trace_v2 (b->handle(), SQLITE_TRACE_STMT, [] (unsigned, void* ctx, void* stmt, void*)
    {
        const std::string q = sqlite3_sql (static_cast<sqlite3_stmt*> (stmt));
        auto& c = *static_cast<std::pair<int*, int*>*> (ctx);
        if (q.rfind ("SAVEPOINT", 0) == 0) ++*c.first;
        if (q.rfind ("SELECT id, kind, slug", 0) == 0) ++*c.second;
        return 0;
    }, &counts);

    using Edit = std::function<void (sv::db::Database&, std::int64_t)>;
    struct Case { const char* name; std::string field; Edit before, now; };
    const Case cases[] = {
        { "rating", "rating", [] (auto& d, auto id) { lib::setRating (d, id, 2); }, [] (auto& d, auto id) { lib::setRating (d, id, 2); } },
        { "favourite", "favourite", [] (auto& d, auto id) { lib::setFavourite (d, id, true); }, [] (auto& d, auto id) { lib::setFavourite (d, id, true); } },
        { "add a tag", "tags", [] (auto& d, auto id) { lib::addTag (d, id, "batch tag"); }, [] (auto& d, auto id) { lib::addTag (d, id, "batch tag"); } },
        { "add a tag some have", "tags", [] (auto& d, auto id) { lib::addTag (d, id, "already"); }, [] (auto& d, auto id) { lib::addTag (d, id, "already"); } },
        { "remove a tag", "tags", [] (auto& d, auto id) { lib::removeTag (d, id, "already"); }, [] (auto& d, auto id) { lib::removeTag (d, id, "already"); } },
        { "category", "category", [taxon] (auto& d, auto id) { oldpath::setCategory (d, id, taxon); }, [taxon] (auto& d, auto id) { lib::setUserPrimaryCategory (d, id, taxon); } },
    };
    for (const auto& c : cases)
    {
        INFO ("edit: " << c.name);
        std::vector<lib::UserFieldState> beforeA, afterA, beforeB, afterB;
        {
            sv::db::Transaction t (*a);
            for (auto id : ids) { beforeA.push_back (lib::captureUserField (*a, id, c.field)); c.before (*a, id); afterA.push_back (lib::captureUserField (*a, id, c.field)); }
            t.commit();
        }
        {
            sv::db::Batch t (*b);
            for (auto id : ids) { beforeB.push_back (lib::captureUserField (*b, id, c.field)); c.now (*b, id); afterB.push_back (lib::captureUserField (*b, id, c.field)); }
            t.commit();
        }
        CHECK (beforeA == beforeB);
        CHECK (afterA == afterB);
        { INFO ("after the edit"); requireSame (*a, *b); }
        auto go = [&] (const std::vector<lib::UserFieldState>& toA, const std::vector<lib::UserFieldState>& toB)
        {
            {
                sv::db::Transaction t (*a);
                for (std::size_t i = 0; i < ids.size(); ++i) oldpath::restore (*a, ids[i], toA[i]);
                t.commit();
            }
            sv::db::Batch t (*b);
            std::vector<std::pair<std::int64_t, const lib::UserFieldState*>> states;
            for (std::size_t i = 0; i < ids.size(); ++i) states.emplace_back (ids[i], &toB[i]);
            lib::restoreUserFields (*b, states, false);
            t.commit();
        };
        go (beforeA, beforeB);
        { INFO ("after Undo"); requireSame (*a, *b); }
        go (afterA, afterB);
        { INFO ("after Redo"); requireSame (*a, *b); }
        go (beforeA, beforeB);
        { INFO ("after Undo again"); requireSame (*a, *b); }
    }
    // Search finds what the edits left, for a sample edited twice in one batch too.
    {
        sv::db::Batch t (*b);
        lib::addTag (*b, ids[0], "zzfirst"); lib::addTag (*b, ids[0], "zzsecond"); lib::removeTag (*b, ids[0], "zzfirst");
        t.commit();
        CHECK (b->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'zzsecond'") == 1);
        CHECK (b->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'zzfirst'") == 0);
    }
    // Why it is quick, as counts and not as a time: no savepoint for each sample, the vocabulary read once for each Undo.
    CHECK (savepoints == 0);
    CHECK (vocabularies <= 2);
    sqlite3_trace_v2 (b->handle(), 0, nullptr, nullptr);
    b->exec ("INSERT INTO sample_fts (sample_fts) VALUES ('integrity-check')");
    CHECK (b->checkIntegrity (false).ok);
    // The values the edits must not have lost, on the new path, after the last Undo.
    CHECK (b->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'rejected'") == a->scalarInt ("SELECT count(*) FROM sample_labels WHERE state = 'rejected'"));
    CHECK (b->scalarInt ("SELECT count(*) FROM sample_attributes WHERE locked = 1") > 0);
}

TEST_CASE ("A batch is one transaction: a part that fails takes everything back, statements in use together stay apart, nothing is held afterwards (SV-R26)", "[db][batch]")
{
    TempDir dir;
    const auto file = dir.path / "library.sqlite";
    auto db = sv::db::openLibraryDatabase (file);
    svault::generateRows (*db, 20, 1);
    const auto was = everything (*db);
    SECTION ("a part that throws, and is not caught inside")
    {
        CHECK_THROWS ([&]
        {
            sv::db::Batch t (*db);
            lib::setRating (*db, 1, 4);
            lib::addTag (*db, 2, "lost");
            db->exec ("INSERT INTO sample_tags (sample_id, tag_id, source) VALUES (1, 999999, 'user')");     // no such tag
            t.commit();
        }());
        CHECK (everything (*db) == was);
        CHECK_FALSE (db->inTransaction());
        const int hadTags = (int) lib::captureUserField (*db, 2, "tags").tags.size();
        lib::setRating (*db, 1, 4);                                                  // the next edit, and the next batch, work
        { sv::db::Batch t (*db); lib::addTag (*db, 2, "kept"); t.commit(); }
        CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = 1") == 4);
        CHECK ((int) lib::captureUserField (*db, 2, "tags").tags.size() == hadTags + 1);
    }
    SECTION ("a part that failed and was caught: the batch refuses to commit")
    {
        CHECK_THROWS ([&]
        {
            sv::db::Batch t (*db);
            lib::setRating (*db, 1, 4);
            { sv::db::Transaction part (*db); lib::setRating (*db, 2, 4); }                                   // not committed
            t.commit();
        }());
        CHECK (everything (*db) == was);
    }
    SECTION ("a category over a locked automatic label, which the database refuses: refused whole, as one after another")
    {
        db->exec ("UPDATE sample_labels SET locked = 1 WHERE is_primary = 1 AND source NOT IN ('user_confirmed', 'user_override') AND sample_id = 5");
        const auto locked = everything (*db);
        const auto taxon = db->scalarInt ("SELECT id FROM taxonomy WHERE kind = 'category' AND slug = 'bass'");
        REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_labels WHERE locked = 1") == 1);
        CHECK_THROWS (oldpath::setCategory (*db, 5, taxon));
        CHECK_THROWS ([&] { sv::db::Batch t (*db); for (std::int64_t id : { 4, 5, 6 }) lib::setUserPrimaryCategory (*db, id, taxon); t.commit(); }());
        CHECK (everything (*db) == locked);
    }
    SECTION ("not committed at all")
    {
        { sv::db::Batch t (*db); lib::setRating (*db, 1, 4); }
        CHECK (everything (*db) == was);
        CHECK_FALSE (db->inTransaction());
    }
    SECTION ("the same text used twice at a time")
    {
        sv::db::Batch t (*db);
        auto one = db->prepare ("SELECT id FROM sample_files WHERE id >= ?1 ORDER BY id"), two = db->prepare ("SELECT id FROM sample_files WHERE id >= ?1 ORDER BY id");
        one.bind (1, 3); two.bind (1, 9);
        REQUIRE (one.step()); REQUIRE (two.step());
        CHECK (one.int64 (0) == 3); CHECK (two.int64 (0) == 9);
        { auto moved = std::move (one); REQUIRE (moved.step()); CHECK (moved.int64 (0) == 4); }
        auto three = db->prepare ("SELECT id FROM sample_files WHERE id >= ?1 ORDER BY id");                  // the one given back: from its start, nothing bound
        CHECK_FALSE (three.step());
        REQUIRE (two.step()); CHECK (two.int64 (0) == 10);
        two.reset();
        t.commit();
    }
    SECTION ("a statement still held in the middle of its rows when the batch commits holds no snapshot")
    {
        auto other = sv::db::openLibraryDatabase (file);
        sv::db::Batch t (*db);
        auto held = db->prepare ("SELECT id FROM sample_files ORDER BY id");
        REQUIRE (held.step());
        lib::setRating (*db, 1, 4);
        t.commit();
        lib::setRating (*other, 2, 3);                                               // another connection writes,
        CHECK_NOTHROW (lib::setRating (*db, 3, 2));                                  // then this one, with `held` still alive
        CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = 2") == 3);
    }
    SECTION ("another connection writes at once afterwards; a batch inside a transaction is refused")
    {
        { sv::db::Batch t (*db); lib::setRating (*db, 1, 4); (void) db->scalarInt ("SELECT count(*) FROM sample_files"); t.commit(); }
        auto other = sv::db::openLibraryDatabase (file);
        lib::setRating (*other, 2, 3);
        lib::setRating (*db, 3, 2);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_user WHERE rating IN (2, 3, 4) AND sample_id IN (1, 2, 3)") == 3);
        sv::db::Transaction t (*db);
        CHECK_THROWS (sv::db::Batch (*db));
    }
}

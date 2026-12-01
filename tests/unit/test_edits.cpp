// Round 5: reset, clear and set for your metadata (SV-R24), and warning acknowledgements (SV-R29).
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/search/Search.h"
#include "PitchWarning.h"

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

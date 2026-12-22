#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "MenuSearch.h"
#include "NoteEntry.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/library/Stages.h"
#include <fstream>
#include <sstream>

using namespace svtest;
namespace lib = sv::library;

// The owner's acceptance test of 22 December 2026 (D-57): SV-BETA-008, 009, 017 and 018.
namespace {
std::string bytes (const fs::path& p) { std::ifstream in (p, std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str(); }
void scan (const fs::path& file, lib::ScanOptions o = {}) { lib::Scanner s (file, o); s.start(); s.wait(); }
std::string primary (sv::db::Database& db, const std::string& name)
{
    return db.scalarText ("SELECT COALESCE((SELECT t.slug FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id JOIN sample_files s ON s.id = l.sample_id"
                          " WHERE s.filename = '" + name + "' AND l.is_primary = 1 AND l.state = 'active'), '')");
}
} // namespace

TEST_CASE ("SV-BETA-009: a generic FX is a sound effect; a vocal effect needs a voice in the name or folder", "[library][owner]")
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    const auto v = lib::Vocabulary::load (*db);
    auto cat = [&] (const char* stem, std::vector<std::string> folders) { auto p = lib::parseName (v, stem, folders); auto* h = p.primaryCategory(); return h ? h->term.slug : std::string(); };
    auto hasVocal = [&] (const char* stem, std::vector<std::string> folders) { auto p = lib::parseName (v, stem, folders); for (auto& h : p.categories) if (h.term.slug.rfind ("vocals", 0) == 0) return true; return false; };
    const std::vector<std::string> pack { "ACID_LAB_VOL_2_SAMPLE_PACK", "09 FX" };
    for (auto* n : { "Amun Re FX_01", "Ancient Tribes FX_01", "Creation Dub FX_01", "FX_01", "Sfx_Hit", "Dark FX" })
    {
        CAPTURE (n);
        CHECK (cat (n, pack).rfind ("fx", 0) == 0);
        CHECK_FALSE (hasVocal (n, pack));
    }
    CHECK (cat ("Amun Re FX_01", pack) == "fx");
    CHECK (cat ("Riser_FX_02", pack) == "fx.riser");
    CHECK (cat ("Ragga Pack FX_01", {}) != "vocals.fx");
    // Vocal evidence, in the name or in a folder.
    CHECK (cat ("Vocal FX 01", {}) == "vocals.fx");
    CHECK (cat ("Vox_FX_03", { "Pack" }) == "vocals.fx");
    CHECK (cat ("Weird_FX_01", { "Vocals" }) == "vocals.fx");
    CHECK (cat ("Vocal Effect 2", {}) == "vocals.fx");
    CHECK (cat ("Whisper_FX", {}).rfind ("vocals", 0) == 0);
    // The word alone, in the vocabulary, is sound effects only.
    const auto* fx = v.lookup ("fx");
    REQUIRE (fx != nullptr);
    for (auto& t : *fx) CHECK (t.slug == "fx");
}

TEST_CASE ("SV-BETA-009: existing files classified again keep every value you set", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "ACID_LAB_VOL_2_SAMPLE_PACK";
    for (auto* n : { "Amun Re FX_01.wav", "Ancient Tribes FX_01.wav", "Creation Dub FX_01.wav", "Mine FX_01.wav" }) writeWav (root / "09 FX" / n, noise (0.3, 0.3, 44100, (unsigned) n[0]), 44100, 1);
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    auto db = sv::db::openLibraryDatabase (file);
    const auto vocal = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'vocals.fx'"), kick = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'drums.kick'");
    auto id = [&] (const char* n) { return db->scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + n + "'"); };
    // As the earlier rules left it: Vocal effect, automatic.
    db->exec ("DELETE FROM sample_labels");
    db->prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, locked, updated_at) SELECT id, ?1, 'active', 'filename', 0.65, 1, 0, 'x' FROM sample_files").bind (1, vocal).exec();
    db->prepare ("INSERT INTO assertions (sample_id, subject, taxon_id, source, confidence, producer, evidence_json, created_at) SELECT id, 'label', ?1, 'filename', 0.65, 'name-parser/1.4', '{}', 'x' FROM sample_files").bind (1, vocal).exec();
    lib::setUserPrimaryCategory (*db, id ("Mine FX_01.wav"), vocal);                 // you chose the same one: it is yours
    lib::setUserPrimaryCategory (*db, id ("Creation Dub FX_01.wav"), kick);
    lib::clearUserCategory (*db, id ("Ancient Tribes FX_01.wav"));
    lib::setRating (*db, id ("Amun Re FX_01.wav"), 4);
    lib::MetadataFilter force; force.force = true;
    CHECK (lib::updateMetadata (*db, force, false) == 4);
    CHECK (primary (*db, "Amun Re FX_01.wav") == "fx");
    CHECK (primary (*db, "Mine FX_01.wav") == "vocals.fx");
    CHECK (primary (*db, "Creation Dub FX_01.wav") == "drums.kick");
    CHECK (primary (*db, "Ancient Tribes FX_01.wav").empty());
    CHECK (db->scalarInt ("SELECT rating FROM sample_user") == 4);
}

TEST_CASE ("SV-BETA-008, D-57: values you set survive reclassification, a full rescan, changed audio and new suggestions", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    WavOptions o; o.smplRoot = 60;
    writeWav (root / "808_Bass_01_F.wav", sine (43.65, 0.5, 1.5, 44100), 44100, 1, o);
    writeWav (root / "Second_Bass_F.wav", sine (43.65, 0.5, 1.5, 44100), 44100, 1, o);
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    std::int64_t a = 0, b = 0, reese = 0;
    std::vector<lib::UserFieldState> before;
    const char* fields[] = { "root_note", "bpm", "key", "category", "content_type" };
    auto states = [&] (sv::db::Database& db) { std::vector<lib::UserFieldState> v; for (auto id : { a, b }) for (auto* f : fields) v.push_back (lib::captureUserField (db, id, f)); return v; };
    {
        auto db = sv::db::openLibraryDatabase (file);
        a = db->scalarInt ("SELECT id FROM sample_files WHERE filename = '808_Bass_01_F.wav'"); b = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Second_Bass_F.wav'");
        reese = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'bass.reese'");
        lib::setUserAttribute (*db, a, "root_note", 31.0, std::nullopt, false);
        lib::setUserAttribute (*db, a, "bpm", 151.0, std::nullopt, false);
        lib::setUserAttribute (*db, a, "key", std::nullopt, std::string ("D# major"), false);
        lib::setUserPrimaryCategory (*db, a, reese);
        lib::setUserContentType (*db, a, std::string ("loop"), false);
        for (auto* f : { "root_note", "bpm", "key" }) lib::clearUserAttribute (*db, b, f);      // "none, set by you" is a value too
        lib::clearUserCategory (*db, b);
        before = states (*db);
        for (std::size_t i = 0; i < before.size(); ++i) if (before[i].field != "content_type" || i < 5) CHECK (before[i].mode != lib::UserFieldState::Mode::automatic);
        lib::MetadataFilter force; force.force = true;
        CHECK (lib::updateMetadata (*db, force, false) == 2);
        CHECK (states (*db) == before);
    }
    lib::ScanOptions full; full.full = true; full.suggestions = true;
    scan (file, full);
    { auto db = sv::db::openLibraryDatabase (file); CHECK (states (*db) == before); }
    // The audio itself changes: measured again, and still yours.
    writeWav (root / "808_Bass_01_F.wav", sine (220.0, 0.5, 2.0, 44100), 44100, 1, o);
    writeWav (root / "Second_Bass_F.wav", sine (220.0, 0.5, 2.0, 44100), 44100, 1, o);
    const auto audio = bytes (root / "808_Bass_01_F.wav");
    scan (file, full);
    auto db = sv::db::openLibraryDatabase (file);
    CHECK (std::abs (db->scalarInt ("SELECT CAST(round(f0_hz) AS INTEGER) FROM sample_features WHERE sample_id = " + std::to_string (a)) - 220) <= 2);
    CHECK (states (*db) == before);
    CHECK (bytes (root / "808_Bass_01_F.wav") == audio);
}

TEST_CASE ("SV-BETA-008: the evidence for a root note is kept apart, and answers to suggestions change no value", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    WavOptions o; o.smplRoot = 60;                                        // C3 in the file, whatever the sound is
    writeWav (root / "808_Bass_01_F.wav", sine (43.65, 0.5, 1.5, 44100), 44100, 1, o);
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    auto db = sv::db::openLibraryDatabase (file);
    const auto id = db->scalarInt ("SELECT id FROM sample_files");
    const auto ev = lib::rootNoteEvidence (*db, id);
    REQUIRE (ev.size() == 2);
    CHECK (ev[0].source == "embedded"); CHECK (ev[0].midi == 60);
    CHECK (ev[1].source == "dsp"); CHECK (ev[1].midi == 29);
    REQUIRE (ev[1].hz); CHECK (std::abs (*ev[1].hz - 43.65) < 0.5);
    CHECK (lib::nameNoteWithoutOctave (*db, id, "filename") == 5);
    CHECK_FALSE (lib::nameNoteWithoutOctave (*db, id, "folder"));
    auto resolved = [&] { return db->scalarText ("SELECT source || ' ' || value_num FROM sample_attributes WHERE attr_key = 'root_note'"); };
    const auto was = resolved();
    CHECK_FALSE (lib::suggestionRejected (*db, id, "root_note", "root-note/0.3.0", "F0"));
    lib::answerSuggestion (*db, id, "root_note", "root-note/0.3.0", "F0", false);
    CHECK (lib::suggestionRejected (*db, id, "root_note", "root-note/0.3.0", "F0"));
    CHECK_FALSE (lib::suggestionRejected (*db, id, "root_note", "root-note/0.3.0", "F1"));     // another value is another suggestion
    CHECK_FALSE (lib::suggestionRejected (*db, id, "root_note", "root-note/0.4.0", "F0"));
    CHECK (resolved() == was);
    lib::answerSuggestion (*db, id, "root_note", "root-note/0.3.0", "F0", true);
    CHECK_FALSE (lib::suggestionRejected (*db, id, "root_note", "root-note/0.3.0", "F0"));
}

TEST_CASE ("SV-BETA-018: a typed root note is read, or refused with the reason", "[inspector][owner]")
{
    using sv::gui::noteentry::parse;
    CHECK (parse ("F1", false).midi == 41); CHECK (parse ("f1", false).midi == 41); CHECK (parse (" F 1 ", false).midi == 41);
    CHECK (parse ("F1", true).midi == 29); CHECK (parse ("C3", false).midi == 60); CHECK (parse ("C4", true).midi == 60);
    CHECK (parse ("F#-1", false).midi == 18); CHECK (parse ("Bb2", false).midi == 58); CHECK (parse ("b2", false).midi == 59); CHECK (parse ("Cb3", false).midi == 59);
    CHECK (parse ("60", false).midi == 60); CHECK (parse ("0", false).midi == 0); CHECK (parse ("127", false).midi == 127);
    for (auto* ok : { "F1", "60", "C-2", "G8" }) CHECK (parse (ok, false).problem.empty());
    CHECK_FALSE (parse ("", false).midi); CHECK (parse ("  ", false).problem.empty());
    for (auto* bad : { "F", "F#", "Bb", "H1", "none", "F99", "G9", "128", "999", "F1x", "F-", "-1", "1.5" })
    {
        CAPTURE (bad);
        CHECK_FALSE (parse (bad, false).midi);
        CHECK_FALSE (parse (bad, false).problem.empty());
    }
    CHECK (parse ("F", false).problem.find ("octave") != std::string::npos);
    CHECK (parse ("F#", false).problem.find ("F#1") != std::string::npos);
}

TEST_CASE ("SV-BETA-017: typing in a long menu finds the entry, shows it with its parents and children, and highlights it", "[inspector][owner]")
{
    using namespace sv::gui::menusearch;
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    std::vector<Entry> all { { 1000, "Automatic: none", 0, {}, false }, { 1001, "No category", 0, {}, false } };
    int id = 1;
    for (auto& t : lib::Vocabulary::load (*db).all()) if (t.kind == "category") all.push_back ({ id++, t.name, t.depth, { t.slug.substr (t.slug.rfind ('.') + 1) }, false });
    auto texts = [&] (const Result& r) { std::vector<std::string> v; for (auto& s : r.rows) v.push_back (all[s.index].text); return v; };
    auto lit = [&] (const Result& r) { return r.highlighted < 0 ? std::string() : all[r.rows[(std::size_t) r.highlighted].index].text; };
    for (auto* typed : { "sound", "SOUND", "  Sound eff" })
    {
        const auto r = filter (all, typed, 1000);
        CHECK (lit (r) == "Sound effects");
        const auto v = texts (r);
        for (auto* child : { "Impact", "Riser", "Foley" }) CHECK (std::find (v.begin(), v.end(), child) != v.end());
        CHECK (std::find (v.begin(), v.end(), "Kick") == v.end());
    }
    CHECK (lit (filter (all, "fx", 1000)) == "Sound effects");                      // by its short word; the broader entry first
    CHECK (lit (filter (all, "riser", 1000)) == "Riser");
    const auto riser = texts (filter (all, "riser", 1000));
    CHECK (riser.front() == "Sound effects");                                       // under its parent
    CHECK (lit (filter (all, "kick", 1000)) == "Kick");
    CHECK (filter (all, "zzzz", 1000).rows.empty());
    CHECK (filter (all, "zzzz", 1000).highlighted == -1);
    const auto untouched = filter (all, "", 1001);
    CHECK (untouched.rows.size() == all.size());
    CHECK (lit (untouched) == "No category");
}

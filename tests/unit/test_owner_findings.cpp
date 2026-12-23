#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "Synthetic.h"
#include "MenuSearch.h"
#include "NameRulesCorpus.h"
#include "FaultVfs.h"
#include "NoteEntry.h"
#include "sv/core/Json.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/library/Stages.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/search/Search.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#if ! defined (_WIN32)
 #include <csignal>
 #include <sys/wait.h>
 #include <unistd.h>
#endif
#include <sstream>
#include <atomic>
#include <chrono>
#include <thread>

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
    for (auto* n : { "Amun Re FX_01", "Ancient Tribes FX_01", "Creation Dub FX_01", "FX_01", "Sfx_03", "Dark FX" })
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
    auto hasEffect = [&] (const char* stem, std::vector<std::string> folders) { auto p = lib::parseName (v, stem, folders); for (auto& h : p.categories) if (h.term.slug == "vocals.fx") return true; return false; };
    CHECK (hasEffect ("Vocal chop FX_01", {}));                 // the voice is inside a longer phrase
    CHECK (hasEffect ("Vocal Loop 02", { "FX" }));
    CHECK (cat ("FX_01", { "Vocal loop" }) == "vocals.fx");
    CHECK (hasEffect ("chop FX_01", { "Vocal chop" }));
    CHECK_FALSE (hasEffect ("FX chop", {}));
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
    const auto vocabulary = lib::Vocabulary::load (*db);
    for (auto& t : vocabulary.all()) if (t.kind == "category") all.push_back ({ id++, t.name, t.depth, { t.slug.substr (t.slug.rfind ('.') + 1) }, false });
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

TEST_CASE ("SV-BETA-009: against the rules before, only an FX that was a Vocal effect without a voice changes", "[library][owner][namerules]")
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    const auto v = lib::Vocabulary::load (*db);
    std::vector<std::string> synonyms;
    { auto st = db->prepare ("SELECT synonyms FROM taxonomy WHERE synonyms IS NOT NULL ORDER BY id");
      while (st.step()) if (auto j = sv::json::parse (st.text (0))) for (auto& s : j->items()) synonyms.push_back (s.asString()[0] == '=' ? s.asString().substr (1) : s.asString()); }
    std::map<std::string, std::string> old;
    { std::ifstream in (fs::path (SV_SOURCE_DIR) / "tests" / "unit" / "fixtures" / "name-rules" / "name-parser-1.4.txt");
      std::string line; while (std::getline (in, line)) { if (! line.empty() && line.back() == '\r') line.pop_back(); if (const auto tab = line.find ('\t'); tab != std::string::npos) old[line.substr (0, tab)] = line.substr (tab + 1); } }
    // Every changed outcome is committed too; the list and the rules must agree.
    std::map<std::string, std::string> listed;
    { std::ifstream in (fs::path (SV_SOURCE_DIR) / "tests" / "unit" / "fixtures" / "name-rules" / "changes-1.4-to-1.5.txt");
      std::string line; while (std::getline (in, line)) { if (! line.empty() && line.back() == '\r') line.pop_back(); if (line.empty() || line[0] == '#') continue; const auto tab = line.find ('\t'); REQUIRE (tab != std::string::npos); listed[line.substr (0, tab)] = line.substr (tab + 1); } }
    auto categoriesOf = [] (const std::string& s) { return s.substr (0, s.find (" genres=")); };
    auto isEffect = [] (const std::string& s) { return s.find ("vocals.fx:") != std::string::npos; };
    std::set<std::string> seen;
    int compared = 0, changed = 0, voices = 0;
    for (const auto& n : namerules::corpus (namerules::words (v, synonyms)))
    {
        const auto key = namerules::key (n), now = namerules::outcome (v, n);
        if (! seen.insert (key).second) continue;
        CAPTURE (key);
        REQUIRE (old.count (key) == 1);
        const auto& was = old[key];
        INFO ("before: " << was); INFO ("now:    " << now);
        ++compared;
        CHECK ((isEffect (was) || ! isEffect (now)));                               // nothing becomes a Vocal effect
        if (namerules::saysVoice (key)) { if (isEffect (was)) ++voices; CHECK (was == now); }   // with a voice, nothing changes at all
        else CHECK_FALSE (isEffect (now));                                           // without one, no FX is a Vocal effect
        if (was == now) { CHECK (listed.count (key) == 0); continue; }
        ++changed;
        CHECK (listed[key] == categoriesOf (was) + "\t" + categoriesOf (now));
        // The only change allowed: the label vocals.fx, made from the word "fx", is gone; everything else is the same.
        std::string without = was;
        const auto at = without.find ("vocals.fx:");
        REQUIRE (at != std::string::npos);
        auto end = without.find_first_of (", ", at);
        if (without[end] == ',') without.erase (at, end - at + 1);
        else { without.erase (at, end - at); if (without[at - 1] == ',') without.erase (at - 1, 1); }
        const auto rest = [] (const std::string& s) { return s.substr (s.find (" categories=")); };
        CHECK (rest (without) == rest (now));
        // And the primary category changes only from Vocal effect.
        const auto primaryOf = [] (const std::string& s) { return s.substr (8, s.find (' ') - 8); };
        if (primaryOf (was) != primaryOf (now)) CHECK (primaryOf (was) == "vocals.fx");
    }
    CHECK (voices > 300);
    CHECK ((int) listed.size() == changed);
    WARN (compared << " names compared, " << changed << " changed; " << voices << " Vocal effects with a voice kept");
    CHECK (compared > 1500);
    CHECK (changed > 0);
}

namespace {
/** Everything automatic, and everything of yours, about the names, without ids and times. */
std::string nameState (sv::db::Database& db)
{
    std::string out;
    auto add = [&] (const char* sql) { auto st = db.prepare (sql); while (st.step()) out += st.text (0) + "\n"; };
    add ("SELECT s.rel_path || '|' || t.slug || '|' || l.state || '|' || l.source || '|' || l.confidence || '|' || l.is_primary || '|' || l.locked FROM sample_labels l"
         " JOIN sample_files s ON s.id = l.sample_id JOIN taxonomy t ON t.id = l.taxon_id ORDER BY 1");
    add ("SELECT s.rel_path || '|' || a.attr_key || '|' || COALESCE(a.value_num, '') || '|' || COALESCE(a.value_text, '') || '|' || a.source || '|' || a.locked FROM sample_attributes a JOIN sample_files s ON s.id = a.sample_id ORDER BY 1");
    add ("SELECT s.rel_path || '|' || a.subject || '|' || COALESCE(a.taxon_id, '') || '|' || COALESCE(a.value_num, '') || '|' || a.source || '|' || a.producer FROM assertions a JOIN sample_files s ON s.id = a.sample_id WHERE a.superseded_at IS NULL ORDER BY 1");
    add ("SELECT rel_path || '|' || status || '|' || COALESCE(content_type, '') FROM sample_files ORDER BY 1");
    return out;
}
} // namespace

TEST_CASE ("SV-BETA-009: the update of names, stopped part-way and started again, ends as an uninterrupted one; offline files are updated and never marked missing", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Pack";
    for (int i = 0; i < 160; ++i) writeWav (root / (i % 2 ? "09 FX" : "Vocals") / ("Tribe FX_" + std::to_string (i) + ".wav"), noise (0.3, 0.02, 8000, (unsigned) i + 1), 8000, 1);
    auto build = [&] (const fs::path& file)
    {
        { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
        scan (file);
        auto db = sv::db::openLibraryDatabase (file);
        db->exec ("UPDATE analysis_stages SET version = 'filename/1.4' WHERE stage = 'filename'");      // as the build before left it
        db->exec ("UPDATE analysis_stages SET version = 'folder/1.3' WHERE stage = 'folder'");
        CHECK (lib::outdatedMetadataCount (*db, 0) == 160);
        return db;
    };
    auto whole = build (t.path / "a.sqlite"), stopped = build (t.path / "b.sqlite");
    CHECK (lib::updateMetadata (*whole, {}, false) == 160);
    std::atomic<bool> cancel { false };
    std::atomic<std::int64_t> done { 0 };
    std::int64_t first = 0;
    {
        std::thread stop ([&] { while (done.load() < 16) std::this_thread::yield(); cancel = true; });
        first = lib::updateMetadata (*stopped, {}, false, &cancel, &done);
        stop.join();
    }
    CHECK (first >= 16);
    CHECK (lib::outdatedMetadataCount (*stopped, 0) == 160 - first);
    // The drive goes away before the update goes on: names need no disk.
    stopped->exec ("UPDATE libraries SET state = 'offline'");
    fs::rename (root, t.path / "away");
    CHECK (first + lib::updateMetadata (*stopped, {}, false) == 160);
    CHECK (lib::outdatedMetadataCount (*stopped, 0) == 0);
    CHECK (lib::updateMetadata (*stopped, {}, false) == 0);                 // nothing is done twice
    CHECK (stopped->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    CHECK (nameState (*stopped) == nameState (*whole));
}

TEST_CASE ("SV-BETA-009: edits made while names are updated are kept and do not stop the update", "[library][owner]")
{
    TempDir t;
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); svault::generateRows (*db, 800, 5); db->exec ("DELETE FROM analysis_stages WHERE stage IN ('filename', 'folder')"); }
    auto db = sv::db::openLibraryDatabase (file), app = sv::db::openLibraryDatabase (file);
    app->setInteractive();                                                          // as the app's own connection
    std::atomic<bool> running { true };
    std::atomic<int> edits { 0 }, failed { 0 };
    // The generated library already has ratings on every seventh sample; those the edits do not reach must stay as they are.
    const char* others = "SELECT group_concat(sample_id || '=' || COALESCE(rating, '')) FROM (SELECT * FROM sample_user WHERE sample_id > ?1 ORDER BY sample_id)";
    auto ratingsAfter = [&] (std::int64_t id) { auto st = db->prepare (others); st.bind (1, id); return st.step() ? st.text (0) : std::string(); };
    std::vector<std::string> before;
    for (int i = 0; i <= 200; ++i) before.push_back (ratingsAfter (i));
    std::thread person ([&]
    {
        for (int i = 0; running && i < 200; ++i)
        {
            try { lib::setRating (*app, i + 1, i % 5 + 1); ++edits; } catch (const std::exception&) { ++failed; }
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
    });
    std::string problem;
    std::int64_t n = 0;
    try { n = lib::updateMetadata (*db, {}, false); } catch (const std::exception& e) { problem = e.what(); }
    running = false;
    person.join();
    CHECK (problem == "");
    CHECK (n == 800);
    CHECK (failed == 0);
    CHECK (edits >= 3);                                                             // they did overlap
    CHECK (db->scalarInt (std::string ("SELECT count(*) FROM sample_user WHERE rating = sample_id - 1 - (sample_id - 1) / 5 * 5 + 1 AND sample_id <= ") + std::to_string (edits.load())) == edits);
    CHECK_FALSE (before[(std::size_t) edits.load()].empty());
    CHECK (ratingsAfter (edits.load()) == before[(std::size_t) edits.load()]);
    CHECK (lib::outdatedMetadataCount (*db, 0) == 0);
}

TEST_CASE ("SV-BETA-009: measured, 10,000 names updated while ratings are being set", "[library][owner][.measure]")
{
    TempDir t;
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); svault::generateRows (*db, 10000, 5); db->exec ("DELETE FROM analysis_stages WHERE stage IN ('filename', 'folder')"); }
    auto db = sv::db::openLibraryDatabase (file), other = sv::db::openLibraryDatabase (file);
    other->setInteractive();
    const auto outdated = lib::outdatedMetadataCount (*db, 0);
    using clock = std::chrono::steady_clock;
    std::atomic<bool> running { true };
    std::vector<double> waits;
    std::thread person ([&]
    {
        for (int i = 1; running; ++i)
        {
            const auto t0 = clock::now();
            try { lib::setRating (*other, i % 1000 + 1, i % 6); } catch (const std::exception&) { waits.push_back (1e9); break; }   // shown as the longest wait
            waits.push_back (std::chrono::duration<double, std::milli> (clock::now() - t0).count());
            std::this_thread::sleep_for (std::chrono::milliseconds (50));
        }
    });
    const auto t0 = clock::now();
    std::int64_t n = -1;
    std::string problem;
    try { n = lib::updateMetadata (*db, {}, false); } catch (const std::exception& e) { problem = e.what(); }
    const double seconds = std::chrono::duration<double> (clock::now() - t0).count();
    running = false;
    person.join();
    std::sort (waits.begin(), waits.end());
    CHECK (problem == "");
    CHECK (n == outdated);
    std::printf ("[measure] %lld of %lld names updated in %.2f s; %zu ratings set meanwhile, median wait %.1f ms, longest %.1f ms\n", (long long) n, (long long) outdated, seconds,
                 waits.size(), waits.empty() ? 0.0 : waits[waits.size() / 2], waits.empty() ? 0.0 : waits.back());
}

TEST_CASE ("D-57: Analyse Selected Samples measures the chosen files only, names what it leaves out, keeps your values and reads files only", "[library][owner][measureselected]")
{
    TempDir t;
    const auto on = t.path / "On", away = t.path / "Away";
    for (int i = 0; i < 6; ++i) writeWav (on / ("Bass_" + std::to_string (i) + ".wav"), saw (55.0 + i, 0.5, 1.0, 44100), 44100, 1);
    writeWav (away / "Offline.wav", saw (70.0, 0.5, 1.0, 44100), 44100, 1);
    const auto file = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, on); lib::registerLibrary (*db, away); }
    scan (file);
    std::vector<std::int64_t> id;
    std::int64_t offline = 0, assertions = 0;
    {
        auto db = sv::db::openLibraryDatabase (file);
        for (int i = 0; i < 6; ++i) id.push_back (db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Bass_" + std::to_string (i) + ".wav'"));
        offline = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Offline.wav'");
        lib::setUserAttribute (*db, id[0], "root_note", 31.0, std::nullopt, false);
        lib::clearUserAttribute (*db, id[1], "root_note");
        assertions = db->scalarInt ("SELECT count(*) FROM assertions");
        CHECK (lib::outdatedSuggestionSamples (*db, id).size() == 6);
    }
    fs::rename (away, t.path / "Gone");
    fs::remove (on / "Bass_3.wav");
    auto values = [&] (sv::db::Database& db) { std::string v; auto st = db.prepare ("SELECT sample_id || attr_key || COALESCE(value_num, '') || COALESCE(value_text, '') || source || updated_at FROM sample_attributes ORDER BY sample_id, attr_key"); while (st.step()) v += st.text (0) + "\n"; return v; };
    std::string before;
    std::map<std::string, std::pair<std::string, fs::file_time_type>> audio;
    { auto db = sv::db::openLibraryDatabase (file); before = values (*db); }
    for (auto& e : fs::directory_iterator (on)) audio[e.path().filename().string()] = { bytes (e.path()), e.last_write_time() };
    lib::ScanOptions o;
    o.measureOnly = { id[0], id[1], id[2], id[3], offline, 999999 };
    {
        lib::Scanner s (file, o); s.start(); s.wait();
        CHECK (s.progress().state.load() == 4);
        const auto r = s.measureReport();
        CHECK (r.requested == 6); CHECK (r.measured == 3); CHECK_FALSE (r.cancelled);
        auto why = [&] (const std::string& name) { for (auto& k : r.skipped) if (k.name == name) return k.reason; return std::string(); };
        CHECK (why ("Offline.wav").find ("offline") != std::string::npos);
        CHECK (why ("Bass_3.wav").find ("missing") != std::string::npos);
        CHECK (s.progress().discovered.load() == 0);                              // no folder was walked
    }
    auto db = sv::db::openLibraryDatabase (file);
    CHECK (lib::outdatedSuggestionSamples (*db, { id[0], id[1], id[2] }).empty());
    CHECK (lib::outdatedSuggestionSamples (*db, { id[4], id[5] }).size() == 2);     // not chosen: not measured
    CHECK (values (*db) == before);
    CHECK (db->scalarInt ("SELECT count(*) FROM assertions") > assertions);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);   // it is not a scan: no status changes
    for (auto& [name, was] : audio) { CHECK (bytes (on / name) == was.first); CHECK ((fs::last_write_time (on / name) == was.second)); }
    // The same again: nothing left to do.
    o.measureOnly = { id[0], id[2] };
    { lib::Scanner s (file, o); s.start(); s.wait(); CHECK (s.measureReport().alreadyMeasured == 2); CHECK (s.measureReport().measured == 0); CHECK (s.measureReport().skipped.empty()); }
    // Cancelled at once: what was measured is kept, and a file not reached is not reported as a fault.
    o.measureOnly = { id[4], id[5] };
    { lib::Scanner s (file, o); s.start(); s.cancel(); s.wait(); const auto r = s.measureReport();
      CHECK (r.cancelled); CHECK (r.skipped.empty()); CHECK ((std::int64_t) lib::outdatedSuggestionSamples (*db, { id[4], id[5] }).size() == 2 - r.measured); }
}

// SV-ENG-010: the note without an octave (pitch_class) is worked out from the automatic evidence. It carried the person's
// source after they had set a root note and the names were read again, and then was never worked out again.
TEST_CASE ("SV-ENG-010: the derived note never becomes the person's: right after set, change, Clear, Reset, Undo and Redo, with the names read again after each", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", file = t.path / "lib.sqlite";
    writeWav (root / "Pad_C.wav", noise (0.3, 1.0, 44100, 1), 44100, 1);             // the name gives C, no octave
    writeWav (root / "Texture.wav", noise (0.3, 1.0, 44100, 2), 44100, 1);           // nothing gives a note
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    auto db = sv::db::openLibraryDatabase (file);
    const auto vocab = lib::Vocabulary::load (*db);
    const auto pad = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Pad_C.wav'"), texture = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Texture.wav'");
    lib::MetadataFilter again; again.force = true;
    // What the list shows for a file, and the note filters that find it.
    auto shown = [&] (std::int64_t id)
    {
        sv::search::Engine engine (*db, vocab);
        std::string out;
        for (const auto& r : engine.run ({})) if (r.id == id) out = r.rootMidi ? "midi " + std::to_string (*r.rootMidi) : r.pitchClassOnly ? "class " + std::to_string (*r.pitchClassOnly) : std::string ("none");
        for (int pc = 0; pc < 12; ++pc)
        {
            sv::search::Query q; q.pitchClass = pc;
            for (const auto& r : engine.run (q)) if (r.id == id) out += ", found as " + std::to_string (pc);
        }
        return out;
    };
    auto expect = [&] (const char* what, const std::string& forPad, const std::string& forTexture)
    {
        for (int pass = 0; pass < 2; ++pass)                                         // at once, and after the names were read again
        {
            INFO (what << (pass == 0 ? ", at once" : ", names read again"));
            CHECK (shown (pad) == forPad);
            CHECK (shown (texture) == forTexture);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'pitch_class' AND source LIKE 'user%'") == 0);
            CHECK (lib::updateMetadata (*db, again, false) == 2);
        }
    };
    auto set = [&] (double note) { for (auto id : { pad, texture }) lib::setUserAttribute (*db, id, "root_note", note, std::nullopt, false); };
    auto states = [&] { return std::vector<lib::UserFieldState> { lib::captureUserField (*db, pad, "root_note"), lib::captureUserField (*db, texture, "root_note") }; };
    auto restore = [&] (const std::vector<lib::UserFieldState>& v) { lib::restoreUserField (*db, pad, v[0], false); lib::restoreUserField (*db, texture, v[1], false); };
    expect ("automatic", "class 0, found as 0", "none");
    const auto automatic = states();
    set (41);
    expect ("F1 set", "midi 41, found as 5", "midi 41, found as 5");
    const auto f1 = states();
    set (43);
    expect ("changed to G1", "midi 43, found as 7", "midi 43, found as 7");
    restore (f1);
    expect ("Undo: F1", "midi 41, found as 5", "midi 41, found as 5");
    restore (automatic);
    expect ("Undo: automatic", "class 0, found as 0", "none");
    restore (f1);
    expect ("Redo: F1", "midi 41, found as 5", "midi 41, found as 5");
    for (auto id : { pad, texture }) lib::clearUserAttribute (*db, id, "root_note");
    expect ("Clear", "none", "none");
    for (auto id : { pad, texture }) lib::resetUserAttribute (*db, id, "root_note", false);
    expect ("Reset", "class 0, found as 0", "none");
}

TEST_CASE ("SV-ENG-010: the one-time update puts right a derived note frozen by an earlier build; root notes, and a pitch class set or locked by a person, stay", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", file = t.path / "lib.sqlite";
    unsigned seed = 1;
    for (auto* n : { "Frozen_C.wav", "Frozen.wav", "Set_C.wav", "Locked_C.wav", "Mine_C.wav" }) writeWav (root / n, noise (0.3, 1.0, 44100, seed++), 44100, 1);
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    auto db = sv::db::openLibraryDatabase (file);
    auto id = [&] (const char* n) { return db->scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + n + "'"); };
    auto pitchClass = [&] (const char* n) { return db->scalarText ("SELECT CAST(value_num AS INTEGER) || ' ' || source || ' ' || locked FROM sample_attributes WHERE attr_key = 'pitch_class' AND sample_id = " + std::to_string (id (n))); };
    // As the earlier build left them: F, with the person's source, beside no root note, or beside the root note they set.
    auto frozen = [&] (const char* n, int locked) { db->prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, confidence, locked, has_conflict, updated_at) VALUES (?1, 'pitch_class', 5, 'known', 'user_override', 1, ?2, 0, 'x')"
                                                                 " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = 5, source = 'user_override', confidence = 1, locked = ?2").bind (1, id (n)).bind (2, locked).exec(); };
    lib::setUserAttribute (*db, id ("Set_C.wav"), "root_note", 41.0, std::nullopt, false);
    lib::setUserAttribute (*db, id ("Mine_C.wav"), "pitch_class", 5.0, std::nullopt, false);       // no control sets it, but the store allows it
    for (auto* n : { "Frozen_C.wav", "Frozen.wav", "Set_C.wav" }) frozen (n, 0);
    frozen ("Locked_C.wav", 1);
    db->exec ("UPDATE analysis_stages SET version = 'filename/1.4' WHERE stage = 'filename'");
    const auto roots = [&] { return db->scalarText ("SELECT group_concat(sample_id || '=' || COALESCE(value_num, '') || value_state || source || locked || updated_at) FROM (SELECT * FROM sample_attributes WHERE attr_key = 'root_note' ORDER BY sample_id)"); };
    const auto before = roots();
    REQUIRE_FALSE (before.empty());
    CHECK (lib::updateMetadata (*db, {}, false) == 5);
    CHECK (pitchClass ("Frozen_C.wav") == "0 filename 0");
    CHECK (pitchClass ("Frozen.wav") == "");
    CHECK (pitchClass ("Set_C.wav") == "0 filename 0");
    CHECK (pitchClass ("Locked_C.wav") == "5 user_override 1");
    CHECK (pitchClass ("Mine_C.wav") == "5 user_override 0");
    CHECK (roots() == before);
}

namespace {
/** `rows` generated files whose names are due, with derived notes frozen by an earlier build on every file from `a` to `b`. */
void frozenLibrary (const fs::path& file, int rows, int a, int b)
{
    auto db = sv::db::openLibraryDatabase (file);
    svault::generateRows (*db, rows, 5);
    const auto range = std::to_string (a) + " AND " + std::to_string (b);
    // A third of them beside a root note the person set, the others after they had taken theirs back.
    for (int id = a; id <= b; id += 3) lib::setUserAttribute (*db, id, "root_note", 41.0, std::nullopt, false);
    db->exec ("DELETE FROM sample_attributes WHERE attr_key = 'pitch_class' AND sample_id BETWEEN " + range);
    db->exec ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, confidence, locked, has_conflict, updated_at)"
              " SELECT id, 'pitch_class', 5, 'known', 'user_override', 1, 0, 0, 'x' FROM sample_files WHERE id BETWEEN " + range);
    db->exec ("DELETE FROM analysis_stages WHERE stage IN ('filename', 'folder', 'content_type')");
    db->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
}
/** Everything the update writes about one file: labels, attributes, live evidence, type, stages, search text. */
std::string allOf (sv::db::Database& db, std::int64_t id)
{
    std::string out;
    const auto n = std::to_string (id);
    for (const auto& sql : { "SELECT 'label ' || taxon_id || state || source || confidence || is_primary || updated_at FROM sample_labels WHERE sample_id = " + n + " ORDER BY 1",
                             "SELECT 'attribute ' || attr_key || quote(value_num) || quote(value_text) || source || updated_at FROM sample_attributes WHERE sample_id = " + n + " ORDER BY 1",
                             "SELECT 'evidence ' || id || subject || quote(superseded_at) FROM assertions WHERE sample_id = " + n + " ORDER BY id",
                             "SELECT 'type ' || quote(content_type) || quote(content_type_reason) FROM sample_files WHERE id = " + n,
                             "SELECT 'stage ' || stage || version || state || updated_at FROM analysis_stages WHERE sample_id = " + n + " ORDER BY 1",
                             "SELECT 'word ' || term || ' ' || col || ' ' || offset FROM temp.words WHERE doc = " + n + " ORDER BY 1" })
    {
        if (sql.find ("temp.words") != std::string::npos) db.exec ("CREATE VIRTUAL TABLE IF NOT EXISTS temp.words USING fts5vocab (main, sample_fts, instance)");
        auto st = db.prepare (sql);
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}
} // namespace

#if ! defined (_WIN32)
TEST_CASE ("SV-ENG-010: the one-time update with frozen notes among 3,000 files, its process killed twice and started again, ends as an uninterrupted one", "[library][owner]")
{
    TempDir t;
    const auto whole = t.path / "whole.sqlite", killed = t.path / "killed.sqlite";
    frozenLibrary (whole, 3000, 1400, 1600);
    fs::copy_file (whole, killed);
    std::vector<lib::FailedMetadata> failed;
    lib::MetadataFilter asTheScan; asTheScan.failed = &failed;
    std::string want;
    {
        auto db = sv::db::openLibraryDatabase (whole);
        CHECK (lib::updateMetadata (*db, asTheScan, false) == 3000);
        CHECK (failed.empty());
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE attr_key = 'pitch_class' AND source LIKE 'user%'") == 0);
        want = nameState (*db);
    }
    for (const std::int64_t stopAt : { (std::int64_t) 2300, (std::int64_t) 1500, (std::int64_t) -1 })        // before the frozen files, among them, never
    {
        const auto child = ::fork();
        REQUIRE (child >= 0);
        if (child == 0)
        {
            try { auto db = sv::db::openLibraryDatabase (killed); lib::updateMetadata (*db, asTheScan, false); } catch (...) { ::_exit (3); }
            ::_exit (failed.empty() ? 0 : 4);
        }
        if (stopAt >= 0)
        {
            auto db = sv::db::Database::open (killed, sv::db::Database::Mode::readOnly);
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (120);
            while (lib::outdatedMetadataCount (*db, 0) > stopAt && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for (std::chrono::milliseconds (1));
            ::kill (child, SIGKILL);
        }
        int status = 0;
        REQUIRE (::waitpid (child, &status, 0) == child);
        if (stopAt >= 0) CHECK (WIFSIGNALED (status));
        else { CHECK (WIFEXITED (status)); CHECK (WEXITSTATUS (status) == 0); }
        auto db = sv::db::openLibraryDatabase (killed);
        const auto left = lib::outdatedMetadataCount (*db, 0);
        if (stopAt >= 0) { CHECK (left > 0); CHECK (left <= stopAt); } else CHECK (left == 0);
    }
    auto db = sv::db::openLibraryDatabase (killed);
    CHECK (nameState (*db) == want);
    CHECK (db->checkIntegrity (false).ok);
}
#endif

TEST_CASE ("SV-ENG-010: a file that cannot be updated keeps everything it had; the 15 others of its batch, all later files and the folder scan go on", "[library][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", file = t.path / "lib.sqlite";
    for (int i = 10; i < 50; ++i) writeWav (root / ("Pad_C_" + std::to_string (i) + ".wav"), noise (0.1, 0.3, 44100, (unsigned) i), 44100, 1);
    { auto db = sv::db::openLibraryDatabase (file); lib::registerLibrary (*db, root); }
    scan (file);
    std::int64_t bad = 0;
    std::string before;
    {
        auto db = sv::db::openLibraryDatabase (file);
        auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 1 OFFSET 23");            // the eighth of the second batch of 16
        REQUIRE (st.step());
        bad = st.int64 (0);
        st.reset();
        // Refused at the last thing written about the file, after its evidence, attributes, labels, type and search text.
        db->exec ("CREATE TRIGGER test_refuses BEFORE UPDATE ON analysis_stages WHEN NEW.sample_id = " + std::to_string (bad) + " AND NEW.stage = 'content_type' AND NEW.version <> 'old' BEGIN SELECT RAISE (ABORT, 'refused by the test'); END");
        db->exec ("UPDATE analysis_stages SET version = 'old' WHERE stage IN ('filename', 'content_type')");
        CHECK (allOf (*db, bad).find ("word pad") != std::string::npos);
        db->exec ("DELETE FROM sample_fts WHERE rowid = " + std::to_string (bad));    // so that search text written and not taken back would show
        before = allOf (*db, bad);
        CHECK (before.find ("word ") == std::string::npos);
        CHECK_THROWS (lib::updateMetadata (*db, {}, false));                          // without a list (an edit), it is thrown, as before
        CHECK (allOf (*db, bad) == before);
        db->exec ("UPDATE analysis_stages SET version = 'old' WHERE stage IN ('filename', 'content_type')");
    }
    writeWav (root / "New_C.wav", noise (0.1, 0.3, 44100, 99), 44100, 1);            // the folder scan after the names must still find it
    for (int start = 0; start < 2; ++start)                                          // and at the next start: tried once more, blocking nothing
    {
        lib::Scanner s (file, {});
        s.start(); s.wait();
        CHECK (s.progress().state == 4);
        CHECK (s.lastError() == "");
        CHECK (s.progress().metadataFailed == 1);
        CHECK (s.progress().metadataTotal == (start == 0 ? 40 : 1));
        CHECK (s.progress().metadataDone == s.progress().metadataTotal);
        auto db = sv::db::openLibraryDatabase (file);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE filename = 'New_C.wav' AND status = 'analysed'") == 1);
        CHECK (lib::outdatedMetadataCount (*db, 0) == 1);                             // that file alone, not marked as current
        CHECK (allOf (*db, bad) == before);
    }
}

TEST_CASE ("SV-ENG-010: trouble of the whole database ends the update of names and is reported; nothing is counted as one file's", "[library][owner]")
{
    for (const int code : { SQLITE_FULL, SQLITE_IOERR_WRITE, SQLITE_READONLY })
    {
        CAPTURE (code);
        TempDir t;
        const auto file = t.path / "lib.sqlite";
        frozenLibrary (file, 200, 50, 60);
        std::vector<lib::FailedMetadata> failed;
        lib::MetadataFilter asTheScan; asTheScan.failed = &failed;
        {
            svtest::FaultVfs faults ([] (const std::string& name) { return name.find ("lib.sqlite") != std::string::npos; }, 40, code);
            auto db = sv::db::Database::open (file);
            CHECK_THROWS_AS (lib::updateMetadata (*db, asTheScan, false), sv::db::Error);
            CHECK (faults.failed() > 0);
        }
        CHECK (failed.empty());
        auto db = sv::db::openLibraryDatabase (file);
        CHECK (db->checkIntegrity (false).ok);
        CHECK (lib::updateMetadata (*db, asTheScan, false) > 0);                      // the next start finishes
        CHECK (lib::outdatedMetadataCount (*db, 0) == 0);
        CHECK (failed.empty());
    }
    // How each kind is told apart.
    using sv::db::Error;
    for (int c : { SQLITE_CONSTRAINT, SQLITE_MISMATCH, SQLITE_TOOBIG }) CHECK (sv::db::belongsToOneRow (Error ("x", c)));
    for (int c : { SQLITE_FULL, SQLITE_IOERR, SQLITE_CORRUPT, SQLITE_BUSY, SQLITE_LOCKED, SQLITE_READONLY, SQLITE_NOMEM, SQLITE_NOTADB, SQLITE_CANTOPEN, SQLITE_INTERRUPT, (int) Error::notCompiled }) CHECK_FALSE (sv::db::belongsToOneRow (Error ("x", c)));
    CHECK_FALSE (sv::db::belongsToOneRow (std::bad_alloc()));
    CHECK (sv::db::belongsToOneRow (std::out_of_range ("x")));
    auto db = sv::db::Database::openInMemory();
    try { db->exec ("INSERT INTO nowhere VALUES (1)"); FAIL ("ran"); } catch (const Error& e) { CHECK (e.code == Error::notCompiled); }
    db->exec ("CREATE TABLE t (a CHECK (a > 0))");
    try { db->prepare ("INSERT INTO t VALUES (0)").exec(); FAIL ("inserted"); } catch (const Error& e) { CHECK (e.code == SQLITE_CONSTRAINT); }
    try { (void) db->prepare ("SELECT nothing FROM nowhere"); FAIL ("compiled"); } catch (const Error& e) { CHECK (e.code == Error::notCompiled); }
}

// SV-ENG-012: an exception while a scan stores its results left the block with its feeding thread still running.
namespace {
#if defined (__SANITIZE_THREAD__)
 #define SV_IN_THIS_PROCESS 1
#elif defined (__has_feature)
 #if __has_feature (thread_sanitizer)
  #define SV_IN_THIS_PROCESS 1
 #endif
#endif
#if defined (_WIN32) || defined (__APPLE__)
 #define SV_IN_THIS_PROCESS 1
#endif
/** What `work` returns, run in a child process, so that a program that ends itself is seen and the tests go on: 1000 and the
    signal when it was ended, -1 when it had not come back after `seconds`. (In this process on Windows, under
    ThreadSanitizer, which cannot follow a fork, and on macOS, whose own libraries end a forked child that decodes audio, with or without
    a fault: CI run 279. A program that ends itself then ends the test program, which CTest reports as a failure.) */
int inChild (const std::function<int()>& work, int seconds = 90)
{
#if defined (SV_IN_THIS_PROCESS)
    (void) seconds;
    return work();
#else
    const auto child = ::fork();
    if (child < 0) return -2;
    if (child == 0) ::_exit (work());
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (seconds);
    int status = 0;
    while (::waitpid (child, &status, WNOHANG) == 0)
    {
        if (std::chrono::steady_clock::now() > until) { ::kill (child, SIGKILL); ::waitpid (child, &status, 0); return -1; }
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    }
    return WIFSIGNALED (status) ? 1000 + WTERMSIG (status) : WEXITSTATUS (status);
#endif
}
/** A registered library of `n` short files that was not scanned yet. */
void newLibrary (const fs::path& root, const fs::path& file, int n, double seconds = 0.3)
{
    for (int i = 0; i < n; ++i) writeWav (root / ("Hit_C_" + std::to_string (100 + i) + ".wav"), noise (0.1, seconds, 44100, (unsigned) i + 1), 44100, 1);
    auto db = sv::db::openLibraryDatabase (file);
    lib::registerLibrary (*db, root);
}
constexpr int scanEnded = 0;
/** Scans and says how it ended: 0 for the state expected, else 10 and the state. */
int scanTo (int state, const fs::path& file, lib::ScanOptions o = {}, std::int64_t notStored = 0)
{
    o.threads = 2;
    lib::Scanner s (file, o);
    s.start(); s.wait();
    if (s.progress().state != state) return 10 + s.progress().state;
    if (state == 6 && s.lastError().empty()) return 20;
    return s.progress().metadataFailed == notStored ? scanEnded : 21;
}
} // namespace

TEST_CASE ("SV-ENG-012: a file whose analysis cannot be stored is left as it was and named; the others are analysed, and a later scan takes it up again", "[library][scan][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", file = t.path / "lib.sqlite";
    newLibrary (root, file, 40);
    const char* refuse = "CREATE TRIGGER test_refuses BEFORE UPDATE ON sample_files WHEN NEW.filename = 'Hit_C_120.wav' AND NEW.status = 'analysed' BEGIN SELECT RAISE (ABORT, 'refused by the test'); END";
    { auto db = sv::db::openLibraryDatabase (file); db->exec (refuse); }
    CHECK (inChild ([&] { return scanTo (4, file, {}, 1); }) == scanEnded);
    auto count = [&] (const std::string& sql) { auto db = sv::db::openLibraryDatabase (file); return db->scalarInt (sql); };
    auto one = [&] { auto db = sv::db::openLibraryDatabase (file); return allOf (*db, db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Hit_C_120.wav'"))
                                                                          + db->scalarText ("SELECT status || size_bytes || quote(audio_hash) || mtime_ns FROM sample_files WHERE filename = 'Hit_C_120.wav'"); };
    CHECK (count ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 39);
    CHECK (count ("SELECT count(*) FROM analysis_stages a JOIN sample_files s ON s.id = a.sample_id WHERE s.filename = 'Hit_C_120.wav'") == 0);
    CHECK (count ("SELECT count(*) FROM assertions a JOIN sample_files s ON s.id = a.sample_id WHERE s.filename = 'Hit_C_120.wav'") == 0);
    CHECK (count ("SELECT count(*) FROM scan_jobs WHERE state = 'completed' AND files_analysed = 39 AND files_failed = 1") == 1);
    { auto db = sv::db::openLibraryDatabase (file); db->exec ("DROP TRIGGER test_refuses"); }
    CHECK (inChild ([&] { return scanTo (4, file); }) == scanEnded);
    CHECK (count ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 40);
    // A known file that changed on the disk: it keeps its earlier results until its new ones can be stored.
    const auto before = one();
    { auto db = sv::db::openLibraryDatabase (file); db->exec (refuse); }
    writeWav (root / "Hit_C_120.wav", noise (0.2, 0.6, 44100, 777), 44100, 1);
    CHECK (inChild ([&] { return scanTo (4, file, {}, 1); }) == scanEnded);
    CHECK (one() == before);
    { auto db = sv::db::openLibraryDatabase (file); db->exec ("DROP TRIGGER test_refuses"); }
    CHECK (inChild ([&] { return scanTo (4, file); }) == scanEnded);
    CHECK (one() != before);
}

TEST_CASE ("SV-ENG-012: the disk full, failing or read-only in the middle of a scan ends the scan with a message, not the app, also when it is paused or cancelled; the next scan finishes", "[library][scan][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", fresh = t.path / "fresh.sqlite", healthy = t.path / "healthy.sqlite";
    newLibrary (root, fresh, 160, 0.1);
    { auto db = sv::db::openLibraryDatabase (fresh); db->exec ("PRAGMA wal_checkpoint(TRUNCATE)"); }
    fs::copy_file (fresh, healthy);
    auto isTest = [] (const std::string& name) { return name.find ("healthy.sqlite") != std::string::npos || name.find ("fault_") != std::string::npos; };
    long writes = 0;
    { svtest::FaultVfs counted (isTest, 0); REQUIRE (scanTo (4, healthy) == scanEnded); writes = counted.writes(); }
    REQUIRE (writes > 200);
    int k = 0;
    for (const int code : { SQLITE_FULL, SQLITE_IOERR_WRITE, SQLITE_READONLY, SQLITE_FULL, SQLITE_FULL, SQLITE_FULL, SQLITE_FULL })
    {
        const int run = k++;                                                        // 0 to 2 undisturbed; then paused and resumed, or cancelled
        CAPTURE (code, run);
        const auto file = t.path / ("fault_" + std::to_string (run) + ".sqlite");
        fs::copy_file (fresh, file);
        CHECK (inChild ([&]
        {
            svtest::FaultVfs faults (isTest, writes * 6 / 10, code);
            lib::ScanOptions o; o.threads = 2;
            lib::Scanner s (file, o);
            s.start();
            if (run >= 3)
            {
                while (s.running() && s.progress().analysed < 20) std::this_thread::sleep_for (std::chrono::milliseconds (1));
                s.pause();
                std::this_thread::sleep_for (std::chrono::milliseconds (40 * (run - 2)));
                if (run % 2 == 1) s.resume(); else s.cancel();
            }
            s.wait();
            const int state = s.progress().state;
            if (run >= 3 && run % 2 == 0) return state == 5 || state == 6 ? scanEnded : 10 + state;      // cancelled, or failed first
            if (state != 6) return 10 + state;
            if (s.lastError().empty()) return 20;
            if (s.progress().analysed < 1 || s.progress().analysed >= 160) return 22;                  // not in the middle of the analysis
            return s.progress().metadataFailed == 0 ? scanEnded : 21;                                    // never taken for one file's
        }) == scanEnded);
        CHECK (scanTo (4, file) == scanEnded);
        auto db = sv::db::openLibraryDatabase (file);
        CHECK (db->checkIntegrity (false).ok);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 160);
    }
}

TEST_CASE ("SV-ENG-012: Analyse Selected Samples whose results cannot be stored ends with a message, not the app", "[library][scan][owner]")
{
    TempDir t;
    const auto root = t.path / "Lib", file = t.path / "lib.sqlite";
    newLibrary (root, file, 40, 1.0);
    REQUIRE (scanTo (4, file) == scanEnded);
    lib::ScanOptions chosen;
    {
        auto db = sv::db::openLibraryDatabase (file);
        for (int id = 1; id <= 40; ++id) chosen.measureOnly.push_back (id);
        db->exec ("CREATE TRIGGER test_refuses_1 BEFORE INSERT ON assertions BEGIN SELECT RAISE (ABORT, 'refused by the test'); END");
        db->exec ("CREATE TRIGGER test_refuses_2 BEFORE INSERT ON analysis_stages BEGIN SELECT RAISE (ABORT, 'refused by the test'); END");
    }
    CHECK (inChild ([&] { return scanTo (6, file, chosen); }) == scanEnded);
    { auto db = sv::db::openLibraryDatabase (file); db->exec ("DROP TRIGGER test_refuses_1; DROP TRIGGER test_refuses_2"); }
    CHECK (inChild ([&] { return scanTo (4, file, chosen); }) == scanEnded);
    auto db = sv::db::openLibraryDatabase (file);
    CHECK (lib::outdatedSuggestionSamples (*db, chosen.measureOnly).empty());
}

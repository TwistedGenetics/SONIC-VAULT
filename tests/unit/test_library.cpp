#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

using namespace svtest;
using Catch::Matchers::WithinAbs;
namespace lib = sv::library;

static std::unique_ptr<sv::db::Database> memoryDb()
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    return db;
}

static bool hasLabel (const std::vector<lib::LabelHit>& v, const std::string& slug)
{
    for (auto& h : v) if (h.term.slug == slug) return true;
    return false;
}

TEST_CASE ("Tokenizer splits separators, camelCase and digits but keeps notes", "[library][parser]")
{
    std::vector<std::string> got;
    for (auto& t : lib::tokenize ("SpeedGarageBass_F#1-174bpm (Gm) 909Kick")) got.push_back (t.lower);
    CHECK (got == std::vector<std::string> { "speed", "garage", "bass", "f#1", "174", "bpm", "gm", "909", "kick" });
}

TEST_CASE ("Filename parser: categories, genres, tempo, notes and keys", "[library][parser]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);

    auto a = lib::parseName (v, "Dark_Jungle_Reese_Bass_F#_174", {});
    REQUIRE (a.primaryCategory());
    CHECK (a.primaryCategory()->term.slug == "bass.reese");
    CHECK (hasLabel (a.genres, "jungle"));
    CHECK (hasLabel (a.characteristics, "dark"));
    REQUIRE (a.bpm); CHECK (a.bpm->value == 174);
    REQUIRE (a.note); CHECK (a.note->pitchClass == 6); CHECK_FALSE (a.note->octaveDigit);

    auto b = lib::parseName (v, "Amen_Break_Chopped_170", { "Analogue Breaks Archive", "Breaks", "170" });
    REQUIRE (b.primaryCategory());
    CHECK (b.primaryCategory()->term.slug == "loop.break");
    CHECK (b.primaryCategory()->source == "filename");
    REQUIRE (b.bpm); CHECK (b.bpm->value == 170); CHECK (b.bpm->source == "filename");

    auto c = lib::parseName (v, "Kick_01", { "Drums", "Kicks" });
    REQUIRE (c.primaryCategory());
    CHECK (c.primaryCategory()->term.slug == "drums.kick");
    CHECK (c.variation == 1);
    CHECK_FALSE (c.bpm);

    auto d = lib::parseName (v, "UKG_Organ_Bass_G#m_130bpm", {});
    CHECK (hasLabel (d.genres, "uk-garage"));
    REQUIRE (d.note); CHECK (d.note->pitchClass == 8); CHECK (d.note->mode == lib::NoteHit::Mode::minor);
    REQUIRE (d.bpm); CHECK (d.bpm->value == 130); CHECK (d.bpm->confidence > 0.9);

    auto e = lib::parseName (v, "SpeedGarageBassC1", {});
    CHECK (hasLabel (e.genres, "speed-garage"));
    REQUIRE (e.note); CHECK (e.note->pitchClass == 0); CHECK (e.note->octaveDigit == 1);

    auto f = lib::parseName (v, "DnB_Roller_Loop_172", {});
    CHECK (hasLabel (f.genres, "drum-bass"));
    CHECK (f.oneShot == false);

    auto g = lib::parseName (v, "909 Kick Hard", {});
    REQUIRE (g.primaryCategory());
    CHECK (g.primaryCategory()->term.slug == "drums.kick.909");

    // Folder evidence is weaker than the filename's.
    auto h = lib::parseName (v, "untitled_3", { "Snares" });
    REQUIRE (h.primaryCategory());
    CHECK (h.primaryCategory()->term.slug == "drums.snare");
    CHECK (h.primaryCategory()->source == "folder");
    CHECK (h.primaryCategory()->confidence < 0.6);
}

TEST_CASE ("Note helpers: octave conventions and octave from measured pitch", "[library][parser]")
{
    CHECK (lib::midiFromNote (6, 1) == 42);          // F#1 with C3 = 60
    CHECK (lib::midiFromNote (6, 1, true) == 30);    // F#1 with C4 = 60
    CHECK (lib::nearestWithPitchClass (6, 30.2) == 30);
    CHECK (lib::nearestWithPitchClass (6, 41.6) == 42);
    CHECK (lib::nearestWithPitchClass (0, 65.9) == 60);
}

namespace {
struct Fixture
{
    TempDir dir;
    fs::path root, dbFile;
    std::map<std::string, std::string> hashes;   // rel path -> sha256 + mtime
    Fixture()
    {
        root = dir.path / "Samples";
        dbFile = dir.path / "data" / "library.sqlite";
        WavOptions w24; w24.bits = 24;
        writeWav (root / "Bass" / "Reese" / "Dark_Reese_Bass_F#_174.wav", sine (46.25, 0.5, 1.0, 44100), 44100, 1, w24);
        auto kick = sine (55, 0.9, 0.3, 44100);
        for (std::size_t i = 0; i < kick.size(); ++i) kick[i] *= (float) std::exp (-(double) i / 4000.0);
        writeWav (root / "Drums" / "Kicks" / "Kick_01.wav", kick, 44100, 1);
        WavOptions acid; acid.acidTempo = 170.0f;
        auto brk = noise (0.6, 2.0, 44100, 3);
        writeWav (root / "Loops" / "Breaks" / "Amen_Break_Chopped_170.wav", brk, 44100, 1, acid);
        { std::ofstream (root / "Loops" / "corrupt.wav", std::ios::binary) << "RIFF\x24\0\0\0WAVEfmt nonsense"; }
        writeWav (root / ".hidden" / "ignored.wav", sine (100, 0.5, 0.1, 44100), 44100, 1);
        { std::ofstream (root / "readme.txt") << "not audio"; }
        snapshot();
    }
    void snapshot()
    {
        hashes.clear();
        for (auto& e : fs::recursive_directory_iterator (root))
            if (e.is_regular_file())
            {
                std::ifstream in (e.path(), std::ios::binary);
                std::string bytes ((std::istreambuf_iterator<char> (in)), {});
                hashes[sv::relativeUtf8 (e.path(), root)] = sv::sha256Hex (bytes) + "@" + std::to_string ((long long) fs::last_write_time (e.path()).time_since_epoch().count());
            }
    }
};

lib::ScanProgress const& scanOnce (lib::Scanner& s) { s.start(); s.wait(); return s.progress(); }
} // namespace

TEST_CASE ("Scanning a library: discovery, analysis, resolution, search text, peaks, and originals untouched (INV-01)", "[library][scan][invariant]")
{
    Fixture fx;
    {
        auto db = sv::db::openLibraryDatabase (fx.dbFile);
        lib::registerLibrary (*db, fx.root, "Samples");
        // The stored location is exactly the folder registered, never a parent (regression: macOS
        // firmlinks made statfs report /System/Volumes/Data for files under /private/var).
        const auto libs = lib::listLibraries (*db);
        REQUIRE (libs.size() == 1);
        CHECK (fs::equivalent (libs[0].root, fx.root));
        CHECK_THROWS (lib::registerLibrary (*db, fx.root / "Bass"));         // inside an existing library
        CHECK_THROWS (lib::registerLibrary (*db, fx.dir.path / "nope"));     // missing
    }
    lib::ScanOptions opts; opts.threads = 2; opts.peaksDatabase = fx.dir.path / "cache" / "peaks.sqlite";
    lib::Scanner scanner (fx.dbFile, opts);
    const auto& p = scanOnce (scanner);
    INFO (scanner.lastError());
    CHECK (p.state == 4);
    CHECK (p.discovered == 4);          // hidden folder and .txt skipped
    CHECK (p.analysed == 3);
    CHECK (p.failed == 1);

    auto db = sv::db::openLibraryDatabase (fx.dbFile);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 3);
    CHECK (db->scalarText ("SELECT status FROM sample_files WHERE filename = 'corrupt.wav'") == "corrupt");
    CHECK (db->scalarInt ("SELECT count(*) FROM scan_errors") == 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM folders") == 7);   // root, Bass, Bass/Reese, Drums, Drums/Kicks, Loops, Loops/Breaks

    // Reese: category from the name, root note F# with the octave taken from the measured pitch (MIDI 30).
    const auto reese = db->scalarInt ("SELECT id FROM sample_files WHERE filename LIKE 'Dark_Reese%'");
    CHECK (db->scalarText ("SELECT t.slug FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (reese) + " AND l.is_primary = 1") == "bass.reese");
    CHECK (db->scalarInt ("SELECT value_num FROM sample_attributes WHERE attr_key = 'root_note' AND sample_id = " + std::to_string (reese)) == 30);
    CHECK (db->scalarInt ("SELECT bit_depth FROM sample_files WHERE id = " + std::to_string (reese)) == 24);
    CHECK (db->scalarText ("SELECT pitch_gate FROM sample_features WHERE sample_id = " + std::to_string (reese)) == "ok");

    // Break: tempo from the embedded acid chunk and the name agree.
    const auto brk = db->scalarInt ("SELECT id FROM sample_files WHERE filename LIKE 'Amen%'");
    CHECK (db->scalarInt ("SELECT value_num FROM sample_attributes WHERE attr_key = 'bpm' AND sample_id = " + std::to_string (brk)) == 170);
    CHECK (db->scalarInt ("SELECT has_conflict FROM sample_attributes WHERE attr_key = 'bpm' AND sample_id = " + std::to_string (brk)) == 0);
    CHECK (db->scalarText ("SELECT pitch_gate FROM sample_features WHERE sample_id = " + std::to_string (brk)) != "ok");

    // Full-text search by name, folder and label.
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'reese'") == 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'kicks'") == 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'labels:breakbeat'") == 1);

    // Peaks cached by audio hash.
    auto peaks = lib::openPeaksDatabase (opts.peaksDatabase);
    CHECK (peaks->scalarInt ("SELECT count(*) FROM peaks") == 3);

    // User edits survive a full rescan (I-7): bpm override, rejected label, rating.
    lib::setUserAttribute (*db, brk, "bpm", 172.0, std::nullopt, false);
    const auto bassTaxon = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'bass'");
    lib::rejectLabel (*db, reese, bassTaxon);
    lib::setRating (*db, reese, 4);
    lib::addTag (*db, reese, "keeper");
    db.reset();

    lib::ScanOptions full = opts; full.full = true;
    lib::Scanner again (fx.dbFile, full);
    scanOnce (again);
    db = sv::db::openLibraryDatabase (fx.dbFile);
    CHECK (db->scalarInt ("SELECT value_num FROM sample_attributes WHERE attr_key = 'bpm' AND sample_id = " + std::to_string (brk)) == 172);
    CHECK (db->scalarText ("SELECT source FROM sample_attributes WHERE attr_key = 'bpm' AND sample_id = " + std::to_string (brk)) == "user_override");
    CHECK (db->scalarText ("SELECT state FROM sample_labels WHERE sample_id = " + std::to_string (reese) + " AND taxon_id = " + std::to_string (bassTaxon)) == "rejected");
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (reese)) == 4);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_fts WHERE sample_fts MATCH 'keeper'") == 1);

    // No source file was written to, at any point.
    const auto before = fx.hashes;
    fx.snapshot();
    CHECK (fx.hashes == before);

    // Incremental rescan: only the changed file is analysed; a deleted file keeps its row as missing.
    db.reset();
    writeWav (fx.root / "Drums" / "Kicks" / "Kick_01.wav", sine (60, 0.5, 0.4, 44100), 44100, 1);
    fs::remove (fx.root / "Loops" / "corrupt.wav");
    lib::Scanner inc (fx.dbFile, opts);
    const auto& pi = scanOnce (inc);
    CHECK (pi.analysed == 1);
    CHECK (pi.skipped == 2);
    CHECK (pi.missing == 1);
    db = sv::db::openLibraryDatabase (fx.dbFile);
    CHECK (db->scalarText ("SELECT status FROM sample_files WHERE filename = 'corrupt.wav'") == "missing");
    const auto h = lib::healthReport (*db);
    CHECK (h.samples == 4);
    CHECK (h.analysed == 3);
    CHECK (h.missing == 1);
    CHECK (h.userEdited == 1);
}

TEST_CASE ("An offline library keeps its samples and reports why it was not scanned", "[library][scan]")
{
    Fixture fx;
    { auto db = sv::db::openLibraryDatabase (fx.dbFile); lib::registerLibrary (*db, fx.root); }
    lib::Scanner s (fx.dbFile);
    scanOnce (s);
    fs::rename (fx.root, fx.dir.path / "Unplugged");
    lib::Scanner s2 (fx.dbFile);
    scanOnce (s2);
    CHECK (s2.lastError().find ("offline") != std::string::npos);
    auto db = sv::db::openLibraryDatabase (fx.dbFile);
    CHECK (db->scalarText ("SELECT state FROM libraries") == "offline");
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 3);
    CHECK (lib::healthReport (*db).librariesOffline.size() == 1);
}

TEST_CASE ("Pause, resume and cancel", "[library][scan]")
{
    TempDir t;
    const auto root = t.path / "Many";
    for (int i = 0; i < 60; ++i) writeWav (root / ("tone_" + std::to_string (i) + ".wav"), sine (100 + i, 0.5, 0.5, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
    lib::ScanOptions o; o.threads = 1;
    lib::Scanner s (dbFile, o);
    s.start();
    s.pause();
    std::this_thread::sleep_for (std::chrono::milliseconds (300));
    const auto pausedAt = s.progress().analysed.load();
    std::this_thread::sleep_for (std::chrono::milliseconds (300));
    CHECK (s.progress().analysed.load() <= pausedAt + 2);    // at most the files already in flight
    s.resume();
    s.cancel();
    s.wait();
    CHECK (s.progress().state == 5);
    CHECK (s.progress().analysed < 60);
    lib::Scanner s2 (dbFile, o);
    scanOnce (s2);
    auto db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 60);
}

#if defined(__APPLE__)
#include "sv/platform/Platform.h"
TEST_CASE ("FSEvents reports new files in a watched library folder", "[platform][macos]")
{
    TempDir t;
    std::mutex m; std::condition_variable cv; std::vector<std::string> seen;
    auto w = sv::platform::FileWatcher::create ({ t.path }, [&] (const std::vector<std::string>& p)
    { std::lock_guard<std::mutex> l (m); seen.insert (seen.end(), p.begin(), p.end()); cv.notify_all(); }, 0.2);
    REQUIRE (w);
    std::this_thread::sleep_for (std::chrono::milliseconds (500));
    writeWav (t.path / "new_kick.wav", sine (55, 0.5, 0.1, 44100), 44100, 1);
    std::unique_lock<std::mutex> l (m);
    cv.wait_for (l, std::chrono::seconds (10), [&] { return std::any_of (seen.begin(), seen.end(), [] (const std::string& s) { return s.find ("new_kick.wav") != std::string::npos; }); });
    CHECK (std::any_of (seen.begin(), seen.end(), [] (const std::string& s) { return s.find ("new_kick.wav") != std::string::npos; }));
}
#endif

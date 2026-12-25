#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <atomic>
#include <fstream>
#include <sstream>
#include "sv/engine/Audition.h"
#include <cstring>
#include <set>
#if defined(__APPLE__) || defined(__linux__)
#include <sys/xattr.h>
#endif
#include "sv/audio_io/AudioReader.h"
#include <algorithm>
#include <random>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <chrono>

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
        // An existing extended attribute (like a Finder tag) that must survive untouched.
        const auto tagged = root / "Drums" / "Kicks" / "Kick_01.wav";
#if defined(__APPLE__)
        setxattr (tagged.c_str(), "com.twistedgenetics.test", "keep", 4, 0, 0);
#elif defined(__linux__)
        lsetxattr (tagged.c_str(), "user.twistedgenetics.test", "keep", 4, 0);
#endif
        snapshot();
    }
    void snapshot()
    {
        // Content hash, modification time and every extended attribute (name and value) of every
        // source file: non-destructive operations must change none of them (INV-01, SV-R11).
        hashes.clear();
        for (auto& e : fs::recursive_directory_iterator (root))
            if (e.is_regular_file())
            {
                std::ifstream in (e.path(), std::ios::binary);
                std::string bytes ((std::istreambuf_iterator<char> (in)), {});
                hashes[sv::relativeUtf8 (e.path(), root)] = sv::sha256Hex (bytes) + "@" + std::to_string ((long long) fs::last_write_time (e.path()).time_since_epoch().count())
                                                            + "#" + xattrs (e.path());
            }
    }
    static std::string xattrs (const fs::path& p)
    {
        std::string out;
#if defined(__APPLE__) || defined(__linux__)
        char names[4096];
  #if defined(__APPLE__)
        const ssize_t n = listxattr (p.c_str(), names, sizeof names, XATTR_NOFOLLOW);
  #else
        const ssize_t n = llistxattr (p.c_str(), names, sizeof names);
  #endif
        for (ssize_t i = 0; i < n; i += (ssize_t) std::strlen (names + i) + 1)
        {
            char value[4096];
  #if defined(__APPLE__)
            const ssize_t v = getxattr (p.c_str(), names + i, value, sizeof value, 0, XATTR_NOFOLLOW);
  #else
            const ssize_t v = lgetxattr (p.c_str(), names + i, value, sizeof value);
  #endif
            out += std::string (names + i) + "=" + (v > 0 ? sv::sha256Hex (std::string_view (value, (std::size_t) v)) : std::string ("-")) + ";";
        }
#endif
        return out;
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

    // SV-R12: the loudness convention is recorded per sample, and a sound shorter than one gating
    // block reports integrated loudness as unavailable (NULL plus a reason), never a number.
    CHECK (db->scalarText ("SELECT json_extract(extra_json, '$.loudness_convention') FROM sample_features WHERE sample_id = " + std::to_string (reese)).find ("dual mono") != std::string::npos);
    CHECK (db->scalarText ("SELECT json_extract(extra_json, '$.loudness_note') FROM sample_features WHERE sample_id = " + std::to_string (reese)).find ("few gating blocks") != std::string::npos);
    const auto kickId = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Kick_01.wav'");
    CHECK (db->scalarInt ("SELECT loudness_lufs IS NULL FROM sample_features WHERE sample_id = " + std::to_string (kickId)) == 1);
    CHECK (db->scalarText ("SELECT json_extract(extra_json, '$.loudness_note') FROM sample_features WHERE sample_id = " + std::to_string (kickId)).find ("under 400 ms") != std::string::npos);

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

    // Audition loading reads the same files (decode and rate conversion for playback).
    {
        // What the callbacks use is declared before the loader, so it outlives them: a request still loading when
        // the block ends calls back inside ~ClipLoader. Declared after it, the mutex was destroyed first, and on
        // macOS that call aborted the test ("mutex lock failed: Invalid argument", run 20, job 152278893955).
        std::mutex lm; std::condition_variable lcv; int done = 0;
        sv::engine::ClipLoader loader;
        for (auto& [rel, h] : fx.hashes)
            if (rel.find (".wav") != std::string::npos && rel.find ("corrupt") == std::string::npos && rel.find (".hidden") == std::string::npos)
                loader.request (std::hash<std::string>{} (rel) & 0xffff, fx.root / rel, 48000, [&] (sv::engine::ClipPtr, std::string) { std::lock_guard<std::mutex> l (lm); ++done; lcv.notify_all(); });
        std::unique_lock<std::mutex> l (lm);
        lcv.wait_for (l, std::chrono::seconds (10), [&] { return done >= 1; });
    }

    // No source file, modification time or extended attribute changed, at any point.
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
    auto w = sv::platform::FileWatcher::create ({ t.path }, [&] (const std::vector<sv::platform::FileEvent>& events)
    { std::lock_guard<std::mutex> l (m); for (auto& e : events) seen.push_back (e.pathUtf8); cv.notify_all(); }, 0.2);
    REQUIRE (w);
    std::this_thread::sleep_for (std::chrono::milliseconds (500));
    writeWav (t.path / "new_kick.wav", sine (55, 0.5, 0.1, 44100), 44100, 1);
    std::unique_lock<std::mutex> l (m);
    cv.wait_for (l, std::chrono::seconds (10), [&] { return std::any_of (seen.begin(), seen.end(), [] (const std::string& s) { return s.find ("new_kick.wav") != std::string::npos; }); });
    CHECK (std::any_of (seen.begin(), seen.end(), [] (const std::string& s) { return s.find ("new_kick.wav") != std::string::npos; }));
}
#endif

// ---- SV-R02: malformed files, resource limits, crash safety ------------------------------------
namespace {
void writeBytes (const fs::path& p, const std::string& bytes)
{
    fs::create_directories (p.parent_path());
    std::ofstream (p, std::ios::binary).write (bytes.data(), (std::streamsize) bytes.size());
}
std::string le32 (std::uint32_t v) { std::string s; for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 255); return s; }
std::string le16 (std::uint16_t v) { std::string s; s += (char) (v & 255); s += (char) (v >> 8); return s; }
std::string wavHeader (std::uint16_t fmtTag, std::uint16_t ch, std::uint32_t rate, std::uint16_t bits, std::uint32_t dataSize, std::uint32_t fmtSize = 16)
{
    std::string fmt = le16 (fmtTag) + le16 (ch) + le32 (rate) + le32 (rate * ch * (bits / 8)) + le16 ((std::uint16_t) (ch * (bits / 8))) + le16 (bits);
    return "RIFF" + le32 (0xFFFFFFF0u) + "WAVE" + "fmt " + le32 (fmtSize) + fmt + "data" + le32 (dataSize);
}
std::string randomBytes (std::size_t n, unsigned seed)
{
    std::mt19937 g (seed); std::string s (n, '\0');
    for (auto& c : s) c = (char) (g() & 255);
    return s;
}
std::string fileBytes (const fs::path& p) { std::ifstream in (p, std::ios::binary); return std::string ((std::istreambuf_iterator<char> (in)), {}); }

/** Writes the malformed corpus into dir; returns how many files it wrote. */
int writeMalformedCorpus (const fs::path& dir)
{
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    std::vector<std::pair<std::string, std::string>> files = {
        { "empty.wav", "" },
        { "riff_only.wav", "RIFF" },
        { "zero_channels.wav", wavHeader (1, 0, 44100, 16, 1000) + std::string (1000, '\0') },
        { "huge_channels.wav", wavHeader (1, 65535, 44100, 16, 4000) + std::string (4000, '\x11') },
        { "zero_rate.wav", wavHeader (1, 2, 0, 16, 4000) + std::string (4000, '\x22') },
        { "absurd_rate.wav", wavHeader (1, 2, 4000000000u, 16, 4000) + std::string (4000, '\x22') },
        { "data_claims_2gb.wav", wavHeader (1, 2, 44100, 16, 0x7FFFFFF0u) + std::string (100, '\x33') },
        { "bits7.wav", wavHeader (1, 1, 44100, 7, 1000) + std::string (1000, '\x44') },
        { "bits64int.wav", wavHeader (1, 1, 44100, 64, 1024) + std::string (1024, '\x55') },
        { "fmt_size_huge.wav", wavHeader (1, 1, 44100, 16, 1000, 0xFFFFFFF0u) + std::string (1000, '\x66') },
        { "unknown_codec.wav", wavHeader (0x1234, 2, 44100, 16, 4000) + std::string (4000, '\x77') },
        { "garbage.flac", "fLaC" + randomBytes (5000, 1) },
        { "garbage.ogg", "OggS" + randomBytes (5000, 2) },
        { "garbage.mp3", "ID3" + randomBytes (5000, 3) },
        { "garbage.aiff", "FORM" + le32 (0xFFFFFFF0u) + "AIFFCOMM" + randomBytes (4000, 4) },
        { "noise.wav", randomBytes (8000, 5) },
        { "noise.flac", randomBytes (8000, 6) },
    };
    const auto flac = fileBytes (enc / "tone440.flac"), mp3 = fileBytes (enc / "tone440.mp3"), ogg = fileBytes (enc / "tone440.ogg");
    files.push_back ({ "truncated.flac", flac.substr (0, flac.size() / 3) });
    files.push_back ({ "truncated.mp3", mp3.substr (0, mp3.size() / 3) });
    files.push_back ({ "truncated.ogg", ogg.substr (0, ogg.size() / 3) });
    for (auto& [name, bytes] : files) writeBytes (dir / name, bytes);
    return (int) files.size();
}
} // namespace

TEST_CASE ("Malformed files fail cleanly in every decoder (SV-R02)", "[library][malformed]")
{
    TempDir t;
    const int n = writeMalformedCorpus (t.path);
    int failed = 0, decodedShort = 0;
    for (auto& e : fs::directory_iterator (t.path))
    {
        std::string err;
        auto d = sv::audio::decodeFile (e.path(), &err, 48000LL * 60);
        if (! d) ++failed;
        else
        {
            ++decodedShort;                                   // truncated streams decode what is there
            CHECK (d->frames() < 48000LL * 60);
        }
    }
    CHECK (failed + decodedShort == n);
    CHECK (failed >= n / 2);   // the rest are truncated or junk streams some decoders read as short noise; bounded above
}

TEST_CASE ("A scan over malformed files records them and keeps the database and collections intact (SV-R02)", "[library][malformed][scan]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    const int bad = writeMalformedCorpus (root / "Bad");
    writeWav (root / "Good" / "Kick_Good.wav", sine (55, 0.5, 0.2, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
    lib::ScanOptions o; o.threads = 2;
    { lib::Scanner s (dbFile, o); s.start(); s.wait(); CHECK (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == bad + 1);
    CHECK (db->scalarText ("SELECT status FROM sample_files WHERE filename = 'Kick_Good.wav'") == "analysed");
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status IN ('corrupt','unsupported')") >= bad - 5);
    // Every malformed file that was analysed must be one that legitimately holds audio: the
    // truncated streams (what is there decodes), a data chunk shorter than declared, and unusual but
    // legal integer PCM (7-bit, left-justified in a byte; 64-bit), which some decoders read. Junk must
    // not become "audio" through any decoder or the Core Audio fallback (SV-R14).
    auto ok = db->prepare ("SELECT filename, COALESCE((SELECT json_extract(extra_json, '$.decoder') FROM sample_features WHERE sample_id = s.id), '')"
                           " FROM sample_files s WHERE status = 'analysed' AND filename <> 'Kick_Good.wav'");
    const std::set<std::string> legitimate { "truncated.flac", "truncated.mp3", "truncated.ogg", "data_claims_2gb.wav", "bits7.wav", "bits64int.wav" };
    while (ok.step())
    {
        INFO ("analysed: " << ok.text (0) << " via " << ok.text (1));
        CHECK (legitimate.count (ok.text (0)) == 1);
    }
    CHECK (db->checkIntegrity (false).ok);
}

#if ! defined(_WIN32)
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
TEST_CASE ("Killing the process mid-scan leaves the database consistent and collections intact (SV-R02)", "[library][crash][scan]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    for (int i = 0; i < 300; ++i) writeWav (root / ("Tone_" + std::to_string (i) + ".wav"), sine (100 + i, 0.5, 0.4, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, root);
        lib::Scanner s (dbFile); s.start(); s.wait();   // first scan completes
        db->exec ("INSERT INTO collection_nodes (uuid, kind, name, sort_key, created_at, updated_at) VALUES ('n1', 'folder', 'Keep me', 'a', 'now', 'now');"
                  "INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) SELECT 1, 'original', id, 'a', 'now' FROM sample_files LIMIT 50;");
    }
    // A full rescan in a child process that is killed (SIGKILL: no cleanup at all) while it writes.
    const pid_t pid = fork();
    REQUIRE (pid >= 0);
    if (pid == 0)
    {
        lib::ScanOptions o; o.full = true; o.threads = 2;
        lib::Scanner s (dbFile, o);
        s.start();
        while (s.progress().analysed.load() < 40) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        kill (getpid(), SIGKILL);
        _exit (0);
    }
    int status = 0;
    waitpid (pid, &status, 0);
    CHECK (WIFSIGNALED (status));
    auto db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->checkIntegrity (false).ok);
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 50);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 300);
    db.reset();
    lib::Scanner again (dbFile); again.start(); again.wait();
    db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 300);
}
#endif

TEST_CASE ("Edits stay responsive while scanning, cancelling and backing up concurrently (SV-R03)", "[library][contention][scan]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    for (int i = 0; i < 400; ++i) writeWav (root / ("Loop_" + std::to_string (i) + "_170.wav"), sine (80 + i, 0.5, 0.5, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); lib::Scanner s (dbFile); s.start(); s.wait(); }
    auto ui = sv::db::openLibraryDatabase (dbFile);              // the interface's own connection, as in the app
    ui->setInteractive();                                        // round 6 (SV-R26): as the app marks it; without it, Windows CI saw p99 489 ms, max 892 ms
    std::vector<double> ms;
    lib::ScanOptions o; o.full = true; o.threads = 2;
    auto scanner = std::make_unique<lib::Scanner> (dbFile, o);
    scanner->start();
    const double t0 = sv::monotonicSeconds();
    int k = 0;
    bool cancelled = false, backedUp = false;
    while (sv::monotonicSeconds() - t0 < 30 && (scanner->running() || ! cancelled))
    {
        const double a = sv::monotonicSeconds();
        lib::setRating (*ui, 1 + (k % 400), k % 6);
        ms.push_back (1000 * (sv::monotonicSeconds() - a));
        ++k;
        if (! backedUp && k == 50) { ui->backupTo (t.path / "backup.sqlite"); backedUp = true; }
        if (! cancelled && k == 120) { scanner->cancel(); scanner->wait(); scanner = std::make_unique<lib::Scanner> (dbFile, o); scanner->start(); cancelled = true; }
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    scanner->wait();
    std::sort (ms.begin(), ms.end());
    const double p50 = ms[ms.size() / 2], p99 = ms[(ms.size() * 99) / 100], worst = ms.back();
    WARN ("UI edit latency during scan: " << ms.size() << " edits, p50 " << p50 << " ms, p99 " << p99 << " ms, max " << worst << " ms");
    CHECK (worst < 1000.0);        // far below the 5 s busy timeout: edits never wait for a whole scan
    CHECK (p99 < 250.0);
    CHECK (ui->checkIntegrity (true).ok);
    auto backup = sv::db::Database::open (t.path / "backup.sqlite", sv::db::Database::Mode::readOnly);
    CHECK (backup->checkIntegrity (false).ok);
}

// SV-R26 (Stream A, 14 December 2026): the interface lists the libraries without touching the disk; whether a
// root is reachable is asked of the disk on a worker (AppModel::checkLibrariesLater). With a slow drive
// simulated (each root check waits), the listing without the disk takes no time and gives the recorded state;
// the disk check takes the delay and sees what is there now. (That the app's message thread does not wait is
// checked by the app's evidence self-test, with the same simulated delay.)
TEST_CASE ("Libraries are listed without the disk for the interface; the disk check is separate and may be slow (SV-R26)", "[library][volumes]")
{
    TempDir dir;
    const auto here = dir.path / "Drives" / "Here", gone = dir.path / "Drives" / "Gone";
    writeWav (here / "Kick_01.wav", sine (55, 0.8, 0.2, 8000), 8000, 1);
    writeWav (gone / "Snare_01.wav", sine (200, 0.8, 0.2, 8000), 8000, 1);
    auto db = sv::db::openLibraryDatabase (dir.path / "lib.sqlite");
    lib::registerLibrary (*db, here, "Here");
    lib::registerLibrary (*db, gone, "Gone");
    fs::remove_all (gone);                                     // the drive went away; nothing recorded it yet
    struct Reset { ~Reset() { lib::setRootCheckDelayForTests (0); } } reset;
    lib::setRootCheckDelayForTests (300);                      // a slow drive: each root check waits 300 ms
    using Clock = std::chrono::steady_clock;
    auto ms = [] (Clock::time_point t0) { return std::chrono::duration<double, std::milli> (Clock::now() - t0).count(); };

    auto t0 = Clock::now();
    const auto recorded = lib::listLibraries (*db, false);
    const double withoutDisk = ms (t0);
    REQUIRE (recorded.size() == 2);
    for (const auto& l : recorded) CHECK (l.online);           // the recorded state: both were online when registered
    CHECK (withoutDisk < 150.0);                               // no root was checked (one check alone takes 300 ms)

    t0 = Clock::now();
    const auto checked = lib::listLibraries (*db);
    const double withDisk = ms (t0);
    CHECK (withDisk >= 600.0);                                 // two roots, each checked with the delay
    std::map<std::string, bool> online;
    for (const auto& l : checked) online[l.name] = l.online;
    CHECK (online["Here"]);
    CHECK_FALSE (online["Gone"]);
    CHECK (lib::rootOnline (here));
    CHECK_FALSE (lib::rootOnline (gone));
}

// Stream 1, D-53 (P1-5): the drive holding a library goes away in the middle of a scan. Simulated by moving the
// library's folder away from inside the scan (the walk's per-file hook, or a worker's decode hook): from then on no
// path under the library exists, as after an unplugged drive. Not simulated: reads that block or fail with a device
// error on files already open (that needs a real drive).
// Required: the scan ends without a crash; no catalogue row is lost or given another identity; nothing is reported
// missing because the drive was away; the person's own metadata stays; the database passes its integrity check; the
// next scan says the library is offline; and when the folder is back one scan leaves everything analysed as it was.
namespace {
struct AwayFixture
{
    TempDir dir;
    fs::path root = dir.path / "Drive" / "Samples", away = dir.path / "Unplugged", dbFile = dir.path / "data" / "library.sqlite";
    std::map<std::string, std::string> fileHashes;
    std::string rows, user;
    static constexpr int files = 24;
    AwayFixture()
    {
        for (int i = 0; i < files; ++i)
            writeWav (root / ("Folder" + std::to_string (i % 4)) / ("tone_" + std::to_string (i) + ".wav"), sine (100 + 7 * i, 0.5, 0.4, 44100), 44100, 1);
        { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
        lib::ScanOptions o; o.threads = 2;
        { lib::Scanner s (dbFile, o); s.start(); s.wait(); }
        auto db = sv::db::openLibraryDatabase (dbFile);
        REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == files);
        db->exec ("INSERT INTO sample_user (sample_id, rating, favourite, notes, updated_at) SELECT id, 4, 1, 'mine', '2026-12-22T00:00:00.000Z' FROM sample_files WHERE id % 3 = 0"
                  " ON CONFLICT (sample_id) DO UPDATE SET rating = 4, favourite = 1, notes = 'mine'");
        rows = identities (*db);
        user = userRows (*db);
        for (auto& e : fs::recursive_directory_iterator (root)) if (e.is_regular_file()) fileHashes[sv::relativeUtf8 (e.path(), root)] = hashOf (e.path());
        REQUIRE ((int) fileHashes.size() == files);
    }
    static std::string hashOf (const fs::path& p) { std::ifstream in (p, std::ios::binary); std::ostringstream o; o << in.rdbuf(); return sv::sha256Hex (o.str()); }
    static std::string list (sv::db::Database& db, const char* sql)
    {
        std::string out;
        auto st = db.prepare (sql);
        while (st.step()) out += st.text (0) + "\n";
        return out;
    }
    static std::string identities (sv::db::Database& db) { return list (db, "SELECT id || '|' || uuid || '|' || rel_path || '|' || hex(content_hash) FROM sample_files ORDER BY id"); }
    static std::string userRows (sv::db::Database& db) { return list (db, "SELECT sample_id || '|' || COALESCE(rating, '') || '|' || favourite || '|' || COALESCE(notes, '') FROM sample_user ORDER BY sample_id"); }
    void goAway() { fs::rename (root.parent_path(), away); }
    void comeBack() { fs::rename (away, root.parent_path()); }

    /** After the scan the drive left in the middle of, then while it is away, then when it is back. */
    void requireRecovers (const std::string& scanError)
    {
        lib::ScanOptions o; o.threads = 2;
        {
            auto db = sv::db::openLibraryDatabase (dbFile);
            INFO ("the interrupted scan said: " << scanError);
            INFO ("statuses after it: " << list (*db, "SELECT status || ' ' || count(*) FROM sample_files GROUP BY status ORDER BY status"));
            CHECK (identities (*db) == rows);                                            // no row lost, none given another identity
            CHECK (userRows (*db) == user);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);   // away is not missing
            CHECK (db->checkIntegrity (false).ok);
        }
        {
            lib::Scanner s (dbFile, o); s.start(); s.wait();                             // a scan while it is away
            CHECK (s.lastError().find ("offline") != std::string::npos);
            auto db = sv::db::openLibraryDatabase (dbFile);
            CHECK (db->scalarText ("SELECT state FROM libraries") == "offline");
            CHECK (identities (*db) == rows);
            CHECK (userRows (*db) == user);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
        }
        comeBack();
        {
            lib::Scanner s (dbFile, o); s.start(); s.wait();                             // and when it is back
            auto db = sv::db::openLibraryDatabase (dbFile);
            INFO ("the scan after the return said: " << s.lastError());
            INFO ("statuses after it: " << list (*db, "SELECT status || ' ' || count(*) FROM sample_files GROUP BY status ORDER BY status"));
            CHECK (db->scalarText ("SELECT state FROM libraries") != "offline");
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == files);
            CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == files);
            CHECK (identities (*db) == rows);
            CHECK (userRows (*db) == user);
            CHECK (db->checkIntegrity (false).ok);
        }
        std::map<std::string, std::string> now;
        for (auto& e : fs::recursive_directory_iterator (root)) if (e.is_regular_file()) now[sv::relativeUtf8 (e.path(), root)] = hashOf (e.path());
        CHECK (now == fileHashes);                                                       // no audio file touched
    }
};
} // namespace

TEST_CASE ("A library whose drive goes away while its folders are being walked: nothing lost or reported missing, offline at the next scan, whole again when it is back (D-53)", "[library][scan][volume]")
{
#if defined(_WIN32)
    SKIP ("Windows does not let a folder be moved while files in it are open; this simulation needs that");
#endif
    AwayFixture fx;
    std::atomic<int> found { 0 };
    lib::ScanOptions o; o.threads = 2; o.full = true;
    o.onFileFoundForTests = [&] { if (++found == 6) fx.goAway(); };
    std::string error;
    { lib::Scanner s (fx.dbFile, o); s.start(); s.wait(); error = s.lastError(); }
    REQUIRE (found >= 6);
    REQUIRE_FALSE (fs::exists (fx.root));
    fx.requireRecovers (error);
}

TEST_CASE ("A library whose drive goes away while its files are being analysed: nothing lost or reported missing, offline at the next scan, whole again when it is back (D-53)", "[library][scan][volume]")
{
#if defined(_WIN32)
    SKIP ("Windows does not let a folder be moved while files in it are open; this simulation needs that");
#endif
    AwayFixture fx;
    std::atomic<int> decoded { 0 };
    lib::ScanOptions o; o.threads = 2; o.full = true;
    o.decodedFramesForTests = [&] (float*, std::int64_t, int) { if (++decoded == 6) fx.goAway(); };
    std::string error;
    { lib::Scanner s (fx.dbFile, o); s.start(); s.wait(); error = s.lastError(); }
    REQUIRE (decoded >= 6);
    REQUIRE_FALSE (fs::exists (fx.root));
    fx.requireRecovers (error);
}

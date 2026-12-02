// Regression tests for the findings from the first real-library test (SV-R13 to SV-R19).
// All fixtures are generated here; no third-party audio is used (C-02).
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/analysis/Features.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/search/Search.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <set>

using namespace svtest;
namespace lib = sv::library;

namespace {

std::unique_ptr<sv::db::Database> memoryDb()
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    return db;
}

bool hasCategory (const lib::ParsedName& p, const std::string& slugPrefix)
{
    for (auto& h : p.categories) if (h.term.slug == slugPrefix || h.term.slug.rfind (slugPrefix + ".", 0) == 0) return true;
    return false;
}

lib::ContentTypeResult classify (const lib::Vocabulary& v, const std::string& stem, std::vector<std::string> folders, double seconds,
                                 const std::string& purpose = "samples", bool embedded = false)
{
    static thread_local lib::ParsedName parsed;
    parsed = lib::parseName (v, stem, folders);
    static thread_local std::vector<std::string> keep;
    keep = folders;
    return lib::classifyContent ({ stem, &keep, seconds * 1000.0, purpose, &parsed, embedded });
}

std::string fileHash (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    std::string s ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    return sv::sha256Hex (s);
}

} // namespace

// ---- SV-R13: complete music tracks ---------------------------------------------------------------
TEST_CASE ("Complete tracks are classified as tracks, not as instruments (SV-R13)", "[library][content]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    // The four reported examples, in typical release folders.
    CHECK (classify (v, "Big Vern - Big Bass", { "Jungle", "Big Vern - Big Bass EP" }, 330).type == "track");
    CHECK (classify (v, "Hard and Pure - Jungle Fever", { "Hard and Pure - Jungle Fever EP" }, 360).type == "track");
    CHECK (classify (v, "02 Tango - Future Followers", { "Tango", "Future Followers EP (1995)" }, 410).type == "track");
    CHECK (classify (v, "One_A_One_Sound_-_The_Tip_Off", { "Vinyl Rips" }, 300).type == "track");
    // Without a release folder, "Artist - Title" naming and a track's length are enough.
    CHECK (classify (v, "Big Vern - Big Bass", { "Music" }, 330).type == "track");
    // Mixes and long recordings.
    CHECK (classify (v, "DJ Hype - Live at Helter Skelter 1995", { "Tape packs" }, 25 * 60).type == "dj_mix");
    CHECK (classify (v, "Field recording rain", {}, 40 * 60).type == "long_recording");
    // Samples stay samples, even when long or in a folder with a year.
    CHECK (classify (v, "Dark_Reese_Bass_F#_174", { "Bass", "Reese" }, 1.0).type != "track");
    CHECK (classify (v, "Kick_01", { "Drums", "Kicks" }, 0.3).type == "one_shot");
    CHECK (classify (v, "Amen_Break_Chopped_170", { "Loops", "Breaks" }, 5.6).type == "break");
    CHECK (classify (v, "Pad Loop - Cm - 120", { "Pads (2019)" }, 120).type == "loop");          // loop naming vetoes "track"
    CHECK (classify (v, "Strings - Long Note", { "Orchestral" }, 95, "samples", true).type != "track");   // embedded sample metadata
    // A reference library holds music.
    CHECK (classify (v, "intro", {}, 3, "reference").type == "track");
    CHECK (classify (v, "Mix", {}, 90 * 60, "reference").type == "dj_mix");
    // Round 4 (Q3): duration supports, never decides alone.
    CHECK (classify (v, "DJ Hype - Live at Helter Skelter 1995", {}, 95 * 60, "reference").type == "dj_mix");
    CHECK (classify (v, "Live Recording 2003", {}, 95 * 60, "reference").type == "unknown");              // a concert or a DJ set: not decided
    CHECK (classify (v, "Side A", {}, 45 * 60, "reference").type == "unknown");                           // long, not named as a mix
    CHECK (classify (v, "Artist - Title (Original Mix)", {}, 7 * 60, "reference").type == "track");       // a version, not a DJ mix
    CHECK (classify (v, "Artist - Title (Extended Mix)", { "Music" }, 9 * 60).type == "track");
    CHECK (classify (v, "01 Intro", { "Album - Name (1996)" }, 35).type == "track");                     // short album intro
    CHECK (classify (v, "Interlude", {}, 50, "reference").type == "track");
    CHECK (classify (v, "Dark Ambient Drone C", { "Atmospheres" }, 240).type == "long_recording");         // extended ambient sample
    CHECK (classify (v, "Modular Jam 2024-03-01", { "Recordings" }, 25 * 60).type == "long_recording");    // long synthesiser recording
    CHECK (classify (v, "Untitled 7", {}, 75).type == "unknown");                                        // not enough evidence
    CHECK (classify (v, "Nachtbraker - Woke", { "Nachtbraker - Woke EP" }, 307.25).type == "track");
    CHECK (classify (v, "Bass Patrol - Where the Freak At", { "Bass Patrol" }, 290).type == "track");
    CHECK (classify (v, "Boymerang - Soul Beat Runna", { "Boymerang" }, 380).type == "track");
    CHECK (classify (v, "Big Vern - Big Bass", { "Big Vern - Big Bass EP" }, -1).type == "track");      // pending: length not yet known
    CHECK_FALSE (lib::isMusicContent ("long_recording"));
}

TEST_CASE ("Release words in folder names are not instruments or loops (SV-R13)", "[library][parser]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    CHECK_FALSE (hasCategory (lib::parseName (v, "Future Followers", { "Tango", "Future Followers EP" }), "instrument.epiano"));
    CHECK (hasCategory (lib::parseName (v, "Rhodes_EP_C3", { "Keys" }), "instrument.epiano"));         // in a filename "EP" still counts
    CHECK_FALSE (hasCategory (lib::parseName (v, "Track 1", { "Classics LP" }), "loop"));
    CHECK_FALSE (hasCategory (lib::parseName (v, "The Tip Off", { "Vinyl" }), "fx.texture"));
    CHECK (hasCategory (lib::parseName (v, "Vinyl_Crackle_01", { "FX" }), "fx.texture"));
}

TEST_CASE ("Tracks get no labels from their titles, are left out of sample searches, and follow the library purpose (SV-R13)", "[library][content][scan]")
{
    TempDir dir;
    const auto root = dir.path / "Mixed";
    const auto dbFile = dir.path / "lib.sqlite";
    // Low sample rate keeps the 6-minute "track" small; the content is a plain tone.
    writeWav (root / "Big Vern - Big Bass EP" / "Big Vern - Big Bass.wav", sine (110, 0.3, 360, 8000), 8000, 1);
    writeWav (root / "Bass" / "Reese" / "Dark_Reese_Bass_F#_174.wav", sine (46.25, 0.5, 1.0, 44100), 44100, 1);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, root, "Mixed");
    }
    lib::ScanOptions o; o.threads = 2;
    lib::Scanner s (dbFile, o);
    s.start(); s.wait();
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto track = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Big Vern - Big Bass.wav'");
    CHECK (db->scalarText ("SELECT content_type FROM sample_files WHERE id = " + std::to_string (track)) == "track");
    // No "Bass" category from the title.
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = "
                          + std::to_string (track) + " AND t.kind = 'category' AND l.state = 'active'") == 0);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    auto q = sv::search::parseQueryText (vocab, "bass").query;
    for (auto& r : e.run (q)) CHECK (r.filename != "Big Vern - Big Bass.wav");                  // ordinary search
    q = sv::search::parseQueryText (vocab, "tracks").query;
    const auto tracks = e.run (q);
    REQUIRE (tracks.size() == 1);
    CHECK (tracks[0].contentType == "track");
    sv::search::Query browse; browse.libraryId = db->scalarInt ("SELECT id FROM libraries");
    CHECK (e.count (browse) == 2);                                                               // browsing shows everything
    // Purpose "reference": the track stays music. Round 6: the purpose is evidence, not an override;
    // the 1 s sample is a one-shot by the sample rules (a sound shorter than 10 s), keeps its
    // categories and stays in sample searches. (Round 4 made it "unknown" and treated it as music.)
    lib::setLibraryPurpose (*db, *browse.libraryId, "reference");
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE content_type = 'track'") == 1);
    CHECK (db->scalarText ("SELECT content_type FROM sample_files WHERE filename LIKE 'Dark_Reese%'") == "one_shot");
    {
        const auto v2 = lib::Vocabulary::load (*db);
        sv::search::Engine e2 (*db, v2);
        CHECK (e2.run (sv::search::parseQueryText (v2, "reese").query).size() == 1);
        CHECK (e2.count (sv::search::parseQueryText (v2, "reference").query) == 1);
    }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id JOIN sample_files f ON f.id = l.sample_id"
                          " WHERE f.filename LIKE 'Big Vern%' AND t.kind = 'category' AND l.state = 'active'") == 0);
    lib::setLibraryPurpose (*db, *browse.libraryId, "samples");
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id JOIN sample_files f ON f.id = l.sample_id"
                          " WHERE f.filename LIKE 'Dark_Reese%' AND t.slug LIKE 'bass%' AND l.state = 'active'") >= 1);
    // A user's own content type is kept.
    lib::setUserContentType (*db, track, "loop");
    q = sv::search::parseQueryText (vocab, "tracks").query;
    CHECK (e.run (q).empty());
    // ...and it re-resolves labels at once: a track marked as a loop gets its title's category, a
    // sample marked as a track loses its categories, a full rescan keeps the user's choice, and
    // clearing it restores the automatic result.
    auto categories = [&] (std::int64_t id)
    { return db->scalarInt ("SELECT count(*) FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = " + std::to_string (id)
                            + " AND t.kind = 'category' AND l.state = 'active'"); };
    CHECK (categories (track) >= 1);
    const auto reese = db->scalarInt ("SELECT id FROM sample_files WHERE filename LIKE 'Dark_Reese%'");
    CHECK (categories (reese) >= 1);
    lib::setUserContentType (*db, reese, "track");
    CHECK (categories (reese) == 0);
    {
        lib::ScanOptions full; full.threads = 2; full.full = true;
        lib::Scanner again (dbFile, full);
        again.start(); again.wait();
    }
    CHECK (categories (reese) == 0);
    CHECK (db->scalarText ("SELECT content_type_user FROM sample_files WHERE id = " + std::to_string (reese)) == "track");
    lib::setUserContentType (*db, reese, std::nullopt);
    CHECK (categories (reese) >= 1);
}

TEST_CASE ("A mixed collection: tracks, mixes, acapellas, stems, loops, one-shots, field recordings, misleading names and folders (SV-R13, SV-R28, round 6)", "[library][content]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    struct Case { const char* stem; std::vector<std::string> folders; double seconds; const char* purpose; const char* expected; };
    const Case cases[] = {
        // Complete music.
        { "Nachtbraker - Woke", { "Nachtbraker - Woke EP" }, 307, "mixed", "track" },
        { "Big Vern - Big Bass", { "Big Vern - Big Bass EP" }, 360, "samples", "track" },                       // a title, not a bass
        { "Bass Patrol - Where the Freak At", {}, 290, "mixed", "track" },
        { "Artist - Title (Instrumental)", { "Artist - Title (12in)" }, 330, "mixed", "track" },               // an instrumental version is music
        { "DJ Hype - Live at Telepathy 1995", { "Mixes" }, 3600, "mixed", "dj_mix" },
        { "Randall - Mixtape Side A", {}, 2700, "samples", "dj_mix" },
        // Source material: acapellas, stems, field recordings.
        { "Artist - Title (Acapella)", { "Artist - Title (12in)" }, 240, "mixed", "long_recording" },
        { "Title - Drums Stem", { "Stems" }, 300, "mixed", "long_recording" },
        { "Field Recording - Rain on Tin Roof", { "Field" }, 1500, "mixed", "long_recording" },
        { "Modular Jam 2026-03-01", {}, 900, "samples", "long_recording" },
        { "Acapella_Vocal_Hook_174_Am", { "Vocals" }, 8, "samples", "loop" },
        // Samples.
        { "Kick_Punchy_01", { "Drums", "Kicks" }, 0.3, "samples", "one_shot" },
        { "Amen_Break_170bpm", { "Breaks" }, 5.6, "samples", "break" },
        { "Hat_Loop_174", { "Drums", "Loops" }, 2.7, "samples", "loop" },
        { "Reese - Dark", {}, 2.0, "samples", "one_shot" },                                                      // titled like a track, 2 s
        // Ambiguous folders.
        { "Artist - Title", { "Breaks" }, 300, "mixed", "track" },                                              // a track in a "Breaks" folder
        { "Snare_01", { "Tracks" }, 0.4, "mixed", "one_shot" },                                                // a snare in a "Tracks" folder
        // Reference library: the purpose is evidence, not an override (round 6).
        { "Untitled 07", {}, 200, "reference", "track" },
        { "Kick_Punchy_01", { "Reference" }, 0.3, "reference", "one_shot" },
        { "Hat_Loop_174", {}, 2.7, "reference", "loop" },
        { "Artist - Title (Acapella)", {}, 240, "reference", "long_recording" },
        { "Untitled long take", {}, 3000, "reference", "unknown" },                                              // not identified: never "track"
    };
    for (const auto& c : cases)
    {
        const auto r = classify (v, c.stem, c.folders, c.seconds, c.purpose);
        INFO (c.stem << " in " << c.purpose << ", " << c.seconds << " s: " << r.type << " (" << r.reason << ")");
        CHECK (r.type == c.expected);
    }
}

TEST_CASE ("Music is left out of sample searches by default, found with an explicit music search, and owner decisions win (SV-R13, SV-R28, round 6)", "[library][content][scan][search]")
{
    TempDir dir;
    const auto samples = dir.path / "Samples", reference = dir.path / "Reference";
    const auto dbFile = dir.path / "lib.sqlite";
    writeWav (samples / "Big Vern - Big Bass EP" / "Big Vern - Big Bass.wav", sine (110, 0.3, 150, 4000), 4000, 1);
    writeWav (samples / "Drums" / "Kicks" / "Kick_Punchy_01.wav", sine (55, 0.8, 0.3, 44100), 44100, 1);
    writeWav (samples / "Vocals" / "Artist - Title (Acapella).wav", sine (440, 0.2, 90, 4000), 4000, 1);
    writeWav (reference / "Untitled 07.wav", sine (220, 0.3, 100, 4000), 4000, 1);
    writeWav (reference / "Kick_Hard_02.wav", sine (60, 0.8, 0.3, 44100), 44100, 1);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, samples, "Samples");
        const auto ref = lib::registerLibrary (*db, reference, "Reference");
        lib::setLibraryPurpose (*db, ref, "reference");
    }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    auto names = [&] (const std::string& text)
    {
        std::set<std::string> out;
        for (auto& r : e.run (sv::search::parseQueryText (vocab, text).query)) out.insert (r.filename);
        return out;
    };
    // Ordinary sample searches: no complete music; samples from both libraries.
    CHECK (names ("bass").count ("Big Vern - Big Bass.wav") == 0);
    CHECK (names ("kick") == std::set<std::string> { "Kick_Punchy_01.wav", "Kick_Hard_02.wav" });
    CHECK (names ("").count ("Untitled 07.wav") == 0);
    CHECK (names ("").count ("Artist - Title (Acapella).wav") == 1);                // source material, searchable
    // Explicit music search.
    CHECK (names ("tracks") == std::set<std::string> { "Big Vern - Big Bass.wav", "Untitled 07.wav" });
    CHECK (names ("reference") == std::set<std::string> { "Big Vern - Big Bass.wav", "Untitled 07.wav" });   // all music
    // Owner decisions win: your type on the acapella makes it music; your type on a track makes it a sample.
    const auto acapella = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Artist - Title (Acapella).wav'");
    const auto track = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Big Vern - Big Bass.wav'");
    lib::setUserContentType (*db, acapella, std::string ("track"));
    lib::setUserContentType (*db, track, std::string ("loop"));
    CHECK (names ("").count ("Artist - Title (Acapella).wav") == 0);
    CHECK (names ("bass").count ("Big Vern - Big Bass.wav") == 1);
    { lib::ScanOptions o; o.threads = 2; o.full = true; lib::Scanner s (dbFile, o); s.start(); s.wait(); }
    CHECK (names ("").count ("Artist - Title (Acapella).wav") == 0);                // kept through a full rescan
    CHECK (names ("bass").count ("Big Vern - Big Bass.wav") == 1);
}

// ---- SV-R14: decoding ------------------------------------------------------------------------------
TEST_CASE ("Formats are recognised by content, not extension (SV-R14)", "[audio_io][probe]")
{
    auto sniff = [] (std::string bytes) { return sv::audio::sniffContainer (reinterpret_cast<const std::uint8_t*> (bytes.data()), bytes.size()); };
    CHECK (sniff (std::string ("RIFF\x10\0\0\0WAVEfmt ", 16)) == "wav");
    CHECK (sniff (std::string ("RF64\xff\xff\xff\xffWAVEds64", 16)) == "rf64");
    CHECK (sniff (std::string ("FORM\0\0\0\x10" "AIFC", 12)) == "aiff");
    CHECK (sniff ("fLaC\0\0\0\x22") == "flac");
    CHECK (sniff ("OggS\0\x02") == "ogg");
    CHECK (sniff ("ID3\x04\0\0") == "mp3");
    CHECK (sniff (std::string ("\xff\xfb\x90\x64", 4)) == "mp3");
    CHECK (sniff (std::string ("\0\0\0\x20" "ftypM4A ", 12)) == "m4a");
    CHECK (sniff ("caff\0\x01") == "caf");
    CHECK (sniff ("hello world").empty());

    TempDir t;
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    fs::copy_file (enc / "tone440.flac", t.path / "really_flac.wav");
    fs::copy_file (enc / "tone440.mp3", t.path / "really_mp3.aif");
    for (auto name : { "really_flac.wav", "really_mp3.aif" })
    {
        sv::audio::OpenFailure f;
        const auto ext = fs::path (name).extension().string().substr (1);
        auto r = sv::audio::openRobust (t.path / name, nullptr, ext, &f);
        INFO (name << ": " << f.code << " " << f.detail);
        REQUIRE (r);
        CHECK (r->info().decoder.find ("content is") != std::string::npos);
        std::vector<float> buf (4096 * 2);
        CHECK (r->read (buf.data(), 1024) > 0);
    }
}

TEST_CASE ("Decoder failures say exactly what is wrong; valid but truncated audio is still read (SV-R14)", "[audio_io][probe]")
{
    TempDir t;
    auto riff = [] (std::uint16_t tag, std::uint32_t declaredData, std::size_t actualData)
    {
        std::string fmt; put16 (fmt, tag); put16 (fmt, 2); put32 (fmt, 44100); put32 (fmt, 44100 * 4); put16 (fmt, 4); put16 (fmt, 16);
        std::string body = "WAVEfmt "; put32 (body, (std::uint32_t) fmt.size()); body += fmt;
        body += "data"; put32 (body, declaredData); body += std::string (actualData, '\x01');
        std::string out = "RIFF"; put32 (out, (std::uint32_t) body.size()); return out + body;
    };
    { std::ofstream (t.path / "mp3_in_wav.wav", std::ios::binary) << riff (0x0055, 4000, 4000); }
    { std::ofstream (t.path / "truncated.wav", std::ios::binary) << riff (0x0001, 176400, 88200); }
    { std::ofstream (t.path / "text.wav", std::ios::binary) << "This is not audio, just a text file."; }
    { std::ofstream (t.path / "empty.wav", std::ios::binary); }
    {
        std::string comm; put16 (comm, 0); comm.clear();
        auto be16 = [] (std::string& s, std::uint16_t v) { s += (char) (v >> 8); s += (char) (v & 0xff); };
        auto be32 = [] (std::string& s, std::uint32_t v) { for (int i = 3; i >= 0; --i) s += (char) ((v >> (8 * i)) & 0xff); };
        std::string c; be16 (c, 2); be32 (c, 1000); be16 (c, 16);
        c += std::string ("\x40\x0E\xAC\x44\0\0\0\0\0\0", 10);        // 44100 as an 80-bit float
        c += "ima4"; c += std::string ("\x0dIMA 4:1 ADPCM", 14);
        std::string body = "AIFCCOMM"; be32 (body, (std::uint32_t) c.size()); body += c;
        body += "SSND"; be32 (body, 8 + 34 * 10); body += std::string (8 + 34 * 10, '\0');
        std::string out = "FORM"; be32 (out, (std::uint32_t) body.size());
        std::ofstream (t.path / "ima4.aif", std::ios::binary) << out << body;
    }
    auto diag = [&] (const char* n) { return sv::audio::diagnoseHeader (t.path / n); };
    CHECK (diag ("mp3_in_wav.wav").code == "codec_unsupported");
    CHECK (diag ("mp3_in_wav.wav").detail.find ("MPEG Layer 3") != std::string::npos);
    CHECK (diag ("truncated.wav").code == "truncated");
    CHECK (diag ("text.wav").code == "not_audio");
    CHECK (diag ("empty.wav").code == "empty");
    CHECK (diag ("ima4.aif").code == "codec_unsupported");
    CHECK (diag ("ima4.aif").detail.find ("ima4") != std::string::npos);

    // A truncated file still decodes what it holds instead of being rejected.
    sv::audio::OpenFailure f;
    auto r = sv::audio::openRobust (t.path / "truncated.wav", nullptr, "wav", &f);
    REQUIRE (r);
    std::vector<float> buf (44100 * 2);
    std::int64_t total = 0;
    for (std::int64_t got; (got = r->read (buf.data(), 22050)) > 0; ) total += got;
    CHECK (total == 22050);       // 88,200 bytes of 16-bit stereo

    auto fails = [&] (const char* n, const char* code)
    {
        sv::audio::OpenFailure ff;
        auto rr = sv::audio::openRobust (t.path / n, nullptr, "wav", &ff);
        INFO (n << " -> " << ff.code << ": " << ff.detail);
        CHECK_FALSE (rr);
        CHECK (ff.code == code);
    };
    fails ("text.wav", "not_audio");
    fails ("empty.wav", "empty");
#if ! defined(__APPLE__)
    fails ("mp3_in_wav.wav", "codec_unsupported");     // Core Audio may attempt it on macOS
#endif
}

#if defined(__APPLE__)
TEST_CASE ("Core Audio decodes what the portable decoders cannot (SV-R14, macOS)", "[audio_io][probe][macos]")
{
    TempDir t;
    writeWav (t.path / "src.wav", sine (440, 0.5, 1.0, 44100), 44100, 1);
    const std::string cmd = "afconvert -f AIFC -d ima4 '" + (t.path / "src.wav").string() + "' '" + (t.path / "ima4.aif").string() + "' 2>/dev/null";
    if (std::system (cmd.c_str()) != 0) { WARN ("afconvert unavailable; skipped"); return; }
    sv::audio::OpenFailure f;
    auto r = sv::audio::openRobust (t.path / "ima4.aif", nullptr, "aif", &f);
    INFO (f.code << ": " << f.detail);
    REQUIRE (r);
    CHECK (r->info().decoder.find ("(fallback)") != std::string::npos);
    std::vector<float> buf (4096);
    CHECK (r->read (buf.data(), 4096) > 0);
}
#endif

TEST_CASE ("Long recordings are analysed, not rejected as unsupported (SV-R14)", "[library][scan]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    writeWav (root / "Field recording 1995.wav", sine (50, 0.3, 61 * 60, 1000), 1000, 1);        // 61 minutes
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
    lib::Scanner s (dbFile, {});
    s.start(); s.wait();
    auto db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->scalarText ("SELECT status FROM sample_files") == "analysed");
    CHECK (db->scalarInt ("SELECT duration_ms FROM sample_files") == 61 * 60 * 1000);
    CHECK (db->scalarText ("SELECT content_type FROM sample_files") == "long_recording");
}

// ---- SV-R16: clipping ---------------------------------------------------------------------------
namespace {
std::vector<float> quantise16 (std::vector<float> x)
{
    for (auto& v : x) v = (float) (std::clamp (std::lround ((double) v * 32768.0), -32768L, 32767L) / 32768.0);
    return x;
}
sv::analysis::Features measure (const std::vector<float>& x, int rate, sv::analysis::SourceFormat f)
{
    sv::analysis::Analyser a (rate, 1, f);
    a.add (x.data(), (std::int64_t) x.size());
    return a.finish();
}
}

TEST_CASE ("Clipping: full-scale peaks, true-peak overs and hard clipping are told apart (SV-R16)", "[analysis][clipping]")
{
    const sv::analysis::SourceFormat pcm16 { 16, false, false };
    const int fs = 44100;
    // 1 kHz at -0.1 dBFS: nothing.
    CHECK (measure (quantise16 (sine (1000, std::pow (10, -0.1 / 20), 1, fs)), fs, pcm16).clipStatus == "none");
    // A 40 Hz sub normalised to exactly full scale: a normal mastered sample, not clipping.
    {
        auto x = sine (40, 1.0, 2, fs);
        const auto f = measure (quantise16 (x), fs, pcm16);
        CHECK (f.clipStatus == "full_scale_peak");
        CHECK (f.hardClipEvents == 0);
    }
    // A 100 Hz sine driven 3x into full scale: flat tops entered abruptly.
    {
        auto x = sine (100, 3.0, 1, fs);
        for (auto& v : x) v = std::clamp (v, -1.0f, 1.0f);
        const auto f = measure (quantise16 (x), fs, pcm16);
        CHECK (f.clipStatus == "suspected_hard_clipping");
        CHECK (f.hardClipEvents >= 100);
    }
    // Soft saturation (tanh) peaking below full scale: not clipping.
    {
        auto x = sine (100, 1.0, 1, fs);
        for (auto& v : x) v = (float) (0.97 * std::tanh (4.0 * v) / std::tanh (4.0));
        CHECK (measure (quantise16 (x), fs, pcm16).clipStatus != "suspected_hard_clipping");
    }
    // fs/4 at 45 degrees, sample peak -0.5 dBFS: inter-sample overs of about +2.5 dBTP.
    {
        std::vector<float> x ((std::size_t) fs);
        const double a = std::pow (10, -0.5 / 20) / std::sin (pi / 4);
        for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (pi / 2 * (double) i + pi / 4));
        const auto f = measure (quantise16 (x), fs, pcm16);
        CHECK (f.clipStatus == "true_peak_over");
    }
    // A float file above 1.0 is not clipped in the file.
    CHECK (measure (sine (200, 1.5, 0.5, fs), fs, { 32, true, false }).clipStatus == "over_full_scale_float");
    // Decoded lossy audio at full scale cannot establish clipping.
    CHECK (measure (sine (200, 1.0, 0.5, fs), fs, { 0, false, true }).clipStatus == "inconclusive");
}

// ---- SV-R19: library management -----------------------------------------------------------------
TEST_CASE ("Libraries can be renamed, disabled, re-pointed and removed without touching audio (SV-R19)", "[library][manage]")
{
    TempDir dir;
    const auto root = dir.path / "Samples";
    writeWav (root / "Kicks" / "Kick_01.wav", sine (60, 0.8, 0.3, 44100), 44100, 1);
    writeWav (root / "Kicks" / "Kick_02.wav", sine (55, 0.8, 0.3, 44100), 44100, 1);
    const auto dbFile = dir.path / "lib.sqlite";
    std::int64_t id = 0;
    { auto db = sv::db::openLibraryDatabase (dbFile); id = lib::registerLibrary (*db, root, "Samples"); }
    { lib::Scanner s (dbFile, {}); s.start(); s.wait(); }
    const auto before = fileHash (root / "Kicks" / "Kick_01.wav");
    auto db = sv::db::openLibraryDatabase (dbFile);

    // Overlapping roots are refused, so no file is indexed twice.
    CHECK_THROWS (lib::registerLibrary (*db, root / "Kicks"));
    CHECK_THROWS (lib::registerLibrary (*db, dir.path));
    CHECK_THROWS (lib::registerLibrary (*db, root));
#if ! defined(_WIN32)
    fs::create_directory_symlink (root, dir.path / "alias");
    CHECK_THROWS (lib::registerLibrary (*db, dir.path / "alias"));     // the same folder by another path
#endif

    lib::renameLibrary (*db, id, "  Drums  ");
    CHECK (lib::listLibraries (*db)[0].name == "Drums");
    CHECK_THROWS (lib::renameLibrary (*db, id, "   "));

    // Disabled: kept, not scanned, not searched; browsing it directly still works.
    lib::setLibraryEnabled (*db, id, false);
    writeWav (root / "Kicks" / "Kick_03.wav", sine (50, 0.8, 0.3, 44100), 44100, 1);
    { lib::Scanner s (dbFile, {}); s.start(); s.wait(); }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 2);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    CHECK (e.count (sv::search::Query {}) == 0);
    sv::search::Query browse; browse.libraryId = id;
    CHECK (e.count (browse) == 2);
    lib::setLibraryEnabled (*db, id, true);
    { lib::Scanner s (dbFile, {}); s.start(); s.wait(); }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 3);

    // Moved folder: re-point the library; files keep their ids and data.
    const auto moved = dir.path / "Moved Samples";
    fs::copy (root, moved, fs::copy_options::recursive);
    const auto firstId = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Kick_01.wav'");
    CHECK_THROWS (lib::relocateLibrary (*db, id, dir.path / "nowhere", true));
    fs::create_directories (dir.path / "Unrelated");
    CHECK_THROWS (lib::relocateLibrary (*db, id, dir.path / "Unrelated", true));          // not the same library
    const auto check = lib::relocateLibrary (*db, id, moved, false);
    CHECK (check.found == check.checked);
    CHECK (lib::relocateLibrary (*db, id, moved, true).applied);
    CHECK (fs::equivalent (lib::listLibraries (*db)[0].root, moved));
    { lib::Scanner s (dbFile, {}); s.start(); s.wait(); }
    CHECK (db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Kick_01.wav'") == firstId);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);

    // Removal is refused while a collection refers to the library, then removes only the index.
    db->exec ("INSERT INTO collection_nodes (uuid, kind, name, sort_key, created_at, updated_at) VALUES ('n1', 'folder', 'Keep', 'a', 'now', 'now');"
              "INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (1, 'original', " + std::to_string (firstId) + ", 'a', 'now');");
    CHECK (lib::libraryImpact (*db, id).collectionItems == 1);
    CHECK_THROWS (lib::removeLibrary (*db, id));
    db->exec ("DELETE FROM collection_items");
    const auto backup = dir.path / "backups" / "before-removing.sqlite";
    lib::removeLibrary (*db, id, backup);
    CHECK (db->scalarInt ("SELECT count(*) FROM libraries") == 0);
    {
        auto copy = sv::db::Database::open (backup, sv::db::Database::Mode::readOnly);   // the catalogue as it was
        CHECK (copy->scalarInt ("SELECT count(*) FROM libraries") == 1);
        CHECK (copy->scalarInt ("SELECT count(*) FROM sample_files") > 0);
    }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 0);
    CHECK (fileHash (root / "Kicks" / "Kick_01.wav") == before);
    CHECK (fileHash (moved / "Kicks" / "Kick_01.wav") == before);
}

// Builds tests/fixtures/legacy/library-85407a4.sqlite: a library database made by the first test
// build's code (commit 85407a4), for the upgrade regression test (round 4: SV-R13, SV-R16, SV-R22).
// Compile against THAT commit's headers and libraries (tools/repro/make_legacy_fixture.sh); it does
// not build with the current tree. Audio is generated sine tones; the names are the release names
// from the owner's report (folder names assumed). User edits are made with 85407a4's own edit
// functions, as its app stored them.
//   usage: legacy_fixture_85407a4 LIBRARY_DIR DATABASE ENCODED_FIXTURES_DIR
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// The same list is in tests/unit/test_upgrade.cpp (kLegacyFiles); keep them in step.
struct File { const char* rel; double freq, seconds; };
static const File files[] = {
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

static void writeWav (const fs::path& p, double freq, double seconds)
{
    const int rate = 4000;
    const auto n = (std::uint32_t) (seconds * rate);
    fs::create_directories (p.parent_path());
    std::ofstream o (p, std::ios::binary);
    auto u32 = [&] (std::uint32_t v) { o.write (reinterpret_cast<const char*> (&v), 4); };
    auto u16 = [&] (std::uint16_t v) { o.write (reinterpret_cast<const char*> (&v), 2); };
    o.write ("RIFF", 4); u32 (36 + n * 2); o.write ("WAVEfmt ", 8); u32 (16); u16 (1); u16 (1); u32 (rate); u32 (rate * 2); u16 (2); u16 (16);
    o.write ("data", 4); u32 (n * 2);
    for (std::uint32_t i = 0; i < n; ++i)
    {
        const auto s = (std::int16_t) std::lround (0.3 * 32767.0 * std::sin (2.0 * 3.14159265358979323846 * freq * i / rate));
        u16 ((std::uint16_t) s);
    }
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage: %s LIBRARY_DIR DATABASE ENCODED_FIXTURES_DIR\n", argv[0]); return 2; }
    const fs::path root = argv[1], dbFile = argv[2], enc = argv[3];
    for (const auto& f : files) writeWav (root / f.rel, f.freq, f.seconds);
    fs::create_directories (root / "Reference" / "Broken");
    fs::copy_file (enc / "tone440.mp3", root / "Reference" / "Broken" / "Artist - Mixtape Side A.wav", fs::copy_options::overwrite_existing);   // MP3 in a .wav
    {
        std::ifstream in (enc / "tone440.mp3", std::ios::binary);
        std::string bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        std::ofstream o (root / "Reference" / "Broken" / "Artist - Cut Short.mp3", std::ios::binary);
        o.write (bytes.data(), (std::streamsize) (bytes.size() / 40));
    }
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        sv::library::registerLibrary (*db, root, "Library");
    }
    sv::library::ScanOptions o;
    o.threads = 2;
    sv::library::Scanner s (dbFile, o);
    s.start();
    s.wait();
    auto db = sv::db::openLibraryDatabase (dbFile);
    auto id = [&] (const char* name) { auto st = db->prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, name); st.step(); return st.int64 (0); };
    auto taxon = [&] (const char* slug) { auto st = db->prepare ("SELECT id FROM taxonomy WHERE slug = ?1"); st.bind (1, slug); st.step(); return st.int64 (0); };
    // Edits the owner could have made in the first build, through its own functions.
    sv::library::setUserPrimaryCategory (*db, id ("Wild Rythems - The Realm.wav"), taxon ("fx.texture"));     // confirmed by the user: must survive
    sv::library::setUserAttribute (*db, id ("Dark_Reese_Bass_F#_174.wav"), "root_note", 30.0, std::nullopt, true);   // locked root note
    sv::library::setRating (*db, id ("Nachtbraker - Woke.wav"), 5);
    sv::library::setNotes (*db, id ("Nachtbraker - Woke.wav"), "play out at 174");
    sv::library::rejectLabel (*db, id ("Rhodes_EP_C3.wav"), taxon ("instrument.epiano"));                       // rejected: must stay rejected
    db->exec ("VACUUM");
    std::printf ("legacy fixture written: %s\n", dbFile.string().c_str());
    return 0;
}

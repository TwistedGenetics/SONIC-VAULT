// SV-R42: library discovery. A library on an external SSD showed three of its many files, and the
// rescan reported 0 new, 0 failures and 3 unchanged in about no time. These tests reproduce every way
// the earlier walk could lose files without saying so, at several folder depths, and check that the
// new walk finds them, or names the reason it does not, and never stops at one unreadable folder.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "DiskImages.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/library/Discovery.h"
#include "sv/platform/Platform.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <set>
#if ! defined(_WIN32)
  #include <sys/stat.h>
  #include <unistd.h>
#endif

using namespace svtest;
namespace lib = sv::library;

namespace {

/** A minimal 16-bit mono AIFF (big-endian), written here so the test does not use the decoder's
    own writer. Old Mac sample CDs hold files like this with no extension. */
void writeAiff (const fs::path& file, const std::vector<float>& x, int rate)
{
    std::string d;
    auto be16 = [&] (std::uint16_t v) { d += (char) (v >> 8); d += (char) (v & 255); };
    auto be32 = [&] (std::uint32_t v) { for (int i = 3; i >= 0; --i) d += (char) ((v >> (8 * i)) & 255); };
    const std::uint32_t ssnd = 8 + (std::uint32_t) x.size() * 2;
    d += "FORM"; be32 (4 + 26 + 8 + ssnd); d += "AIFF";
    d += "COMM"; be32 (18); be16 (1); be32 ((std::uint32_t) x.size()); be16 (16);
    // 80-bit extended sample rate (44100 or 48000): exponent and mantissa.
    int e = 16383 + 15; std::uint64_t m = (std::uint64_t) rate << 48;
    while (! (m & 0x8000000000000000ull)) { m <<= 1; --e; }
    be16 ((std::uint16_t) e); for (int i = 7; i >= 0; --i) d += (char) ((m >> (8 * i)) & 255);
    d += "SSND"; be32 (ssnd); be32 (0); be32 (0);
    for (float f : x) be16 ((std::uint16_t) (std::int16_t) std::lround (std::max (-1.0f, std::min (1.0f, f)) * 32767));
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (d.data(), (std::streamsize) d.size());
}

void writeText (const fs::path& file, const std::string& text)
{
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary) << text;
}

std::string sha (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
}

/** A library with audio at depths 0 to 5 and every kind of entry the walk must handle. Returns the
    audio files it must find (library-relative). */
std::set<std::string> makeLibrary (const fs::path& root, const fs::path& outside)
{
    const auto tone = sine (220, 0.3, 0.05, 8000);
    std::set<std::string> expect;
    auto wav = [&] (const std::string& rel) { writeWav (root / rel, tone, 8000, 1); expect.insert (rel); };
    wav ("Top_Kick.wav");
    wav ("Top_Snare.WAV");                                         // upper-case extension
    wav ("Top_Hat.Wav");
    wav ("Breaks/Amen_170.wav");
    wav ("Breaks/Think/Think_136.wav");
    wav ("Breaks/Think/Chops/Chop_01.wav");
    wav ("Packs/Pack A/Drums/Kicks/Deep/Kick_09.wav");              // depth 5
    wav ("Packs/Pack B/Bass/Reese_F#.wav");
    wav ("Packs/Pack C/Leads/Lead.wave");
    writeAiff (root / "Old CD/Amen Break", tone, 44100);             // classic Mac file: no extension
    expect.insert ("Old CD/Amen Break");
    writeWav (root / "Old CD/Think.sample", tone, 8000, 1);          // unknown extension, WAV content
    expect.insert ("Old CD/Think.sample");
    // Left out, each for a reason.
    writeWav (root / ".hidden_take.wav", tone, 8000, 1);             // hidden
    writeWav (root / "Breaks/._Amen_170.wav", tone, 8000, 1);        // AppleDouble metadata (hidden)
    writeWav (root / ".Trashes/old.wav", tone, 8000, 1);             // hidden folder
    writeText (root / "Breaks/Amen_170.wav.asd", "ableton analysis");   // not audio (extension)
    writeText (root / "Packs/Pack A/readme.txt", "licence");
    writeText (root / "Packs/Pack B/Loop.rx2", "REX2 data");          // audio format this build does not read
    writeText (root / "Old CD/Notes", "just text, no extension");     // not audio (content)
    writeText (root / "Old CD/Empty", "");                            // empty
#if ! defined(_WIN32)
    // Links: a folder outside the library (followed), a folder inside it (left out: found at its own
    // place), a loop, a broken link, and a link to a file.
    writeWav (outside / "Shared Breaks/Apache.wav", tone, 8000, 1);
    writeWav (outside / "Shared Breaks/Deep/Funky Drummer.wav", tone, 8000, 1);
    fs::create_directory_symlink (outside / "Shared Breaks", root / "Linked Breaks");
    expect.insert ("Linked Breaks/Apache.wav");
    expect.insert ("Linked Breaks/Deep/Funky Drummer.wav");
    fs::create_directory_symlink (root / "Breaks", root / "Packs/Breaks again");
    fs::create_directory_symlink (root, root / "Packs/Pack C/back to the top");
    fs::create_symlink (root / "nowhere.wav", root / "Packs/broken.wav");
    fs::create_symlink (root / "Top_Kick.wav", root / "Packs/Kick shortcut.wav");
    expect.insert ("Packs/Kick shortcut.wav");
#endif
    return expect;
}

} // namespace

TEST_CASE ("Discovery finds audio at every depth, by extension in any case and by content, and names every file it leaves out (SV-R42)", "[library][discovery]")
{
    TempDir dir;
    const auto root = dir.path / "External SSD" / "Jungle Samples";
    const auto expect = makeLibrary (root, dir.path / "Elsewhere");
    lib::DiscoveryReport r;
    std::set<std::string> found;
    std::map<std::string, lib::DiscoveredFile> byRel;
    lib::discover (root, {}, [&] (lib::DiscoveredFile&& f) { found.insert (f.rel); byRel[f.rel] = f; }, r);
    CHECK (found == expect);
    CHECK (r.complete());
    CHECK (r.directoriesUnreadable == 0);
    CHECK (r.audioCandidates == (std::int64_t) expect.size());
    CHECK (r.recognisedByContent == 2);
    CHECK (byRel["Old CD/Amen Break"].decodeAs == "aiff");
    CHECK (byRel["Old CD/Think.sample"].decodeAs == "wav");
    CHECK (byRel["Top_Snare.WAV"].extension == "wav");
    CHECK (r.excluded["hidden"] == 3);
    CHECK (r.excluded["not_audio_extension"] == 2);
    CHECK (r.excluded["unsupported_audio_format"] == 1);
    CHECK (r.excludedExtensions["rx2"] == 1);
    CHECK (r.excluded["not_audio_content"] == 1);
    CHECK (r.excluded["empty_file"] == 1);
#if ! defined(_WIN32)
    CHECK (r.linksFollowed == 1);
    CHECK (byRel["Linked Breaks/Deep/Funky Drummer.wav"].via == "folder link");
    CHECK (r.excluded["link_inside_library"] == 2);                  // "Breaks again" and the loop to the top
    CHECK (r.excluded["broken_link"] == 1);
#endif
    // Every reason has an example the owner can look at, and the record is valid JSON.
    for (auto& [reason, n] : r.excluded)
    {
        bool example = false;
        for (auto& e : r.examples) example = example || e.reason == reason;
        CHECK (example);
    }
    auto j = sv::json::parse (r.toJson());
    REQUIRE (j);
    CHECK ((*j)["audio_candidates"].asNumber() == (double) expect.size());
}

TEST_CASE ("One folder that cannot be read is reported and never stops the walk (SV-R42)", "[library][discovery]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    const auto expect = makeLibrary (root, dir.path / "Elsewhere");
    // The earlier walk ended at the first folder it could not open (any error but "permission
    // denied"), after the files it had already passed, and reported the scan as complete: a library
    // showed only its first few files. Simulated here for a folder early in the walk.
    for (const std::string bad : { "Breaks", "Packs/Pack A", "Packs/Pack A/Drums/Kicks/Deep" })
    {
        INFO (bad);
        lib::DiscoveryOptions o;
        o.directoryErrorForTests = [&] (const std::string& rel) { return rel == bad ? std::string ("Operation not permitted") : std::string(); };
        lib::DiscoveryReport r;
        std::set<std::string> found;
        lib::discover (root, o, [&] (lib::DiscoveredFile&& f) { found.insert (f.rel); }, r);
        std::set<std::string> want;
        for (auto& e : expect) if (! (e == bad || sv::startsWith (e, bad + "/"))) want.insert (e);
        CHECK (found == want);                                      // everything else is still found
        CHECK (r.directoriesUnreadable == 1);
        REQUIRE (r.accessErrors.size() == 1);
        CHECK (r.accessErrors[0].rel == bad);
        CHECK (r.accessErrors[0].message == "Operation not permitted");
        CHECK_FALSE (r.complete());
        CHECK (r.underUnreadable (bad + "/x.wav"));
        CHECK_FALSE (r.underUnreadable ("Top_Kick.wav"));
    }
    // The library's own folder unreadable: nothing found, said so.
    lib::DiscoveryOptions o;
    o.directoryErrorForTests = [] (const std::string& rel) { return rel.empty() ? std::string ("Input/output error") : std::string(); };
    lib::DiscoveryReport r;
    int n = 0;
    lib::discover (root, o, [&] (lib::DiscoveredFile&&) { ++n; }, r);
    CHECK (n == 0);
    CHECK_FALSE (r.rootReadable);
    CHECK (r.underUnreadable ("anything.wav"));
}

#if ! defined(_WIN32)
TEST_CASE ("A folder without permission is reported with the system's error, not skipped silently (SV-R42)", "[library][discovery]")
{
    if (::geteuid() == 0) { WARN ("running as root: permissions are not enforced, test skipped"); return; }
    TempDir dir;
    const auto root = dir.path / "Lib";
    writeWav (root / "a/one.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    writeWav (root / "b/two.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    writeWav (root / "c/three.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    ::chmod ((root / "b").c_str(), 0);
    // A file with no extension that cannot be opened to look at its content: said, and never taken
    // as "not audio" (the same happens when the process has too many files open).
    writeWav (root / "c/Old Mac Sample", sine (220, 0.3, 0.05, 8000), 8000, 1);
    ::chmod ((root / "c/Old Mac Sample").c_str(), 0);
    lib::DiscoveryReport r;
    std::set<std::string> found;
    lib::discover (root, {}, [&] (lib::DiscoveredFile&& f) { found.insert (f.rel); }, r);
    ::chmod ((root / "b").c_str(), 0755);
    ::chmod ((root / "c/Old Mac Sample").c_str(), 0644);
    CHECK (found == std::set<std::string> { "a/one.wav", "c/three.wav" });
    REQUIRE (r.accessErrors.size() == 1);
    CHECK (r.accessErrors[0].rel == "b");
    CHECK_FALSE (r.accessErrors[0].message.empty());
    CHECK (r.excluded["unreadable_entry"] == 1);
    CHECK (r.excluded.count ("not_audio_content") == 0);
    CHECK (r.underUnreadable ("c/Old Mac Sample"));
}
#endif

TEST_CASE ("Scanning a nested library finds every file; unreadable folders are recorded, warned about and not marked missing (SV-R42)", "[library][discovery][scan]")
{
    TempDir dir;
    const auto root = dir.path / "External SSD" / "Samples";
    const auto expect = makeLibrary (root, dir.path / "Elsewhere");
    std::map<std::string, std::string> before;
    for (auto& e : fs::recursive_directory_iterator (root)) if (e.is_regular_file() && ! e.is_symlink()) before[e.path().string()] = sha (e.path());
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }
    {
        lib::ScanOptions o; o.threads = 2;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.warnings().empty());
        CHECK (s.progress().discovered.load() == (std::int64_t) expect.size());
        CHECK (s.progress().directoriesUnreadable.load() == 0);
    }
    auto db = sv::db::openLibraryDatabase (dbFile);
    std::set<std::string> indexed;
    { auto st = db->prepare ("SELECT rel_path FROM sample_files WHERE status <> 'missing'"); while (st.step()) indexed.insert (st.text (0)); }
    CHECK (indexed == expect);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == (std::int64_t) expect.size());   // the AIFF with no extension decodes too
    {
        auto j = sv::json::parse (db->scalarText ("SELECT discovery_json FROM scan_jobs ORDER BY id DESC LIMIT 1"));
        REQUIRE (j);
        CHECK ((*j)["complete"].asBool());
        CHECK ((*j)["audio_candidates"].asNumber() == (double) expect.size());
        CHECK ((*j)["excluded"]["hidden"].asNumber() == 3);
    }
    // A second, incremental scan in which one folder cannot be read: the scan says so, its files
    // are not called missing, and every other file is found unchanged.
    {
        lib::ScanOptions o; o.threads = 2;
        o.directoryErrorForTests = [] (const std::string& rel) { return rel == "Packs/Pack A" ? std::string ("Operation not permitted") : std::string(); };
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        REQUIRE (s.warnings().size() == 1);
        CHECK (s.warnings()[0].find ("could not be read") != std::string::npos);
        CHECK (s.progress().missing.load() == 0);
        CHECK (s.progress().skipped.load() == (std::int64_t) expect.size() - 1);   // all but the one under Pack A
    }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    {
        auto j = sv::json::parse (db->scalarText ("SELECT discovery_json FROM scan_jobs ORDER BY id DESC LIMIT 1"));
        REQUIRE (j);
        CHECK_FALSE ((*j)["complete"].asBool());
        REQUIRE ((*j)["access_errors"].items().size() == 1);
        CHECK ((*j)["access_errors"].items()[0]["folder"].asString() == "Packs/Pack A");
    }
#if ! defined(_WIN32)
    // A folder link whose target is not reachable (the other drive not mounted): its files cannot be
    // checked, so they are not called missing; they are found again once the target is back.
    fs::rename (dir.path / "Elsewhere" / "Shared Breaks", dir.path / "Elsewhere" / "Unmounted");
    {
        lib::ScanOptions o; o.threads = 2;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().missing.load() == 0);
    }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    CHECK (db->scalarInt ("SELECT json_extract(discovery_json, '$.excluded.broken_link') FROM scan_jobs ORDER BY id DESC LIMIT 1") == 2);
    fs::rename (dir.path / "Elsewhere" / "Unmounted", dir.path / "Elsewhere" / "Shared Breaks");
#endif
    // Sources never written (CLAUDE.md rule 1).
    for (auto& [p, h] : before) CHECK (sha (p) == h);
}

#if ! defined(_WIN32)
// A file that cannot be read from the disk (here: no permission; equally too many open files, an I/O
// error or a drive going away) was recorded as a failure "cannot open for reading" without the reason,
// and, being unchanged, was never tried again by a rescan. It now carries the system's reason and is
// tried again by every scan, like a file not downloaded from the cloud.
TEST_CASE ("A file that could not be read from the disk keeps the system's reason and is tried again by the next scan (SV-R42)", "[library][discovery][scan]")
{
    if (::geteuid() == 0) { WARN ("running as root: permissions are not enforced, test skipped"); return; }
    TempDir dir;
    const auto root = dir.path / "Lib";
    writeWav (root / "Kick.wav", sine (60, 0.5, 0.2, 44100), 44100, 1);
    writeWav (root / "Locked/Snare.wav", sine (200, 0.5, 0.2, 44100), 44100, 1);
    ::chmod ((root / "Locked/Snare.wav").c_str(), 0);
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    auto scan = [&]
    {
        lib::ScanOptions o; o.threads = 2;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        return s.progress().analysed.load() + s.progress().failed.load();
    };
    scan();
    auto db = sv::db::openLibraryDatabase (dbFile);
    CHECK (db->scalarText ("SELECT error_code FROM sample_files WHERE rel_path = 'Locked/Snare.wav'") == "read_error");
    CHECK (db->scalarText ("SELECT error_detail FROM sample_files WHERE rel_path = 'Locked/Snare.wav'").find (std::strerror (EACCES)) != std::string::npos);
    CHECK (scan() == 1);                                     // tried again, still unreadable
    ::chmod ((root / "Locked/Snare.wav").c_str(), 0644);
    CHECK (scan() == 1);                                     // tried again, and now analysed
    CHECK (db->scalarText ("SELECT status FROM sample_files WHERE rel_path = 'Locked/Snare.wav'") == "analysed");
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'") == 2);
}
#endif

#if defined(__APPLE__)
TEST_CASE ("A library on a separately mounted volume (disk image) is found at every depth (SV-R42, macOS)", "[library][discovery][scan][macos][print-on-pass]")
{
    TempDir dir;
    // Every Mac has hdiutil: if it cannot make or mount the image, the test fails rather than
    // passing without having run (so a green CI run means the volume was really tested).
    DiskImage disk (dir.path, "ExFAT", "SVEXT");
    disk.attach (dir.path / "mnt");
    const auto mount = disk.mount;
    const auto root = mount / "Samples";
    const auto tone = sine (220, 0.3, 0.05, 8000);
    std::set<std::string> expect;
    for (const char* rel : { "Kick.wav", "Breaks/Amen.WAV", "Breaks/Think/Think.wav", "Packs/A/B/C/D/Deep.aif" })
    {
        if (std::string (rel).size() > 4 && std::string (rel).substr (std::string (rel).size() - 4) == ".aif") writeAiff (root / rel, tone, 44100);
        else writeWav (root / rel, tone, 8000, 1);
        expect.insert (rel);
    }
    writeAiff (root / "Old CD/No Extension", tone, 44100);
    expect.insert ("Old CD/No Extension");
    const auto v = sv::platform::volumeForPath (root);
    CHECK (v.storageKind != "internal");                            // a disk image is not the startup disk
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "External"); }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); CHECK (s.warnings().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    std::set<std::string> indexed;
    { auto st = db->prepare ("SELECT rel_path FROM sample_files"); while (st.step()) indexed.insert (st.text (0)); }
    CHECK (indexed == expect);
    // exFAT writes "._" files beside others on some systems: hidden, never indexed.
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE filename LIKE '._%'") == 0);
    disk.release();                                 // KI-72: nothing of ours may hold the image
}

TEST_CASE ("Finder aliases to folders are followed and their files found (SV-R42, macOS)", "[library][discovery][macos]")
{
    TempDir dir;
    const auto root = dir.path / "Lib", target = dir.path / "Elsewhere" / "Breaks";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    writeWav (target / "Apache.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    REQUIRE (sv::platform::makeFinderAliasForTests (target, root / "Breaks alias"));
    CHECK (sv::platform::isFinderAlias (root / "Breaks alias"));
    lib::DiscoveryReport r;
    std::set<std::string> found;
    lib::discover (root, {}, [&] (lib::DiscoveredFile&& f) { found.insert (f.rel); }, r);
    CHECK (found == std::set<std::string> { "Here.wav", "Breaks alias/Apache.wav" });
    CHECK (r.aliasesFollowed == 1);
}
#endif

// SV-R26 rule, kept by the round 10 refresh: the volume refresh asks the operating system about
// drives with no transaction open, so an edit in the interface never waits for a drive (round 10 had
// put the per-library query inside the write transaction).
TEST_CASE ("Volume refresh asks the system about drives with no transaction open (SV-R26, SV-R38)", "[library][storage][contention]")
{
    TempDir dir;
    fs::create_directories (dir.path / "Lib");
    auto db = sv::db::openLibraryDatabase (dir.path / "lib.sqlite");
    lib::registerLibrary (*db, dir.path / "Lib", "Lib");
    int queries = 0, insideTransaction = 0;
    lib::setVolumeQueryHookForTests ([&] { ++queries; insideTransaction += db->inTransaction() ? 1 : 0; });
    lib::refreshVolumeStates (*db);
    lib::setVolumeQueryHookForTests ({});
    CHECK (queries >= 2);                  // the recorded mount point and the library's own folder
    CHECK (insideTransaction == 0);
    CHECK (db->scalarText ("SELECT state FROM volumes") == "online");
}

TEST_CASE ("Storage kind is refreshed from each library's own folder, so no reachable library stays unknown for want of a match (SV-R38)", "[library][storage]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    writeWav (root / "a.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    auto db = sv::db::openLibraryDatabase (dir.path / "lib.sqlite");
    lib::registerLibrary (*db, root, "Lib");
    // As a volume row written before migration 0006 whose recorded identity is not the one any
    // mount point reports (on macOS a library in the home folder is on the Data volume, while "/"
    // reports the system volume): the old refresh never matched it, so it stayed "unknown" and was
    // marked offline although its library was reachable.
    db->exec ("UPDATE volumes SET storage_kind = 'unknown', storage_evidence = NULL, volume_uuid = 'not-the-mounted-identity'");
    lib::refreshVolumeStates (*db);
    CHECK (db->scalarText ("SELECT state FROM volumes") == "online");
    const auto expected = sv::platform::volumeForPath (root);
    CHECK (db->scalarText ("SELECT storage_kind FROM volumes") == expected.storageKind);
    CHECK_FALSE (db->scalarText ("SELECT COALESCE(storage_evidence, '') FROM volumes").empty());
#if defined(__APPLE__)
    CHECK (db->scalarText ("SELECT storage_kind FROM volumes") == "internal");   // the temporary folder is on the startup disk
#endif
}

// Phase 1 closeout (SV-R38 evidence): the owner's final report attributed all 41 auditions to
// internal storage although auditions were made on both drives. Storage is recorded per volume and
// an audition took its library folder's volume; a file found through a folder link (or a Finder
// alias, SV-R42) on another drive was therefore attributed to the library's drive. Each file's own
// volume is now used.
namespace {
/** Scans `root` as a library with a folder link "Linked" to `elsewhere` (another volume), sets the
    library volume's recorded storage to internal, and checks each file's attribution. */
void checkLinkedFileOnAnotherVolume (const fs::path& work, const fs::path& elsewhere)
{
    const auto root = work / "Lib";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.05, 8000), 8000, 1);
    writeWav (elsewhere / "There.wav", sine (330, 0.3, 0.05, 8000), 8000, 1);
    fs::create_directory_symlink (elsewhere, root / "Linked");
    const auto dbFile = work / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    { lib::ScanOptions o; o.threads = 1; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    db->exec ("UPDATE volumes SET storage_kind = 'internal'");
    const auto here = db->scalarInt ("SELECT id FROM sample_files WHERE rel_path = 'Here.wav'");
    const auto there = db->scalarInt ("SELECT id FROM sample_files WHERE rel_path = 'Linked/There.wav'");
    REQUIRE (here > 0);
    REQUIRE (there > 0);
    // What an audition recorded before the correction: the library's volume, for both files.
    CHECK (db->scalarText ("SELECT v.storage_kind FROM sample_files s JOIN libraries l ON l.id = s.library_id JOIN volumes v ON v.id = l.volume_id"
                           " WHERE s.id = " + std::to_string (there)) == "internal");
    const auto loc = lib::locateSampleFiles (*db, { here, there, here });
    REQUIRE (loc.size() == 2);
    const auto& h = loc.at (here);
    CHECK (h.reachable);
    CHECK (h.sameVolumeAsLibrary);
    CHECK (h.storageKind == "internal");                          // the library volume's recorded storage
    CHECK (h.libraryId == db->scalarInt ("SELECT id FROM libraries"));
    CHECK (h.volumeId == db->scalarInt ("SELECT volume_id FROM libraries"));   // the library's own (link targets' volumes are recorded too since SV-R44)
    const auto& t = loc.at (there);
    CHECK (t.reachable);
    CHECK_FALSE (t.sameVolumeAsLibrary);
    CHECK (t.libraryStorage == "internal");
    CHECK (t.storageKind == sv::platform::volumeForPath (elsewhere).storageKind);   // the other volume, as the system describes it
    CHECK (t.storageEvidence.find ("another volume") != std::string::npos);
    // A file that is no longer where the app opens it is not given any storage.
    fs::remove (root / "Here.wav");
    const auto gone = lib::locateSampleFiles (*db, { here });
    CHECK_FALSE (gone.at (here).reachable);
    CHECK (gone.at (here).storageKind == "unknown");
}
}

#if ! defined(_WIN32)
TEST_CASE ("An audition is attributed to the volume holding its file, not to its library's folder (SV-R38 closeout)", "[library][storage]")
{
    TempDir dir;
    // A second file system: a RAM disk where the system has one (Linux runners mount /dev/shm).
    const fs::path shm = "/dev/shm";
    std::error_code ec;
    const auto a = sv::platform::deviceOf (dir.path), b = fs::is_directory (shm, ec) ? sv::platform::deviceOf (shm) : std::nullopt;
    if (! a || ! b || *a == *b) { SUCCEED ("no second file system here; covered by the macOS disk-image test"); return; }
    const auto elsewhere = shm / ("sv-test-" + sv::newUuid());
    struct Remove { fs::path p; ~Remove() { std::error_code e; fs::remove_all (p, e); } } cleanup { elsewhere };
    fs::create_directories (elsewhere);
    REQUIRE (sv::platform::deviceOf (elsewhere) != sv::platform::deviceOf (dir.path));
    checkLinkedFileOnAnotherVolume (dir.path, elsewhere);
}
#endif

#if defined(__APPLE__)
TEST_CASE ("An audition of a file on an external drive reached from an internal library is attributed to the drive (SV-R38 closeout, macOS)", "[library][storage][macos][print-on-pass]")
{
    // As the owner's setup: the library is on the startup disk; the file is on an exFAT volume.
    TempDir dir;
    DiskImage disk (dir.path, "ExFAT", "SVEXT2");
    disk.attach (dir.path / "mnt");
    const auto mount = disk.mount;
    const auto work = dir.path / "work";
    fs::create_directories (work);
    REQUIRE (sv::platform::volumeForPath (work).storageKind == "internal");      // the temporary folder is on the startup disk
    REQUIRE (sv::platform::volumeForPath (mount).storageKind != "internal");     // a disk image is not
    checkLinkedFileOnAnotherVolume (work, mount / "Breaks");
    disk.release();                                 // KI-72: nothing of ours may hold the image
}
#endif

#if ! defined(_WIN32)
#include "sv/audio_io/AudioReader.h"
#include "sv/engine/Audition.h"
#include "sv/waveform/Service.h"
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

namespace {
/** Open file descriptors of this process (/dev/fd on macOS and Linux). */
int openDescriptors()
{
    int n = 0;
    std::error_code ec;
    for (fs::directory_iterator it ("/dev/fd", ec), end; ! ec && it != end; it.increment (ec)) ++n;
    return n;
}
} // namespace

// SV-R42, round 10: the earlier walk kept one folder open per level, and a folder that could not be
// opened for "too many open files" ended it. Whatever the walk does, nothing in scanning, decoding,
// audition loading or waveform making may keep files open afterwards, including on the paths that
// fail (an MP3 cut short, an MP3 named .wav, an empty file, text named as audio).
TEST_CASE ("Scanning, decoding, audition loading and waveform making leave no file open, also when they fail (SV-R42)", "[library][discovery][scan][files]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    std::vector<fs::path> files;
    for (int i = 0; i < 4; ++i)
    {
        files.push_back (root / ("Depth " + std::to_string (i)) / "Deeper" / ("tone_" + std::to_string (i) + ".wav"));
        writeWav (files.back(), sine (110.0 + 30 * i, 0.4, 0.3, 44100, 2), 44100, 2);
    }
    writeAiff (root / "Old CD" / "Amen Break", sine (220, 0.4, 0.2, 8000), 8000);
    files.push_back (root / "Old CD" / "Amen Break");
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    {
        std::ifstream in (enc / "tone440.mp3", std::ios::binary);
        const std::string b ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        fs::create_directories (root / "Broken");
        std::ofstream (root / "Broken" / "Cut Short.mp3", std::ios::binary).write (b.data(), (std::streamsize) (b.size() / 40));
        std::ofstream (root / "Broken" / "Really An MP3.wav", std::ios::binary).write (b.data(), (std::streamsize) b.size());
        std::ofstream (root / "Broken" / "Empty.wav", std::ios::binary);
        std::ofstream (root / "Broken" / "Notes.aif") << "not audio at all";
    }
    for (const char* f : { "Cut Short.mp3", "Really An MP3.wav", "Empty.wav", "Notes.aif" }) files.push_back (root / "Broken" / f);
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    auto scan = [&] (bool full)
    {
        lib::ScanOptions o; o.threads = 2; o.full = full; o.peaksDatabase = dir.path / "peaks.sqlite";
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
    };
    auto loadAll = [&]
    {
        std::mutex m; std::condition_variable cv; int answered = 0;   // before the loader: it outlives its callbacks
        sv::engine::ClipLoader loader;
        std::int64_t id = 100;
        for (auto& f : files)
        {
            loader.request (++id, f, 48000, [&] (sv::engine::ClipPtr, std::string) { std::lock_guard<std::mutex> l (m); ++answered; cv.notify_all(); });
            std::unique_lock<std::mutex> l (m);
            const int want = (int) (id - 100);
            cv.wait_for (l, std::chrono::seconds (10), [&] { return answered >= want; });
        }
        for (auto& f : files) { std::string err; (void) sv::audio::decodeFile (f, &err); }
        sv::waveform::Options o;
        o.diskCache = dir.path / "cache" / "waveforms.sqlite";
        sv::waveform::Service w (o, {});
        for (auto& f : files)
        {
            sv::waveform::Request r;
            std::error_code ec;
            r.file = f;
            r.expectedSize = (std::int64_t) fs::file_size (f, ec);
            r.expectedMtimeNs = (std::int64_t) fs::last_write_time (f, ec).time_since_epoch().count();
            r.key = sv::waveform::makeKey ({ 1, 2, 3 }, r.expectedSize, r.expectedMtimeNs) + ":" + f.filename().string();
            w.request (r);
        }
        REQUIRE (w.waitIdle (std::chrono::seconds (30)));
    };
    // One round first, so that what is opened once per process (libraries, caches) is open already.
    scan (true); loadAll();
    const int before = openDescriptors();
    for (int round = 0; round < 3; ++round) { scan (round == 0); scan (false); loadAll(); }
    CHECK (openDescriptors() == before);
}
#endif

// ================================================================================================
// SV-R44 (D-30, ADR-0010): files found through a Finder alias are opened by the alias's target.
// Discovery records them under the alias's name ("Breaks alias/Apache.wav"); every use used to open
// "library folder / alias file / Apache.wav", a path through a file. The resolver (SamplePaths) opens
// the target, from what scans and the background refresh record (library_links, migration 0008).
// On macOS the aliases are real; elsewhere they are simulated through the platform's test hooks
// (TestAliases), which resolve them as the system would.
// ================================================================================================
#include "sv/library/SamplePaths.h"
#include "sv/search/Search.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/engine/Audition.h"
#include "sv/waveform/Service.h"
#include <condition_variable>
#include <mutex>

namespace {

void scanLibrary (const fs::path& dbFile, lib::ScanProgress* out = nullptr, std::int64_t* remeasured = nullptr)
{
    lib::ScanOptions o; o.threads = 2;
    lib::Scanner s (dbFile, o);
    s.start(); s.wait();
    REQUIRE (s.lastError().empty());
    if (remeasured) *remeasured = s.progress().remeasured.load();
    (void) out;
}

/** SHA-256 of every regular file under each root, keyed by "<root index>:<relative path>" (links are
    not followed: the files themselves, as they are on disk). */
std::map<std::string, std::string> hashTree (const std::vector<fs::path>& roots)
{
    std::map<std::string, std::string> out;
    for (std::size_t i = 0; i < roots.size(); ++i)
        for (auto it = fs::recursive_directory_iterator (roots[i]); it != fs::recursive_directory_iterator(); ++it)
            if (it->is_regular_file() && ! it->is_symlink())
                out[std::to_string (i) + ":" + sv::relativeUtf8 (it->path(), roots[i])] = sha (it->path());
    return out;
}

std::map<std::string, std::int64_t> sampleIds (sv::db::Database& db)
{
    std::map<std::string, std::int64_t> ids;
    auto st = db.prepare ("SELECT rel_path, id FROM sample_files");
    while (st.step()) ids[st.text (0)] = st.int64 (1);
    return ids;
}

std::string statusOf (sv::db::Database& db, std::int64_t id) { return db.scalarText ("SELECT status FROM sample_files WHERE id = " + std::to_string (id)); }

/** The search engine's row for one sample (what the browser shows). */
sv::search::Row searchRow (sv::db::Database& db, std::int64_t libraryId, std::int64_t sampleId)
{
    const auto vocab = lib::Vocabulary::load (db);
    sv::search::Engine e (db, vocab);
    sv::search::Query q; q.libraryId = libraryId; q.limit = 1000; q.music = sv::search::Query::Music::include;
    for (auto& r : e.run (q)) if (r.id == sampleId) return r;
    FAIL ("sample not returned by the search");
    return {};
}

/** Loads each file with the audition loader; returns how many loaded. */
int auditionLoads (const std::vector<fs::path>& files)
{
    std::mutex m; std::condition_variable cv; int answered = 0, loaded = 0;   // before the loader: it outlives its callbacks
    sv::engine::ClipLoader loader;
    std::int64_t id = 500;
    for (auto& f : files)
    {
        loader.request (++id, f, 48000, [&] (sv::engine::ClipPtr clip, std::string) { std::lock_guard<std::mutex> l (m); ++answered; loaded += clip ? 1 : 0; cv.notify_all(); });
        std::unique_lock<std::mutex> l (m);
        const int want = (int) (id - 500);
        cv.wait_for (l, std::chrono::seconds (10), [&] { return answered >= want; });
    }
    return loaded;
}

/** Makes each file's waveform with the waveform service; returns how many were made. */
int waveformsMade (const fs::path& cacheDir, const std::vector<fs::path>& files)
{
    sv::waveform::Options o;
    o.diskCache = cacheDir / "waveforms.sqlite";
    sv::waveform::Service w (o, {});
    std::vector<std::string> keys;
    for (auto& f : files)
    {
        sv::waveform::Request r;
        std::error_code ec;
        r.file = f;
        r.expectedSize = (std::int64_t) fs::file_size (f, ec);
        r.expectedMtimeNs = (std::int64_t) fs::last_write_time (f, ec).time_since_epoch().count();
        r.key = sv::waveform::makeKey ({ 4, 4 }, r.expectedSize, r.expectedMtimeNs) + ":" + sv::pathToUtf8 (f);
        keys.push_back (r.key);
        w.request (r);
    }
    REQUIRE (w.waitIdle (std::chrono::seconds (30)));
    int made = 0;
    for (auto& k : keys) made += w.find (k) ? 1 : 0;
    return made;
}

void refreshAll (sv::db::Database& db) { lib::refreshVolumeStates (db); lib::refreshLibraryLinks (db); }

} // namespace

TEST_CASE ("Files found through a Finder alias are opened by the alias's target: audition, waveform, drag and Reveal get a real path (SV-R44)", "[library][discovery][aliases]")
{
    TempDir dir;
    TestAliases aliases;
    const auto root = dir.path / "Lib", elsewhere = dir.path / "Elsewhere";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Deep" / "Think.wav", sine (440, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "One Kick.wav", sine (55, 0.5, 0.2, 8000), 8000, 1);
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));          // an alias to a folder
    REQUIRE (aliases.make (elsewhere / "One Kick.wav", root / "Kick alias"));      // and to a file
    const auto sources = hashTree ({ root, elsewhere });
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    auto ids = sampleIds (*db);
    REQUIRE (ids.size() == 4);
    const std::map<std::string, fs::path> expect {
        { "Here.wav", root / "Here.wav" }, { "Breaks alias/Apache.wav", elsewhere / "Breaks" / "Apache.wav" },
        { "Breaks alias/Deep/Think.wav", elsewhere / "Breaks" / "Deep" / "Think.wav" }, { "Kick alias", elsewhere / "One Kick.wav" } };
    for (auto& [rel, file] : expect) { REQUIRE (ids.count (rel)); CHECK (statusOf (*db, ids[rel]) == "analysed"); }
    // The scan recorded both aliases, with their bookmark data and target.
    CHECK (db->scalarInt ("SELECT count(*) FROM library_links WHERE kind = 'finder_alias' AND state = 'available' AND bookmark IS NOT NULL") == 2);
    CHECK (db->scalarText ("SELECT target_kind FROM library_links WHERE item_rel = 'Kick alias'") == "file");
    CHECK (db->scalarText ("SELECT target_kind FROM library_links WHERE item_rel = 'Breaks alias'") == "folder");

    lib::SamplePaths paths (*db);
    std::vector<fs::path> opened;
    for (auto& [rel, file] : expect)
    {
        INFO (rel);
        const auto p = paths.sample (ids[rel]);
        CHECK (p.available());
        CHECK (fs::equivalent (p.path, file));
        CHECK (fs::is_regular_file (p.path));            // what drag-and-drop offers
        CHECK (p.revealPath() == p.path);                // what Reveal in Finder shows
        if (rel != "Here.wav")
        {
            CHECK (p.linkKind == "finder_alias");
            // The defect: the old path (library folder / recorded path) runs through the alias file,
            // or is the alias file itself for an alias to a file: no audio can be read from it.
            CHECK_FALSE (sv::audio::decodeFile (root / sv::utf8ToPath (rel), nullptr).has_value());
        }
        opened.push_back (p.path);
        CHECK (searchRow (*db, db->scalarInt ("SELECT id FROM libraries"), ids[rel]).linkAvailable);
    }
    // The audition loader and the waveform service open every file.
    CHECK (auditionLoads (opened) == 4);
    CHECK (waveformsMade (dir.path / "cache", opened) == 4);
    // The report's storage attribution finds each file (SV-R38 closeout helper).
    for (auto& [id, loc] : lib::locateSampleFiles (*db, { ids["Here.wav"], ids["Breaks alias/Apache.wav"], ids["Kick alias"] })) CHECK (loc.reachable);
    CHECK (lib::healthReport (*db).behindUnavailableLinks == 0);

    // Moving the library folder (its aliases move with it): Change Location counts every file.
    const auto moved = dir.path / "Moved Lib";
    fs::rename (root, moved);
    const auto check = lib::relocateLibrary (*db, db->scalarInt ("SELECT id FROM libraries"), moved, false);
    CHECK (check.checked == 4);
    CHECK (check.found == 4);
    lib::relocateLibrary (*db, db->scalarInt ("SELECT id FROM libraries"), moved, true);
    lib::SamplePaths after (*db);
    CHECK (fs::equivalent (after.sample (ids["Here.wav"]).path, moved / "Here.wav"));
    CHECK (fs::equivalent (after.sample (ids["Breaks alias/Apache.wav"]).path, elsewhere / "Breaks" / "Apache.wav"));
    // Sources are read only: every file (audio and aliases) unchanged.
    CHECK (hashTree ({ moved, elsewhere }) == sources);
}

TEST_CASE ("An alias target that is moved or renamed is followed; one that is not found keeps its files as broken, never missing (SV-R44)", "[library][discovery][aliases]")
{
    TempDir dir;
    TestAliases aliases;
    const auto root = dir.path / "Lib", elsewhere = dir.path / "Elsewhere";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Think.wav", sine (440, 0.3, 0.2, 8000), 8000, 1);
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto ids = sampleIds (*db);
    const auto apache = ids.at ("Breaks alias/Apache.wav"), think = ids.at ("Breaks alias/Think.wav");
    lib::setRating (*db, apache, 5);
    lib::addTag (*db, apache, "amen-ish");

    // Moved and renamed on its volume (as in Finder): the alias's bookmark follows; no rescan needed.
    aliases.moveTarget (elsewhere / "Breaks", elsewhere / "Moved" / "Breaks renamed");
    refreshAll (*db);
    {
        lib::SamplePaths paths (*db);
        const auto p = paths.sample (apache);
        CHECK (p.available());
        CHECK (fs::equivalent (p.path, elsewhere / "Moved" / "Breaks renamed" / "Apache.wav"));
        CHECK (sv::audio::decodeFile (p.path, nullptr).has_value());
    }
    // A rescan keeps the same rows, analyses nothing again and loses nothing.
    std::int64_t remeasured = -1;
    scanLibrary (dbFile, nullptr, &remeasured);
    CHECK (sampleIds (*db) == ids);
    CHECK (remeasured == 0);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 5);

    // Not found any more (deleted, or moved to another drive), while its drive is connected: the
    // files are reported as not available with the reason; they are not missing and keep everything.
    fs::remove_all (elsewhere / "Moved");
    refreshAll (*db);
    for (auto id : { apache, think })
    {
        const auto p = lib::resolveSamplePath (*db, id);
        CHECK (p.access == lib::FileAccess::targetBroken);
        CHECK (p.reason.find ("not found") != std::string::npos);
        CHECK (fs::equivalent (p.revealPath(), root / "Breaks alias"));  // Reveal shows the alias
        CHECK (statusOf (*db, id) == "analysed");
        CHECK_FALSE (searchRow (*db, db->scalarInt ("SELECT id FROM libraries"), id).linkAvailable);
    }
    CHECK (lib::healthReport (*db).behindUnavailableLinks == 2);
    CHECK (lib::healthReport (*db).missing == 0);
    scanLibrary (dbFile);                                              // the walk cannot check them: not missing
    CHECK (statusOf (*db, apache) == "analysed");
    CHECK (db->scalarText ("SELECT state FROM library_links") == "broken");
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 5);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_tags WHERE sample_id = " + std::to_string (apache)) == 1);
}

#if ! defined(_WIN32) && ! defined(__APPLE__)
// The same on a second file system where the system has one (/dev/shm on Linux), with the drive's
// absence simulated: the target is taken away and its volume row recorded at a mount point that does
// not exist, so the volume refresh finds the drive not connected. The macOS tests below use a real
// disk image that is ejected and attached again.
TEST_CASE ("Files behind an alias whose drive is not connected are unavailable, not missing, and come back when it is (SV-R44)", "[library][discovery][aliases][storage]")
{
    TempDir dir;
    const fs::path shm = "/dev/shm";
    std::error_code ec;
    const auto a = sv::platform::deviceOf (dir.path), b = fs::is_directory (shm, ec) ? sv::platform::deviceOf (shm) : std::nullopt;
    if (! a || ! b || *a == *b) { SUCCEED ("no second file system here; covered by the macOS disk-image test"); return; }
    TestAliases aliases;
    const auto drive = shm / ("sv-test-" + sv::newUuid()), away = shm / ("sv-test-away-" + sv::newUuid());
    struct Remove { std::vector<fs::path> p; ~Remove() { std::error_code e; for (auto& x : p) fs::remove_all (x, e); } } cleanup { { drive, away } };
    const auto root = dir.path / "Lib";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (drive / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    REQUIRE (aliases.make (drive / "Breaks", root / "Breaks alias"));
    const auto sources = hashTree ({ root, drive });
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto apache = sampleIds (*db).at ("Breaks alias/Apache.wav");
    const auto libraryId = db->scalarInt ("SELECT id FROM libraries");
    lib::setRating (*db, apache, 4);
    const auto targetVolume = db->scalarInt ("SELECT target_volume_id FROM library_links");
    CHECK (targetVolume != db->scalarInt ("SELECT volume_id FROM libraries"));
    CHECK (db->scalarText ("SELECT last_mount_path FROM volumes WHERE id = " + std::to_string (targetVolume)) == "/dev/shm");
    CHECK (lib::resolveSamplePath (*db, apache).volumeId == targetVolume);

    // The drive goes away.
    fs::rename (drive, away);
    db->exec ("UPDATE volumes SET last_mount_path = '/sv-test-drive-not-mounted' WHERE id = " + std::to_string (targetVolume));
    refreshAll (*db);
    CHECK (db->scalarText ("SELECT state FROM volumes WHERE id = " + std::to_string (targetVolume)) == "offline");
    {
        const auto p = lib::resolveSamplePath (*db, apache);
        CHECK (p.access == lib::FileAccess::targetUnavailable);
        CHECK (p.reason.find ("not connected") != std::string::npos);
        CHECK_FALSE (searchRow (*db, libraryId, apache).linkAvailable);
        CHECK (lib::healthReport (*db).behindUnavailableLinks == 1);
        CHECK (lib::healthReport (*db).text().find ("Behind unavailable aliases or links: 1") != std::string::npos);
    }
    scanLibrary (dbFile);                                    // a scan while it is away marks nothing missing
    CHECK (statusOf (*db, apache) == "analysed");
    CHECK (db->scalarText ("SELECT state FROM library_links") == "unavailable");

    // The drive comes back at its mount point: available again without a rescan, with everything kept.
    fs::rename (away, drive);
    db->exec ("UPDATE volumes SET last_mount_path = '/dev/shm' WHERE id = " + std::to_string (targetVolume));
    refreshAll (*db);
    const auto p = lib::resolveSamplePath (*db, apache);
    CHECK (p.available());
    CHECK (fs::equivalent (p.path, drive / "Breaks" / "Apache.wav"));
    CHECK (sv::audio::decodeFile (p.path, nullptr).has_value());
    CHECK (searchRow (*db, libraryId, apache).linkAvailable);
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 4);
    CHECK (hashTree ({ root, drive }) == sources);
}
#endif

TEST_CASE ("Finder aliases never make the walk or resolution loop, and no file is reached twice (SV-R44)", "[library][discovery][aliases]")
{
    TempDir dir;
    TestAliases aliases;
    const auto work = dir.path / "work", root = work / "Lib", elsewhere = work / "Elsewhere", other = dir.path / "Other";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.1, 8000), 8000, 1);
    writeWav (root / "Sub" / "In.wav", sine (230, 0.3, 0.1, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.1, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Funky.wav", sine (340, 0.3, 0.1, 8000), 8000, 1);
    writeWav (other / "Lone.wav", sine (350, 0.3, 0.1, 8000), 8000, 1);
    REQUIRE (aliases.make (root, root / "To the library"));                         // into the library
    REQUIRE (aliases.make (root / "Sub", root / "To Sub"));
    REQUIRE (aliases.make (root / "Sub" / "In.wav", root / "To In"));               // a file in the library
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks again"));           // a second way to the same folder
    REQUIRE (aliases.make (elsewhere / "Breaks" / "Apache.wav", root / "Apache alias"));   // a file in a folder that is walked
    REQUIRE (aliases.make (other / "Lone.wav", root / "Lone alias"));
    REQUIRE (aliases.make (other / "Lone.wav", root / "Lone again"));               // a second way to the same file
    REQUIRE (aliases.make (elsewhere / "Breaks", elsewhere / "Breaks" / "Back to Breaks"));   // a cycle inside the target
    REQUIRE (aliases.make (root, elsewhere / "Breaks" / "Back to the library"));
    REQUIRE (aliases.make (work, root / "Up alias"));                                // the folder holding the library: a loop
    const auto sources = hashTree ({ work, other });
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);

    // Each audio file is catalogued exactly once, and every row opens a different file.
    lib::SamplePaths paths (*db);
    std::map<std::string, int> byFile;
    for (auto& [rel, id] : sampleIds (*db))
    {
        const auto p = paths.sample (id);
        REQUIRE (p.available());
        byFile[sv::pathToUtf8 (fs::canonical (p.path))]++;
    }
    CHECK (byFile.size() == 5);
    for (auto& [file, n] : byFile) { INFO (file); CHECK (n == 1); }
    const auto walk = sv::json::parse (db->scalarText ("SELECT discovery_json FROM scan_jobs ORDER BY id DESC LIMIT 1"));
    REQUIRE (walk);
    CHECK ((*walk)["version"].asString() == "discovery/3");
    CHECK ((*walk)["excluded"]["link_inside_library"].asNumber() >= 4);             // To the library, To Sub, To In, Back to the library
    CHECK ((*walk)["excluded"]["link_loop"].asNumber() >= 5);                       // Breaks again (or Up alias's way to Breaks), Apache alias, Lone again, Back to Breaks, the library inside Up alias

    // Resolution cannot loop either: re-pointing an alias at a place already reached, or into the
    // library, is noticed by the background refresh and not used (the next scan applies the same rules).
    // Of the two aliases to Lone.wav, the one listed first was taken (the order is the file system's:
    // alphabetical on APFS and NTFS, by hash on ext4); the other was left out.
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files WHERE rel_path IN ('Lone alias', 'Lone again')") == 1);
    const auto lone = db->scalarInt ("SELECT id FROM sample_files WHERE rel_path IN ('Lone alias', 'Lone again')");
    const std::string loneRel = db->scalarText ("SELECT rel_path FROM sample_files WHERE id = " + std::to_string (lone));
    REQUIRE (aliases.make (root / "Here.wav", root / sv::utf8ToPath (loneRel)));
    refreshAll (*db);
    {
        const auto p = lib::resolveSamplePath (*db, lone);
        CHECK (p.access == lib::FileAccess::targetBroken);
        CHECK (p.reason.find ("leads into this library") != std::string::npos);
    }
    REQUIRE (aliases.make (other / "Lone.wav", root / sv::utf8ToPath (loneRel)));
    refreshAll (*db);
    CHECK (lib::resolveSamplePath (*db, lone).available());
    CHECK (fs::equivalent (lib::resolveSamplePath (*db, lone).path, other / "Lone.wav"));
    // Every file is unchanged except the one alias file this test re-pointed itself (audio and every
    // other alias included; the keys are "<root index>:<path under the root>").
    auto now = hashTree ({ work, other });
    CHECK (now.size() == sources.size());
    const std::string rewritten = "0:Lib/" + loneRel;
    REQUIRE (sources.count (rewritten) == 1);
    for (auto& [k, h] : sources) if (k != rewritten) { INFO (k); CHECK (now[k] == h); }
}

TEST_CASE ("A deleted alias: its files follow the rules for missing files and keep their metadata (SV-R44)", "[library][discovery][aliases]")
{
    TempDir dir;
    TestAliases aliases;
    const auto root = dir.path / "Lib", elsewhere = dir.path / "Elsewhere";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto apache = sampleIds (*db).at ("Breaks alias/Apache.wav");
    lib::setRating (*db, apache, 3);
    lib::setNotes (*db, apache, "keep me");

    fs::remove (root / "Breaks alias");
    refreshAll (*db);
    CHECK (lib::resolveSamplePath (*db, apache).access == lib::FileAccess::targetBroken);
    CHECK (lib::resolveSamplePath (*db, apache).reason.find ("no longer in the library's folder") != std::string::npos);
    scanLibrary (dbFile);
    CHECK (db->scalarInt ("SELECT count(*) FROM library_links") == 0);
    CHECK (statusOf (*db, apache) == "missing");
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 3);
    CHECK (db->scalarText ("SELECT notes FROM sample_user WHERE sample_id = " + std::to_string (apache)) == "keep me");
    // Put back: the same row returns, with its metadata.
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
    scanLibrary (dbFile);
    CHECK (sampleIds (*db).at ("Breaks alias/Apache.wav") == apache);
    CHECK (statusOf (*db, apache) == "analysed");
    CHECK (lib::resolveSamplePath (*db, apache).available());
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 3);
}

// Review 02 (SV-R44): alias targets moved or renamed while their drive stays mounted. Nothing about the
// mounted volumes changes, so a check that waits for a volume change would never see it. The app checks a
// file when it fails to load and looks for the aliases again when it comes to the front; these tests
// use only that check (revalidateSamplePath), never a volume refresh. Each case: the target is changed,
// the catalogue's recorded path is shown to be stale, the check finds the file again (or says why not),
// and a rescan keeps the same rows and your data, with nothing marked missing.
namespace {
struct MountedAliasCase
{
    TempDir dir;
    TestAliases aliases;
    fs::path root, elsewhere, dbFile;
    std::unique_ptr<sv::db::Database> db;
    std::int64_t libraryId = 0, apache = 0, think = 0, kick = 0;   // two files through a folder alias, one through a file alias
    MountedAliasCase()
    {
        root = dir.path / "Lib";
        elsewhere = dir.path / "Elsewhere";
        writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
        writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
        writeWav (elsewhere / "Breaks" / "Deep" / "Think.wav", sine (440, 0.3, 0.2, 8000), 8000, 1);
        writeWav (elsewhere / "Kick.wav", sine (55, 0.5, 0.2, 8000), 8000, 1);
        REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
        REQUIRE (aliases.make (elsewhere / "Kick.wav", root / "Kick alias"));
        dbFile = dir.path / "lib.sqlite";
        { auto d = sv::db::openLibraryDatabase (dbFile); libraryId = lib::registerLibrary (*d, root, "Lib"); }
        scanLibrary (dbFile);
        db = sv::db::openLibraryDatabase (dbFile);
        const auto ids = sampleIds (*db);
        apache = ids.at ("Breaks alias/Apache.wav");
        think = ids.at ("Breaks alias/Deep/Think.wav");
        kick = ids.at ("Kick alias");
        lib::setRating (*db, apache, 5);
        lib::addTag (*db, kick, "punchy");
    }
    /** The recorded path is stale: the catalogue (database only) still points where the target was. */
    void checkStale (std::int64_t id)
    {
        const auto p = lib::resolveSamplePath (*db, id);
        INFO ("recorded path: " << sv::pathToUtf8 (p.path));
        CHECK_FALSE (fs::exists (p.path));
    }
    /** After a rescan: the same rows, your data, nothing missing, nothing analysed again. */
    void checkRescan()
    {
        const auto before = sampleIds (*db);
        std::int64_t remeasured = -1;
        scanLibrary (dbFile, nullptr, &remeasured);
        CHECK (sampleIds (*db) == before);
        CHECK (remeasured == 0);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
        CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 5);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_tags WHERE sample_id = " + std::to_string (kick)) == 1);
    }
};

/** The use-time check, and what it found, printed (the report asked what the resolver does in each case). */
lib::Revalidation useAfterChange (MountedAliasCase& c, std::int64_t id, const char* what)
{
    const auto r = lib::revalidateSamplePath (*c.db, id);
    std::printf ("[SV-R44 mounted] %s: %s; looked for the aliases again: %s; records changed: %d; changed since scanned: %s; %s\n", what,
                 r.path.available() ? "available" : lib::fileAccessCode (r.path.access), r.reresolved ? "yes" : "no", r.linksChanged,
                 r.changedSinceScan ? "yes" : "no", r.path.reason.c_str());
    return r;
}
} // namespace

TEST_CASE ("Alias targets moved on their volume while it stays mounted are found again at use, with no volume change (SV-R44, Review 02)", "[library][discovery][aliases][print-on-pass]")
{
    MountedAliasCase c;
    const auto signature = sv::platform::mountedVolumesSignature();
    c.aliases.moveTarget (c.elsewhere / "Breaks", c.dir.path / "Archive" / "2026" / "Breaks");
    c.aliases.moveTarget (c.elsewhere / "Kick.wav", c.dir.path / "Archive" / "Kick.wav");
    INFO ("mounted volumes unchanged: " << (sv::platform::mountedVolumesSignature() == signature ? "yes" : "no (another process mounted something)"));
    for (auto id : { c.apache, c.kick }) c.checkStale (id);
    // A refresh limited to another library does not touch this one.
    CHECK (lib::refreshLibraryLinks (*c.db, c.libraryId + 1000) == 0);
    c.checkStale (c.apache);
    const auto a = useAfterChange (c, c.apache, "moved folder");
    CHECK (a.reresolved);
    CHECK (a.present);
    CHECK_FALSE (a.changedSinceScan);
    CHECK (fs::equivalent (a.path.path, c.dir.path / "Archive" / "2026" / "Breaks" / "Apache.wav"));
    // The library's aliases were looked for again: the other file under the same alias follows.
    CHECK (fs::equivalent (lib::resolveSamplePath (*c.db, c.think).path, c.dir.path / "Archive" / "2026" / "Breaks" / "Deep" / "Think.wav"));
    const auto k = useAfterChange (c, c.kick, "moved file");
    CHECK (k.present);
    CHECK (fs::equivalent (k.path.path, c.dir.path / "Archive" / "Kick.wav"));
    CHECK (sv::audio::decodeFile (k.path.path, nullptr).has_value());
    // A file that is where it was is only checked, never re-resolved.
    const auto again = lib::revalidateSamplePath (*c.db, c.apache);
    CHECK (again.present);
    CHECK_FALSE (again.reresolved);
    c.checkRescan();
}

TEST_CASE ("Alias targets renamed while their drive stays mounted are found again at use (SV-R44, Review 02)", "[library][discovery][aliases][print-on-pass]")
{
    MountedAliasCase c;
    c.aliases.moveTarget (c.elsewhere / "Breaks", c.elsewhere / "Breaks (renamed)");
    c.aliases.moveTarget (c.elsewhere / "Kick.wav", c.elsewhere / "Kick old.wav");
    for (auto id : { c.apache, c.kick }) c.checkStale (id);
    // The file alias first here: its own check looks for the library's aliases again.
    const auto k = useAfterChange (c, c.kick, "renamed file");
    CHECK (k.reresolved);
    CHECK (k.present);
    CHECK (fs::equivalent (k.path.path, c.elsewhere / "Kick old.wav"));
    CHECK_FALSE (k.changedSinceScan);
    const auto a = useAfterChange (c, c.apache, "renamed folder");
    CHECK (a.present);
    CHECK (fs::equivalent (a.path.path, c.elsewhere / "Breaks (renamed)" / "Apache.wav"));
    c.checkRescan();
}

TEST_CASE ("Alias targets moved into a subfolder are found again at use; into their own library, they are not used (SV-R44, Review 02)", "[library][discovery][aliases][print-on-pass]")
{
    SECTION ("into a subfolder beside where they were")
    {
        MountedAliasCase c;
        c.aliases.moveTarget (c.elsewhere / "Breaks", c.elsewhere / "Sub" / "Breaks");
        c.aliases.moveTarget (c.elsewhere / "Kick.wav", c.elsewhere / "Sub" / "Deeper" / "Kick.wav");
        for (auto id : { c.apache, c.kick }) c.checkStale (id);
        const auto a = useAfterChange (c, c.apache, "folder moved into a subfolder");
        CHECK (a.present);
        CHECK (fs::equivalent (a.path.path, c.elsewhere / "Sub" / "Breaks" / "Apache.wav"));
        const auto k = useAfterChange (c, c.kick, "file moved into a subfolder");
        CHECK (k.present);
        CHECK (fs::equivalent (k.path.path, c.elsewhere / "Sub" / "Deeper" / "Kick.wav"));
        c.checkRescan();
    }
    SECTION ("into a subfolder of the library itself: never a second way to the same files")
    {
        MountedAliasCase c;
        c.aliases.moveTarget (c.elsewhere / "Breaks", c.root / "Moved in" / "Breaks");
        const auto a = useAfterChange (c, c.apache, "folder moved into its own library");
        CHECK (a.path.access == lib::FileAccess::targetBroken);
        CHECK (a.path.reason.find ("leads into this library") != std::string::npos);
        CHECK (statusOf (*c.db, c.apache) == "analysed");           // kept with your data, not missing
        // The next scan finds those files at their own place (new rows); the rows found through the
        // alias follow the missing rules with your data kept (relinking them is later work).
        scanLibrary (c.dbFile);
        const auto ids = sampleIds (*c.db);
        CHECK (ids.count ("Moved in/Breaks/Apache.wav") == 1);
        CHECK (statusOf (*c.db, c.apache) == "missing");
        CHECK (c.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (c.apache)) == 5);
    }
}

TEST_CASE ("An alias target replaced by a different file with the same name: found at the same path and marked changed, or reported broken; never missing (SV-R44, Review 02)", "[library][discovery][aliases][print-on-pass]")
{
    MountedAliasCase c;
    const auto kickSize = (std::int64_t) fs::file_size (c.elsewhere / "Kick.wav");
    fs::remove (c.elsewhere / "Kick.wav");
    writeWav (c.elsewhere / "Kick.wav", sine (60, 0.5, 0.5, 8000), 8000, 1);          // another sound, another length
    REQUIRE ((std::int64_t) fs::file_size (c.elsewhere / "Kick.wav") != kickSize);
    fs::remove_all (c.elsewhere / "Breaks");                                            // the folder replaced by another of the same name
    writeWav (c.elsewhere / "Breaks" / "Apache.wav", sine (300, 0.4, 0.4, 8000), 8000, 1);
    writeWav (c.elsewhere / "Breaks" / "Deep" / "Think.wav", sine (440, 0.3, 0.2, 8000), 8000, 1);
    std::map<std::int64_t, bool> foundAtSamePath;
    for (auto [id, what] : { std::pair<std::int64_t, const char*> { c.kick, "file replaced at the same path" }, { c.apache, "folder replaced at the same path" } })
    {
        const auto r = useAfterChange (c, id, what);
        INFO (what);
        // What the system's alias resolution does with an original that is gone decides between the two;
        // either way nothing is lost and nothing is called missing.
        const bool newFileAtSamePath = r.present && r.changedSinceScan;
        const bool reportedBroken = r.path.access == lib::FileAccess::targetBroken;
        CHECK ((newFileAtSamePath || reportedBroken));
        if (! TestAliases::real()) CHECK (newFileAtSamePath);          // the simulation resolves by path
        CHECK (statusOf (*c.db, id) == "analysed");
        foundAtSamePath[id] = newFileAtSamePath;
    }
    // The next scan analyses the new files again under the same rows, keeping your data; a target
    // reported broken keeps its rows as they were (not checked, so not missing).
    const auto before = sampleIds (*c.db);
    scanLibrary (c.dbFile);
    CHECK (sampleIds (*c.db) == before);
    if (foundAtSamePath[c.kick])
        CHECK (c.db->scalarInt ("SELECT size_bytes FROM sample_files WHERE id = " + std::to_string (c.kick)) == (std::int64_t) fs::file_size (c.elsewhere / "Kick.wav"));
    CHECK (c.db->scalarInt ("SELECT count(*) FROM sample_tags WHERE sample_id = " + std::to_string (c.kick)) == 1);
    CHECK (c.db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (c.apache)) == 5);
    CHECK (c.db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
}

// SV-R26 rules for the new upkeep: nothing waits on a drive while the write lock is held, and resolving
// a path (done on the interface thread) reads only the database.
TEST_CASE ("Alias records are written with no transaction open, and resolution reads only the database (SV-R26, SV-R44)", "[library][discovery][aliases]")
{
    TempDir dir;
    TestAliases aliases;
    const auto root = dir.path / "Lib", elsewhere = dir.path / "Elsewhere";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.1, 8000), 8000, 1);
    writeWav (elsewhere / "Breaks" / "Apache.wav", sine (330, 0.3, 0.1, 8000), 8000, 1);
    writeWav (elsewhere / "Kick.wav", sine (55, 0.3, 0.1, 8000), 8000, 1);
    REQUIRE (aliases.make (elsewhere / "Breaks", root / "Breaks alias"));
    REQUIRE (aliases.make (elsewhere / "Kick.wav", root / "Kick alias"));
#if ! defined(_WIN32)
    writeWav (elsewhere / "Linked" / "Funky.wav", sine (340, 0.3, 0.1, 8000), 8000, 1);
    fs::create_directory_symlink (elsewhere / "Linked", root / "Folder link");
#endif
    const auto dbFile = dir.path / "lib.sqlite";
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto libraryId = lib::registerLibrary (*db, root, "Lib");
    lib::DiscoveryReport report;
    lib::discover (root, {}, [] (lib::DiscoveredFile&&) {}, report);
    int queries = 0, inside = 0;
    lib::setLinkQueryHookForTests ([&] { ++queries; inside += db->inTransaction() ? 1 : 0; });
    lib::updateLibraryLinks (*db, libraryId, root, report);
    const int afterUpdate = queries;
    lib::refreshLibraryLinks (*db);
    lib::setLinkQueryHookForTests ({});
    CHECK (afterUpdate > 0);
    CHECK (queries > afterUpdate);
    CHECK (inside == 0);
#if ! defined(_WIN32)
    CHECK (db->scalarInt ("SELECT count(*) FROM library_links") == 3);
    CHECK (db->scalarText ("SELECT kind FROM library_links WHERE item_rel = 'Folder link'") == "folder_link");
#else
    CHECK (db->scalarInt ("SELECT count(*) FROM library_links") == 2);
#endif
    // Resolution gives the same answer with nothing on disk: it never looks there.
    { lib::ScanOptions o; o.threads = 1; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    lib::SamplePaths first (*db);
    std::map<std::int64_t, std::pair<std::string, lib::FileAccess>> before;
    for (auto& [rel, id] : sampleIds (*db)) { const auto p = first.sample (id); before[id] = { sv::pathToUtf8 (p.path), p.access }; }
    CHECK (before.size() >= 3);
    fs::rename (root, dir.path / "Lib away");
    fs::rename (elsewhere, dir.path / "Elsewhere away");
    lib::SamplePaths second (*db);
    for (auto& [id, was] : before) { const auto p = second.sample (id); CHECK (sv::pathToUtf8 (p.path) == was.first); CHECK (p.access == was.second); }
}

#if ! defined(_WIN32)
// KI-72: the disk-image tests list who holds an image before each detach (DiskImages.h). The parsing and
// the retry rule, on every non-Windows system:
TEST_CASE ("KI-72: a failed hdiutil create or attach is tried again only for a transient system error, and its message is kept", "[discovery][macos-support]")
{
    // the messages hdiutil gives for busy system resources (make_dmg.sh retries the first on the release image)
    CHECK (transientHdiutilError ("hdiutil: create failed - Resource temporarily unavailable\n"));
    CHECK (transientHdiutilError ("hdiutil: attach failed - resource busy\n"));
    // anything else is a real failure and is not retried
    CHECK_FALSE (transientHdiutilError ("hdiutil: create failed - No space left on device\n"));
    CHECK_FALSE (transientHdiutilError ("hdiutil: create: unknown file system type\n"));
    CHECK_FALSE (transientHdiutilError (""));
    // runHdiutil keeps what the command wrote to stdout and stderr, and its exit code (here without hdiutil: a
    // missing command exits 127 from the shell, with the shell's message)
    std::string said;
#if defined(__APPLE__)
    CHECK (runHdiutil ("info", said) == 0);   // the real tool
    CHECK (! said.empty());
#else
    CHECK (runHdiutil ("info", said) == 127);
    CHECK (said.find ("hdiutil") != std::string::npos);
#endif
}

TEST_CASE ("KI-72: a failed disk-image detach is tried again only when system processes hold the volume, never when this process does", "[discovery][macos-support]")
{
    const std::string lsof = "p91\ncmds\nfcwd\nn/private/tmp/sv-test/mnt\np92\ncmdworker_shared\nf12\nn/private/tmp/sv-test/mnt/.Spotlight-V100/Store-V2/x\n"
                             "p93\ncfseventsd\nf7\nn/private/tmp/sv-test/mnt/.fseventsd/0000\nf8\nn/private/tmp/sv-test/mnt/.fseventsd/fseventsd-uuid\n";
    const auto holders = parseLsofFields (lsof);
    REQUIRE (holders.size() == 4);
    CHECK (holders[0].pid == 91);
    CHECK (holders[0].command == "mds");
    CHECK (holders[0].fd == "cwd");
    CHECK (holders[3].command == "fseventsd");
    CHECK (holders[3].name == "/private/tmp/sv-test/mnt/.fseventsd/fseventsd-uuid");
    CHECK (detachVerdict (holders, 4242) == DetachVerdict::retry);
    CHECK (detachVerdict ({}, 4242) == DetachVerdict::nothingVisible);
    auto withUs = holders;
    withUs.push_back ({ 4242, "sv_tests", "17r", "/private/tmp/sv-test/mnt/Breaks/Apache.wav" });
    CHECK (detachVerdict (withUs, 4242) == DetachVerdict::ourProcess);           // even beside system processes
    CHECK (detachVerdict ({ { 77, "Finder", "9", "/private/tmp/sv-test/mnt" } }, 4242) == DetachVerdict::otherProcess);
    CHECK (detachVerdict (parseLsofFields ("p5\ncDiskImages UI Agent\nf3\nn/x\n"), 4242) == DetachVerdict::otherProcess);
    // What the tests print.
    CHECK (holderText (holders[1]) == "mdworker_shared (pid 92, fd 12): /private/tmp/sv-test/mnt/.Spotlight-V100/Store-V2/x");
    CHECK (std::string (verdictText (DetachVerdict::ourProcess)).find ("THIS TEST PROCESS") != std::string::npos);
    CHECK (std::string (verdictText (DetachVerdict::retry)).find ("tried again") != std::string::npos);
}
#endif

#if defined(__APPLE__)

// As the owner's setup: the library on the startup disk; an alias in it to a folder on the external
// exFAT drive. Ejected, the drive's files are unavailable with the drive's name, never missing; attached
// again, they are available with no rescan.
TEST_CASE ("A Finder alias to a folder on an external drive: unavailable when ejected, available again when attached (SV-R44, macOS)", "[library][discovery][aliases][macos][print-on-pass]")
{
    TempDir dir;
    DiskImage disk (dir.path, "ExFAT", "SVEXT44");
    disk.attach (dir.path / "mnt");
    const auto root = dir.path / "work" / "Lib";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (disk.mount / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    REQUIRE (sv::platform::makeFinderAliasForTests (disk.mount / "Breaks", root / "Breaks alias"));
    const auto sources = hashTree ({ root, disk.mount / "Breaks" });
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto apache = sampleIds (*db).at ("Breaks alias/Apache.wav");
    const auto libraryId = db->scalarInt ("SELECT id FROM libraries");
    lib::setRating (*db, apache, 4);
    {
        const auto p = lib::resolveSamplePath (*db, apache);
        REQUIRE (p.available());
        CHECK (fs::equivalent (p.path, disk.mount / "Breaks" / "Apache.wav"));
        CHECK (auditionLoads ({ p.path }) == 1);
        CHECK (waveformsMade (dir.path / "cache", { p.path }) == 1);
        CHECK (lib::locateSampleFiles (*db, { apache }).at (apache).storageKind == sv::platform::volumeForPath (disk.mount).storageKind);
        CHECK (db->scalarText ("SELECT storage_kind FROM volumes WHERE id = " + std::to_string (p.volumeId)) != "internal");
    }
    disk.detach();
    refreshAll (*db);
    {
        const auto p = lib::resolveSamplePath (*db, apache);
        CHECK (p.access == lib::FileAccess::targetUnavailable);
        CHECK (p.reason.find ("SVEXT44") != std::string::npos);
        CHECK_FALSE (searchRow (*db, libraryId, apache).linkAvailable);
    }
    scanLibrary (dbFile);
    CHECK (statusOf (*db, apache) == "analysed");
    CHECK (db->scalarText ("SELECT state FROM library_links") == "unavailable");
    disk.attach (dir.path / "mnt");
    refreshAll (*db);
    const auto p = lib::resolveSamplePath (*db, apache);
    CHECK (p.available());
    CHECK (fs::equivalent (p.path, disk.mount / "Breaks" / "Apache.wav"));
    CHECK (auditionLoads ({ p.path }) == 1);
    CHECK (db->scalarInt ("SELECT rating FROM sample_user WHERE sample_id = " + std::to_string (apache)) == 4);
    CHECK (hashTree ({ root, disk.mount / "Breaks" }) == sources);
    disk.release();                                 // KI-72: nothing of ours may hold the image
}

// A drive that comes back at another mount point (macOS adds " 1" when the name is taken): the alias's
// bookmark finds the volume there.
TEST_CASE ("A Finder alias follows its target's drive when it is remounted elsewhere (SV-R44, macOS)", "[library][discovery][aliases][macos][print-on-pass]")
{
    TempDir dir;
    DiskImage disk (dir.path, "APFS", "SVAPFS44");
    disk.attach (dir.path / "mnt");
    const auto root = dir.path / "work" / "Lib";
    writeWav (root / "Here.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (disk.mount / "Breaks" / "Apache.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    REQUIRE (sv::platform::makeFinderAliasForTests (disk.mount / "Breaks", root / "Breaks alias"));
    const auto dbFile = dir.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    scanLibrary (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto apache = sampleIds (*db).at ("Breaks alias/Apache.wav");
    disk.detach();
    disk.attach (dir.path / "mnt elsewhere");
    refreshAll (*db);
    const auto p = lib::resolveSamplePath (*db, apache);
    CHECK (p.available());
    CHECK (fs::equivalent (p.path, disk.mount / "Breaks" / "Apache.wav"));
    CHECK (sv::audio::decodeFile (p.path, nullptr).has_value());
    disk.release();                                 // KI-72: nothing of ours may hold the image
}
#endif

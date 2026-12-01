// SV-R42: library discovery. A library on an external SSD showed three of its many files, and the
// rescan reported 0 new, 0 failures and 3 unchanged in about no time. These tests reproduce every way
// the earlier walk could lose files without saying so, at several folder depths, and check that the
// new walk finds them, or names the reason it does not, and never stops at one unreadable folder.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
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
TEST_CASE ("A library on a separately mounted volume (disk image) is found at every depth (SV-R42, macOS)", "[library][discovery][scan][macos]")
{
    TempDir dir;
    const auto image = dir.path / "external.dmg", mount = dir.path / "mnt";
    fs::create_directories (mount);
    const std::string create = "hdiutil create -quiet -size 20m -fs ExFAT -volname SVEXT -type UDIF \"" + image.string() + "\"";
    const std::string attach = "hdiutil attach -quiet -nobrowse -mountpoint \"" + mount.string() + "\" \"" + image.string() + "\"";
    // Every Mac has hdiutil: if it cannot make or mount the image, the test fails rather than
    // passing without having run (so a green CI run means the volume was really tested).
    REQUIRE (std::system (create.c_str()) == 0);
    REQUIRE (std::system (attach.c_str()) == 0);
    struct Detach { fs::path m; ~Detach() { std::system (("hdiutil detach -quiet -force \"" + m.string() + "\"").c_str()); } } detach { mount };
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
    CHECK (h.volumeId == db->scalarInt ("SELECT id FROM volumes"));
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
TEST_CASE ("An audition of a file on an external drive reached from an internal library is attributed to the drive (SV-R38 closeout, macOS)", "[library][storage][macos]")
{
    // As the owner's setup: the library is on the startup disk; the file is on an exFAT volume.
    TempDir dir;
    const auto image = dir.path / "external.dmg", mount = dir.path / "mnt";
    fs::create_directories (mount);
    REQUIRE (std::system (("hdiutil create -quiet -size 20m -fs ExFAT -volname SVEXT2 -type UDIF \"" + image.string() + "\"").c_str()) == 0);
    REQUIRE (std::system (("hdiutil attach -quiet -nobrowse -mountpoint \"" + mount.string() + "\" \"" + image.string() + "\"").c_str()) == 0);
    struct Detach { fs::path m; ~Detach() { std::system (("hdiutil detach -quiet -force \"" + m.string() + "\"").c_str()); } } detach { mount };
    const auto work = dir.path / "work";
    fs::create_directories (work);
    REQUIRE (sv::platform::volumeForPath (work).storageKind == "internal");      // the temporary folder is on the startup disk
    REQUIRE (sv::platform::volumeForPath (mount).storageKind != "internal");     // a disk image is not
    checkLinkedFileOnAnotherVolume (work, mount / "Breaks");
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
        sv::engine::ClipLoader loader;
        std::mutex m; std::condition_variable cv; int answered = 0;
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

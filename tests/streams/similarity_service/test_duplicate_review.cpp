// SV-BETA-010 (D-57): what passed the owner's test, exact duplicates across libraries, has its own regression test here,
// and the library-wide review of the two exact classes: groups, paths, libraries, the state of a drive that is away, your
// note about which file to keep, and that no file or sample changes. Generated sounds only.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity_service/DuplicateReview.h"
#include "sv/similarity_service/LibrarySimilarity.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
namespace svc = sv::similarity::service;
using sv::similarity::Classification;
using namespace std::chrono_literals;

namespace {

constexpr int rate = 44100;

std::map<std::string, std::string> hashAll (const fs::path& root)
{
    std::map<std::string, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator (root))
        if (e.is_regular_file())
        {
            std::ifstream in (e.path(), std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            const auto s = ss.str();
            out[e.path().string()] = sv::xxh3_128 (s.data(), s.size()).hex();
        }
    return out;
}

/** Two libraries. Kick: the same file three times, two of them with other names, across both. Bass: two files with the same bytes and one
    with other bytes and the same audio (a sampler chunk). Snare and Hat: the same length, other sounds, no copy. */
struct TwoLibraries
{
    svtest::TempDir t;
    fs::path one = t.path / "One", two = t.path / "Two", dbFile = t.path / "data" / "library.sqlite";
    std::unique_ptr<sv::db::Database> db;
    std::int64_t idOne = 0, idTwo = 0;

    TwoLibraries()
    {
        const auto kick = svtest::sine (50.0, 0.8, 0.4, rate);
        svtest::writeWav (one / "Drums" / "Kick_A.wav", kick, rate, 1);
        fs::create_directories (two / "Mixed" / "Old");
        fs::copy_file (one / "Drums" / "Kick_A.wav", two / "Mixed" / "BD final 02.wav");
        fs::copy_file (one / "Drums" / "Kick_A.wav", two / "Mixed" / "Old" / "Kick_A.wav");
        const auto bass = svtest::saw (55.0, 0.5, 1.0, rate);
        svtest::writeWav (one / "Bass" / "Bass_F.wav", bass, rate, 1);
        fs::copy_file (one / "Bass" / "Bass_F.wav", one / "Bass" / "Bass_F copy.wav");
        svtest::WavOptions tagged;
        tagged.smplRoot = 41;
        svtest::writeWav (two / "Bass_F tagged.wav", bass, rate, 1, tagged);
        svtest::writeWav (one / "Drums" / "Snare.wav", svtest::noise (0.5, 0.4, rate, 3), rate, 1);
        svtest::writeWav (two / "Hat.wav", svtest::noise (0.5, 0.4, rate, 4), rate, 1);
        db = sv::db::openLibraryDatabase (dbFile);
        idOne = sv::library::registerLibrary (*db, one, "One");
        idTwo = sv::library::registerLibrary (*db, two, "Two");
        sv::library::ScanOptions o;
        o.threads = 2;
        o.reason = "duplicate review test";
        sv::library::Scanner s (dbFile, o);
        s.start();
        s.wait();
        REQUIRE (s.lastError().empty());
    }
    std::int64_t id (const std::string& library, const std::string& rel)
    {
        auto q = db->prepare ("SELECT s.id FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.name = ? AND s.rel_path = ?");
        q.bind (1, library).bind (2, rel);
        REQUIRE (q.step());
        return q.int64 (0);
    }
};

std::set<std::string> names (const svc::ReviewGroup& g)
{
    std::set<std::string> out;
    for (const auto& c : g.copies) out.insert (c.library + ":" + (c.folder.empty() ? "" : c.folder + "/") + c.filename);
    return out;
}

const svc::ReviewCopy& copy (const svc::ReviewGroup& g, const std::string& filename, const std::string& library)
{
    for (const auto& c : g.copies)
        if (c.filename == filename && c.library == library) return c;
    FAIL ("no " << filename << " in " << library);
    return g.copies.front();
}

} // namespace

TEST_CASE ("exact duplicates are found across libraries whatever their names, with nothing indexed (SV-BETA-010, owner-confirmed)", "[similarity][integration][service][exact]")
{
    TwoLibraries L;
    svc::Options o;
    o.database = L.dbFile;
    o.cache = L.t.path / "cache" / "similarity-cache.sqlite";
    svc::LibrarySimilarity service (o);   // no pass is asked for: the exact classes need the scan's hashes only
    REQUIRE (service.waitIdle (30s));
    auto kinds = [&] (std::int64_t id)
    {
        std::map<std::int64_t, Classification> out;
        for (const auto& e : service.duplicatesOf (*L.db, id).entries) out[e.sampleId] = e.kind;
        return out;
    };
    const auto kick = L.id ("One", "Drums/Kick_A.wav"), renamed = L.id ("Two", "Mixed/BD final 02.wav"), old = L.id ("Two", "Mixed/Old/Kick_A.wav");
    CHECK (kinds (kick) == std::map<std::int64_t, Classification> { { renamed, Classification::identicalFile }, { old, Classification::identicalFile } });
    CHECK (kinds (renamed) == std::map<std::int64_t, Classification> { { kick, Classification::identicalFile }, { old, Classification::identicalFile } });
    const auto bass = L.id ("One", "Bass/Bass_F.wav"), bassCopy = L.id ("One", "Bass/Bass_F copy.wav"), tagged = L.id ("Two", "Bass_F tagged.wav");
    CHECK (kinds (bass) == std::map<std::int64_t, Classification> { { bassCopy, Classification::identicalFile }, { tagged, Classification::sameAudio } });
    CHECK (kinds (tagged) == std::map<std::int64_t, Classification> { { bass, Classification::sameAudio }, { bassCopy, Classification::sameAudio } });
    CHECK (kinds (L.id ("One", "Drums/Snare.wav")).empty());
    CHECK (kinds (L.id ("Two", "Hat.wav")).empty());
}

TEST_CASE ("duplicate review: the two exact classes, apart, with where each file is", "[similarity][integration][service][review]")
{
    TwoLibraries L;
    const auto before = hashAll (L.one), beforeTwo = hashAll (L.two);
    const auto r = svc::reviewDuplicates (*L.db);
    CHECK (r.identicalGroups == 2);
    CHECK (r.identicalFiles == 5);
    CHECK (r.sameAudioGroups == 1);
    CHECK (r.sameAudioFiles == 3);
    CHECK (r.notScanned == 0);
    CHECK (r.matching == 3);
    REQUIRE (r.groups.size() == 3);
    // identical files first, by the first copy's name
    const auto &bass = r.groups[0], &kick = r.groups[1], &audio = r.groups[2];
    CHECK (bass.kind == Classification::identicalFile);
    CHECK (names (bass) == std::set<std::string> { "One:Bass/Bass_F copy.wav", "One:Bass/Bass_F.wav" });
    CHECK (kick.kind == Classification::identicalFile);
    CHECK (names (kick) == std::set<std::string> { "One:Drums/Kick_A.wav", "Two:Mixed/BD final 02.wav", "Two:Mixed/Old/Kick_A.wav" });
    CHECK (audio.kind == Classification::sameAudio);
    CHECK (names (audio) == std::set<std::string> { "One:Bass/Bass_F copy.wav", "One:Bass/Bass_F.wav", "Two:Bass_F tagged.wav" });
    CHECK (audio.versions == 2);
    CHECK (copy (audio, "Bass_F.wav", "One").version == copy (audio, "Bass_F copy.wav", "One").version);
    CHECK (copy (audio, "Bass_F.wav", "One").version != copy (audio, "Bass_F tagged.wav", "Two").version);
    for (const auto& g : r.groups)
        for (const auto& c : g.copies)
        {
            CHECK (c.available);
            CHECK (fs::exists (c.path));
            CHECK (c.path.filename().string() == c.filename);
            CHECK (c.sizeBytes == (std::int64_t) fs::file_size (c.path));
            CHECK_FALSE (c.chosen);
        }

    svc::ReviewFilter f;
    f.kind = Classification::sameAudio;
    CHECK (svc::reviewDuplicates (*L.db, f).groups.size() == 1);
    f.kind = Classification::identicalFile;
    f.text = "bd FINAL";                                    // one copy's name finds the whole group
    const auto found = svc::reviewDuplicates (*L.db, f);
    REQUIRE (found.groups.size() == 1);
    CHECK (found.groups[0].copies.size() == 3);
    CHECK (found.identicalGroups == 2);                     // the totals stay the whole library's
    f.text = "no such name";
    CHECK (svc::reviewDuplicates (*L.db, f).groups.empty());
    svc::ReviewFilter one;
    one.maxGroups = 1;
    const auto cut = svc::reviewDuplicates (*L.db, one);
    CHECK (cut.groups.size() == 1);
    CHECK (cut.matching == 3);                              // so the interface can say that more exist

    CHECK (hashAll (L.one) == before);
    CHECK (hashAll (L.two) == beforeTwo);
}

TEST_CASE ("duplicate review: drives that are away are listed and said to be; missing files and disabled libraries are left out", "[similarity][integration][service][review]")
{
    TwoLibraries L;
    L.db->exec ("UPDATE libraries SET state = 'offline' WHERE name = 'Two'");
    const auto away = svc::reviewDuplicates (*L.db);
    REQUIRE (away.groups.size() == 3);
    CHECK (copy (away.groups[1], "Kick_A.wav", "One").available);
    CHECK_FALSE (copy (away.groups[1], "Kick_A.wav", "Two").available);
    CHECK_FALSE (copy (away.groups[1], "Kick_A.wav", "Two").unavailableReason.empty());
    L.db->exec ("UPDATE libraries SET state = 'online' WHERE name = 'Two'");
    REQUIRE (svc::reviewDuplicates (*L.db).groups[1].copies[1].available);

    L.db->prepare ("UPDATE sample_files SET status = 'missing' WHERE id = ?").bind (1, L.id ("One", "Bass/Bass_F copy.wav")).exec();
    const auto gone = svc::reviewDuplicates (*L.db);
    CHECK (gone.identicalGroups == 1);                      // one file left with those bytes: no longer a group
    CHECK (gone.sameAudioFiles == 2);

    sv::library::setLibraryEnabled (*L.db, L.idTwo, false);
    const auto off = svc::reviewDuplicates (*L.db);
    CHECK (off.identicalGroups == 0);
    CHECK (off.sameAudioGroups == 0);
}

TEST_CASE ("duplicate review: your note about which file to keep changes nothing else and is remembered", "[similarity][integration][service][review]")
{
    TwoLibraries L;
    const auto one = hashAll (L.one), two = hashAll (L.two);
    auto rows = [&]
    {
        std::string all;
        auto q = L.db->prepare ("SELECT id, rel_path, status, hex(content_hash), hex(audio_hash) FROM sample_files ORDER BY id");
        while (q.step()) for (int c = 0; c < 5; ++c) all += q.text (c) + "\x1f";
        return all;
    };
    const auto samples = rows();
    const auto groups = svc::reviewDuplicates (*L.db).groups;
    const auto &kick = groups[1], &audio = groups[2];
    const auto a = copy (kick, "Kick_A.wav", "One").sampleId, b = copy (kick, "BD final 02.wav", "Two").sampleId;
    auto chosen = [&] (std::size_t g)
    {
        std::vector<std::int64_t> out;
        auto fresh = sv::db::openLibraryDatabase (L.dbFile);   // as after a restart
        const auto again = svc::reviewDuplicates (*fresh);
        for (const auto& c : again.groups.at (g).copies) if (c.chosen) out.push_back (c.sampleId);
        return out;
    };
    REQUIRE (svc::chooseToKeep (*L.db, kick.kind, kick.key, a).ok());
    CHECK (chosen (1) == std::vector<std::int64_t> { a });
    REQUIRE (svc::chooseToKeep (*L.db, kick.kind, kick.key, b).ok());
    CHECK (chosen (1) == std::vector<std::int64_t> { b });      // one per group
    CHECK (chosen (2).empty());                                  // the classes are apart: another group, another note
    REQUIRE (svc::chooseToKeep (*L.db, kick.kind, kick.key, std::nullopt).ok());
    CHECK (chosen (1).empty());

    // refused: a file of another group, and any class that is not certain
    const auto wrong = svc::chooseToKeep (*L.db, kick.kind, kick.key, audio.copies.front().sampleId);
    REQUIRE_FALSE (wrong.ok());
    CHECK (wrong.error().code == "not_in_group");
    CHECK (svc::chooseToKeep (*L.db, Classification::nearDuplicate, kick.key, a).error().code == "not_a_class");

    CHECK (rows() == samples);
    CHECK (hashAll (L.one) == one);
    CHECK (hashAll (L.two) == two);
}

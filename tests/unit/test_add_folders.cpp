// D-59, section 3: several folders added as libraries at once, below the window. Every folder gets one result; no
// file is indexed twice; nothing of an existing library is lost; the folders are only read.
#include "TestSupport.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/library/AddFolders.h"
#include "sv/library/Library.h"

#include <catch2/catch_test_macros.hpp>
#include <iterator>
#include <set>
#if ! defined(_WIN32)
 #include <unistd.h>
#endif

using namespace svtest;
namespace lib = sv::library;
using Outcome = lib::FolderOutcome;

namespace {

std::map<std::string, std::string> hashes (const fs::path& root)
{
    std::map<std::string, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator (root))
    {
        if (! e.is_regular_file()) continue;
        std::ifstream f (e.path(), std::ios::binary);
        out[sv::pathToUtf8 (e.path())] = sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()));
    }
    return out;
}

struct Disk
{
    TempDir dir;
    fs::path root = dir.path / "Disk", dbFile = dir.path / "library.sqlite";
    std::unique_ptr<sv::db::Database> db;
    Disk()
    {
        for (const char* f : { "Drums/Kicks/Kick.wav", "Drums/Kicks/Deep/Deeper/Sub.wav", "Drums/Snares/Snare.wav", "Breaks/Amen.wav", "Bass/Reese.wav" }) add (f);
        db = sv::db::openLibraryDatabase (dbFile);
    }
    void add (const std::string& rel) { writeWav (root / rel, sine (100 + 37 * (double) count++, 0.5, 0.1, 44100), 44100, 1); }
    void scan() { lib::Scanner s (dbFile, {}); s.start(); s.wait(); INFO (s.lastError()); CHECK (s.lastError().empty()); }
    std::int64_t number (const std::string& sql) { return db->scalarInt (sql); }
    /** Every indexed file by its real place on the disk: how many rows, and how many files. */
    std::pair<std::size_t, std::size_t> indexed()
    {
        std::multiset<std::string> rows;
        std::map<std::int64_t, fs::path> roots;
        for (const auto& l : lib::listLibraries (*db)) roots[l.id] = l.root;
        auto st = db->prepare ("SELECT library_id, rel_path FROM sample_files");
        while (st.step()) rows.insert (sv::pathToUtf8 (fs::canonical (roots[st.int64 (0)] / sv::utf8ToPath (st.text (1)))));
        return { rows.size(), std::set<std::string> (rows.begin(), rows.end()).size() };
    }
    int count = 0;
};

std::string codes (const std::vector<lib::FolderResult>& r)
{
    std::string s;
    for (const auto& f : r) s += (s.empty() ? "" : " ") + std::string (lib::folderOutcomeCode (f.outcome));
    return s;
}
std::string told (const std::vector<lib::FolderResult>& r)
{
    std::string s;
    for (const auto& f : r) s += sv::pathToUtf8 (f.given) + ": " + lib::folderOutcomeCode (f.outcome) + " " + f.library + " | " + f.reason + "\n";
    return s;
}

} // namespace

TEST_CASE ("D-59 folders: several at once, each a library, scanned together with their subfolders; the folders are only read", "[library][addfolders]")
{
    Disk d;
    const auto before = hashes (d.root);
    const std::vector<fs::path> given { d.root / "Drums", d.root / "Breaks" / "", d.root / "Bass" };
    const auto planned = lib::checkFolders (*d.db, given);
    CHECK (codes (planned) == "added added added");
    CHECK (d.number ("SELECT count(*) FROM libraries") == 0);           // checked only
    const auto r = lib::addFolders (*d.db, given, "mixed");
    INFO (told (r));
    CHECK (codes (r) == "added added added");
    for (std::size_t i = 0; i < r.size(); ++i) { CHECK (r[i].given == given[i]); CHECK (r[i].libraryId > 0); CHECK (r[i].reason.empty()); }
    CHECK (r[1].library == "Breaks");
    CHECK (d.number ("SELECT count(*) FROM libraries WHERE purpose = 'mixed'") == 3);
    d.scan();
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 5, 5 });
    CHECK (d.number ("SELECT count(*) FROM sample_files WHERE rel_path = 'Kicks/Deep/Deeper/Sub.wav'") == 1);
    CHECK (hashes (d.root) == before);                                  // same files, same bytes, none copied beside them
    CHECK (lib::addFolders (*d.db, {}).empty());
    CHECK_THROWS (lib::addFolders (*d.db, { d.root }, "music"));
}

TEST_CASE ("D-59 folders: a folder given with one that holds it, in either order, or given twice, is added once", "[library][addfolders]")
{
    Disk d;
    const auto r = lib::addFolders (*d.db, { d.root / "Drums" / "Kicks" / "Deep", d.root / "Drums", d.root / "Drums" / "Kicks", d.root / "Drums", d.root / "Breaks" });
    INFO (told (r));
    CHECK (codes (r) == "inside_library added inside_library already_there added");
    for (const std::size_t i : { 0u, 2u, 3u }) { CHECK (r[i].libraryId == r[1].libraryId); CHECK (r[i].library == "Drums"); CHECK_FALSE (r[i].reason.empty()); }
    CHECK (d.number ("SELECT count(*) FROM libraries") == 2);
    d.scan();
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 4, 4 });
}

TEST_CASE ("D-59 folders: against registered libraries: the same, inside and around are named with the library; everything the library has stays", "[library][addfolders]")
{
    Disk d;
    const auto drums = lib::registerLibrary (*d.db, d.root / "Drums", "My Drums");
    d.scan();
    d.db->exec ("INSERT OR REPLACE INTO sample_user (sample_id, rating, favourite, notes, updated_at) SELECT id, 4, 1, 'mine', 'now' FROM sample_files WHERE filename = 'Kick.wav'");
    auto state = [&]
    {
        std::string s;
        for (const char* sql : { "SELECT group_concat (id || uuid || name || root_rel_path || purpose || enabled || added_at) FROM libraries WHERE name = 'My Drums'",
                                 "SELECT group_concat (id || rel_path || status || hex (audio_hash)) FROM (SELECT * FROM sample_files WHERE library_id = 1 ORDER BY id)",
                                 "SELECT group_concat (sample_id || rating || favourite || notes) FROM sample_user",
                                 "SELECT count(*) || ' ' || total (loudness_max_momentary) FROM sample_features WHERE sample_id IN (SELECT id FROM sample_files WHERE library_id = 1)" })
            s += d.db->scalarText (sql) + "\n";
        return s;
    };
    REQUIRE (drums == 1);
    const auto before = state();
    CHECK (before.find ("41mine") != std::string::npos);
    const auto r = lib::addFolders (*d.db, { d.root / "Drums", d.root / "Drums" / "Kicks", d.root, d.root / "Breaks" });
    INFO (told (r));
    CHECK (codes (r) == "already_there inside_library contains_library added");
    for (const std::size_t i : { 0u, 1u, 2u }) { CHECK (r[i].libraryId == drums); CHECK (r[i].library == "My Drums"); CHECK (r[i].reason.find ("My Drums") != std::string::npos); }
    CHECK (state() == before);
    d.scan();
    CHECK (state() == before);
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 4, 4 });
    // Beside a library whose name begins the same way: not inside it.
    d.add ("Drums 2/Hat.wav");
    CHECK (codes (lib::addFolders (*d.db, { d.root / "Drums 2" })) == "added");
}

#if ! defined(_WIN32)
TEST_CASE ("D-59 folders: the same folder through a link is the same folder; one that a library already finds through its own link is not added again", "[library][addfolders][links]")
{
    Disk d;
    fs::create_directory_symlink (d.root / "Drums", d.dir.path / "Link to Drums");
    fs::create_directory_symlink (d.root / "Nowhere", d.dir.path / "Broken");
    lib::registerLibrary (*d.db, d.root / "Drums");
    const auto r = lib::addFolders (*d.db, { d.dir.path / "Link to Drums", d.dir.path / "Link to Drums" / "Kicks", d.dir.path / "Broken" });
    INFO (told (r));
    CHECK (codes (r) == "already_there inside_library refused");
    CHECK (r[0].folder == fs::canonical (d.root / "Drums"));
    // By identity, where the spelling says nothing (what another letter case is on a disk that ignores case).
    CHECK (lib::folderPlace (d.dir.path / "Link to Drums", d.root / "Drums") == lib::FolderPlace::same);
    CHECK (lib::folderPlace (d.dir.path / "Link to Drums" / "Kicks", d.root / "Drums") == lib::FolderPlace::inside);
    CHECK (lib::folderPlace (d.root / "Drums", d.dir.path / "Link to Drums" / "Kicks") == lib::FolderPlace::contains);
    CHECK (lib::folderPlace (d.root / "Drums", d.root / "Breaks") == lib::FolderPlace::apart);

    // The library follows a link of its own to Breaks: those files are indexed through it.
    fs::create_directory_symlink (d.root / "Breaks", d.root / "Drums" / "Breaks link");
    d.scan();
    REQUIRE (d.number ("SELECT count(*) FROM library_links WHERE kind = 'folder_link'") == 1);
    const auto again = lib::addFolders (*d.db, { d.root / "Breaks", d.root / "Bass" });
    INFO (told (again));
    CHECK (codes (again) == "inside_library added");
    CHECK (again[0].reason.find ("Breaks link") != std::string::npos);
    d.scan();
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 5, 5 });
}

TEST_CASE ("D-59 folders: a folder that cannot be read is refused with the system's reason, and the others are added", "[library][addfolders][unreadable]")
{
    Disk d;
    const auto shut = d.root / "Bass";
    fs::permissions (shut, fs::perms::none);
    const bool root = ::geteuid() == 0;
    if (root) REQUIRE (::seteuid (65534) == 0);                         // root reads everything: checked as nobody
    const auto r = lib::checkFolders (*d.db, { shut, d.root / "Breaks" });
    if (root) REQUIRE (::seteuid (0) == 0);
    fs::permissions (shut, fs::perms::owner_all);
    INFO (told (r));
    CHECK (codes (r) == "refused added");
    CHECK (r[0].reason.find ("cannot be read") != std::string::npos);
}
#endif

TEST_CASE ("D-59 folders: another letter case is the same folder exactly where the disk says so", "[library][addfolders][case][print-on-pass]")
{
    Disk d;
    lib::registerLibrary (*d.db, d.root / "Drums");
    const bool ignoresCase = fs::exists (d.root / "dRUMS");
    WARN ("this disk " << (ignoresCase ? "ignores" : "distinguishes") << " letter case");
    if (! ignoresCase) d.add ("dRUMS/Other.wav");                      // here it is a folder of its own
    const auto r = lib::addFolders (*d.db, { d.root / "dRUMS", d.root / "bREAKS", d.root / "Breaks" });
    INFO (told (r));
    CHECK (codes (r) == (ignoresCase ? "already_there added already_there" : "added refused added"));
    d.scan();
    const auto [rows, files] = d.indexed();
    CHECK (rows == files);
}

TEST_CASE ("D-59 folders: Finder aliases: to a folder it is that folder; to a file, or to nothing, it is refused", "[library][addfolders][aliases]")
{
    Disk d;
    TestAliases aliases;
    REQUIRE (aliases.make (d.root / "Drums", d.dir.path / "Drums alias"));
    REQUIRE (aliases.make (d.root / "Breaks", d.dir.path / "Breaks alias"));
    REQUIRE (aliases.make (d.root / "Bass" / "Reese.wav", d.dir.path / "Reese alias"));
    d.add ("Gone/x.wav");
    REQUIRE (aliases.make (d.root / "Gone", d.dir.path / "Gone alias"));
    fs::remove_all (d.root / "Gone");
    lib::registerLibrary (*d.db, d.root / "Drums");
    const auto r = lib::addFolders (*d.db, { d.dir.path / "Drums alias", d.dir.path / "Breaks alias", d.root / "Breaks", d.dir.path / "Reese alias", d.dir.path / "Gone alias" });
    INFO (told (r));
    CHECK (codes (r) == "already_there added already_there refused refused");
    CHECK (r[1].library == "Breaks");
    CHECK (r[1].libraryId == r[2].libraryId);
}

TEST_CASE ("D-59 folders: a file among the folders, one that is not there, and a library whose folder is away", "[library][addfolders]")
{
    Disk d;
    const auto away = lib::registerLibrary (*d.db, d.root / "Bass", "Bass drive");
    d.scan();
    fs::rename (d.root / "Bass", d.root / "Unplugged");
    const auto r = lib::addFolders (*d.db, { d.root / "Breaks" / "Amen.wav", d.root / "Never there", d.root / "Bass", fs::path(), d.root / "Breaks" });
    INFO (told (r));
    CHECK (codes (r) == "refused refused already_there refused added");
    CHECK (r[0].reason.find ("file") != std::string::npos);
    CHECK (r[1].reason.find ("not there") != std::string::npos);
    CHECK (r[2].libraryId == away);
    CHECK (d.number ("SELECT count(*) FROM sample_files WHERE library_id = " + std::to_string (away)) == 1);
    // A folder that would hold it when it comes back is not added either.
    CHECK (codes (lib::checkFolders (*d.db, { d.root })) == "contains_library");
}

TEST_CASE ("D-59 folders: one scan for all of them says how far it is, can be cancelled, and the next one finishes without a file twice", "[library][addfolders][scan]")
{
    Disk d;
    for (int i = 0; i < 40; ++i) d.add ((i % 2 ? "Drums/More/" : "Breaks/More/") + std::to_string (i) + ".wav");
    REQUIRE (codes (lib::addFolders (*d.db, { d.root / "Drums", d.root / "Breaks" })) == "added added");
    lib::Scanner* running = nullptr;
    int found = 0;
    lib::ScanOptions o;
    o.onFileFoundForTests = [&] { if (++found == 5) running->cancel(); };
    {
        lib::Scanner s (d.dbFile, o);
        running = &s;
        s.start (0);
        s.wait();
        CHECK (s.progress().state.load() == 5);                         // cancelled
        CHECK (s.progress().discovered.load() < 44);
        CHECK (s.lastError().empty());
    }
    CHECK (d.number ("SELECT count(*) FROM libraries") == 2);           // still registered
    CHECK (d.number ("SELECT count(*) FROM sample_files WHERE status = 'missing'") == 0);
    {
        lib::Scanner s (d.dbFile, {});
        s.start (0);
        s.wait();
        CHECK (s.progress().discovered.load() == 44);                   // counted over both libraries
        CHECK (s.progress().analysed.load() == 44);
    }
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 44, 44 });
}

#if ! defined(_WIN32)
TEST_CASE ("D-59 folders, LIMITATION as it is today: a link inside a new folder that leads into a registered library indexes those files a second time, as exact duplicates",
           "[library][addfolders][links][limitation]")
{
    Disk d;
    lib::registerLibrary (*d.db, d.root / "Breaks");
    d.scan();
    const auto first = d.number ("SELECT id FROM sample_files WHERE filename = 'Amen.wav'");
    fs::create_directory_symlink (d.root / "Breaks", d.root / "Bass" / "My breaks");
    CHECK (codes (lib::addFolders (*d.db, { d.root / "Bass" })) == "added");       // the link is not looked for
    d.scan();
    CHECK (d.indexed() == std::pair<std::size_t, std::size_t> { 3, 2 });           // three entries for two files
    CHECK (d.number ("SELECT count(*) FROM sample_files WHERE rel_path = 'My breaks/Amen.wav' AND status = 'analysed'") == 1);
    CHECK (d.number ("SELECT count(DISTINCT content_hash) FROM sample_files WHERE filename = 'Amen.wav'") == 1);
    const auto health = lib::healthReport (*d.db);                                 // both are shown, as one duplicate group
    CHECK (health.duplicateGroups == 1);
    CHECK (health.duplicateFiles == 2);
    CHECK (d.number ("SELECT id FROM sample_files WHERE library_id = 1") == first);  // the first entry is untouched
}
#endif

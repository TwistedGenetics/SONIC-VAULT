// Uncompressed folder export (architecture §7): atomic staging and rename, per-item failures, injected
// destination failures, replace only with a fresh confirmation, the library guard. Every test compares
// the fixture library byte for byte before and after (sources are read-only).
#include "ExportTestSupport.h"
#include "SourceGuard.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#ifndef _WIN32
  #include <unistd.h>
#endif

using namespace svtest::exp;

namespace {

struct Library
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root, drums, bass;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes

    Library()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Test Pack", {}, NodeKind::packProject);
        drums = tree.add ("Drums", root);
        bass = tree.add ("B\xC3\xA4sse", root);   // "Bässe": non-ASCII folder
        tree.addItem (drums, cat.add (makeOriginal (1, lib / "drums" / "kick.wav", svtest::sine (55, 0.8, 0.25, 44100), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (2, lib / "drums" / "snare.wav", svtest::noise (0.5, 0.2, 44100, 7), 44100, 1, 24)));
        tree.addItem (bass, cat.add (makeOriginal (3, lib / "bass" / "sub.wav", svtest::sine (41.2, 0.7, 0.5, 48000, 2), 48000, 2)));
        before = snapshot (lib); sources.emplace (lib);
    }

    ExportPlan plan (ExportSettings s = {})
    {
        if (s.pack.name.empty()) s.pack.name = "Test Pack";
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        REQUIRE_FALSE (p->hasErrors());
        return *p;
    }

    ExportRequest request (TargetKind kind = TargetKind::folder) const
    {
        ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard.libraryRoots = { lib };
        r.jobId = "0190c2a1-7e00-7000-8000-000000000001";
        r.createdAt = "2026-12-01T12:00:00.000Z";
        r.appVersion = "test";
        r.chunkBytes = 4096;   // several chunks per file
        return r;
    }

    void checkSourcesUnchanged() const { CHECK (snapshot (lib) == before); }
};

void checkNothingWritten (const fs::path& out)
{
    CHECK (listNames (out).empty());   // no target, no staging, no replaced folder
}

} // namespace

TEST_CASE ("folder export: writes the plan atomically with a manifest", "[export][folder]")
{
    Library L;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = L.plan();
    const auto rep = runExport (plan, L.request(), *fsys, src);
    INFO (rep.destinationError.message);
    REQUIRE (rep.state == JobState::completed);
    CHECK (listNames (L.out) == std::vector<std::string> { "Test Pack" });
    const auto target = L.out / "Test Pack";
    CHECK (rep.target == target);
    CHECK (readBytes (target / "Drums" / "kick.wav") == readBytes (L.lib / "drums" / "kick.wav"));
    CHECK (readBytes (target / "Drums" / "snare.wav") == readBytes (L.lib / "drums" / "snare.wav"));
    CHECK (readBytes (target / sv::utf8ToPath ("B\xC3\xA4sse") / "sub.wav") == readBytes (L.lib / "bass" / "sub.wav"));
    CHECK (rep.count (ItemState::done) == 3);

    const auto manifestText = readBytes (target / manifestFileName);
    CHECK (manifestText == rep.manifestJson);
    auto m = sv::json::parse (manifestText);
    REQUIRE (m.has_value());
    CHECK ((*m)["format"].asString() == "export-manifest/1.1");
    CHECK ((*m)["root"].asString() == "Test Pack");
    REQUIRE ((*m)["items"].items().size() == 3);
    for (const auto& it : (*m)["items"].items())
    {
        CHECK (it["state"].asString() == "done");
        CHECK (it["output_sha256"].asString().size() == 64);
        // Bare hex in the manifest; hash text inside the module (C1).
        CHECK (sv::contracts::hashText (it["source_content_hash"].asString()) == L.cat.at ({ ItemRef::Kind::sample, (std::int64_t) it["item_id"].asNumber() }).sourceContentHash);
        CHECK ((std::uint64_t) it["output_bytes"].asNumber() == fs::file_size (target / sv::utf8ToPath (it["path"].asString())));
    }
    CHECK ((*m)["summary"]["done"].asNumber() == 3);
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: the report gives the target as the user gave it, not resolved", "[export][folder][paths]")
{
#ifdef _WIN32
    SKIP ("needs a directory link; on Windows CI the 8.3 short temp path is the same case (covered by the test above)");
#else
    // As macOS's /var -> /private/var (and Windows' RUNNER~1 short names): the destination is reached
    // through a link. The report and the files use the path as given; only the safety checks resolve it.
    Library L;
    fs::create_directories (L.tmp.path / "real");
    fs::create_directory_symlink (L.tmp.path / "real", L.tmp.path / "alias");
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    auto req = L.request();
    req.destinationParent = L.tmp.path / "alias";
    const auto rep = runExport (L.plan(), req, *fsys, src);
    REQUIRE (rep.state == JobState::completed);
    CHECK (rep.target == L.tmp.path / "alias" / "Test Pack");
    CHECK (fs::exists (L.tmp.path / "real" / "Test Pack" / "Drums" / "kick.wav"));
    const auto pf = preflight (L.plan(), req.destinationParent, TargetKind::folder, req.guard, *fsys);
    CHECK (pf.target == L.tmp.path / "alias" / "Test Pack");
    L.checkSourcesUnchanged();
#endif
}

TEST_CASE ("folder export: the same inputs give identical output", "[export][folder]")
{
    Library L;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = L.plan();
    auto r1 = L.request();
    auto r2 = L.request();
    fs::create_directories (L.out / "a");
    fs::create_directories (L.out / "b");
    r1.destinationParent = L.out / "a";
    r2.destinationParent = L.out / "b";
    REQUIRE (runExport (plan, r1, *fsys, src).state == JobState::completed);
    REQUIRE (runExport (plan, r2, *fsys, src).state == JobState::completed);
    CHECK (snapshot (L.out / "a") == snapshot (L.out / "b"));
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: an existing target is never overwritten without a fresh confirmation", "[export][folder]")
{
    Library L;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = L.plan();
    const auto target = L.out / "Test Pack";
    fs::create_directories (target);
    svtest::writeWav (target / "mine.wav", svtest::sine (440, 0.1, 0.01, 44100), 44100, 1);
    const auto mine = readBytes (target / "mine.wav");

    SECTION ("no confirmation: refused, untouched")
    {
        const auto rep = runExport (plan, L.request(), *fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::destinationExists);
        CHECK (readBytes (target / "mine.wav") == mine);
        CHECK (listNames (L.out) == std::vector<std::string> { "Test Pack" });
        CHECK (rep.count (ItemState::done) == 0);
    }
    SECTION ("confirmation for the listing the user saw: replaced")
    {
        const auto pf = preflight (plan, L.out, TargetKind::folder, L.request().guard, *fsys);
        CHECK (pf.status.code == errc::destinationExists);
        CHECK (pf.targetExists);
        auto req = L.request();
        req.replace = confirmReplace (pf);
        const auto rep = runExport (plan, req, *fsys, src);
        REQUIRE (rep.state == JobState::completed);
        CHECK_FALSE (fs::exists (target / "mine.wav"));
        CHECK (fs::exists (target / "Drums" / "kick.wav"));
        CHECK (listNames (L.out) == std::vector<std::string> { "Test Pack" });   // replaced folder removed
        CHECK (rep.leftover.empty());
    }
    SECTION ("the target changed after confirming: refused, untouched")
    {
        const auto pf = preflight (plan, L.out, TargetKind::folder, L.request().guard, *fsys);
        auto req = L.request();
        req.replace = confirmReplace (pf);
        svtest::writeWav (target / "new since.wav", svtest::sine (220, 0.1, 0.01, 44100), 44100, 1);
        const auto rep = runExport (plan, req, *fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::confirmationStale);
        CHECK (readBytes (target / "mine.wav") == mine);
        CHECK (fs::exists (target / "new since.wav"));
        CHECK (listNames (L.out) == std::vector<std::string> { "Test Pack" });
    }
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: never inside a registered library, and no library inside the target", "[export][folder][guard]")
{
    Library L;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = L.plan();

    SECTION ("destination inside the library")
    {
        auto req = L.request();
        req.destinationParent = L.lib / "drums";
        const auto rep = runExport (plan, req, *fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::destinationInsideLibrary);
    }
    SECTION ("destination inside the library, spelled with other case")
    {
        auto req = L.request();
        fs::create_directories (L.out / "LIB");
        req.guard.libraryRoots = { L.out / "LIB" };
        // On a case-sensitive test file system "lib" is another folder; the guard still refuses it,
        // because the comparison is case-insensitive on purpose (macOS default volumes).
        fs::create_directories (L.out / "lib");
        req.destinationParent = L.out / "lib";
        const auto rep = runExport (plan, req, *fsys, src);
        CHECK (rep.destinationError.code == errc::destinationInsideLibrary);
        CHECK (listNames (L.out / "lib").empty());
    }
    SECTION ("a library inside the target")
    {
        auto req = L.request();
        req.guard.libraryRoots.push_back (L.out / "Test Pack" / "nested library");
        const auto rep = runExport (plan, req, *fsys, src);
        CHECK (rep.destinationError.code == errc::libraryInsideDestination);
        checkNothingWritten (L.out);
    }
#ifndef _WIN32
    SECTION ("a symbolic link into the library is resolved")
    {
        fs::create_directory_symlink (L.lib / "bass", L.out / "link");
        auto req = L.request();
        req.destinationParent = L.out / "link";
        const auto rep = runExport (plan, req, *fsys, src);
        CHECK (rep.destinationError.code == errc::destinationInsideLibrary);
        fs::remove (L.out / "link");
    }
#endif
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: per-item failures are recorded and the job continues", "[export][folder]")
{
    Library L;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    // A missing source (the catalogue points at a file that is not there; nothing is deleted), a changed
    // source (the pinned hash does not match) and a virtual sample (no renderer yet).
    L.cat.at ({ ItemRef::Kind::sample, 1 }).sourcePath = L.lib / "drums" / "not-there.wav";
    L.cat.at ({ ItemRef::Kind::sample, 2 }).sourceContentHash = sv::contracts::hashText (std::string (32, '0'));
    L.tree.addItem (L.bass, L.cat.add (makeVirtual (10, "Reese", L.cat.at ({ ItemRef::Kind::sample, 3 }))));
    const auto plan = L.plan();
    const auto rep = runExport (plan, L.request(), *fsys, src);
    REQUIRE (rep.state == JobState::completedWithErrors);
    CHECK (rep.items[0].state == ItemState::failed);
    CHECK (rep.items[0].code == errc::sourceMissing);
    CHECK (rep.items[1].state == ItemState::failed);
    CHECK (rep.items[1].code == errc::sourceChanged);
    CHECK (rep.items[2].state == ItemState::done);
    CHECK (rep.items[3].state == ItemState::failed);
    CHECK (rep.items[3].code == errc::renderUnavailable);
    const auto target = L.out / "Test Pack";
    CHECK_FALSE (fs::exists (target / "Drums" / "kick.wav"));
    CHECK_FALSE (fs::exists (target / "Drums" / "snare.wav"));   // partial copy removed
    CHECK (fs::exists (target / sv::utf8ToPath ("B\xC3\xA4sse") / "sub.wav"));
    auto m = sv::json::parse (readBytes (target / manifestFileName));
    REQUIRE (m.has_value());
    CHECK ((*m)["items"].items()[1]["error"].asString() == "source_changed");
    CHECK ((*m)["summary"]["failed"].asNumber() == 3);
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: destination failures leave nothing behind", "[export][folder][faults]")
{
    Library L;
    const auto plan = L.plan();
    FaultFs fsys;
    CopyItemSource src (fsys);

    SECTION ("disk full in the middle of a file")
    {
        fsys.faults().diskFullAfterBytes = 30000;
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::diskFull);
        CHECK (fsys.written() == 30000);
        for (const auto& o : rep.items) CHECK (o.state == ItemState::cancelled);
    }
    SECTION ("disk full while writing the manifest")
    {
        std::uint64_t total = 0;
        for (const auto& p : plan.items) total += p.info.bytes;
        fsys.faults().diskFullAfterBytes = total + 10;
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::diskFull);
    }
    SECTION ("permission denied creating a file")
    {
        fsys.faults().denyCreateContaining = "snare";
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::permissionDenied);
    }
    SECTION ("permission denied creating the staging folder")
    {
        fsys.faults().denyCreateContaining = ".sv-export-";
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::permissionDenied);
    }
    SECTION ("the final rename fails")
    {
        fsys.faults().failFinalRename = true;
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::ioError);
    }
    SECTION ("fsync fails")
    {
        fsys.faults().failSync = true;
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.state == JobState::failed);
    }
    SECTION ("not enough free space is caught before writing")
    {
        fsys.faults().freeSpace = 1000;
        const auto rep = runExport (plan, L.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::notEnoughSpace);
        CHECK (fsys.written() == 0);
    }
    SECTION ("cancelled after the first file")
    {
        CancelToken cancel;
        int created = 0;
        fsys.faults().onCreateFile = [&] (const fs::path&) { if (++created == 2) cancel.cancel(); };
        auto req = L.request();
        req.cancel = &cancel;
        const auto rep = runExport (plan, req, fsys, src);
        CHECK (rep.state == JobState::cancelled);
    }
    checkNothingWritten (L.out);
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: a staging folder that cannot be removed is reported", "[export][folder][faults]")
{
    Library L;
    const auto plan = L.plan();
    FaultFs fsys;
    CopyItemSource src (fsys);
    fsys.faults().diskFullAfterBytes = 1000;
    fsys.faults().failRemove = true;
    const auto rep = runExport (plan, L.request(), fsys, src);
    CHECK (rep.destinationError.code == errc::diskFull);
    REQUIRE_FALSE (rep.leftover.empty());
    CHECK (fs::exists (rep.leftover));
    CHECK (sv::pathToUtf8 (rep.leftover.filename()).find (".sv-export-") != std::string::npos);
    CHECK_FALSE (fs::exists (L.out / "Test Pack"));
    fs::remove_all (rep.leftover);
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: a plan with errors is refused before anything is written", "[export][folder]")
{
    Library L;
    ExportSettings s;
    s.pack.name = "Test Pack";
    s.strictTemplate = true;
    s.fileTemplate = "{key}_{name}";
    auto plan = planExport (L.tree, L.cat, L.root, s);
    REQUIRE (plan.ok());
    REQUIRE (plan->hasErrors());
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto rep = runExport (*plan, L.request(), *fsys, src);
    CHECK (rep.destinationError.code == errc::invalidPlan);
    checkNothingWritten (L.out);
    L.checkSourcesUnchanged();
}

TEST_CASE ("folder export: a real read-only destination is refused", "[export][folder][faults]")
{
#ifdef _WIN32
    SKIP ("POSIX permissions only");
#else
    if (::geteuid() == 0) SKIP ("running as root: chmod does not deny writes, so this case is covered only by injection");
    Library L;
    const auto plan = L.plan();
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    fs::permissions (L.out, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace);
    const auto rep = runExport (plan, L.request(), *fsys, src);
    fs::permissions (L.out, fs::perms::owner_all, fs::perm_options::replace);
    CHECK (rep.destinationError.code == errc::permissionDenied);
    checkNothingWritten (L.out);
    L.checkSourcesUnchanged();
#endif
}

TEST_CASE ("an export cancelled part-way leaves nothing behind, folder and ZIP", "[export][folder][zip][cancel]")
{
    // Review 02 (F-7, interrupted exports): the user's cancel arrives while files are being written. The
    // job ends cancelled, nothing appears at the target, the staging folder is removed and no source is
    // touched. (An interruption the process does not survive is the start-up cleanup test in
    // test_staging.cpp.)
    Library L;
    const auto plan = L.plan();
    for (auto kind : { TargetKind::folder, TargetKind::zip })
    {
        sv::contracts::CancelToken token;
        FaultFs fsys;
        // Cancels as the second item is opened: the first item is written, the second is in progress.
        class CancellingSource final : public ItemSource
        {
        public:
            CancellingSource (ExportFs& efs, sv::contracts::CancelToken& t) : inner_ (efs), token_ (t) {}
            sv::Result<std::unique_ptr<InputFile>> open (const PlannedItem& p) override
            {
                if (++opens_ == 2) token_.cancel();
                return inner_.open (p);
            }
        private:
            CopyItemSource inner_;
            sv::contracts::CancelToken& token_;
            int opens_ = 0;
        } src (fsys, token);
        auto req = L.request (kind);
        req.cancel = &token;
        const auto rep = runExport (plan, req, fsys, src);
        INFO ((kind == TargetKind::zip ? "zip: " : "folder: ") + rep.destinationError.code + ": " + rep.destinationError.message);
        CHECK (rep.state == JobState::cancelled);
        CHECK (rep.destinationError.code == errc::cancelled);
        CHECK (rep.count (ItemState::done) == 0);
        CHECK (rep.leftover.empty());
        checkNothingWritten (L.out);
    }
    L.checkSourcesUnchanged();
}

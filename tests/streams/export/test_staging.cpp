// Staging folders with markers, start-up cleanup of leftovers, the manifest beside the pack, and the
// replace path's safety when the commit fails (architecture §7.2, §7.3, §7.5).
#include "ExportTestSupport.h"
#include "SourceGuard.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace svtest::exp;

namespace {

const std::string jobA = "0190c2a1-7e00-7000-8000-0000000000c1";
const std::string jobB = "0190c2a1-7e00-7000-8000-0000000000c2";

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Stage Pack", {}, NodeKind::packProject);
        tree.addItem (root, cat.add (makeOriginal (1, lib / "a.wav", svtest::sine (100, 0.5, 0.2, 44100), 44100, 1)));
        tree.addItem (root, cat.add (makeOriginal (2, lib / "b.wav", svtest::sine (200, 0.5, 0.2, 44100), 44100, 1)));
        before = snapshot (lib); sources.emplace (lib);
    }
    ExportPlan plan (ManifestPlacement m = ManifestPlacement::inside)
    {
        ExportSettings s;
        s.pack.name = "Stage Pack";
        s.manifest = m;
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        return *p;
    }
    ExportRequest request (const std::string& job = jobA, TargetKind kind = TargetKind::folder)
    {
        ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard.libraryRoots = { lib };
        r.jobId = job;
        r.createdAt = "2026-12-02T10:00:00.000Z";
        return r;
    }
};

/** Makes a staging leftover the way an interrupted export leaves it: run with injected failures that
 *  also stop the cleanup. */
fs::path leftoverFrom (Fixture& f, const std::string& job, Faults faults)
{
    FaultFs fsys (std::move (faults));
    fsys.faults().failRemove = true;
    CopyItemSource src (fsys);
    const auto rep = runExport (f.plan(), f.request (job), fsys, src);
    REQUIRE (rep.state == JobState::failed);
    REQUIRE_FALSE (rep.leftover.empty());
    return rep.leftover;
}

} // namespace

TEST_CASE ("staging: an interrupted export leaves a marked folder that start-up cleanup removes", "[export][staging]")
{
    Fixture f;
    Faults diskFull;
    diskFull.diskFullAfterBytes = 20000;
    const auto left = leftoverFrom (f, jobA, diskFull);
    CHECK (sv::pathToUtf8 (left.filename()) == ".sv-export-" + jobA);
    auto marker = sv::json::parse (readBytes (left / stagingMarkerName));
    REQUIRE (marker.has_value());
    CHECK ((*marker)["format"].asString() == "sv-export-staging/1");
    CHECK ((*marker)["job_id"].asString() == jobA);
    CHECK ((*marker)["target"].asString() == "Stage Pack");

    // FaultFs with no injected faults: it refuses, as Windows does, to remove a folder holding an open file.
    FaultFs fsys;
    SECTION ("a running job is left alone")
    {
        const auto rep = cleanUpStaging ({ f.out }, { jobA }, { { f.lib } }, fsys);
        CHECK (rep.removed.empty());
        REQUIRE (rep.left.size() == 1);
        CHECK (rep.left[0].second == "the job is running");
        CHECK (fs::exists (left));
    }
    SECTION ("not running: removed")
    {
        const auto rep = cleanUpStaging ({ f.out, f.out }, {}, { { f.lib } }, fsys);
        for (const auto& [path, why] : rep.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
        CHECK (rep.removed == std::vector<fs::path> { left });   // as given, like every path in a report
        CHECK (listNames (f.out).empty());
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("staging: cleanup removes only folders it can prove are its own", "[export][staging][safety]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    // Look-alikes: no marker; a marker naming another job; a marker that is not ours; a file; a link to
    // the library; a name that is not a UUID; and an unrelated user folder.
    const auto noMarker = f.out / (".sv-export-" + jobA);
    fs::create_directories (noMarker / "Stage Pack");
    std::ofstream (noMarker / "Stage Pack" / "user.wav") << "keep";
    const auto otherJob = f.out / (".sv-export-" + jobB);
    fs::create_directories (otherJob);
    std::ofstream (otherJob / stagingMarkerName) << "{\"format\":\"sv-export-staging/1\",\"job_id\":\"" << jobA << "\"}";
    const auto foreign = f.out / ".sv-export-0190c2a1-7e00-7000-8000-0000000000c3";
    fs::create_directories (foreign);
    std::ofstream (foreign / stagingMarkerName) << "{\"format\":\"something-else\"}";
    std::ofstream (f.out / ".sv-export-0190c2a1-7e00-7000-8000-0000000000c4") << "a file";
    const auto notUuid = f.out / ".sv-export-notes";
    fs::create_directories (notUuid);
#ifndef _WIN32
    fs::create_directory_symlink (f.lib, f.out / ".sv-export-0190c2a1-7e00-7000-8000-0000000000c5");
#endif
    fs::create_directories (f.out / "My Pack");
    std::ofstream (f.out / "My Pack" / "mine.wav") << "mine";
    const auto outBefore = snapshot (f.out);

    const auto rep = cleanUpStaging ({ f.out, f.tmp.path / "does-not-exist" }, {}, { { f.lib } }, *fsys);
    CHECK (rep.removed.empty());
    CHECK (snapshot (f.out) == outBefore);
    std::map<std::string, std::string> reasons;
    for (const auto& [path, why] : rep.left) reasons[sv::pathToUtf8 (path.filename())] = why;
    CHECK (reasons[".sv-export-" + jobA] == "no marker file");
    CHECK (reasons[".sv-export-" + jobB] == "the marker does not name this job");
    CHECK (reasons[".sv-export-0190c2a1-7e00-7000-8000-0000000000c3"] == "the marker does not name this job");
    CHECK (reasons[".sv-export-0190c2a1-7e00-7000-8000-0000000000c4"] == "not a staging folder of this app");
    CHECK (reasons[".sv-export-notes"] == "not a staging folder of this app");
#ifndef _WIN32
    CHECK (reasons[".sv-export-0190c2a1-7e00-7000-8000-0000000000c5"] == "a link, not a staging folder");
#endif
    CHECK (reasons["does-not-exist"] == "not a folder");
    CHECK_FALSE (reasons.count ("My Pack"));   // unrelated folders are not even listed

    // A destination inside a library is never cleaned by export.
    const auto inLib = cleanUpStaging ({ f.lib }, {}, { { f.lib } }, *fsys);
    REQUIRE (inLib.left.size() == 1);
    CHECK (inLib.left[0].second.find ("library") != std::string::npos);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("staging: a folder left before its marker was written (empty, or holding only an empty marker) is removed; one that holds anything is left",
           "[export][staging][safety]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    const std::string c1 = "0190c2a1-7e00-7000-8000-0000000000d1", c2 = "0190c2a1-7e00-7000-8000-0000000000d2",
                      c3 = "0190c2a1-7e00-7000-8000-0000000000d3", c4 = "0190c2a1-7e00-7000-8000-0000000000d4",
                      c5 = "0190c2a1-7e00-7000-8000-0000000000d5", c6 = "0190c2a1-7e00-7000-8000-0000000000d6";
    auto dir = [&] (const std::string& id) { const auto p = f.out / (".sv-export-" + id); fs::create_directories (p); return p; };
    const auto empty = dir (c1);                                   // ended before the marker existed
    const auto emptyMarker = dir (c2);                             // ended after the marker was created, before it was written
    { std::ofstream touch (emptyMarker / stagingMarkerName); }
    const auto running = dir (c3);                                 // empty, but its job is running: left alone
    const auto holdsFile = dir (c4);                               // no marker, and something inside: never removed
    std::ofstream (holdsFile / "user.wav") << "keep";
    const auto markerAndMore = dir (c5);                           // an empty marker and something else: never removed
    { std::ofstream touch (markerAndMore / stagingMarkerName); }
    std::ofstream (markerAndMore / "user.wav") << "keep";
    const auto emptyFolderInside = dir (c6);                       // a folder inside is not "nothing": left
    fs::create_directories (emptyFolderInside / "Pack");

    const auto rep = cleanUpStaging ({ f.out }, { c3 }, { { f.lib } }, *fsys);
    std::set<std::string> removed;
    for (const auto& p : rep.removed) removed.insert (sv::pathToUtf8 (p.filename()));
    CHECK (removed == std::set<std::string> { ".sv-export-" + c1, ".sv-export-" + c2 });
    CHECK_FALSE (fs::exists (empty));
    CHECK_FALSE (fs::exists (emptyMarker));
    std::map<std::string, std::string> reasons;
    for (const auto& [path, why] : rep.left) reasons[sv::pathToUtf8 (path.filename())] = why;
    CHECK (reasons[".sv-export-" + c3] == "the job is running");
    CHECK (reasons[".sv-export-" + c4] == "no marker file");
    CHECK (reasons[".sv-export-" + c5] == "the marker does not name this job");
    CHECK (reasons[".sv-export-" + c6] == "no marker file");
    CHECK (fs::exists (running));
    CHECK (readBytes (holdsFile / "user.wav") == "keep");
    CHECK (readBytes (markerAndMore / "user.wav") == "keep");
    CHECK (fs::is_directory (emptyFolderInside / "Pack"));
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("manifest beside the pack", "[export][staging][manifest]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    SECTION ("folder")
    {
        const auto rep = runExport (f.plan (ManifestPlacement::beside), f.request(), *fsys, src);
        REQUIRE (rep.state == JobState::completed);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack", "Stage Pack.sonic-vault-manifest.json" });
        CHECK_FALSE (fs::exists (f.out / "Stage Pack" / manifestFileName));
        CHECK (readBytes (f.out / "Stage Pack.sonic-vault-manifest.json") == rep.manifestJson);
        auto m = sv::json::parse (rep.manifestJson);
        REQUIRE (m.has_value());
        CHECK ((*m)["settings"]["manifest"].asString() == "beside");
    }
    SECTION ("ZIP")
    {
        const auto rep = runExport (f.plan (ManifestPlacement::beside), f.request (jobA, TargetKind::zip), *fsys, src);
        REQUIRE (rep.state == JobState::completed);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack.sonic-vault-manifest.json", "Stage Pack.zip" });
    }
    SECTION ("none: only in the report")
    {
        const auto rep = runExport (f.plan (ManifestPlacement::none), f.request(), *fsys, src);
        REQUIRE (rep.state == JobState::completed);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack" });
        CHECK (listNames (f.out / "Stage Pack") == std::vector<std::string> { "a.wav", "b.wav" });
        CHECK_FALSE (rep.manifestJson.empty());
    }
    SECTION ("an existing manifest beside the target counts as an existing target")
    {
        std::ofstream (f.out / "Stage Pack.sonic-vault-manifest.json") << "old";
        const auto plan = f.plan (ManifestPlacement::beside);
        const auto refused = runExport (plan, f.request(), *fsys, src);
        CHECK (refused.destinationError.code == errc::destinationExists);
        CHECK (readBytes (f.out / "Stage Pack.sonic-vault-manifest.json") == "old");
        const auto pf = preflight (plan, f.out, TargetKind::folder, { { f.lib } }, *fsys);
        auto req = f.request (jobB);
        req.replace = confirmReplace (pf);
        const auto rep = runExport (plan, req, *fsys, src);
        REQUIRE (rep.state == JobState::completed);
        CHECK (readBytes (f.out / "Stage Pack.sonic-vault-manifest.json") == rep.manifestJson);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack", "Stage Pack.sonic-vault-manifest.json" });
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("replace: a failed commit puts the previous export back", "[export][staging][faults]")
{
    Fixture f;
    const auto target = f.out / "Stage Pack";
    fs::create_directories (target);
    std::ofstream (target / "previous.wav") << "the user's previous export";
    const auto previous = snapshot (target);
    const auto plan = f.plan();
    FaultFs fsys;
    CopyItemSource src (fsys);
    const auto pf = preflight (plan, f.out, TargetKind::folder, { { f.lib } }, fsys);
    auto req = f.request();
    req.replace = confirmReplace (pf);

    SECTION ("the new pack cannot be renamed into place: the previous one is restored, staging removed")
    {
        fsys.faults().failFinalRename = true;
        const auto rep = runExport (plan, req, fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (snapshot (target) == previous);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack" });
        CHECK (rep.leftover.empty());
    }
    // D-55 (export-transaction/1): until recovery, the previous export is kept in the staging folder and nothing
    // deletes it; recovery at the next start then puts it back in its place (before D-55 clean-up only left
    // the folder with a message, and the user had to move it back by hand).
    SECTION ("restoring also fails: the staging folder is kept with the previous export in it, and recovery puts it back")
    {
        fsys.faults().failFinalRename = true;
        fsys.faults().failRestore = true;
        const auto rep = runExport (plan, req, fsys, src);
        CHECK (rep.state == JobState::failed);
        REQUIRE_FALSE (rep.leftover.empty());
        CHECK (snapshot (rep.leftover / "replaced" / "Stage Pack") == previous);   // nothing lost
        CHECK_FALSE (fs::exists (target));                                            // and nothing looks like an export
        auto real = makeRealExportFs();
        const auto clean = cleanUpStaging ({ f.out }, {}, { { f.lib } }, *real);
        REQUIRE (clean.recovered.size() == 1);
        CHECK (clean.recovered[0].outcome == StagingRecovery::Outcome::rolledBack);
        CHECK (clean.recovered[0].restored == 1);
        CHECK (clean.left.empty());
        CHECK (snapshot (target) == previous);                                        // the user's previous export, byte for byte
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack" });
    }
    SECTION ("committed, but the replaced copy cannot be removed: cleanup finishes it later")
    {
        fsys.faults().failRemove = true;
        const auto rep = runExport (plan, req, fsys, src);
        REQUIRE (rep.state == JobState::completed);
        REQUIRE_FALSE (rep.leftover.empty());
        CHECK (fs::exists (rep.leftover / "committed"));
        CHECK (fs::exists (target / "a.wav"));
        auto real = makeRealExportFs();
        const auto clean = cleanUpStaging ({ f.out }, {}, { { f.lib } }, *real);
        CHECK (clean.removed.size() == 1);
        CHECK (listNames (f.out) == std::vector<std::string> { "Stage Pack" });
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("the job id must be a UUID (it names the staging folder)", "[export][staging]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    auto req = f.request ("../../escape");
    const auto rep = runExport (f.plan(), req, *fsys, src);
    CHECK (rep.state == JobState::failed);
    CHECK (listNames (f.out).empty());
}

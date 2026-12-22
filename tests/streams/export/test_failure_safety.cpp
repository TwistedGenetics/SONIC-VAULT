// Export failure safety (owner direction D-52: "export failures never leave incomplete or misleadingly successful
// packs"). For every failure point, as a folder, as a ZIP and with the manifest beside the pack:
//  - nothing at the destination looks like a finished pack: no pack folder, no archive, no manifest;
//  - the job is reported as failed or stopped, never completed, with its reason, and no item is reported written;
//  - what could not be removed is the export's own hidden staging folder, with its marker, and start-up clean-up
//    removes it;
//  - a pack some of whose files failed is written only with a manifest that says so, and is reported as such;
//  - the library's files are unchanged (rule 1).
// Failure points: disk full (in a file, and in the manifest), the volume removed, permission denied (a file, the
// staging folder), the final rename, fsync, stopped by the person, a name the destination refuses, a source or
// render that fails (one item, every item), and the process ended in the middle of writing (a separate program).
#include "FailureSafetyFixture.h"
#include "SourceGuard.h"
#include "RunProgram.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <functional>
#include <set>

using namespace svtest::exp;

namespace {

struct Fixture
{
    svtest::TempDir tmp;
    SafetyPack pack;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    explicit Fixture (const std::string& name = safetyPackName) : pack (tmp.path, name) { before = snapshot (pack.lib); sources.emplace (pack.lib); }
    void checkSourcesUnchanged() const { CHECK (snapshot (pack.lib) == before); }
};

/** What at the destination would be taken for a finished export: the pack folder, the archive, or a manifest. */
std::vector<std::string> looksComplete (const fs::path& out)
{
    std::vector<std::string> found;
    for (const auto& name : listNames (out))
        if (name.rfind (stagingPrefix, 0) != 0) found.push_back (name);
    return found;
}

/** A staging folder left behind is the export's own, marked, and names the job. */
void checkLeftoverIsMarkedStaging (const fs::path& out)
{
    for (const auto& name : listNames (out))
    {
        INFO (name);
        REQUIRE (name == std::string (stagingPrefix) + safetyJobId);
        REQUIRE (name[0] == '.');                                  // hidden
        const auto marker = sv::json::parse (readBytes (out / sv::utf8ToPath (name) / stagingMarkerName));
        REQUIRE (marker.has_value());
        CHECK ((*marker)["format"].asString() == stagingMarkerFormat);
        CHECK ((*marker)["job_id"].asString() == safetyJobId);
    }
}

void checkFailedReport (const ExportReport& rep, bool stopped = false)
{
    CHECK (rep.state == (stopped ? JobState::cancelled : JobState::failed));
    CHECK (rep.state != JobState::completed);
    if (! stopped)
    {
        CHECK_FALSE (rep.destinationError.code.empty());            // the reason is given
        CHECK_FALSE (rep.destinationError.message.empty());
    }
    for (const auto& o : rep.items)
    {
        CHECK (o.state != ItemState::done);                        // no item is reported as written
        CHECK (o.outputSha256.empty());
        CHECK (o.outputBytes == 0);
    }
    CHECK (rep.extraFiles.empty());
    CHECK (rep.manifestJson.empty());                              // and no manifest, in the report either
}

struct Variant { const char* name; TargetKind kind; ManifestPlacement manifest; };
const Variant variants[] = {
    { "folder, manifest inside", TargetKind::folder, ManifestPlacement::inside },
    { "folder, manifest beside", TargetKind::folder, ManifestPlacement::beside },
    { "zip, manifest inside", TargetKind::zip, ManifestPlacement::inside },
    { "zip, manifest beside", TargetKind::zip, ManifestPlacement::beside },
};

struct FailurePoint
{
    const char* name;
    std::function<void (Faults&, CancelToken&, const Variant&, std::uint64_t itemBytes)> arrange;
    const char* code;                 // the reason reported
    bool stopped = false;
    bool mayLeaveStaging = false;     // the clean-up itself cannot run (the volume is gone)
};

/** A source that fails for chosen items (a render that fails, a source that cannot be read). */
class FailingSource final : public ItemSource
{
public:
    FailingSource (ExportFs& fs, std::set<std::int64_t> failIds) : copy_ (fs), fail_ (std::move (failIds)) {}
    sv::Result<std::unique_ptr<InputFile>> open (const PlannedItem& p) override
    {
        if (fail_.count (p.info.ref.id)) return fail (errc::renderFailed, "injected: the render of '" + p.info.name + "' failed");
        return copy_.open (p);
    }
private:
    CopyItemSource copy_;
    std::set<std::int64_t> fail_;
};

} // namespace

TEST_CASE ("failure safety: no failure of the destination leaves anything that looks like a finished pack, and every one is reported as failed",
           "[export][safety][faults]")
{
    const std::vector<FailurePoint> points {
        { "disk full in the middle of the first file", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.diskFullAfterBytes = 9000; }, errc::diskFull },
        { "disk full in a later file", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.diskFullAfterBytes = 60000; }, errc::diskFull },
        { "disk full at the end (the last file or the manifest)", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t bytes) { f.diskFullAfterBytes = bytes + 200; }, errc::diskFull },
        { "the volume is removed in the middle of the first file", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.volumeGoneAfterBytes = 9000; }, errc::ioError, false, true },
        { "the volume is removed at the end (the last file or the manifest)", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t bytes) { f.volumeGoneAfterBytes = bytes + 200; }, errc::ioError, false, true },
        { "permission denied for one file (the archive, for a ZIP)", [] (Faults& f, CancelToken&, const Variant& v, std::uint64_t) { f.denyCreateContaining = v.kind == TargetKind::zip ? ".zip" : "snare"; }, errc::permissionDenied },
        { "permission denied for the staging folder", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.denyCreateContaining = stagingPrefix; }, errc::permissionDenied },
        { "the final rename fails", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.failFinalRename = true; }, errc::ioError },
        { "fsync fails", [] (Faults& f, CancelToken&, const Variant&, std::uint64_t) { f.failSync = true; }, errc::ioError },
        { "stopped by the person once the first file is open", [] (Faults& f, CancelToken& c, const Variant&, std::uint64_t) { auto n = std::make_shared<int> (0); f.onCreateFile = [n, &c] (const fs::path&) { if (++*n == 2) c.cancel(); }; },
          errc::cancelled, true },
        { "stopped by the person before anything is written", [] (Faults&, CancelToken& c, const Variant&, std::uint64_t) { c.cancel(); }, errc::cancelled, true },
    };
    for (const auto& v : variants)
        for (const auto& point : points)
        {
            DYNAMIC_SECTION (v.name << ": " << point.name)
            {
                Fixture f;
                auto plan = f.pack.plan (v.manifest);
                REQUIRE (plan.ok());
                Faults faults;
                CancelToken cancel;
                std::uint64_t itemBytes = 0;
                for (const auto& p : plan->items) itemBytes += p.info.bytes;
                point.arrange (faults, cancel, v, itemBytes);
                FaultFs fsys (faults);
                CopyItemSource src (fsys);
                auto req = f.pack.request (v.kind);
                req.cancel = &cancel;
                const auto rep = runExport (*plan, req, fsys, src);
                INFO (jobStateName (rep.state) << "; " << rep.destinationError.code << ": " << rep.destinationError.message);
                checkFailedReport (rep, point.stopped);
                if (! point.stopped) CHECK (rep.destinationError.code == point.code);
                CHECK (looksComplete (f.pack.out).empty());         // no pack, no archive, no manifest
                if (point.mayLeaveStaging)
                {
                    // The clean-up could not run either: what is left is the hidden, marked staging folder, the
                    // report names it, and the clean-up at the next start removes it.
                    checkLeftoverIsMarkedStaging (f.pack.out);
                    if (! listNames (f.pack.out).empty())
                    {
                        CHECK_FALSE (rep.leftover.empty());
                        FaultFs later;
                        const auto cleaned = cleanUpStaging ({ f.pack.out }, {}, { { f.pack.lib } }, later);
                        for (const auto& [path, why] : cleaned.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
                        CHECK (cleaned.removed.size() == 1);
                    }
                }
                CHECK (listNames (f.pack.out).empty());             // nothing at all is left
                f.checkSourcesUnchanged();
            }
        }
}

TEST_CASE ("failure safety: a destination that refuses the names, or a plan with errors, writes nothing and is reported as failed",
           "[export][safety]")
{
    for (const auto& v : variants)
    {
        DYNAMIC_SECTION (v.name)
        {
            Fixture f ("Safety Pack?");
            ExportSettings s;
            s.manifest = v.manifest;
            auto plan = planExport (f.pack.tree, f.pack.cat, f.pack.root, s);      // APFS rules keep the '?'
            REQUIRE (plan.ok());
            Faults faults;
            faults.windowsNames = true;
            FaultFs fsys (faults);
            CopyItemSource src (fsys);
            const auto rep = runExport (*plan, f.pack.request (v.kind), fsys, src);
            checkFailedReport (rep);
            CHECK (rep.destinationError.code == errc::nameNotAccepted);
            CHECK (listNames (f.pack.out).empty());
            f.checkSourcesUnchanged();
        }
    }
}

TEST_CASE ("failure safety: when a source or a render fails, the pack is never reported as complete, and its manifest says what is missing",
           "[export][safety]")
{
    for (const auto& v : variants)
    {
        DYNAMIC_SECTION (v.name << ": one item fails")
        {
            Fixture f;
            auto plan = f.pack.plan (v.manifest);
            REQUIRE (plan.ok());
            FaultFs fsys;
            FailingSource src (fsys, { 2 });
            const auto rep = runExport (*plan, f.pack.request (v.kind), fsys, src);
            // Reported as completed WITH ERRORS, never as completed; the failed item carries its reason.
            REQUIRE (rep.state == JobState::completedWithErrors);
            CHECK (rep.count (ItemState::failed) == 1);
            CHECK (rep.count (ItemState::done) == 3);
            for (const auto& o : rep.items)
                if (o.state == ItemState::failed) { CHECK (o.code == errc::renderFailed); CHECK (o.outputSha256.empty()); }
            // The manifest that is written says so: the item is "failed" with its error, and the summary counts it.
            const auto m = sv::json::parse (rep.manifestJson);
            REQUIRE (m.has_value());
            CHECK ((*m)["summary"]["failed"].asNumber() == 1);
            CHECK ((*m)["summary"]["done"].asNumber() == 3);
            std::size_t failedListed = 0;
            for (const auto& item : (*m)["items"].items())
                if (item["state"].asString() == "failed") { ++failedListed; CHECK (item["error"].asString() == errc::renderFailed); CHECK (item["output_sha256"].asString().empty()); }
            CHECK (failedListed == 1);
            // The manifest at the destination is that manifest (folder: read it back; the file that failed is not there).
            if (v.kind == TargetKind::folder)
            {
                const auto written = v.manifest == ManifestPlacement::inside ? rep.target / manifestFileName
                                                                               : f.pack.out / sv::utf8ToPath (besideManifestName (safetyPackName));
                CHECK (readBytes (written) == rep.manifestJson);
                CHECK_FALSE (fs::exists (rep.target / "Drums" / "snare.wav"));
                CHECK (fs::exists (rep.target / "Drums" / "kick.wav"));
            }
            f.checkSourcesUnchanged();
        }
        DYNAMIC_SECTION (v.name << ": every item fails")
        {
            Fixture f;
            auto plan = f.pack.plan (v.manifest);
            REQUIRE (plan.ok());
            FaultFs fsys;
            FailingSource src (fsys, { 1, 2, 3, 4 });
            const auto rep = runExport (*plan, f.pack.request (v.kind), fsys, src);
            INFO (jobStateName (rep.state) << "; " << rep.destinationError.code << ": " << rep.destinationError.message);
            // A pack with nothing in it is not written at all: the job failed, and nothing is at the destination.
            CHECK (rep.state == JobState::failed);
            CHECK (rep.destinationError.code == errc::nothingWritten);
            CHECK (rep.count (ItemState::done) == 0);
            CHECK (rep.count (ItemState::failed) == 4);              // each item keeps its own reason
            for (const auto& o : rep.items) CHECK (o.code == errc::renderFailed);
            CHECK (rep.manifestJson.empty());
            CHECK (listNames (f.pack.out).empty());
            f.checkSourcesUnchanged();
        }
    }
}

TEST_CASE ("failure safety: the process ended in the middle of an export leaves only the marked staging folder, at whichever file it ended",
           "[export][safety][crash]")
{
    const fs::path helper = sv::utf8ToPath (SV_EXPORT_ABORT_HELPER);
    REQUIRE (fs::exists (helper));
    for (const auto& v : variants)
    {
        const std::string kind = v.kind == TargetKind::zip ? "zip" : "folder";
        const std::string where = v.manifest == ManifestPlacement::beside ? "beside" : "inside";
        // How many files a whole export creates (the marker, each item or the archive, the manifest).
        int creates = 0;
        std::map<std::string, std::string> libraryAsGenerated;      // the helper generates the same library each time
        std::vector<std::string> completeNames;                      // what an uninterrupted export leaves at the destination
        std::map<std::string, std::string> completePack;             // and the pack folder's files, hashed
        {
            svtest::TempDir tmp;
            REQUIRE (runProgram ({ sv::pathToUtf8 (helper), sv::pathToUtf8 (tmp.path), kind, where, "0" }) == 0);
            const auto text = readBytes (tmp.path / "creates.txt");
            REQUIRE (text.rfind ("creates ", 0) == 0);
            creates = std::atoi (text.c_str() + 8);
            libraryAsGenerated = snapshot (tmp.path / "library");
            completeNames = looksComplete (tmp.path / "out");
            if (v.kind == TargetKind::folder) completePack = snapshot (tmp.path / "out" / safetyPackName);
            REQUIRE (libraryAsGenerated.size() == 4);
            // The export that was not interrupted is there, complete.
            CHECK (looksComplete (tmp.path / "out").size() == (v.manifest == ManifestPlacement::beside ? 2u : 1u));
        }
        REQUIRE (creates >= 2);
        for (int at = 1; at <= creates; ++at)
        {
            DYNAMIC_SECTION (v.name << ": ended at file " << at << " of " << creates)
            {
                svtest::TempDir tmp;
                REQUIRE (runProgram ({ sv::pathToUtf8 (helper), sv::pathToUtf8 (tmp.path), kind, where, std::to_string (at) }) == 42);
                const auto out = tmp.path / "out";
                const std::string staging = std::string (stagingPrefix) + safetyJobId;
                const auto names = listNames (out);
                FaultFs later;
                if (at < creates)
                {
                    // Whatever was being written, nothing looks like a finished pack: no pack folder, archive or manifest.
                    CHECK (looksComplete (out).empty());
                    // What is there is the hidden staging folder.
                    REQUIRE (names == std::vector<std::string> { staging });
                    const auto cleaned = cleanUpStaging ({ out }, {}, { { tmp.path / "library" } }, later);
                    if (at == 1)
                    {
                        // Ended while the marker itself was being written: the folder cannot be proved to be this
                        // app's, so the clean-up leaves it and says why. It is hidden, and holds no pack.
                        CHECK (cleaned.removed.empty());
                        REQUIRE (cleaned.left.size() == 1);
                        CHECK (listNames (out / sv::utf8ToPath (staging)).empty());
                    }
                    else
                    {
                        for (const auto& [path, why] : cleaned.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
                        CHECK (cleaned.removed.size() == 1);
                        CHECK (listNames (out).empty());
                    }
                }
                else
                {
                    // The last file an export creates is its "committed" note, written after the finished pack was
                    // moved into place. Ended there, the pack IS finished: it is whole, with its manifest, and equal to
                    // the pack of an export that was not interrupted; the staging folder is the only thing extra, and
                    // the clean-up at the next start removes it and nothing else.
                    CHECK (looksComplete (out) == completeNames);
                    for (const auto& name : completeNames)
                        if (fs::is_directory (out / sv::utf8ToPath (name)))
                        {
                            auto files = snapshot (out / sv::utf8ToPath (name));
                            CHECK (files.count (manifestFileName) == completePack.count (manifestFileName));   // the manifest is there
                            files.erase (manifestFileName);                                                // (it may name the folder it was made in)
                            auto expected = completePack;
                            expected.erase (manifestFileName);
                            CHECK (files == expected);
                        }
                    REQUIRE (names.size() == completeNames.size() + 1);
                    const auto cleaned = cleanUpStaging ({ out }, {}, { { tmp.path / "library" } }, later);
                    for (const auto& [path, why] : cleaned.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
                    CHECK (cleaned.removed.size() == 1);
                    CHECK (listNames (out) == completeNames);
                }
                CHECK (snapshot (tmp.path / "library") == libraryAsGenerated);   // the sources are as they were written
            }
        }
    }
}

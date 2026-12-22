// The export transaction and its recovery (export-transaction/1; owner direction D-55, finding 1).
//
// The order of the commit, after everything is staged and flushed in the hidden staging folder:
//   "sealed" written -> a previous export (confirmed for replacing) moved aside -> the manifest put beside (if it
//   goes beside) -> THE PACK PUT IN PLACE (the commit point, one rename) -> "committed" written -> staging removed.
// So a pack at the destination means every required file is there.
//
// Every stage is interrupted here, deterministically, in four ways:
//   fails        the rename returns an error; the export undoes what it did, in the same process;
//   volume gone  the destination disappears at that rename: nothing more can be done until recovery at the next start;
//   ended before the process ends just before that rename (a separate program), then recovery at the next start;
//   ended after  the process ends just after that rename, then recovery at the next start.
// for a folder and an archive, the manifest inside and beside, a fresh destination and a confirmed replace.
// Expected, for every row (the table is in docs/parallel/review-04/stream-3.md, A.1):
//   before the commit point: the destination is exactly as it was before the export (nothing; or the previous
//     export, byte for byte), the export is reported failed, and nothing of the export is left;
//   after it: the destination holds exactly what an uninterrupted export leaves, and nothing else.
// The library's files are hashed before and after (rule 1).
#include "FailureSafetyFixture.h"
#include "SourceGuard.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <set>

using namespace svtest::exp;

namespace {

struct Variant { const char* name; TargetKind kind; ManifestPlacement manifest; bool replace; };
const Variant variants[] = {
    { "folder, manifest inside, fresh", TargetKind::folder, ManifestPlacement::inside, false },
    { "folder, manifest beside, fresh", TargetKind::folder, ManifestPlacement::beside, false },
    { "zip, manifest inside, fresh", TargetKind::zip, ManifestPlacement::inside, false },
    { "zip, manifest beside, fresh", TargetKind::zip, ManifestPlacement::beside, false },
    { "folder, manifest inside, replace", TargetKind::folder, ManifestPlacement::inside, true },
    { "folder, manifest beside, replace", TargetKind::folder, ManifestPlacement::beside, true },
    { "zip, manifest inside, replace", TargetKind::zip, ManifestPlacement::inside, true },
    { "zip, manifest beside, replace", TargetKind::zip, ManifestPlacement::beside, true },
};

const std::string stagingName = std::string (stagingPrefix) + safetyJobId;

/** The destination without the export's own staging folder: every file, hashed. */
std::map<std::string, std::string> destination (const fs::path& out)
{
    auto all = snapshot (out);
    for (auto it = all.begin(); it != all.end();)
        it = it->first.rfind (stagingName, 0) == 0 ? all.erase (it) : std::next (it);
    return all;
}

bool stagingLeft (const fs::path& out) { return fs::exists (out / sv::utf8ToPath (stagingName)); }

struct Run
{
    svtest::TempDir tmp;
    SafetyPack pack;
    SourceGuard sources;
    std::map<std::string, std::string> before;   // the destination before the export
    Run (const Variant& v) : pack (tmp.path), sources (pack.lib)
    {
        if (v.replace) writePreviousExport (pack.out, v.kind, v.manifest);
        before = destination (pack.out);
    }
    /** One export through `fsys`, replacing with the person's confirmation when the variant says so. */
    ExportReport exportWith (const Variant& v, FaultFs& fsys)
    {
        auto plan = pack.plan (v.manifest);
        REQUIRE (plan.ok());
        CopyItemSource src (fsys);
        auto req = pack.request (v.kind);
        if (v.replace)
        {
            const auto pf = preflight (*plan, pack.out, v.kind, req.guard, fsys);
            REQUIRE (pf.status.code == errc::destinationExists);
            req.replace = confirmReplace (pf);
        }
        return runExport (*plan, req, fsys, src);
    }
    StagingCleanupReport recover()
    {
        FaultFs later;   // the next start: the volume is there again, nothing is injected
        return cleanUpStaging ({ pack.out }, {}, { { pack.lib } }, later);
    }
};

/** What an uninterrupted export leaves, and how many renames and file creations it makes. */
struct Reference { std::map<std::string, std::string> complete; int renames = 0, creates = 0; };
Reference reference (const Variant& v)
{
    Run r (v);
    int creates = 0;
    Faults f;
    f.onCreateFile = [&] (const fs::path&) { ++creates; };
    FaultFs fsys (f);
    const auto rep = r.exportWith (v, fsys);
    REQUIRE (rep.state == JobState::completed);
    REQUIRE_FALSE (stagingLeft (r.pack.out));
    Reference ref;
    ref.complete = destination (r.pack.out);
    ref.renames = fsys.renames();
    ref.creates = creates;
    // Renames: the previous pack and manifest aside (replace), the manifest beside, the pack: the pack is the last.
    const int expected = (v.replace ? (v.manifest == ManifestPlacement::beside ? 2 : 1) : 0) + (v.manifest == ManifestPlacement::beside ? 1 : 0) + 1;
    REQUIRE (ref.renames == expected);
    REQUIRE_FALSE (ref.complete.empty());
    REQUIRE (ref.complete != r.before);
    return ref;
}

const StagingRecovery* recoveryOf (const StagingCleanupReport& rep)
{
    for (const auto& r : rep.recovered) if (r.jobId == safetyJobId) return &r;
    return nullptr;
}

std::string helperPath() { return SV_EXPORT_ABORT_HELPER; }

} // namespace

TEST_CASE ("export transaction: the pack is the last thing put in place, after the seal, the previous export moved aside and the manifest beside",
           "[export][transaction]")
{
    for (const auto& v : variants)
    {
        DYNAMIC_SECTION (v.name)
        {
            Run r (v);
            std::vector<std::string> steps;
            Faults f;
            f.onCreateFile = [&] (const fs::path& p) { const auto n = sv::pathToUtf8 (p.filename()); if (n == stagingSealName || n == stagingCommittedName) steps.push_back ("create " + n); };
            // The flushes of the destination folder between the steps (after lead review of D-55): the order on the
            // medium is the order of the steps only if each is flushed before the next.
            f.onSyncDirectory = [&] (int, const fs::path& p) { std::error_code ec; if (fs::equivalent (p, r.pack.out, ec)) steps.push_back ("flush destination"); };
            f.onRemoveTree = [&] (const fs::path& p) { if (sv::pathToUtf8 (p.filename()) == stagingName) steps.push_back ("remove staging"); };
            f.onRename = [&] (int, const fs::path& from, const fs::path& to, bool after)
            {
                if (after) return;
                const bool aside = sv::pathToUtf8 (to.parent_path().filename()) == "replaced";
                const bool manifest = sv::pathToUtf8 (to.filename()) == besideManifestName (safetyPackName);
                steps.push_back (aside ? (manifest ? "previous manifest aside" : "previous pack aside") : manifest ? "manifest beside" : "pack in place");
                (void) from;
            };
            FaultFs fsys (f);
            const auto rep = r.exportWith (v, fsys);
            REQUIRE (rep.state == JobState::completed);
            std::vector<std::string> expected { std::string ("create ") + stagingSealName };
            if (v.replace) expected.push_back ("previous pack aside");
            if (v.replace && v.manifest == ManifestPlacement::beside) expected.push_back ("previous manifest aside");
            if (v.replace) expected.push_back ("flush destination");          // the previous export is aside, durably, before anything takes its place
            if (v.manifest == ManifestPlacement::beside) { expected.push_back ("manifest beside"); expected.push_back ("flush destination"); }   // the manifest before the pack
            expected.push_back ("pack in place");
            expected.push_back ("flush destination");                         // the pack before "committed" and before the previous export is removed
            expected.push_back (std::string ("create ") + stagingCommittedName);
            expected.push_back ("remove staging");
            expected.push_back ("flush destination");
            INFO ([&] { std::string s; for (const auto& x : steps) s += x + " | "; return s; }());
            CHECK (steps == expected);
            CHECK_FALSE (stagingLeft (r.pack.out));
            // Nothing of the previous export is left after a completed replace.
            for (const auto& [path, hash] : destination (r.pack.out)) CHECK (path.find ("previous") == std::string::npos);
        }
    }
}

TEST_CASE ("export transaction: a rename that fails at any stage puts the destination back exactly as it was, in the same process",
           "[export][transaction][faults]")
{
    for (const auto& v : variants)
    {
        const auto ref = reference (v);
        for (int n = 1; n <= ref.renames; ++n)
        {
            DYNAMIC_SECTION (v.name << ": rename " << n << " of " << ref.renames << " fails")
            {
                Run r (v);
                Faults f;
                f.failRenameNumber = n;
                FaultFs fsys (f);
                const auto rep = r.exportWith (v, fsys);
                INFO (jobStateName (rep.state) << "; " << rep.destinationError.code << ": " << rep.destinationError.message);
                CHECK (rep.state == JobState::failed);
                CHECK (rep.destinationError.code == errc::ioError);
                CHECK (rep.manifestJson.empty());
                for (const auto& o : rep.items) CHECK (o.state != ItemState::done);
                CHECK (destination (r.pack.out) == r.before);        // nothing; or the previous export, byte for byte
                CHECK_FALSE (stagingLeft (r.pack.out));
                CHECK (rep.leftover.empty());
            }
        }
    }
}

TEST_CASE ("export transaction: a flush of the destination that fails at any stage: undone before the commit point; after it the pack is "
           "kept, the staging folder is kept, and the export is not reported as plainly completed", "[export][transaction][faults][flush]")
{
    for (const auto& v : variants)
    {
        const auto ref = reference (v);
        // Flushes of the destination up to the commit: after the moves aside (replace), after the manifest (beside), after the pack.
        const int flushes = (v.replace ? 1 : 0) + (v.manifest == ManifestPlacement::beside ? 1 : 0) + 1;
        for (int n = 1; n <= flushes; ++n)
        {
            DYNAMIC_SECTION (v.name << ": flush " << n << " of " << flushes << " of the destination fails")
            {
                Run r (v);
                Faults f;
                int seen = 0;
                f.failSyncWhen = [&] (int, const fs::path& p) { std::error_code ec; return fs::equivalent (p, r.pack.out, ec) && ++seen == n; };
                FaultFs fsys (f);
                const auto rep = r.exportWith (v, fsys);
                REQUIRE (seen >= n);
                if (n < flushes)
                {
                    // Before the commit point: undone at once, exactly as a failed rename is.
                    CHECK (rep.state == JobState::failed);
                    CHECK (rep.destinationError.code == errc::ioError);
                    CHECK (destination (r.pack.out) == r.before);
                    CHECK_FALSE (stagingLeft (r.pack.out));
                    CHECK (rep.leftover.empty());
                    CHECK (r.recover().recovered.empty());
                }
                else
                {
                    // After the commit point: the pack is in place with everything it needs, but its flush is not
                    // confirmed. Not "completed"; the staging folder stays, without a "committed" note, and with
                    // the previous export still in it.
                    CHECK (rep.state == JobState::completedWithErrors);
                    CHECK (rep.destinationError.code == errc::commitNotFlushed);
                    CHECK (rep.destinationError.message.find ("could not confirm") != std::string::npos);
                    CHECK (destination (r.pack.out) == ref.complete);
                    REQUIRE (stagingLeft (r.pack.out));
                    CHECK (rep.leftover == r.pack.out / sv::utf8ToPath (stagingName));
                    CHECK_FALSE (fs::exists (rep.leftover / stagingCommittedName));
                    CHECK (fs::exists (rep.leftover / "replaced") == v.replace);
                    if (v.replace) CHECK (rep.destinationError.message.find (stagingName) != std::string::npos);
                    // The next start, the pack still there: tidied as committed, nothing else changed.
                    const auto rec = r.recover();
                    const auto* mine = recoveryOf (rec);
                    REQUIRE (mine != nullptr);
                    CHECK (mine->outcome == StagingRecovery::Outcome::committed);
                    CHECK (destination (r.pack.out) == ref.complete);
                    CHECK_FALSE (stagingLeft (r.pack.out));
                }
            }
        }
    }
}

TEST_CASE ("export transaction: the destination removed at any stage is put right by recovery at the next start, never completed silently",
           "[export][transaction][faults][recovery]")
{
    for (const auto& v : variants)
    {
        const auto ref = reference (v);
        for (int n = 1; n <= ref.renames; ++n)
            for (const bool afterRename : { false, true })
            {
                DYNAMIC_SECTION (v.name << ": the volume is removed " << (afterRename ? "just after" : "at") << " rename " << n << " of " << ref.renames)
                {
                    Run r (v);
                    Faults f;
                    if (afterRename) f.volumeGoneAfterRename = n; else f.volumeGoneAtRename = n;
                    FaultFs fsys (f);
                    const auto rep = r.exportWith (v, fsys);
                    INFO (jobStateName (rep.state) << "; " << rep.destinationError.code << ": " << rep.destinationError.message);
                    const bool pastCommit = afterRename && n == ref.renames;   // the pack was put in place before the volume went
                    if (pastCommit)
                    {
                        // Every required file was put in place, but the flush that follows the pack's rename failed on the
                        // removed volume: the pack is there, and the export is not reported as plainly completed.
                        CHECK (rep.state == JobState::completedWithErrors);
                        CHECK (rep.destinationError.code == errc::commitNotFlushed);
                        CHECK (rep.leftover == r.pack.out / sv::utf8ToPath (stagingName));
                        CHECK (destination (r.pack.out) == ref.complete);
                    }
                    else
                    {
                        CHECK (rep.state == JobState::failed);
                        CHECK (rep.manifestJson.empty());
                        for (const auto& o : rep.items) CHECK (o.state != ItemState::done);
                        // No pack is in place: whatever the stage, nothing at the destination is this export's pack.
                        const auto now = destination (r.pack.out);
                        const std::string packName = v.kind == TargetKind::zip ? std::string (safetyPackName) + ".zip" : std::string (safetyPackName);
                        for (const auto& [path, hash] : now)
                            if (path == packName || path.rfind (packName + "/", 0) == 0) CHECK (r.before.count (path) == 1);   // only the previous export's
                        CHECK (stagingLeft (r.pack.out));
                        CHECK (rep.leftover == r.pack.out / sv::utf8ToPath (stagingName));
                    }
                    // The next start.
                    const auto cleaned = r.recover();
                    for (const auto& [path, why] : cleaned.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
                    const auto* rec = recoveryOf (cleaned);
                    REQUIRE (rec != nullptr);
                    CHECK (rec->outcome == (pastCommit ? StagingRecovery::Outcome::committed : StagingRecovery::Outcome::rolledBack));
                    CHECK (destination (r.pack.out) == (pastCommit ? ref.complete : r.before));
                    CHECK_FALSE (stagingLeft (r.pack.out));
                }
            }
    }
}

TEST_CASE ("export transaction: the process ended before or after any rename is put right by recovery at the next start",
           "[export][transaction][crash][recovery]")
{
    REQUIRE (fs::exists (sv::utf8ToPath (helperPath())));
    for (const auto& v : variants)
    {
        const auto ref = reference (v);
        const std::string kind = v.kind == TargetKind::zip ? "zip" : "folder";
        const std::string where = v.manifest == ManifestPlacement::beside ? "beside" : "inside";
        const std::string mode = v.replace ? "replace" : "fresh";
        for (int n = 1; n <= ref.renames; ++n)
            for (const bool after : { false, true })
            {
                DYNAMIC_SECTION (v.name << ": the process ended " << (after ? "just after" : "just before") << " rename " << n << " of " << ref.renames)
                {
                    svtest::TempDir tmp;
                    REQUIRE (runProgram ({ helperPath(), sv::pathToUtf8 (tmp.path), kind, where, mode, after ? "rename-after" : "rename-before", std::to_string (n) }) == 42);
                    const auto out = tmp.path / "out";
                    const auto lib = tmp.path / "library";
                    const auto library = snapshot (lib);
                    // What was there before the export: the helper's previous export, which this test can write again to compare.
                    std::map<std::string, std::string> before;
                    {
                        svtest::TempDir again;
                        fs::create_directories (again.path / "out");
                        if (v.replace) writePreviousExport (again.path / "out", v.kind, v.manifest);
                        before = snapshot (again.path / "out");
                    }
                    const bool pastCommit = after && n == ref.renames;
                    REQUIRE (stagingLeft (out));
                    if (! pastCommit)
                    {
                        // No pack of this export is in place, at any stage before the commit point.
                        const std::string packName = v.kind == TargetKind::zip ? std::string (safetyPackName) + ".zip" : std::string (safetyPackName);
                        for (const auto& [path, hash] : destination (out))
                            if (path == packName || path.rfind (packName + "/", 0) == 0) CHECK (before.count (path) == 1);
                    }
                    FaultFs later;
                    const auto cleaned = cleanUpStaging ({ out }, {}, { { lib } }, later);
                    for (const auto& [path, why] : cleaned.left) UNSCOPED_INFO (sv::pathToUtf8 (path) << ": " << why);
                    const auto* rec = recoveryOf (cleaned);
                    REQUIRE (rec != nullptr);
                    CHECK (rec->outcome == (pastCommit ? StagingRecovery::Outcome::committed : StagingRecovery::Outcome::rolledBack));
                    if (pastCommit)
                    {
                        // The manifest names the folder it was made in, so the packs are compared without it; it is there.
                        auto now = destination (out);
                        auto expected = ref.complete;
                        std::set<std::string> keys, expectedKeys;
                        for (const auto& [k, h] : now) keys.insert (k);
                        for (const auto& [k, h] : expected) expectedKeys.insert (k);
                        CHECK (keys == expectedKeys);
                    }
                    else
                        CHECK (destination (out) == before);
                    CHECK_FALSE (stagingLeft (out));
                    CHECK (snapshot (lib) == library);
                }
            }
    }
}

TEST_CASE ("export transaction: recovery never writes over or removes what is not the export's own", "[export][transaction][recovery][safety]")
{
    const Variant v { "folder, manifest beside, replace", TargetKind::folder, ManifestPlacement::beside, true };
    const auto ref = reference (v);
    SECTION ("the previous export's place was taken meanwhile: nothing is written over, and the previous export stays in the staging folder")
    {
        Run r (v);
        Faults f;
        f.volumeGoneAtRename = ref.renames;   // the previous pack and manifest are aside, the new manifest is beside, the pack is not in place
        FaultFs fsys (f);
        REQUIRE (r.exportWith (v, fsys).state == JobState::failed);
        // Meanwhile the person puts something else where the previous pack was.
        fs::create_directories (r.pack.out / safetyPackName);
        std::ofstream (r.pack.out / safetyPackName / "mine.wav", std::ios::binary) << "the person's own file";
        const auto cleaned = r.recover();
        const auto* rec = recoveryOf (cleaned);
        REQUIRE (rec != nullptr);
        CHECK (rec->outcome == StagingRecovery::Outcome::left);
        CHECK (rec->detail.find ("previous export") != std::string::npos);
        CHECK (readBytes (r.pack.out / safetyPackName / "mine.wav") == "the person's own file");
        // The previous pack is safe in the staging folder, byte for byte; the previous manifest (its place was free) is back.
        CHECK (readBytes (r.pack.out / sv::utf8ToPath (stagingName) / "replaced" / safetyPackName / "Old" / "previous.wav") == "the previous export's sample");
        CHECK (readBytes (r.pack.out / sv::utf8ToPath (besideManifestName (safetyPackName))) == "{\"previous\":\"beside\"}");
    }
    SECTION ("a manifest at the destination that is not this export's is left alone")
    {
        const Variant fresh { "folder, manifest beside, fresh", TargetKind::folder, ManifestPlacement::beside, false };
        const auto freshRef = reference (fresh);
        Run r (fresh);
        Faults f;
        f.volumeGoneAtRename = freshRef.renames;   // the manifest is beside, the pack is not in place
        FaultFs fsys (f);
        REQUIRE (r.exportWith (fresh, fsys).state == JobState::failed);
        // Meanwhile the manifest is replaced by another file of the same name.
        const auto placed = r.pack.out / sv::utf8ToPath (besideManifestName (safetyPackName));
        REQUIRE (fs::exists (placed));
        fs::remove (placed);
        std::ofstream (placed, std::ios::binary) << "{\"someone\":\"else's\"}";
        const auto cleaned = r.recover();
        const auto* rec = recoveryOf (cleaned);
        REQUIRE (rec != nullptr);
        CHECK (rec->outcome == StagingRecovery::Outcome::rolledBack);
        CHECK (readBytes (placed) == "{\"someone\":\"else's\"}");     // not ours (another SHA-256): never removed
        CHECK_FALSE (stagingLeft (r.pack.out));
        CHECK (rec->detail.find ("was left in place") != std::string::npos);      // and reported
        CHECK (rec->detail.find ("not this export's manifest") != std::string::npos);
    }
    SECTION ("this export's manifest at the destination that cannot be read at recovery is left, and that is reported")
    {
        const Variant fresh { "folder, manifest beside, fresh", TargetKind::folder, ManifestPlacement::beside, false };
        const auto freshRef = reference (fresh);
        Run r (fresh);
        Faults f;
        f.volumeGoneAtRename = freshRef.renames;   // the manifest is beside, the pack is not in place
        FaultFs fsys (f);
        REQUIRE (r.exportWith (fresh, fsys).state == JobState::failed);
        const auto placed = r.pack.out / sv::utf8ToPath (besideManifestName (safetyPackName));
        REQUIRE (fs::exists (placed));
        const auto bytes = readBytes (placed);
        Faults unreadable;
        unreadable.denyReadContaining = besideManifestName (safetyPackName);
        FaultFs later (unreadable);
        const auto cleaned = cleanUpStaging ({ r.pack.out }, {}, { { r.pack.lib } }, later);
        const auto* rec = recoveryOf (cleaned);
        REQUIRE (rec != nullptr);
        CHECK (rec->outcome == StagingRecovery::Outcome::rolledBack);
        CHECK (readBytes (placed) == bytes);                                       // not proven ours: never removed
        CHECK (rec->detail.find ("could not be read") != std::string::npos);      // and reported, not silent
        CHECK_FALSE (stagingLeft (r.pack.out));
    }
    SECTION ("a job that is running is never touched")
    {
        Run r (v);
        Faults f;
        f.volumeGoneAtRename = 1;
        FaultFs fsys (f);
        REQUIRE (r.exportWith (v, fsys).state == JobState::failed);
        const auto during = snapshot (r.pack.out);
        FaultFs later;
        const auto cleaned = cleanUpStaging ({ r.pack.out }, { safetyJobId }, { { r.pack.lib } }, later);
        CHECK (cleaned.recovered.empty());
        CHECK (snapshot (r.pack.out) == during);
        (void) r.recover();   // then put right, so the fixture's own check of the sources runs on a tidy folder
    }
}

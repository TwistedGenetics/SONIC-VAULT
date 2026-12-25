// Absolute path lengths (lead decision E-114, item 3). Windows without long-path support takes at most 259
// UTF-16 units for a file and 247 for a folder (MAX_PATH less the terminating NUL, and 12 less for
// CreateDirectory). The pre-flight counts every path an export writes, renames or removes, as given and in
// its longest form: the destination, the staging folder `.sv-export-<uuid>/`, the pack and the item, and
// for a replace the `replaced/` folder. These tests pass the Windows limits explicitly, so they run on
// every platform; at the limit the export is also written, which on Windows CI checks the limits
// themselves.
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/Programs.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

namespace {

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    std::size_t outUnits = 0;     // the destination as the exporter counts it (absolute, as given)
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::int64_t nextId = 1;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes; add() is the fixture writing its own sources

    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        outUnits = pathUtf16Units (sv::pathToUtf8 (fs::absolute (out)));
        root = tree.add ("Long Pack", {}, NodeKind::packProject);
        fs::create_directories (lib);
        sources.emplace (lib);
    }
    /** A source with a short file name, under a catalogue name of `name`. */
    void add (NodeId node, const std::string& name)
    {
        const auto path = lib / ("src" + std::to_string (nextId) + ".wav");
        svtest::writeWav (path, svtest::sine (100.0 + (double) nextId, 0.5, 0.05, 44100), 44100, 1);
        sources->accept();
        ItemInfo i;
        i.ref = { ItemRef::Kind::sample, nextId++ };
        i.name = name;
        i.originalFileName = sv::pathToUtf8 (path.filename());
        i.sourcePath = path;
        i.sourceContentHash = sv::contracts::hashText (contentHashHex (path));
        i.sourcePcmHash = pcmHashOf (path);
        i.sampleRate = 44100; i.bitDepth = 16; i.channels = 1;
        i.frames = 2205;
        i.bytes = (std::uint64_t) fs::file_size (path);
        tree.addItem (node, cat.add (i));
    }
    ExportPlan plan()
    {
        ExportSettings s;
        s.pack.name = "Long Pack";
        s.rules = NameRules::forFs (TargetFs::ext4);   // 255-byte names; the limit tested here is the platform's
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        REQUIRE_FALSE (p->hasErrors());
        return *p;
    }
    ExportRequest request() const
    {
        ExportRequest r;
        r.destinationParent = out;
        r.guard.libraryRoots = { lib };
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-02T19:00:00.000Z";
        r.pathLimits = windowsPathLimits();
        return r;
    }
    LibraryGuard guard() const { LibraryGuard g; g.libraryRoots = { lib }; return g; }
    /** Units of "<destination>/.sv-export-<36>/Long Pack/" before an item's relative path. */
    std::size_t stagedPrefixUnits() const { return outUnits + 1 + 11 + 36 + 1 + 9 + 1; }
};

std::string describe (const Preflight& pf)
{
    std::string s = pf.status.code + ": " + pf.status.message + "\n";
    for (const auto& l : pf.longPaths) s += std::to_string (l.units) + " > " + std::to_string (l.limit) + ": " + l.reason + "\n";
    return s;
}

} // namespace

TEST_CASE ("destination paths: a file at Windows' limit is written; one unit more is refused before writing", "[export][paths]")
{
    Fixture f;
    const auto lim = windowsPathLimits();
    REQUIRE (lim.file == 259);
    REQUIRE (f.stagedPrefixUnits() + 4 + 1 < lim.file);
    const std::size_t atLimit = lim.file - f.stagedPrefixUnits() - 4;   // name units, so that "<name>.wav" ends at 259
    REQUIRE (atLimit <= 251);                                           // still a valid ext4 name
    auto fsys = makeRealExportFs();

    SECTION ("at the limit")
    {
        f.add (f.root, std::string (atLimit, 'a'));
        const auto plan = f.plan();
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys, lim);
        INFO (describe (pf));
        CHECK (pf.longPaths.empty());
        CHECK (isNone (pf.status));
        CopyItemSource src (*fsys);
        const auto rep = runExport (plan, f.request(), *fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        CHECK (rep.state == JobState::completed);
        CHECK (fs::is_regular_file (rep.target / (std::string (atLimit, 'a') + ".wav")));
    }
    SECTION ("one unit over")
    {
        f.add (f.root, std::string (atLimit + 1, 'a'));
        f.add (f.root, "short");
        const auto plan = f.plan();
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys, lim);
        INFO (describe (pf));
        CHECK (pf.status.code == errc::pathTooLong);
        REQUIRE (pf.longPaths.size() == 1);
        CHECK (pf.longPaths[0].units == 260);
        CHECK (pf.longPaths[0].limit == 259);
        CHECK (pf.longPaths[0].item.has_value());
        CHECK (pf.longPaths[0].path.find (".sv-export-") != std::string::npos);   // counted inside the staging folder
        CopyItemSource src (*fsys);
        const auto rep = runExport (plan, f.request(), *fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::pathTooLong);
        for (const auto& p : plan.items)
        {
            const bool isLong = p.info.name.size() == atLimit + 1;
            CHECK (rep.items[p.index].state == (isLong ? ItemState::failed : ItemState::cancelled));
            if (isLong) CHECK (rep.items[p.index].code == errc::pathTooLong);
        }
        CHECK (listNames (f.out).empty());   // nothing written, no staging folder, no probe
    }
}

TEST_CASE ("destination paths: a folder at Windows' folder limit is written; one unit more refuses what is inside", "[export][paths]")
{
    Fixture f;
    const auto lim = windowsPathLimits();
    REQUIRE (lim.folder == 247);
    const std::size_t atLimit = lim.folder - f.stagedPrefixUnits();   // folder name units, so the folder ends at 247
    REQUIRE (atLimit <= 255);
    auto fsys = makeRealExportFs();

    SECTION ("at the limit")
    {
        const auto folder = f.tree.add (std::string (atLimit, 'f'), f.root);
        f.add (folder, "a");
        const auto plan = f.plan();
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys, lim);
        INFO (describe (pf));
        CHECK (pf.longPaths.empty());
        CopyItemSource src (*fsys);
        const auto rep = runExport (plan, f.request(), *fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        CHECK (rep.state == JobState::completed);
    }
    SECTION ("one unit over: the folder is refused, and so is the item in it, although the item's own path fits")
    {
        const auto folder = f.tree.add (std::string (atLimit + 1, 'f'), f.root);
        f.add (folder, "a");
        const auto plan = f.plan();
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys, lim);
        INFO (describe (pf));
        CHECK (pf.status.code == errc::pathTooLong);
        REQUIRE (pf.longPaths.size() == 2);
        CHECK_FALSE (pf.longPaths[0].item.has_value());
        CHECK (pf.longPaths[0].units == 248);
        CHECK (pf.longPaths[0].limit == 247);
        REQUIRE (pf.longPaths[1].item.has_value());
        CHECK (pf.longPaths[1].units <= lim.file);
        CHECK (pf.longPaths[1].reason.find ("its folder") != std::string::npos);
    }
}

TEST_CASE ("destination paths: a replace counts the replaced export's files under replaced/", "[export][paths]")
{
    Fixture f;
    const auto lim = windowsPathLimits();
    const std::size_t atLimit = lim.file - f.stagedPrefixUnits() - 4;
    f.add (f.root, std::string (atLimit, 'a'));
    const auto plan = f.plan();
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto first = runExport (plan, f.request(), *fsys, src);
    REQUIRE (first.state == JobState::completed);
    const auto before = snapshot (first.target);

    // Replacing it moves it to "<staging>/replaced/Long Pack/<name>.wav": 9 units longer than the limit.
    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys, lim);
    INFO (describe (pf));
    CHECK (pf.status.code == errc::pathTooLong);   // not destination_exists: a confirmation cannot override it
    CHECK (pf.targetExists);                       // found as well, but the length refusal comes first
    REQUIRE_FALSE (pf.longPaths.empty());
    CHECK (std::any_of (pf.longPaths.begin(), pf.longPaths.end(), [] (const LongPath& l)
                        { return l.reason.find ("a file of the export being replaced") != std::string::npos && l.units == 268; }));
    auto req = f.request();
    req.replace = ReplaceConfirmation { first.target, "any" };
    const auto rep = runExport (plan, req, *fsys, src);
    CHECK (rep.state == JobState::failed);
    CHECK (rep.destinationError.code == errc::pathTooLong);
    CHECK (snapshot (first.target) == before);    // the existing export is untouched
}

TEST_CASE ("destination paths: program files are counted, in the pre-flight and before they are written", "[export][paths][programs]")
{
    // A program is "<folder>/<folder's own name>.sfz", so its path grows twice as fast as its folder's name.
    // "<n letters>" ends at P + 2n + 5 and "xy/<n letters>" at P + 2n + 8 (P: the staged prefix); the form
    // whose parity fits lands exactly on Windows' file limit.
    const auto lim = windowsPathLimits();
    ProgramOptions opts;
    opts.format = ProgramFormat::sfz;
    struct Made { std::unique_ptr<Fixture> f; ExportPlan plan; std::string program; };
    auto make = [&] (std::size_t over)
    {
        Made m { std::make_unique<Fixture>(), {}, {} };
        const auto P = m.f->stagedPrefixUnits();
        const bool nested = (lim.file - P - 5) % 2 != 0;
        const std::size_t n = (lim.file - P - (nested ? 8 : 5)) / 2 + over;
        auto parent = m.f->root;
        if (nested) parent = m.f->tree.add ("xy", parent);
        const auto folder = m.f->tree.add (std::string (n, 'k'), parent);
        m.f->add (folder, "a");
        m.plan = m.f->plan();
        const auto paths = programPaths (m.plan, opts);
        REQUIRE (paths.size() == 1);
        m.program = paths[0];
        CHECK (P + pathUtf16Units (m.program) == lim.file + 2 * over);
        return m;
    };
    auto request = [&] (const Made& m, bool planned)
    {
        auto req = m.f->request();
        req.extraFiles = [opts] (const ExportPlan& pl, const std::vector<ItemOutcome>& o) { return buildPrograms (pl, o, opts); };
        if (planned) req.plannedExtraFiles = programPaths (m.plan, opts);
        return req;
    };
    auto fsys = makeRealExportFs();

    SECTION ("at the limit: counted, and written")
    {
        const auto m = make (0);
        const auto pf = preflight (m.plan, m.f->out, TargetKind::folder, m.f->guard(), *fsys, lim, programPaths (m.plan, opts));
        INFO (describe (pf));
        CHECK (pf.longPaths.empty());
        CopyItemSource src (*fsys);
        const auto rep = runExport (m.plan, request (m, true), *fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        REQUIRE (rep.state == JobState::completed);
        REQUIRE (rep.extraFiles.size() == 1);
        CHECK (rep.extraFiles[0].relativePath == m.program);   // the prediction is the path written
        CHECK (fs::is_regular_file (rep.target / sv::utf8ToPath (m.program)));
    }
    SECTION ("two units over, planned: the pre-flight refuses it before anything is written")
    {
        const auto m = make (1);
        const auto pf = preflight (m.plan, m.f->out, TargetKind::folder, m.f->guard(), *fsys, lim, programPaths (m.plan, opts));
        INFO (describe (pf));
        CHECK (pf.status.code == errc::pathTooLong);
        REQUIRE (pf.longPaths.size() == 1);
        CHECK (pf.longPaths[0].reason.find ("the program") != std::string::npos);
        CHECK (pf.longPaths[0].units == lim.file + 2);
        CopyItemSource src (*fsys);
        const auto rep = runExport (m.plan, request (m, true), *fsys, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::pathTooLong);
        CHECK (listNames (m.f->out).empty());
    }
    SECTION ("two units over, not planned: refused before the program is written, and nothing reaches the target")
    {
        const auto m = make (1);
        CopyItemSource src (*fsys);
        const auto rep = runExport (m.plan, request (m, false), *fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::pathTooLong);
        CHECK (rep.destinationError.message.find ("the program") != std::string::npos);
        CHECK (rep.leftover.empty());
        CHECK (listNames (m.f->out).empty());   // no target, no staging folder
    }
}

TEST_CASE ("destination paths: limits are checked by default on Windows only", "[export][paths]")
{
    const auto d = defaultAbsolutePathLimits();
#if defined(_WIN32)
    CHECK (d.file == 259);
    CHECK (d.folder == 247);
#else
    CHECK (d.file == 0);
    CHECK (d.folder == 0);
#endif
}

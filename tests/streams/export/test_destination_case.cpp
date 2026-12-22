// Destination case (E-114). Before anything is written, a folder export planned with case-sensitive rules
// probes whether the destination's file system tells names apart by case. On one that does not, the plan's
// clashing paths are refused per item (name_collision) and nothing is written. Checked through FaultFs's
// case-insensitive emulation on every platform, on the real file system whichever kind it is, and with a
// probe that cannot be created or removed (case_probe_failed: an error, never a pass).
#include "ExportTestSupport.h"
#include "SourceGuard.h"

#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace svtest::exp;

namespace {

// "Écho" and "écho": one name on NTFS and on APFS (case-insensitive); FaultFs folds ASCII case only, so
// this pair shows that the product's own comparison folds more than the emulation does.
const std::string echoUpper = "\xC3\x89" "cho";
const std::string echoLower = "\xC3\xA9" "cho";

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::int64_t nextId = 1;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes

    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Case Pack", {}, NodeKind::packProject);
        const auto upper = tree.add ("Bass", root);
        const auto lower = tree.add ("bass", root);
        add (upper, "one.wav", 100);
        add (lower, "two.wav", 110);
        add (root, "Kick.wav", 55);
        add (root, "sub/KICK.wav", 56);       // source folders keep every source name apart on any file system
        add (root, echoUpper + ".wav", 60);
        add (root, "fr/" + echoLower + ".wav", 61);
        add (root, "Snare.wav", 200);
        before = snapshot (lib); sources.emplace (lib);
    }
    void add (NodeId node, const std::string& file, double hz)
    {
        const auto path = lib / sv::utf8ToPath (file);
        svtest::writeWav (path, svtest::sine (hz, 0.5, 0.1, 44100), 44100, 1);
        ItemInfo i;
        i.ref = { ItemRef::Kind::sample, nextId++ };
        i.name = sv::pathToUtf8 (path.stem());
        i.originalFileName = sv::pathToUtf8 (path.filename());
        i.sourcePath = path;
        i.sourceContentHash = sv::contracts::hashText (contentHashHex (path));
        i.sourcePcmHash = pcmHashOf (path);
        i.sampleRate = 44100; i.bitDepth = 16; i.channels = 1;
        i.frames = 4410;
        i.bytes = (std::uint64_t) fs::file_size (path);
        tree.addItem (node, cat.add (i));
    }
    ExportPlan plan (TargetFs rulesFs = TargetFs::ext4)
    {
        ExportSettings s;
        s.pack.name = "Case Pack";
        s.rules = NameRules::forFs (rulesFs);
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
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-02T18:00:00.000Z";
        return r;
    }
    LibraryGuard guard() const { LibraryGuard g; g.libraryRoots = { lib }; return g; }
};

/** The plan paths an export refused with name_collision. */
std::set<std::string> refused (const ExportPlan& plan, const ExportReport& rep)
{
    std::set<std::string> out;
    for (const auto& p : plan.items)
        if (rep.items[p.index].code == errc::nameCollision) out.insert (p.relativePath);
    return out;
}

/** What a case-insensitive destination must refuse in the fixture's plan: the second folder (and the
 *  item in it), the second Kick and the second Écho. */
void checkClashes (const ExportPlan& plan, const Preflight& pf)
{
    INFO (pf.status.code + ": " + pf.status.message);
    CHECK (pf.status.code == errc::nameCollision);
    REQUIRE (pf.clashes.size() == 4);
    std::map<std::string, const NameClash*> byPath;
    for (const auto& c : pf.clashes) byPath[c.path] = &c;
    REQUIRE (byPath.count ("Case Pack/bass"));
    CHECK_FALSE (byPath["Case Pack/bass"]->item.has_value());                      // a folder
    CHECK (byPath["Case Pack/bass"]->sameAs == "Case Pack/Bass");
    REQUIRE (byPath.count ("Case Pack/bass/two.wav"));
    CHECK (byPath["Case Pack/bass/two.wav"]->reason.find ("its folder 'Case Pack/bass' is 'Case Pack/Bass'") != std::string::npos);
    REQUIRE (byPath.count ("Case Pack/KICK.wav"));
    CHECK (byPath["Case Pack/KICK.wav"]->sameAs == "Case Pack/Kick.wav");
    REQUIRE (byPath.count ("Case Pack/" + echoLower + ".wav"));
    CHECK (byPath["Case Pack/" + echoLower + ".wav"]->sameAs == "Case Pack/" + echoUpper + ".wav");
    for (const auto& c : pf.clashes)
    {
        CHECK (c.reason.find ("does not tell names apart by case") != std::string::npos);
        if (c.item) CHECK (plan.items[*c.item].relativePath == c.path.substr (std::string ("Case Pack/").size()));
    }
}

void checkRefusedExport (const ExportPlan& plan, const ExportReport& rep)
{
    INFO (rep.destinationError.code + ": " + rep.destinationError.message);
    INFO (itemErrors (rep));
    CHECK (rep.state == JobState::failed);
    CHECK (rep.destinationError.code == errc::nameCollision);
    CHECK (refused (plan, rep) == std::set<std::string> { "bass/two.wav", "KICK.wav", echoLower + ".wav" });
    for (const auto& p : plan.items)
        if (rep.items[p.index].code == errc::nameCollision)
        {
            CHECK (rep.items[p.index].state == ItemState::failed);
            CHECK_FALSE (rep.items[p.index].detail.empty());
        }
        else CHECK (rep.items[p.index].state == ItemState::cancelled);
}

} // namespace

TEST_CASE ("destination case: a case-insensitive destination refuses clashing paths before anything is written", "[export][case]")
{
    Fixture f;
    std::vector<fs::path> created;
    Faults faults;
    faults.caseInsensitive = true;
    faults.onCreateFile = [&] (const fs::path& p) { created.push_back (p); };
    FaultFs folded (faults);
    const auto plan = f.plan();   // ext4 rules: case-sensitive, so the plan keeps Bass/bass, Kick/KICK, Écho/écho

    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), folded);
    REQUIRE (pf.destinationCaseInsensitive.has_value());
    CHECK (*pf.destinationCaseInsensitive);
    checkClashes (plan, pf);
    // The only file the pre-flight created is its probe, in the destination folder, and it is gone again.
    REQUIRE (created.size() == 1);
    CHECK (created[0].parent_path() == f.out);
    CHECK (sv::pathToUtf8 (created[0].filename()).rfind (".sv-case-probe-", 0) == 0);
    CHECK (listNames (f.out).empty());

    created.clear();
    CopyItemSource src (folded);
    const auto rep = runExport (plan, f.request(), folded, src);
    checkRefusedExport (plan, rep);
    CHECK (created.size() == 1);          // the probe again, and nothing else
    CHECK (listNames (f.out).empty());    // no target, no staging folder, no probe
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("destination case: the real file system, whichever kind it is", "[export][case]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    const auto plan = f.plan();
    const bool sensitive = caseSensitiveAt (f.out);
    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *fsys);
    REQUIRE (pf.destinationCaseInsensitive.has_value());
    CHECK (*pf.destinationCaseInsensitive == ! sensitive);
    CHECK (listNames (f.out).empty());    // the probe is removed
    CopyItemSource src (*fsys);
    const auto rep = runExport (plan, f.request(), *fsys, src);
    if (sensitive)
    {
        INFO (pf.status.code + ": " + pf.status.message);
        CHECK (isNone (pf.status));
        CHECK (pf.clashes.empty());
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        CHECK (fs::is_regular_file (rep.target / "bass" / "two.wav"));
        CHECK (fs::is_regular_file (rep.target / "KICK.wav"));
    }
    else
    {
        checkClashes (plan, pf);
        checkRefusedExport (plan, rep);
        CHECK (listNames (f.out).empty());
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("destination case: a probe that cannot be created or removed is an error, never a pass", "[export][case]")
{
    Fixture f;
    const auto plan = f.plan();
    Faults faults;
    SECTION ("it cannot be created")
    {
        faults.denyCreateContaining = ".sv-case-probe-";
        FaultFs efs (faults);
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), efs);
        INFO (pf.status.message);
        CHECK (pf.status.code == errc::caseProbeFailed);
        CHECK (pf.status.message.find ("could not be created") != std::string::npos);
        CHECK (pf.status.message.find ("permission_denied") != std::string::npos);
        CHECK_FALSE (pf.destinationCaseInsensitive.has_value());
        CHECK (pf.clashes.empty());
        CopyItemSource src (efs);
        const auto rep = runExport (plan, f.request(), efs, src);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::caseProbeFailed);
        CHECK (rep.count (ItemState::done) == 0);
        CHECK (listNames (f.out).empty());
    }
    SECTION ("it cannot be removed: the error names it, so it can be removed by hand")
    {
        faults.failRemove = true;
        FaultFs efs (faults);
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), efs);
        INFO (pf.status.message);
        CHECK (pf.status.code == errc::caseProbeFailed);
        CHECK (pf.status.message.find ("could not be removed") != std::string::npos);
        CHECK (pf.status.message.find ("remove it by hand") != std::string::npos);
        CHECK_FALSE (pf.destinationCaseInsensitive.has_value());
        const auto left = listNames (f.out);
        REQUIRE (left.size() == 1);
        CHECK (pf.status.message.find (left[0]) != std::string::npos);
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("destination case: no probe where case cannot clash, or where the export is refused anyway", "[export][case]")
{
    Fixture f;
    std::vector<fs::path> created;
    Faults faults;
    faults.caseInsensitive = true;
    faults.onCreateFile = [&] (const fs::path& p) { created.push_back (p); };
    FaultFs folded (faults);

    // Case-insensitive rules: the planner already kept the names apart (suffixes), so nothing can clash.
    const auto apfsPlan = f.plan (TargetFs::apfs);
    auto pf = preflight (apfsPlan, f.out, TargetKind::folder, f.guard(), folded);
    CHECK_FALSE (pf.destinationCaseInsensitive.has_value());
    CHECK (created.empty());
    {
        CopyItemSource src (folded);
        const auto rep = runExport (apfsPlan, f.request(), folded, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        CHECK (rep.state == JobState::completed);
    }

    // A ZIP: its entries are not names on the destination's file system.
    created.clear();
    const auto plan = f.plan();
    pf = preflight (plan, f.out, TargetKind::zip, f.guard(), folded);
    CHECK_FALSE (pf.destinationCaseInsensitive.has_value());
    CHECK (created.empty());

    // A destination inside the library: refused, and no probe is written there.
    pf = preflight (plan, f.lib, TargetKind::folder, f.guard(), folded);
    CHECK (pf.status.code == errc::destinationInsideLibrary);
    CHECK_FALSE (pf.destinationCaseInsensitive.has_value());
    CHECK (created.empty());
    CHECK (snapshot (f.lib) == f.before);
}

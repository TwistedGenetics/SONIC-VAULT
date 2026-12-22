// Names the destination takes (name_not_accepted). A plan made with rules more permissive than the destination's
// own file system can hold names that file system refuses or silently changes: " * : < > ? \ |, a trailing dot,
// a trailing space. A Unicode-rules plan (the generic folder, SFZ, Decent Sampler and Push profiles) written on
// Windows, or onto an exFAT or FAT32 card on macOS, is such a case. Before anything is written the pre-flight
// probes the destination for exactly the features the plan's names have, and refuses the export with the names.
// Checked through FaultFs's emulation of Windows names on every platform, and on the real file system.
// Found by integration run 50951330923 on Windows: four profile read-back tests' exports failed part-way.
#include "ExportTestSupport.h"
#include "SourceGuard.h"

#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace svtest::exp;

namespace {

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes

    explicit Fixture (bool risky = true)
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add (risky ? "Night Breaks?" : "Night Breaks", {}, NodeKind::packProject);
        const auto drums = tree.add (risky ? "Drums & Perc." : "Drums & Perc", root);
        add (drums, 1, "kick.wav", risky ? "Kick <hard>" : "Kick hard");
        add (drums, 2, "snare.wav", risky ? "Snare?" : "Snare");
        add (root, 3, "pad.wav", risky ? "Pad*" : "Pad");
        add (root, 4, "plain.wav", "Plain");
        before = snapshot (lib); sources.emplace (lib);
    }
    void add (NodeId node, std::int64_t id, const std::string& file, const std::string& name)
    {
        auto i = makeOriginal (id, lib / file, svtest::sine (100.0 + 10.0 * (double) id, 0.5, 0.1, 44100), 44100, 1);
        i.name = name;
        tree.addItem (node, cat.add (i));
    }
    ExportPlan plan (TargetFs rulesFs)
    {
        ExportSettings s;
        s.rules = NameRules::forFs (rulesFs);
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        REQUIRE_FALSE (p->hasErrors());
        return *p;
    }
    LibraryGuard guard() const { LibraryGuard g; g.libraryRoots = { lib }; return g; }
    ExportRequest request (TargetKind kind = TargetKind::folder) const
    {
        ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard = guard();
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-22T03:00:00.000Z";
        return r;
    }
};

std::set<std::string> featuresOf (const Preflight& pf)
{
    std::set<std::string> out;
    for (const auto& n : pf.unacceptedNames) out.insert (n.feature);
    return out;
}

} // namespace

TEST_CASE ("destination names: a destination that does not take the plan's names refuses the export before anything is written",
           "[export][names]")
{
    Fixture f;
    std::vector<fs::path> created;
    Faults faults;
    faults.windowsNames = true;
    faults.onCreateFile = [&] (const fs::path& p) { created.push_back (p); };
    FaultFs windows (faults);
    const auto plan = f.plan (TargetFs::apfs);   // APFS rules keep ? * < > and a trailing dot
    REQUIRE (plan.rootName == "Night Breaks?");

    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), windows);
    REQUIRE (pf.status.code == errc::nameNotAccepted);
    CHECK (featuresOf (pf) == std::set<std::string> { "*", "<", ">", "?", "a trailing dot" });
    for (const auto& n : pf.unacceptedNames)
    {
        INFO (n.feature << ": " << n.reason);
        CHECK_FALSE (n.path.empty());
        CHECK (n.names == (n.feature == "?" ? 2u : 1u));           // the pack's own name and "Snare?"
        CHECK (n.reason.find (n.path) != std::string::npos);
    }
    CHECK (pf.status.message.find ("6 names") != std::string::npos);
    CHECK (pf.status.message.find ("Nothing was written") != std::string::npos);
    // Only probes were created, all in the destination folder, and all are gone again.
    REQUIRE_FALSE (created.empty());
    for (const auto& p : created)
    {
        CHECK (p.parent_path() == f.out);
        CHECK (sv::pathToUtf8 (p.filename()).rfind (".sv-name-probe-", 0) == 0);
    }
    CHECK (listNames (f.out).empty());

    // The export itself is refused the same way: a failed job with that reason, nothing written, nothing left.
    CopyItemSource src (windows);
    const auto rep = runExport (plan, f.request(), windows, src);
    CHECK (rep.state == JobState::failed);
    CHECK (rep.destinationError.code == errc::nameNotAccepted);
    for (const auto& o : rep.items) CHECK (o.state != ItemState::done);
    CHECK (listNames (f.out).empty());
    CHECK (snapshot (f.lib) == f.before);

    // A ZIP holds the names inside the archive: only the archive's own name is at the destination.
    const auto zip = preflight (plan, f.out, TargetKind::zip, f.guard(), windows);
    REQUIRE (zip.status.code == errc::nameNotAccepted);
    CHECK (featuresOf (zip) == std::set<std::string> { "?" });
    CHECK (listNames (f.out).empty());
}

TEST_CASE ("destination names: planned with the destination's own rules, the same pack is written there", "[export][names]")
{
    Fixture f;
    Faults faults;
    faults.windowsNames = true;
    FaultFs windows (faults);
    for (auto rules : { TargetFs::exfat, TargetFs::fat32, TargetFs::ntfs })
    {
        INFO (targetFsName (rules));
        const auto plan = f.plan (rules);
        const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), windows);
        CHECK (isNone (pf.status));
        CHECK (pf.unacceptedNames.empty());
        CopyItemSource src (windows);
        const auto rep = runExport (plan, f.request(), windows, src);
        INFO (rep.destinationError.code << ": " << rep.destinationError.message << itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        // Every planned file is where the plan says, under the name the plan says (nothing was changed on the way).
        for (const auto& item : plan.items) CHECK (fs::is_regular_file (f.out / sv::utf8ToPath (plan.rootName) / sv::utf8ToPath (item.relativePath)));
        std::error_code ec;
        fs::remove_all (f.out / sv::utf8ToPath (plan.rootName), ec);
        CHECK (listNames (f.out).empty());
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("destination names: the real file system is asked, whichever kind it is, and no probe is left", "[export][names]")
{
    Fixture f;
    auto real = makeRealExportFs();
    const auto plan = f.plan (TargetFs::apfs);
    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), *real);
    CHECK (listNames (f.out).empty());
    CopyItemSource src (*real);
    const auto rep = runExport (plan, f.request(), *real, src);
    INFO (rep.destinationError.code << ": " << rep.destinationError.message << itemErrors (rep));
    if (isNone (pf.status))
    {
        // This file system takes the names (Linux, macOS on APFS): the export is written with them.
        CHECK (pf.unacceptedNames.empty());
        REQUIRE (rep.state == JobState::completed);
        for (const auto& item : plan.items) CHECK (fs::is_regular_file (f.out / sv::utf8ToPath (plan.rootName) / sv::utf8ToPath (item.relativePath)));
    }
    else
    {
        // It does not (Windows): refused with the names, before anything was written. Never a job that fails part-way.
        CHECK (pf.status.code == errc::nameNotAccepted);
        CHECK_FALSE (pf.unacceptedNames.empty());
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::nameNotAccepted);
        CHECK (listNames (f.out).empty());
        // And with the destination's rules the same pack is written.
        const auto again = f.plan (TargetFs::ntfs);
        const auto rep2 = runExport (again, f.request(), *real, src);
        INFO (rep2.destinationError.code << ": " << rep2.destinationError.message << itemErrors (rep2));
        CHECK (rep2.state == JobState::completed);
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("destination names: nothing is probed for plain names, or where no file can be made at all", "[export][names]")
{
    {
        Fixture f (false);
        std::vector<fs::path> created;
        Faults faults;
        faults.windowsNames = true;
        faults.onCreateFile = [&] (const fs::path& p) { created.push_back (p); };
        FaultFs windows (faults);
        const auto pf = preflight (f.plan (TargetFs::apfs), f.out, TargetKind::folder, f.guard(), windows);
        CHECK (isNone (pf.status));
        CHECK (created.empty());                                    // plain names: no probe at all
    }
    {
        // A destination where no file can be created is not a matter of names: the name check stays silent,
        // and the export's own checks report the folder (here: when the job tries to write).
        Fixture f;
        Faults faults;
        faults.windowsNames = true;
        faults.denyCreateContaining = ".sv-";
        FaultFs denied (faults);
        const auto pf = preflight (f.plan (TargetFs::apfs), f.out, TargetKind::folder, f.guard(), denied);
        CHECK (pf.status.code != errc::nameNotAccepted);
        CHECK (pf.unacceptedNames.empty());
        CHECK (listNames (f.out).empty());
    }
}

TEST_CASE ("destination names: Windows device names are refused by rule, before anything is written, and never probed", "[export][names]")
{
    CHECK (isWindowsDeviceName ("CON"));
    CHECK (isWindowsDeviceName ("con.wav"));
    CHECK (isWindowsDeviceName ("NUL.tar.gz"));
    CHECK (isWindowsDeviceName ("Aux "));
    CHECK (isWindowsDeviceName ("COM1"));
    CHECK (isWindowsDeviceName ("lpt9.sfz"));
    CHECK_FALSE (isWindowsDeviceName ("CONSOLE.wav"));
    CHECK_FALSE (isWindowsDeviceName ("COM0"));
    CHECK_FALSE (isWindowsDeviceName ("COM10"));
    CHECK_FALSE (isWindowsDeviceName ("my con.wav"));
    CHECK_FALSE (isWindowsDeviceName ("Kick.con"));
    CHECK_FALSE (isWindowsDeviceName (""));

    Fixture f (false);
    const auto aux = f.tree.add ("AUX", f.root);                    // a folder named after a device
    f.add (aux, 5, "send.wav", "Send");
    f.add (f.root, 6, "null.wav", "nul");                          // and a sample: written as "nul.wav"
    f.before = snapshot (f.lib);                                    // the two sources just added are the fixture's own
    f.sources->accept();
    const auto plan = f.plan (TargetFs::apfs);                      // APFS rules keep both names
    std::vector<fs::path> created;
    Faults faults;
    faults.windowsNames = true;
    faults.onCreateFile = [&] (const fs::path& p) { created.push_back (p); };
    FaultFs windows (faults);

    const auto pf = preflight (plan, f.out, TargetKind::folder, f.guard(), windows);
    REQUIRE (pf.status.code == errc::nameNotAccepted);
    REQUIRE (pf.unacceptedNames.size() == 1);
    CHECK (pf.unacceptedNames[0].feature == "a Windows device name");
    CHECK (pf.unacceptedNames[0].names == 2);
    CHECK (pf.status.message.find ("Windows device name") != std::string::npos);
    CHECK (created.empty());                                        // a rule: nothing was created to find out
    CHECK (listNames (f.out).empty());

    CopyItemSource src (windows);
    const auto rep = runExport (plan, f.request(), windows, src);
    CHECK (rep.state == JobState::failed);
    CHECK (rep.destinationError.code == errc::nameNotAccepted);
    CHECK (listNames (f.out).empty());

    // Planned with a Windows or FAT file system's rules, the names are changed and the pack is written.
    const auto safe = f.plan (TargetFs::ntfs);
    CHECK (isNone (preflight (safe, f.out, TargetKind::folder, f.guard(), windows).status));
    // A system that takes such names (macOS, Linux) is not refused them.
    FaultFs plain;
    if (! plain.refusesDeviceNames())
        CHECK (isNone (preflight (plan, f.out, TargetKind::folder, f.guard(), plain).status));
    CHECK (snapshot (f.lib) == f.before);
}

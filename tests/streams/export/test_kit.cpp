// Kit builder (F-20; architecture §9.1): a kit planned through the ordinary planner and written with its
// program; every structural problem is an issue; a layer whose item failed is left out and named. The
// written kit is checked by prototypes/export/validate_export.py (independent readers) as well.
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/Kit.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

namespace {

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockCatalogue cat;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        cat.add (makeOriginal (1, lib / "Kick soft.wav", svtest::sine (55, 0.4, 0.2, 44100), 44100, 1));
        cat.add (makeOriginal (2, lib / "Kick hard.wav", svtest::sine (55, 0.9, 0.2, 44100), 44100, 1));
        for (int i = 3; i <= 5; ++i)
            cat.add (makeOriginal (i, lib / ("Snare " + std::to_string (i - 2) + ".wav"), svtest::noise (0.5, 0.15, 44100, (std::uint32_t) i), 44100, 1, 24));
        cat.add (makeOriginal (6, lib / "Hat.wav", svtest::sine (8000, 0.3, 0.05, 44100, 2), 44100, 2));   // stereo
        before = snapshot (lib); sources.emplace (lib);
    }
    static KitLayer layer (std::int64_t id, int lo = 1, int hi = 127, int rr = 0) { return { { ItemRef::Kind::sample, id }, lo, hi, rr }; }
    static KitSpec kit()
    {
        KitSpec k;
        k.name = "Break Kit";
        k.pads = {
            { "Kick", 36, { layer (1, 1, 63), layer (2, 64, 127) } },
            { "Snare", 38, { layer (3, 1, 127, 1), layer (4, 1, 127, 2), layer (5, 1, 127, 3) } },
            { "Hat", 42, { layer (6) } },
            { "Hat again", 44, { layer (6) } },   // one item on two pads: exported once
        };
        return k;
    }
};

bool hasIssue (const KitPlan& kp, const std::string& code, KitIssue::Severity sev = KitIssue::Severity::error)
{
    return std::any_of (kp.issues.begin(), kp.issues.end(), [&] (const KitIssue& i) { return i.code == code && i.severity == sev; });
}

std::string describe (const KitPlan& kp)
{
    std::string s;
    for (const auto& i : kp.issues) s += i.code + ": " + i.detail + "\n";
    for (const auto& i : kp.plan.issues) s += "plan " + i.code + ": " + i.detail + "\n";
    return s;
}

} // namespace

TEST_CASE ("kit builder: a kit is planned once per item and written with its program", "[export][kit]")
{
    Fixture f;
    for (auto format : { ProgramFormat::sfz, ProgramFormat::decentSampler })
    {
        auto spec = Fixture::kit();
        spec.format = format;
        auto kp = planKit (spec, f.cat, {});
        REQUIRE_OK (kp);
        INFO (describe (*kp));
        CHECK_FALSE (kp->hasErrors());
        CHECK (kp->issues.empty());
        CHECK (kp->plan.items.size() == 6);                          // six distinct items for seven layers
        CHECK (kp->uses[2][0] == kp->uses[3][0]);                    // the hat, once
        CHECK (kp->plan.rootName == "Break Kit");

        auto fsys = makeRealExportFs();
        CopyItemSource src (*fsys);
        ExportRequest req;
        req.destinationParent = f.out / (format == ProgramFormat::sfz ? "sfz" : "ds");
        fs::create_directories (req.destinationParent);
        req.guard.libraryRoots = { f.lib };
        req.jobId = sv::newUuid();
        req.createdAt = "2026-12-02T13:00:00.000Z";
        req.extraFiles = [&] (const ExportPlan&, const std::vector<ItemOutcome>& o) { return kitPrograms (spec, *kp, o); };
        req.plannedExtraFiles = { kitProgramPath (spec, *kp) };
        const auto rep = runExport (kp->plan, req, *fsys, src);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        REQUIRE (rep.extraFiles.size() == 1);
        CHECK (rep.extraFiles[0].relativePath == kitProgramPath (spec, *kp));
        CHECK (rep.extraFiles[0].zones == 7);
        const auto text = readBytes (rep.target / sv::utf8ToPath (rep.extraFiles[0].relativePath));
        if (format == ProgramFormat::sfz)
        {
            CHECK (text.find ("lokey=36 hikey=36 pitch_keycenter=36 lovel=1 hivel=63") != std::string::npos);
            CHECK (text.find ("lovel=64 hivel=127") != std::string::npos);
            CHECK (text.find ("seq_length=3 seq_position=3") != std::string::npos);
            CHECK (text.find ("lokey=44 hikey=44") != std::string::npos);
        }
        else
            CHECK (text.find ("rootNote=\"42\"") != std::string::npos);
        const std::string python = SV_PYTHON3;
        if (python.empty()) SKIP ("python3 was not found when configuring; the independent readers did not run");
        CHECK (runProgram ({ python, "-I", sv::pathToUtf8 (svtest::sourceDir() / "prototypes/export/validate_export.py"),
                             sv::pathToUtf8 (rep.target) }) == 0);
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("kit builder: every structural problem is an issue, never a silent change", "[export][kit]")
{
    Fixture f;
    using Sev = KitIssue::Severity;
    auto plan = [&] (KitSpec k)
    {
        auto kp = planKit (k, f.cat, {});
        REQUIRE_OK (kp);
        return *kp;
    };
    CHECK (hasIssue (plan ({ "Empty", {}, 0, 0, ProgramFormat::sfz }), "empty-kit"));
    auto k = Fixture::kit();
    k.maxPads = 3;
    k.maxLayersPerPad = 2;
    const auto limited = plan (k);
    CHECK (hasIssue (limited, "too-many-pads"));
    CHECK (hasIssue (limited, "too-many-layers"));      // the snare's three
    k = Fixture::kit();
    k.pads[1].note = 36;
    CHECK (hasIssue (plan (k), "duplicate-note"));
    k = Fixture::kit();
    k.pads[0].note = 128;
    CHECK (hasIssue (plan (k), "note-out-of-range"));
    k = Fixture::kit();
    k.pads.push_back ({ "Nothing", 50, {} });
    const auto empty = plan (k);
    CHECK (hasIssue (empty, "empty-pad", Sev::warning));
    CHECK_FALSE (empty.hasErrors());
    k = Fixture::kit();
    k.pads[0].layers[0].hiVel = 200;
    CHECK (hasIssue (plan (k), "bad-velocity"));
    k = Fixture::kit();
    k.pads[0].layers[0].hiVel = 80;                     // 1..80 overlaps 64..127
    CHECK (hasIssue (plan (k), "overlapping-layers"));
    k = Fixture::kit();
    k.pads[1].layers[2].roundRobin = 2;                 // positions 1, 2, 2
    CHECK (hasIssue (plan (k), "bad-round-robin"));
    k = Fixture::kit();
    k.pads[0].layers.pop_back();                        // only 1..63
    CHECK (hasIssue (plan (k), "velocity-gap", Sev::warning));
    k = Fixture::kit();
    k.pads[2].layers[0].item.id = 99;                   // not in the catalogue
    const auto missing = plan (k);
    CHECK (hasIssue (missing, "missing-item"));
    CHECK (missing.hasErrors());
    // A name SFZ cannot hold in a sample path ('=' is an opcode separator): refused before the export.
    f.cat.at ({ ItemRef::Kind::sample, 6 }).name = "Hat=open";
    ExportSettings ext4;
    ext4.rules = NameRules::forFs (TargetFs::ext4);
    auto refused = planKit (Fixture::kit(), f.cat, ext4);
    REQUIRE_OK (refused);
    INFO (describe (*refused));
    CHECK (hasIssue (*refused, "program-refused"));
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("kit builder: a layer whose item was not written is left out of the program and named", "[export][kit]")
{
    Fixture f;
    const auto spec = Fixture::kit();
    auto kp = planKit (spec, f.cat, {});
    REQUIRE_OK (kp);
    std::vector<ItemOutcome> outcomes (kp->plan.items.size());
    for (auto& o : outcomes) o.state = ItemState::done;
    outcomes[kp->uses[1][1]].state = ItemState::failed;   // the second snare
    const auto files = kitPrograms (spec, *kp, outcomes);
    REQUIRE (files.size() == 1);
    CHECK (files[0].zones == 6);
    REQUIRE (files[0].notes.size() == 1);
    CHECK (files[0].notes[0].find ("pad 2") != std::string::npos);
    for (auto& o : outcomes) o.state = ItemState::failed;
    CHECK (kitPrograms (spec, *kp, outcomes).empty());      // nothing written: no program
}

TEST_CASE ("kit builder, MPC XPM (D-51): a drum program per kit, unverified; round robins and too many layers are issues", "[export][kit][xpm]")
{
    Fixture f;
    // The fixture's kit has a three-step round robin: an MPC program cannot hold it yet, which is an error.
    auto withRoundRobin = Fixture::kit();
    withRoundRobin.format = ProgramFormat::mpcXpm;
    auto refused = planKit (withRoundRobin, f.cat, {});
    REQUIRE_OK (refused);
    INFO (describe (*refused));
    CHECK (refused->hasErrors());
    CHECK (hasIssue (*refused, "program-refused"));
    CHECK (hasIssue (*refused, unverifiedIssueCode, KitIssue::Severity::warning));

    // Five layers on one pad: over the four an XPM instrument is written with.
    KitSpec five;
    five.name = "Five";
    five.format = ProgramFormat::mpcXpm;
    five.pads = { { "Stack", 36, { Fixture::layer (1, 1, 20), Fixture::layer (2, 21, 40), Fixture::layer (3, 41, 60), Fixture::layer (4, 61, 80),
                                   Fixture::layer (5, 81, 127) } } };
    auto tooMany = planKit (five, f.cat, {});
    REQUIRE_OK (tooMany);
    CHECK (hasIssue (*tooMany, "program-refused"));

    // Velocity layers only: written, with the pads' notes in the pad map, every item once.
    KitSpec kit;
    kit.name = "MPC Kit";
    kit.format = ProgramFormat::mpcXpm;
    kit.pads = { { "Kick", 36, { Fixture::layer (1, 1, 63), Fixture::layer (2, 64, 127) } },
                 { "Snare", 38, { Fixture::layer (3) } },
                 { "Hat", 42, { Fixture::layer (6) } },
                 { "Hat again", 44, { Fixture::layer (6) } } };
    auto kp = planKit (kit, f.cat, {});
    REQUIRE_OK (kp);
    INFO (describe (*kp));
    CHECK_FALSE (kp->hasErrors());
    CHECK (hasIssue (*kp, unverifiedIssueCode, KitIssue::Severity::warning));
    CHECK (kitProgramPath (kit, *kp) == "MPC Kit.xpm");
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    ExportRequest req;
    req.destinationParent = f.out / "xpm";
    fs::create_directories (req.destinationParent);
    req.guard.libraryRoots = { f.lib };
    req.jobId = sv::newUuid();
    req.createdAt = "2026-12-15T09:00:00.000Z";
    req.extraFiles = [&] (const ExportPlan&, const std::vector<ItemOutcome>& o) { return kitPrograms (kit, *kp, o); };
    req.plannedExtraFiles = { kitProgramPath (kit, *kp) };
    const auto rep = runExport (kp->plan, req, *fsys, src);
    INFO (itemErrors (rep));
    REQUIRE (rep.state == JobState::completed);
    REQUIRE (rep.extraFiles.size() == 1);
    CHECK (rep.extraFiles[0].kind == "xpm");
    CHECK (rep.extraFiles[0].zones == 5);
    REQUIRE_FALSE (rep.extraFiles[0].notes.empty());
    CHECK (rep.extraFiles[0].notes.front() == xpmUnverifiedNote);
    const auto text = readBytes (rep.target / "MPC Kit.xpm");
    CHECK (text.find ("<Program type=\"Drum\">") != std::string::npos);
    CHECK (text.find ("<PadNote number=\"4\">\n        <Note>44</Note>") != std::string::npos);
    CHECK (text.find ("<VelStart>64</VelStart>") != std::string::npos);
    CHECK (text.find ("<SampleFile>Hat.wav</SampleFile>") != std::string::npos);
    CHECK (snapshot (f.lib) == f.before);
}

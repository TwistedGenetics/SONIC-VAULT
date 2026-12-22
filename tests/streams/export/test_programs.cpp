// SFZ and Decent Sampler program writers (architecture §9). SFZ output is parsed back by a small parser
// written here (independent of the writer); Decent Sampler output by Python's xml.etree. Both formats are
// written from the author's knowledge of their documentation (profiles: to verify).
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/Programs.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#include <cstdlib>
#include <sstream>

using namespace svtest::exp;

namespace {

/** Test-side SFZ reader: headers, opcodes, `//` comments, `sample=` read to the end of its line. */
std::vector<std::map<std::string, std::string>> parseSfzRegions (const std::string& text)
{
    std::vector<std::map<std::string, std::string>> regions;
    bool inRegion = false;
    std::istringstream in (text);
    std::string line;
    while (std::getline (in, line))
    {
        if (auto c = line.find ("//"); c != std::string::npos) line.erase (c);
        std::size_t i = 0;
        while (i < line.size())
        {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            if (i >= line.size()) break;
            if (line[i] == '<')
            {
                const auto close = line.find ('>', i);
                REQUIRE (close != std::string::npos);
                const auto header = line.substr (i, close - i + 1);
                inRegion = header == "<region>";
                if (inRegion) regions.emplace_back();
                i = close + 1;
                continue;
            }
            const auto eq = line.find ('=', i);
            REQUIRE (eq != std::string::npos);
            const auto key = line.substr (i, eq - i);
            std::string value;
            if (key == "sample") { value = line.substr (eq + 1); i = line.size(); }
            else
            {
                auto end = line.find_first_of (" \t", eq + 1);
                if (end == std::string::npos) end = line.size();
                value = line.substr (eq + 1, end - eq - 1);
                i = end;
            }
            if (inRegion) regions.back()[key] = value;
        }
    }
    return regions;
}

Zone zone (std::string sample, int lo, int hi, int root)
{
    Zone z;
    z.sample = std::move (sample);
    z.loKey = lo; z.hiKey = hi; z.rootKey = root;
    return z;
}

int runPython (const fs::path& script, const std::vector<std::string>& args)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return -1;
    std::vector<std::string> argv { python, "-I", sv::pathToUtf8 (script) };
    argv.insert (argv.end(), args.begin(), args.end());
    return runProgram (argv);
}

} // namespace

TEST_CASE ("key ranges reach halfway to the neighbouring roots", "[export][programs]")
{
    CHECK (splitKeyRanges ({ 60 }) == std::vector<std::pair<int, int>> { { 0, 127 } });
    CHECK (splitKeyRanges ({ 30, 36, 43 }) == std::vector<std::pair<int, int>> { { 0, 33 }, { 34, 39 }, { 40, 127 } });
    CHECK (splitKeyRanges ({ 60, 61 }) == std::vector<std::pair<int, int>> { { 0, 60 }, { 61, 127 } });
}

TEST_CASE ("SFZ writer: regions parse back with every opcode", "[export][programs][sfz]")
{
    Program p;
    p.name = "Bass";
    p.zones = { zone ("Reese F#1.wav", 0, 33, 30), zone ("Reese C2.wav", 34, 127, 36) };
    p.zones[1].seqLength = 2;
    p.zones[1].seqPosition = 2;
    p.zones[0].loop = LoopMode::loopContinuous;
    p.zones[0].loopStart = 100;
    p.zones[0].loopEnd = 999;
    auto text = writeSfz (p);
    REQUIRE (text.ok());
    const auto regions = parseSfzRegions (*text);
    REQUIRE (regions.size() == 2);
    CHECK (regions[0].at ("sample") == "Reese F#1.wav");   // spaces kept: the path is read to the end of the line
    CHECK (regions[0].at ("lokey") == "0");
    CHECK (regions[0].at ("hikey") == "33");
    CHECK (regions[0].at ("pitch_keycenter") == "30");
    CHECK (regions[0].at ("lovel") == "1");
    CHECK (regions[0].at ("hivel") == "127");
    CHECK (regions[0].at ("loop_mode") == "loop_continuous");
    CHECK (regions[0].at ("loop_start") == "100");
    CHECK (regions[0].at ("loop_end") == "999");
    CHECK (regions[1].at ("seq_length") == "2");
    CHECK (regions[1].at ("seq_position") == "2");
    CHECK (regions[1].count ("loop_mode") == 0);
    CHECK (text->find ("program-sfz/0.1") != std::string::npos);
}

TEST_CASE ("SFZ writer refuses what a parser could misread", "[export][programs][sfz]")
{
    for (const char* bad : { "a=b.wav", "x<region>.wav", "two\nlines.wav", "" })
    {
        Program p;
        p.zones = { zone (bad, 0, 127, 60) };
        CHECK_FALSE (writeSfz (p).ok());
    }
    Program reversed;
    reversed.zones = { zone ("a.wav", 70, 60, 65) };
    CHECK_FALSE (writeSfz (reversed).ok());
    Program loopWithoutEnd;
    loopWithoutEnd.zones = { zone ("a.wav", 0, 127, 60) };
    loopWithoutEnd.zones[0].loop = LoopMode::loopContinuous;
    CHECK_FALSE (writeSfz (loopWithoutEnd).ok());
    Program rr;
    rr.zones = { zone ("a.wav", 0, 127, 60) };
    rr.zones[0].seqLength = 2;
    rr.zones[0].seqPosition = 3;
    CHECK_FALSE (writeSfz (rr).ok());
}

TEST_CASE ("Decent Sampler writer escapes XML", "[export][programs][dspreset]")
{
    Program p;
    p.name = "Bass & \"Sub\"";
    p.zones = { zone ("Bass & Sub <1>.wav", 0, 127, 36) };
    p.zones[0].sample = "Bass & Sub 'one'.wav";
    auto x = writeDecentSampler (p);
    REQUIRE (x.ok());
    CHECK (x->find ("name=\"Bass &amp; &quot;Sub&quot;\"") != std::string::npos);
    CHECK (x->find ("path=\"Bass &amp; Sub &apos;one&apos;.wav\"") != std::string::npos);
    CHECK (x->find ("<DecentSampler minVersion=\"1.0.0\">") != std::string::npos);
}

namespace {

struct ProgramFixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root, drums, bass;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    ProgramFixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Kit Pack", {}, NodeKind::packProject);
        drums = tree.add ("Drums", root);
        bass = tree.add ("Bass & Sub", root);
        tree.addItem (drums, cat.add (makeOriginal (1, lib / "kick.wav", svtest::sine (55, 0.8, 0.2, 44100), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (2, lib / "snare.wav", svtest::noise (0.5, 0.2, 44100, 2), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (3, lib / "hat.wav", svtest::noise (0.3, 0.1, 44100, 3), 44100, 1)));
        int id = 10;
        for (int note : { 30, 36, 36, 43 })
        {
            auto info = makeOriginal (id, lib / ("bass" + std::to_string (id) + ".wav"), svtest::saw (440.0 * std::pow (2.0, (note - 69) / 12.0), 0.5, 0.3, 44100), 44100, 1);
            info.rootMidi = note;
            info.name = "Reese " + std::to_string (id);
            tree.addItem (bass, cat.add (info));
            ++id;
        }
        before = snapshot (lib); sources.emplace (lib);
    }
    ExportRequest request()
    {
        ExportRequest r;
        r.destinationParent = out;
        r.guard.libraryRoots = { lib };
        r.jobId = "0190c2a1-7e00-7000-8000-0000000000b1";
        r.createdAt = "2026-12-02T09:00:00.000Z";
        return r;
    }
};

} // namespace

TEST_CASE ("SFZ programs are written with the export and reference only written files", "[export][programs][sfz]")
{
    ProgramFixture f;
    f.cat.at ({ ItemRef::Kind::sample, 1 }).sourcePath = f.lib / "missing-kick.wav";   // this item fails
    ExportSettings s;
    s.pack.name = "Kit Pack";
    auto plan = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (plan.ok());
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    auto req = f.request();
    req.extraFiles = [] (const ExportPlan& p, const std::vector<ItemOutcome>& o) { return buildPrograms (p, o, { ProgramFormat::sfz }); };
    const auto rep = runExport (*plan, req, *fsys, src);
    REQUIRE (rep.state == JobState::completedWithErrors);
    REQUIRE (rep.extraFiles.size() == 2);

    const auto pack = f.out / "Kit Pack";
    const auto drums = parseSfzRegions (readBytes (pack / "Drums" / "Drums.sfz"));
    REQUIRE (drums.size() == 2);                                   // the failed kick is left out
    CHECK (drums[0].at ("sample") == "snare.wav");
    CHECK (drums[0].at ("lokey") == "36");
    CHECK (drums[0].at ("hikey") == "36");
    CHECK (drums[1].at ("pitch_keycenter") == "37");
    CHECK (drums[0].at ("loop_mode") == "one_shot");
    for (const auto& r : drums) CHECK (fs::exists (pack / "Drums" / sv::utf8ToPath (r.at ("sample"))));

    const auto bassDir = pack / sv::utf8ToPath ("Bass & Sub");
    const auto bass = parseSfzRegions (readBytes (bassDir / sv::utf8ToPath ("Bass & Sub.sfz")));
    REQUIRE (bass.size() == 4);
    CHECK (bass[0].at ("pitch_keycenter") == "30");
    CHECK (bass[0].at ("hikey") == "33");
    CHECK (bass[1].at ("pitch_keycenter") == "36");
    CHECK (bass[1].at ("lokey") == "34");
    CHECK (bass[1].at ("seq_length") == "2");                     // two items share root 36: round robin
    CHECK (bass[2].at ("seq_position") == "2");
    CHECK (bass[3].at ("lokey") == "40");
    CHECK (bass[3].at ("hikey") == "127");
    for (const auto& r : bass) CHECK (fs::exists (bassDir / sv::utf8ToPath (r.at ("sample"))));

    auto m = sv::json::parse (readBytes (pack / manifestFileName));
    REQUIRE (m.has_value());
    REQUIRE ((*m)["programs"].items().size() == 2);
    for (const auto& prog : (*m)["programs"].items())
    {
        const auto file = pack / sv::utf8ToPath (prog["path"].asString());
        CHECK (prog["output_sha256"].asString() == sv::sha256Hex (readBytes (file)));
        CHECK (prog["kind"].asString() == "sfz");
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("Decent Sampler presets read back with Python xml.etree", "[export][programs][dspreset]")
{
    ProgramFixture f;
    ExportSettings s;
    s.pack.name = "Kit Pack";
    auto plan = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (plan.ok());
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    auto req = f.request();
    req.extraFiles = [] (const ExportPlan& p, const std::vector<ItemOutcome>& o) { return buildPrograms (p, o, { ProgramFormat::decentSampler }); };
    const auto rep = runExport (*plan, req, *fsys, src);
    REQUIRE (rep.state == JobState::completed);
    const auto bassDir = f.out / "Kit Pack" / sv::utf8ToPath ("Bass & Sub");
    sv::json::Value spec = sv::json::Value::object();
    spec.set ("group", "Bass & Sub");
    spec.set ("round_robin", true);
    sv::json::Value samples = sv::json::Value::array();
    const int roots[] = { 30, 36, 36, 43 }, lo[] = { 0, 34, 34, 40 }, hi[] = { 33, 39, 39, 127 }, pos[] = { 1, 1, 2, 1 };
    for (int i = 0; i < 4; ++i)
    {
        sv::json::Value v = sv::json::Value::object();
        v.set ("path", "Reese " + std::to_string (10 + i) + ".wav");   // named by the template {name}
        v.set ("rootNote", roots[i]);
        v.set ("loNote", lo[i]);
        v.set ("hiNote", hi[i]);
        v.set ("loVel", 1);
        v.set ("hiVel", 127);
        v.set ("seqPosition", pos[i]);
        samples.push (std::move (v));
    }
    spec.set ("samples", std::move (samples));
    std::ofstream (f.tmp.path / "spec.json") << sv::json::write (spec);
    const int rc = runPython (svtest::sourceDir() / "tests/streams/export/program_readback.py",
                              { sv::pathToUtf8 (bassDir / sv::utf8ToPath ("Bass & Sub.dspreset")), sv::pathToUtf8 (f.tmp.path / "spec.json") });
    if (rc == -1) SKIP ("python3 was not found when configuring; the independent read-back did not run");
    CHECK (rc == 0);
    CHECK (snapshot (f.lib) == f.before);
}

// ---- MPC XPM (D-51: written from public format knowledge; hardware compatibility unverified) --------------

namespace {

sv::json::Value xpmLayer (const std::string& file, int lo, int hi, std::optional<int> root = std::nullopt)
{
    sv::json::Value l = sv::json::Value::object();
    l.set ("file", file);
    sv::json::Value vel = sv::json::Value::array();
    vel.push (lo);
    vel.push (hi);
    l.set ("vel", std::move (vel));
    if (root) l.set ("root", *root);
    return l;
}

} // namespace

TEST_CASE ("MPC XPM programs are written with the export, read back with Python xml.etree, and marked unverified everywhere",
           "[export][programs][xpm]")
{
    ProgramFixture f;
    ExportSettings s;
    s.pack.name = "Kit Pack";
    auto plan = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (plan.ok());
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    auto req = f.request();
    req.extraFiles = [] (const ExportPlan& p, const std::vector<ItemOutcome>& o) { return buildPrograms (p, o, { ProgramFormat::mpcXpm }); };
    req.plannedExtraFiles = programPaths (*plan, { ProgramFormat::mpcXpm });
    CHECK (req.plannedExtraFiles == std::vector<std::string> { "Drums/Drums.xpm", "Bass & Sub/Bass & Sub.xpm" });
    const auto rep = runExport (*plan, req, *fsys, src);
    REQUIRE (rep.state == JobState::completed);
    REQUIRE (rep.extraFiles.size() == 2);
    for (const auto& x : rep.extraFiles)
    {
        INFO (x.relativePath);
        CHECK (x.kind == "xpm");
        REQUIRE_FALSE (x.notes.empty());
        CHECK (x.notes.front() == xpmUnverifiedNote);                 // the job report says it
    }
    // the bass folder has two items on root 36: only round-robin step 1 is written, and the note says so
    CHECK (rep.extraFiles[1].zones == 4);
    CHECK (std::any_of (rep.extraFiles[1].notes.begin(), rep.extraFiles[1].notes.end(),
                        [] (const std::string& n) { return n.find ("1 round-robin step was left out") != std::string::npos; }));

    const auto pack = f.out / "Kit Pack";
    auto m = sv::json::parse (readBytes (pack / manifestFileName));
    REQUIRE (m.has_value());
    REQUIRE ((*m)["programs"].items().size() == 2);
    for (const auto& prog : (*m)["programs"].items())
    {
        CHECK (prog["kind"].asString() == "xpm");
        CHECK (prog["notes"].items().front().asString() == xpmUnverifiedNote);   // the manifest says it
        CHECK (prog["output_sha256"].asString() == sv::sha256Hex (readBytes (pack / sv::utf8ToPath (prog["path"].asString()))));
    }

    // Drum program: one instrument per item, on consecutive pad notes from 36.
    sv::json::Value drum = sv::json::Value::object();
    drum.set ("type", "Drum");
    drum.set ("name", "Drums");
    sv::json::Value di = sv::json::Value::array();
    int note = 36;
    for (const char* file : { "kick.wav", "snare.wav", "hat.wav" })
    {
        sv::json::Value inst = sv::json::Value::object();
        inst.set ("pad_note", note++);
        sv::json::Value layers = sv::json::Value::array();
        layers.push (xpmLayer (file, 1, 127));
        inst.set ("layers", std::move (layers));
        di.push (std::move (inst));
    }
    drum.set ("instruments", std::move (di));
    std::ofstream (f.tmp.path / "drum.json") << sv::json::write (drum);

    // Keygroup program: key ranges halfway between roots; RootNote is the MIDI root plus one (to verify).
    sv::json::Value kg = sv::json::Value::object();
    kg.set ("type", "Keygroup");
    kg.set ("name", "Bass & Sub");
    sv::json::Value ki = sv::json::Value::array();
    const int lo[] = { 0, 34, 40 }, hi[] = { 33, 39, 127 }, root[] = { 30, 36, 43 };
    const char* files[] = { "Reese 10.wav", "Reese 11.wav", "Reese 13.wav" };
    for (int i = 0; i < 3; ++i)
    {
        sv::json::Value inst = sv::json::Value::object();
        inst.set ("low", lo[i]);
        inst.set ("high", hi[i]);
        sv::json::Value layers = sv::json::Value::array();
        layers.push (xpmLayer (files[i], 1, 127, root[i] + 1));
        inst.set ("layers", std::move (layers));
        ki.push (std::move (inst));
    }
    kg.set ("instruments", std::move (ki));
    std::ofstream (f.tmp.path / "keygroup.json") << sv::json::write (kg);

    const auto script = svtest::sourceDir() / "tests/streams/export/xpm_readback.py";
    const int rcDrum = runPython (script, { sv::pathToUtf8 (pack / "Drums" / "Drums.xpm"), sv::pathToUtf8 (f.tmp.path / "drum.json") });
    const int rcKeys = runPython (script, { sv::pathToUtf8 (pack / sv::utf8ToPath ("Bass & Sub") / sv::utf8ToPath ("Bass & Sub.xpm")),
                                            sv::pathToUtf8 (f.tmp.path / "keygroup.json") });
    if (rcDrum == -1) SKIP ("python3 was not found when configuring; the independent read-back did not run");
    CHECK (rcDrum == 0);
    CHECK (rcKeys == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("MPC XPM writer refuses or leaves out, with a note, what it cannot hold as written", "[export][programs][xpm]")
{
    std::vector<std::string> notes;
    Program empty;
    empty.name = "Empty";
    CHECK_FALSE (writeMpcXpm (empty, XpmProgramType::drum, notes).ok());

    Program inFolder;
    inFolder.name = "Folder";
    inFolder.zones.push_back (zone ("Drums/kick.wav", 36, 36, 36));
    auto refused = writeMpcXpm (inFolder, XpmProgramType::drum, notes);
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().code == errc::invalidPlan);

    Program bad;
    bad.name = "Bad";
    auto z = zone ("kick.wav", 36, 36, 36);
    z.loVel = 100;
    z.hiVel = 20;                                                       // reversed: refused as writeSfz refuses it
    bad.zones.push_back (z);
    CHECK_FALSE (writeMpcXpm (bad, XpmProgramType::drum, notes).ok());

    // Six velocity layers on one pad: four are written, two left out with a note; a loop is not written.
    Program layered;
    layered.name = "Layers & <Escapes>";
    for (int i = 0; i < 6; ++i)
    {
        auto l = zone ("snare " + std::to_string (i) + ".wav", 38, 38, 38);
        l.loVel = 1 + i * 20;
        l.hiVel = i == 5 ? 127 : 20 + i * 20;
        if (i == 0) { l.loop = LoopMode::loopContinuous; l.loopStart = 0; l.loopEnd = 100; }
        layered.zones.push_back (l);
    }
    notes.clear();
    auto text = writeMpcXpm (layered, XpmProgramType::drum, notes);
    REQUIRE (text.ok());
    CHECK (text->find ("HARDWARE COMPATIBILITY UNVERIFIED") != std::string::npos);
    CHECK (text->find ("<ProgramName>Layers &amp; &lt;Escapes&gt;</ProgramName>") != std::string::npos);
    std::size_t layers = 0;
    for (auto at = text->find ("<Layer number="); at != std::string::npos; at = text->find ("<Layer number=", at + 1)) ++layers;
    CHECK (layers == xpmMaxLayers);
    CHECK (text->find ("snare 4.wav") == std::string::npos);
    REQUIRE (notes.size() == 2);
    CHECK (notes[0].find ("2 layers were left out") != std::string::npos);
    CHECK (notes[1].find ("1 loop is not written") != std::string::npos);
}

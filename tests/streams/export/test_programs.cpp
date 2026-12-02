// SFZ and Decent Sampler program writers (architecture §9). SFZ output is parsed back by a small parser
// written here (independent of the writer); Decent Sampler output by Python's xml.etree. Both formats are
// written from the author's knowledge of their documentation (profiles: to verify).
#include "ExportTestSupport.h"
#include "sv/export/Programs.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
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
    std::string cmd = "\"" + python + "\" -I \"" + sv::pathToUtf8 (script) + "\"";
    for (const auto& a : args) cmd += " \"" + a + "\"";
    return std::system (cmd.c_str());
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
        before = snapshot (lib);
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

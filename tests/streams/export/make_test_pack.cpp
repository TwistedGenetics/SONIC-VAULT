// Builds the MPC Live 3 verification test pack (docs/research/export/verification/MPC-LIVE-3-VERIFICATION.md):
// synthetic files covering the profile's edge cases (sample rates, bit depths, channels, name lengths,
// folder depth, metadata chunks, lengths, characters), exported through sv_export with the
// akai-mpc-standalone profile's naming rules, as a folder and as a ZIP, plus a results template.
//   sv_export_testpack <output folder>
// Two deliberate overrides of the profile, stated in the pack's READ ME: audio is kept as generated (the
// device must see every format unconverted), and the hierarchy is a tree (to test folder depth).
// Then the export is checked with prototypes/export/validate_export.py (independent readers).
#include "ExportTestSupport.h"
#include "sv/export/Profiles.h"
#include "SmplChunk.h"

#include "sv/core/Json.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>

using namespace svtest::exp;

namespace {

struct Case
{
    std::vector<std::string> folders;   // below the pack root
    std::string name;
    std::string tests, value;           // what the file tests, and the value under test
    int rate = 44100, bits = 16, channels = 1;
    bool isFloat = false;
    double seconds = 1.0;
    std::optional<int> smplRoot;
    std::optional<SmplLoop> smplLoop;   // written with Stream F's own smpl writer (SmplChunk.h)
    std::optional<float> acidTempo;
    std::optional<int> acidRoot;
    bool acidOneShot = false;
};

Case make (std::vector<std::string> folders, std::string name, std::string tests, std::string value,
           int rate, int bits, int channels, bool isFloat = false, double seconds = 1.0)
{
    Case c;
    c.folders = std::move (folders);
    c.name = std::move (name);
    c.tests = std::move (tests);
    c.value = std::move (value);
    c.rate = rate;
    c.bits = bits;
    c.channels = channels;
    c.isFloat = isFloat;
    c.seconds = seconds;
    return c;
}

std::string ruler (int length)
{
    char head[16];
    std::snprintf (head, sizeof head, "L%03d_", length);
    std::string s = head;
    for (int i = 1; (int) s.size() < length; ++i) s += (char) ('0' + i % 10);
    return s.substr (0, (std::size_t) length);
}

std::vector<Case> cases()
{
    std::vector<Case> v;
    for (int rate : { 22050, 32000, 44100, 48000, 88200, 96000, 192000 })
        v.push_back (make ({ "01 Sample Rates" }, "Rate " + std::to_string (rate), "sample rate", std::to_string (rate) + " Hz", rate, 16, 1));
    v.push_back (make ({ "02 Bit Depths" }, "Bits 16", "bit depth", "16-bit integer", 44100, 16, 1));
    v.push_back (make ({ "02 Bit Depths" }, "Bits 24", "bit depth", "24-bit integer", 44100, 24, 1));
    v.push_back (make ({ "02 Bit Depths" }, "Bits 32 int", "bit depth", "32-bit integer", 44100, 32, 1));
    Case f32 = make ({ "02 Bit Depths" }, "Bits 32 float", "bit depth", "32-bit float", 44100, 32, 1);
    f32.isFloat = true;
    v.push_back (f32);
    v.push_back (make ({ "03 Channels" }, "Mono", "channels", "mono", 44100, 24, 1));
    v.push_back (make ({ "03 Channels" }, "Stereo L440 R660", "channels", "stereo, different tones left and right", 44100, 24, 2));
    for (int len : { 8, 12, 16, 20, 24, 31, 32, 48, 64, 100 })
        v.push_back (make ({ "04 Name Lengths" }, ruler (len), "name length", std::to_string (len) + " characters (without .wav)", 44100, 16, 1, false, 0.5));
    std::vector<std::string> depth { "05 Folder Depth" };
    for (int d = 1; d <= 6; ++d)
    {
        depth.push_back ("D" + std::to_string (d));
        v.push_back (make (depth, "Depth " + std::to_string (d + 1), "folder depth", std::to_string (d + 1) + " folders below the pack", 44100, 16, 1, false, 0.5));
    }
    Case root36 = make ({ "06 Metadata" }, "Root MIDI 36", "smpl root note", "MIDI 36", 44100, 24, 1, false, 1.0);
    root36.smplRoot = 36;
    Case root60 = make ({ "06 Metadata" }, "Root MIDI 60", "smpl root note", "MIDI 60 (C3 or C4, depending on convention)", 44100, 24, 1, false, 1.0);
    root60.smplRoot = 60;
    Case loop = make ({ "06 Metadata" }, "Loop 100 to 999", "smpl loop", "forward loop, frames 100 to 999", 44100, 24, 1, false, 2.0);
    loop.smplRoot = 48;
    loop.smplLoop = SmplLoop { 100, 999 };
    Case tempo = make ({ "06 Metadata" }, "Acid 174 BPM root 41", "acid tempo and root", "174 BPM, root MIDI 41", 44100, 24, 2, false, 2.0);
    tempo.acidTempo = 174.0f;
    tempo.acidRoot = 41;
    Case oneShot = make ({ "06 Metadata" }, "Acid one-shot", "acid one-shot flag", "one-shot", 44100, 24, 1, false, 0.5);
    oneShot.acidRoot = 36;
    oneShot.acidOneShot = true;
    for (const auto& c : { root36, root60, loop, tempo, oneShot }) v.push_back (c);
    for (double s : { 0.01, 0.1, 1.0, 10.0, 60.0 })
    {
        char n[32];
        std::snprintf (n, sizeof n, "Length %g s", s);
        v.push_back (make ({ "07 Lengths" }, n, "length", std::string (n).substr (7), 48000, 24, 2, false, s));
    }
    for (const char* name : { "Kick (Hard) #1", "Snare & Clap", "Hat_open-01", "Caf\xC3\xA9 Cr\xC3\xA8me", "Two  Spaces", "Tab.Dot.Name", "UPPER lower Mixed" })
        v.push_back (make ({ "08 Characters" }, name, "characters in names", name, 44100, 16, 1, false, 0.5));
    return v;
}

std::string csvField (const std::string& s)
{
    std::string out = "\"";
    for (char c : s) { if (c == '"') out += '"'; out += c; }
    return out + "\"";
}

} // namespace

int main (int argc, char** argv)
{
    if (argc < 2) { std::cerr << "usage: sv_export_testpack <output folder>\n"; return 2; }
    const fs::path out = argv[1];
    fs::create_directories (out);
    svtest::TempDir tmp;
    const fs::path lib = tmp.path / "generated";

    const auto profileText = readBytes (svtest::sourceDir() / "schema/export-profiles/akai-mpc-standalone.json");
    ProfileInfo info;
    ExportSettings base;
    base.pack.name = "MPC Live 3 Test Pack";
    auto settings = settingsFromProfile (profileText, base, &info);
    if (! settings) { std::cerr << "profile: " << settings.error().message << "\n"; return 1; }
    settings->audio = AudioTarget {};           // override 1: keep every generated format unchanged
    settings->hierarchy = Hierarchy::tree;     // override 2: keep the folder depth
    settings->fileTemplate = "{name}";

    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add (base.pack.name, {}, NodeKind::packProject);
    std::map<std::string, NodeId> nodes;
    std::map<std::int64_t, Case> byId;
    sv::json::Value sourceMap = sv::json::Value::object();
    std::int64_t id = 0;
    for (const auto& c : cases())
    {
        NodeId parent = root;
        std::string key;
        for (const auto& f : c.folders)
        {
            key += "/" + f;
            if (! nodes.count (key)) nodes[key] = tree.add (f, parent);
            parent = nodes[key];
        }
        ++id;
        std::vector<float> data;
        if (c.channels == 2)
        {
            const auto l = svtest::sine (440, 0.5, c.seconds, c.rate), r = svtest::sine (660, 0.5, c.seconds, c.rate);
            for (std::size_t i = 0; i < l.size(); ++i) { data.push_back (l[i]); data.push_back (r[i]); }
        }
        else
            data = svtest::sine (440, 0.5, c.seconds, c.rate);
        svtest::WavOptions o;
        o.bits = c.bits;
        o.isFloat = c.isFloat;
        o.acidTempo = c.acidTempo;
        o.acidRoot = c.acidRoot;
        o.acidOneShot = c.acidOneShot;
        const auto file = lib / ("case-" + std::to_string (id) + ".wav");
        if (c.smplRoot) writeWavWithSmpl (file, data, c.rate, c.channels, o, *c.smplRoot, c.smplLoop);   // root, and a loop only if given
        else svtest::writeWav (file, data, c.rate, c.channels, o);
        ItemInfo i;
        i.ref = { ItemRef::Kind::sample, id };
        i.name = c.name;
        i.originalFileName = sv::pathToUtf8 (file.filename());
        i.sourcePath = file;
        i.sourceContentHash = sv::contracts::hashText (contentHashHex (file));
        i.sourcePcmHash = pcmHashOf (file);
        i.sampleRate = c.rate; i.bitDepth = c.bits; i.isFloat = c.isFloat; i.channels = c.channels;
        i.frames = (std::int64_t) (data.size() / (std::size_t) c.channels);
        i.bytes = (std::uint64_t) fs::file_size (file);
        tree.addItem (parent, cat.add (i));
        byId[id] = c;
        sourceMap.set (std::to_string (id), sv::pathToUtf8 (file));
    }
    std::ofstream (tmp.path / "source-map.json") << sv::json::write (sourceMap);

    auto plan = planExport (tree, cat, root, *settings);
    if (! plan || plan->hasErrors()) { std::cerr << "plan failed\n"; return 1; }

    const std::string readme =
        "MPC Live 3 test pack (Sonic Vault, Stream F)\r\n\r\n"
        "Synthetic test files for checking the akai-mpc-standalone export profile on an MPC Live 3.\r\n"
        "Exported with that profile's naming rules (exFAT, ASCII names), with two deliberate changes:\r\n"
        "  1. audio is kept exactly as generated, so the MPC sees every rate, depth and channel layout;\r\n"
        "  2. folders keep their full depth (the profile itself would fold them into sections).\r\n\r\n"
        "Folders: 01 Sample Rates, 02 Bit Depths, 03 Channels, 04 Name Lengths (L016_... = 16 characters),\r\n"
        "05 Folder Depth, 06 Metadata (root notes, loop, tempo), 07 Lengths, 08 Characters.\r\n"
        "Stereo files play 440 Hz on the left and 660 Hz on the right.\r\n"
        "In 06 Metadata, Root MIDI 36 and Root MIDI 60 carry a root note and no loop; Loop 100 to 999\r\n"
        "carries root MIDI 48 and one forward loop, frames 100 to 999 (smpl chunks written by Stream F's\r\n"
        "own test writer; an earlier pack gave every root-note file that loop).\r\n\r\n"
        "Follow docs/research/export/verification/MPC-LIVE-3-VERIFICATION.md and fill in the results\r\n"
        "template that came with this pack. Nothing here is a statement that the MPC supports these files.\r\n";

    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    int rc = 0;
    fs::path folderTarget;
    for (auto kind : { TargetKind::folder, TargetKind::zip })
    {
        ExportRequest req;
        req.destinationParent = out;
        req.kind = kind;
        req.guard.libraryRoots = { lib };
        req.jobId = sv::newUuid();
        req.createdAt = sv::nowIso();
        req.appVersion = "sv_export_testpack";
        req.extraFiles = [&] (const ExportPlan&, const std::vector<ItemOutcome>&)
        {
            return std::vector<ExtraFile> { { "00 READ ME.txt", readme, "readme", 0, {} } };
        };
        const auto rep = runExport (*plan, req, *fsys, src);
        if (rep.state != JobState::completed) { std::cerr << "export failed: " << rep.destinationError.message << "\n"; return 1; }
        if (kind == TargetKind::folder) folderTarget = rep.target;
        std::cout << "written: " << sv::pathToUtf8 (rep.target) << " (" << rep.count (ItemState::done) << " files)\n";
        const std::string python = SV_PYTHON3;
        if (! python.empty())
        {
            const std::string cmd = "\"" + python + "\" -I \"" + sv::pathToUtf8 (svtest::sourceDir() / "prototypes/export/validate_export.py")
                                    + "\" \"" + sv::pathToUtf8 (rep.target) + "\" --source-map \"" + sv::pathToUtf8 (tmp.path / "source-map.json") + "\"";
            if (std::system (cmd.c_str()) != 0) rc = 1;
        }
        else
            std::cout << "python3 not found: the independent validation did not run\n";
    }

    // Results template, beside the pack (not inside, so the MPC's browser shows only the test files).
    std::ofstream csv (out / "MPC Live 3 Test Pack - results.csv", std::ios::binary);
    csv << "id,path in pack,tests,value,file rate,file bits,file channels,loads (yes/no),plays correctly (yes/no/how),"
           "name as shown on the MPC,root/tempo/loop as shown,notes\r\n";
    for (const auto& p : plan->items)
    {
        const auto& c = byId[p.info.ref.id];
        csv << p.info.ref.id << ',' << csvField (p.relativePath) << ',' << csvField (c.tests) << ',' << csvField (c.value) << ','
            << c.rate << ',' << (c.isFloat ? "32 float" : std::to_string (c.bits)) << ',' << c.channels << ",,,,,\r\n";
    }
    std::cout << "results template: " << sv::pathToUtf8 (out / "MPC Live 3 Test Pack - results.csv") << " (" << plan->items.size() << " rows)\n";
    std::cout << "profile: " << info.id << " " << info.version << " (" << info.status << ", compatibility " << info.compatibility << ")\n";
    return rc;
}

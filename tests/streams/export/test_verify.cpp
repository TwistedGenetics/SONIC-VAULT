// Automated export validation (F-21 as automated validation, D-51): verifyExport reads back every file an
// export wrote and checks it against the plan. The decoder used here is C1's real provider (PcmReader),
// independent of the exporter; the WAV headers are read by verifyExport's own reader. Each test also shows
// that a change to a written file is caught (a check that cannot fail would prove nothing).
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/export/Programs.h"
#include "sv/export/Verify.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <algorithm>
#include <fstream>

using namespace svtest::exp;

namespace {

struct Pack
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    Pack()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Verify Pack", {}, NodeKind::packProject);
        const auto drums = tree.add ("Drums", root);
        const auto tones = tree.add ("Tones", root);
        tree.addItem (drums, cat.add (makeOriginal (1, lib / "Kick.wav", svtest::sine (55, 0.8, 0.25, 44100), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (2, lib / "Snare 24.wav", svtest::noise (0.5, 0.2, 48000, 7), 48000, 1, 24)));
        tree.addItem (tones, cat.add (makeOriginal (3, lib / "Pad stereo.wav", svtest::sine (220, 0.5, 0.3, 96000, 2), 96000, 2, 24)));
        before = snapshot (lib); sources.emplace (lib);
    }
    /** One more original: a file with these bytes, whose word length the catalogue does not know. */
    void addRaw (const std::string& name, const std::string& bytes, int rate, int channels, std::int64_t frames)
    {
        auto i = makeOriginal (4, lib / name, svtest::silence (0.1, rate, channels), rate, channels);
        std::ofstream (lib / name, std::ios::binary | std::ios::trunc) << bytes;
        i.sourceContentHash = sv::contracts::hashText (contentHashHex (lib / name));
        i.bytes = bytes.size();
        i.bitDepth = 0;
        i.frames = frames;
        tree.addItem (root, cat.add (i));
        before = snapshot (lib);
        sources->accept();
    }
    ExportReport run (TargetKind kind, ExportPlan& plan, bool programs = false)
    {
        ExportSettings s;
        s.pack.name = "Verify Pack";
        auto p = planExport (tree, cat, root, s);
        REQUIRE_OK (p);
        plan = *p;
        auto fsys = makeRealExportFs();
        CopyItemSource src (*fsys);
        ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard.libraryRoots = { lib };
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-15T09:00:00.000Z";
        if (programs)
        {
            r.extraFiles = [] (const ExportPlan& pl, const std::vector<ItemOutcome>& o) { return buildPrograms (pl, o, { ProgramFormat::sfz }); };
            r.plannedExtraFiles = programPaths (plan, { ProgramFormat::sfz });
        }
        auto rep = runExport (plan, r, *fsys, src);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        return rep;
    }
};

AudioDecoder c1Decoder()
{
    return [] (const fs::path& p) -> sv::Result<DecodedAudio>
    {
        auto r = sv::audio::PcmReader::open (p);
        if (! r) return r.error();
        return DecodedAudio { (*r)->info().channels, (*r)->info().sampleRate, (*r)->info().frames };
    };
}

std::string failures (const VerifyReport& v)
{
    std::string s = v.summary();
    for (const auto& f : v.files)
        for (const auto& c : f.checks)
            if (c.outcome != VerifyOutcome::pass) s += "\n  " + f.path + " " + c.check + " " + verifyOutcomeName (c.outcome) + ": expected " + c.expected + ", found " + c.found;
    for (const auto& n : v.notRun) s += "\n  not run: " + n;
    return s;
}

const VerifyCheck* findCheck (const VerifyReport& v, const std::string& pathEnd, const std::string& check)
{
    for (const auto& f : v.files)
        if (f.path.size() >= pathEnd.size() && f.path.compare (f.path.size() - pathEnd.size(), pathEnd.size(), pathEnd) == 0)
            for (const auto& c : f.checks)
                if (c.check == check) return &c;
    return nullptr;
}

} // namespace

TEST_CASE ("export validation: a folder export is read back file by file and passes; a changed byte, a cut file and a lost sample are caught",
           "[export][verify]")
{
    Pack p;
    ExportPlan plan;
    const auto rep = p.run (TargetKind::folder, plan, true);
    auto fsys = makeRealExportFs();
    const auto v = verifyExport (plan, rep, TargetKind::folder, *fsys, c1Decoder());
    INFO (failures (v));
    CHECK (v.passed());
    CHECK (v.files.size() == 3 + 2 + 1);                       // three samples, two programs, the manifest
    CHECK (v.notRun.empty());
    const auto* frames = findCheck (v, "Pad stereo.wav", "frames");
    REQUIRE (frames != nullptr);
    CHECK (frames->expected == "28800");                        // 0.3 s at 96 kHz, as the source
    CHECK (findCheck (v, "Snare 24.wav", "bit_depth")->found == "24");
    CHECK (findCheck (v, "Kick.wav", "decode")->outcome == VerifyOutcome::pass);
    CHECK (findCheck (v, "Drums.sfz", "references")->outcome == VerifyOutcome::pass);
    const auto json = sv::json::parse (v.json());
    REQUIRE (json.has_value());
    CHECK ((*json)["version"].asString() == exportVerifyVersion);
    CHECK ((*json)["passed"].asBool());

    // One changed byte in the audio data: the SHA-256 and the content hash both see it.
    const auto kick = rep.target / "Drums" / "Kick.wav";
    {
        std::fstream f (kick, std::ios::in | std::ios::out | std::ios::binary);
        f.seekg (-2, std::ios::end);
        const char was = (char) f.get();
        f.seekp (-2, std::ios::end);
        f.put ((char) (was ^ 0x55));
    }
    // A file cut short: its size, its hash and its header (the data chunk runs past the end).
    const auto pad = rep.target / "Tones" / "Pad stereo.wav";
    fs::resize_file (pad, fs::file_size (pad) - 100);
    // A sample a program names, removed from the pack.
    fs::remove (rep.target / "Drums" / sv::utf8ToPath ("Snare 24.wav"));
    const auto bad = verifyExport (plan, rep, TargetKind::folder, *fsys, c1Decoder());
    INFO (failures (bad));
    CHECK_FALSE (bad.passed());
    CHECK (findCheck (bad, "Kick.wav", "sha256")->outcome == VerifyOutcome::fail);
    CHECK (findCheck (bad, "Kick.wav", "content_hash")->outcome == VerifyOutcome::fail);
    CHECK (findCheck (bad, "Pad stereo.wav", "bytes")->outcome == VerifyOutcome::fail);
    CHECK (findCheck (bad, "Pad stereo.wav", "container")->outcome == VerifyOutcome::fail);
    CHECK (findCheck (bad, "Snare 24.wav", "present")->outcome == VerifyOutcome::fail);
    CHECK (findCheck (bad, "Drums.sfz", "references")->outcome == VerifyOutcome::fail);
    CHECK (snapshot (p.lib) == p.before);                       // sources untouched throughout
}

TEST_CASE ("export validation: a ZIP export is read entry by entry (CRC-32, SHA-256, header, length) and a changed entry is caught",
           "[export][verify][zip]")
{
    Pack p;
    ExportPlan plan;
    const auto rep = p.run (TargetKind::zip, plan);
    auto fsys = makeRealExportFs();
    const auto v = verifyExport (plan, rep, TargetKind::zip, *fsys, c1Decoder());
    INFO (failures (v));
    CHECK (v.passed());
    CHECK (v.files.size() == 3 + 1);
    REQUIRE (v.notRun.size() == 1);                             // ZIP entries are not decoded, and the report says so
    CHECK (v.notRun[0].rfind ("decode:", 0) == 0);
    CHECK (findCheck (v, "Kick.wav", "crc32")->outcome == VerifyOutcome::pass);
    CHECK (findCheck (v, "Kick.wav", "decode") == nullptr);

    // Change one byte inside the archive (the last byte of the first entry's data is far from any header).
    std::string zip = readBytes (rep.target);
    const auto at = zip.find ("data");
    REQUIRE (at != std::string::npos);
    zip[at + 40] = (char) (zip[at + 40] ^ 0x01);
    std::ofstream (rep.target, std::ios::binary | std::ios::trunc) << zip;
    const auto bad = verifyExport (plan, rep, TargetKind::zip, *fsys, c1Decoder());
    INFO (failures (bad));
    CHECK_FALSE (bad.passed());
    CHECK (bad.failed >= 2);                                    // its CRC-32 and its SHA-256
    CHECK (snapshot (p.lib) == p.before);
}

TEST_CASE ("export validation: missing data is an error, never a pass; a failed export has nothing to read back", "[export][verify]")
{
    Pack p;
    ExportPlan plan;
    const auto rep = p.run (TargetKind::folder, plan);
    auto fsys = makeRealExportFs();
    // the catalogue pinned no content hash for one copy: its content check cannot pass
    auto unpinned = plan;
    unpinned.items[0].info.sourceContentHash.clear();
    const auto v = verifyExport (unpinned, rep, TargetKind::folder, *fsys, {});
    INFO (failures (v));
    CHECK_FALSE (v.passed());
    CHECK (v.errors >= 1);
    CHECK (findCheck (v, unpinned.items[0].fileName, "content_hash")->outcome == VerifyOutcome::error);
    REQUIRE_FALSE (v.notRun.empty());                           // no decoder given: said, not passed
    CHECK (v.notRun[0].rfind ("decode:", 0) == 0);

    ExportReport failed;
    failed.state = JobState::failed;
    failed.destinationError = { errc::notEnoughSpace, "full" };
    const auto none = verifyExport (plan, failed, TargetKind::folder, *fsys, {});
    CHECK_FALSE (none.passed());
    CHECK (none.files.empty());
    CHECK (none.notRun.size() == 1);
}

TEST_CASE ("export validation: the length of a sample-rate conversion is round half to even", "[export][verify]")
{
    CHECK (convertedLength (16000, 32000, 44100) == 22050);
    CHECK (convertedLength (48000, 48000, 44100) == 44100);
    CHECK (convertedLength (1, 48000, 44100) == 1);             // 0.91875 -> 1
    CHECK (convertedLength (2, 88200, 44100) == 1);             // exactly 1
    CHECK (convertedLength (1, 88200, 44100) == 0);             // 0.5 -> 0 (even)
    CHECK (convertedLength (3, 88200, 44100) == 2);             // 1.5 -> 2 (even)
    CHECK (convertedLength (5, 88200, 44100) == 2);             // 2.5 -> 2 (even)
    CHECK (convertedLength (10, 0, 44100) == -1);
}

TEST_CASE ("export validation: an exact copy of a file whose format is not read passes by its bytes, and that is said; one damaged in writing fails, folder and ZIP",
           "[export][verify][copy]")
{
    Pack p;
    ExportPlan plan;
    // An IMA ADPCM WAV (format tag 17): one 256-byte block, 505 frames. The catalogue knows no word length for it.
    std::string wav = "RIFF";
    svtest::put32 (wav, 4 + 8 + 20 + 8 + 256);
    wav += "WAVEfmt "; svtest::put32 (wav, 20); svtest::put16 (wav, 17); svtest::put16 (wav, 1); svtest::put32 (wav, 22050); svtest::put32 (wav, 11177);
    svtest::put16 (wav, 256); svtest::put16 (wav, 4); svtest::put16 (wav, 2); svtest::put16 (wav, 505);
    wav += "data"; svtest::put32 (wav, 256); wav += std::string (256, '\0');
    p.addRaw ("Old ADPCM.wav", wav, 22050, 1, 505);
    const auto kind = GENERATE (TargetKind::folder, TargetKind::zip);
    const auto rep = p.run (kind, plan);
    auto fsys = makeRealExportFs();
    const auto v = verifyExport (plan, rep, kind, *fsys, c1Decoder());
    INFO (failures (v));
    CHECK (v.passed());
    CHECK (findCheck (v, "Old ADPCM.wav", "sha256")->outcome == VerifyOutcome::pass);
    CHECK (findCheck (v, "Old ADPCM.wav", "content_hash")->outcome == VerifyOutcome::pass);
    CHECK (findCheck (v, "Old ADPCM.wav", "container") == nullptr);          // not checked, so not passed either
    CHECK (std::any_of (v.notRun.begin(), v.notRun.end(), [] (const std::string& n) { return n.find ("Old ADPCM.wav") != std::string::npos && n.find ("copied exactly; its format is not checked") != std::string::npos; }));

    // Damaged in writing: what the export recorded is what it wrote, so only the source's own hash can tell.
    auto wrong = rep;
    if (kind == TargetKind::folder)
    {
        const auto file = rep.target / "Old ADPCM.wav";
        auto bytes = readBytes (file);
        bytes[bytes.size() - 9] ^= 0x11;
        std::ofstream (file, std::ios::binary | std::ios::trunc) << bytes;
        for (std::size_t i = 0; i < plan.items.size(); ++i)
            if (plan.items[i].fileName == "Old ADPCM.wav") wrong.items[i].outputSha256 = sv::sha256Hex (bytes);
    }
    else
    {
        auto zip = readBytes (rep.target);
        const auto at = zip.find (wav.substr (0, 60));
        REQUIRE (at != std::string::npos);
        zip[at + wav.size() - 9] ^= 0x11;
        std::ofstream (rep.target, std::ios::binary | std::ios::trunc) << zip;
    }
    const auto bad = verifyExport (plan, wrong, kind, *fsys, c1Decoder());
    INFO (failures (bad));
    CHECK_FALSE (bad.passed());
    CHECK (findCheck (bad, "Old ADPCM.wav", "content_hash")->outcome == VerifyOutcome::fail);
    CHECK (std::none_of (bad.notRun.begin(), bad.notRun.end(), [] (const std::string& n) { return n.find ("copied exactly") != std::string::npos; }));
    CHECK (snapshot (p.lib) == p.before);
}

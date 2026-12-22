// ZIP export (architecture §7.4): own STORE-only writer, read back by Python's zipfile and hashlib.
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/ZipWriter.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <fstream>

using namespace svtest::exp;

namespace {

struct Spec
{
    std::vector<std::pair<std::string, std::string>> entries;   // name, source path ("" for none)
    std::string manifest;
};

/** Runs the independent Python read-back; returns its exit status, or -1 if Python is unavailable. */
int readBack (const fs::path& zip, const Spec& spec, const fs::path& work)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return -1;
    sv::json::Value s = sv::json::Value::object();
    sv::json::Value arr = sv::json::Value::array();
    for (const auto& [name, src] : spec.entries)
    {
        sv::json::Value e = sv::json::Value::object();
        e.set ("name", name);
        e.set ("source", src.empty() ? sv::json::Value() : sv::json::Value (src));
        arr.push (std::move (e));
    }
    s.set ("entries", std::move (arr));
    s.set ("manifest", spec.manifest);
    const auto specFile = work / "spec.json";
    std::ofstream (specFile, std::ios::binary) << sv::json::write (s);
    const auto script = svtest::sourceDir() / "tests/streams/export/zip_readback.py";
    return runProgram ({ python, "-I", sv::pathToUtf8 (script), sv::pathToUtf8 (zip), sv::pathToUtf8 (specFile) });
}

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root, drums, bass;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Zip Pack", {}, NodeKind::packProject);
        drums = tree.add ("Drums", root);
        bass = tree.add ("B\xC3\xA4sse", root);
        tree.addItem (drums, cat.add (makeOriginal (1, lib / "kick.wav", svtest::sine (55, 0.8, 0.25, 44100), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (2, lib / "snare.wav", svtest::noise (0.5, 0.2, 44100, 3), 44100, 1, 24)));
        tree.addItem (bass, cat.add (makeOriginal (3, lib / sv::utf8ToPath ("R\xC3\xA9" "ese.wav"), svtest::saw (41.2, 0.5, 0.3, 44100), 44100, 1)));
        before = snapshot (lib); sources.emplace (lib);
    }
    ExportPlan plan()
    {
        ExportSettings s;
        s.pack.name = "Zip Pack";
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        return *p;
    }
    ExportRequest request() const
    {
        ExportRequest r;
        r.destinationParent = out;
        r.kind = TargetKind::zip;
        r.guard.libraryRoots = { lib };
        r.jobId = "0190c2a1-7e00-7000-8000-00000000000a";
        r.createdAt = "2026-12-01T12:34:56.000Z";
        r.chunkBytes = 4096;
        return r;
    }
};

} // namespace

TEST_CASE ("CRC-32 matches the standard check value", "[export][zip]")
{
    const std::string check = "123456789";
    CHECK (crc32 (check.data(), check.size()) == 0xCBF43926u);   // CRC-32/ISO-HDLC check value
    CHECK (crc32 ("", 0) == 0u);
    // Updatable: two halves give the same result as the whole.
    CHECK (crc32 (check.data() + 4, 5, crc32 (check.data(), 4)) == 0xCBF43926u);
}

TEST_CASE ("DOS timestamps from ISO-8601", "[export][zip]")
{
    const auto t = dosTimestampFromIso ("2026-12-01T12:34:56.000Z");
    CHECK (t.date == (std::uint16_t) (((2026 - 1980) << 9) | (12 << 5) | 1));
    CHECK (t.time == (std::uint16_t) ((12 << 11) | (34 << 5) | 28));
    const auto d = dosTimestampFromIso ("garbage");
    CHECK (d.date == (std::uint16_t) ((1 << 5) | 1));
    CHECK (d.time == 0);
    CHECK (dosTimestampFromIso ("1970-01-01T00:00:00Z").date == d.date);
}

TEST_CASE ("ZIP writer refuses more than 65,535 entries (no ZIP64)", "[export][zip]")
{
    MemoryOutput mem;
    ZipWriter z (mem, {});
    for (std::size_t i = 0; i < ZipWriter::maxEntries; ++i)
        REQUIRE (z.addDirectory ("d" + std::to_string (i) + "/").ok());
    const auto s = z.addDirectory ("one-too-many/");
    REQUIRE_FALSE (s.ok());
    CHECK (s.error().code == errc::zipLimit);
    const auto b = z.beginFile ("x");
    REQUIRE_FALSE (b.ok());
    CHECK (b.error().code == errc::zipLimit);
}

TEST_CASE ("ZIP export: archive read back by Python zipfile", "[export][zip]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = f.plan();
    const auto rep = runExport (plan, f.request(), *fsys, src);
    INFO (rep.destinationError.message);
    REQUIRE (rep.state == JobState::completed);
    CHECK (listNames (f.out) == std::vector<std::string> { "Zip Pack.zip" });
    Spec spec;
    spec.entries = {
        { "Zip Pack/", "" }, { "Zip Pack/Drums/", "" }, { "Zip Pack/B\xC3\xA4sse/", "" },
        { "Zip Pack/Drums/kick.wav", sv::pathToUtf8 (f.lib / "kick.wav") },
        { "Zip Pack/Drums/snare.wav", sv::pathToUtf8 (f.lib / "snare.wav") },
        { "Zip Pack/B\xC3\xA4sse/R\xC3\xA9" "ese.wav", sv::pathToUtf8 (f.lib / sv::utf8ToPath ("R\xC3\xA9" "ese.wav")) },
        { "Zip Pack/sonic-vault-manifest.json", "" },
    };
    spec.manifest = "Zip Pack/sonic-vault-manifest.json";
    const int rc = readBack (f.out / "Zip Pack.zip", spec, f.tmp.path);
    if (rc == -1) SKIP ("python3 was not found when configuring; the independent read-back did not run");
    CHECK (rc == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("ZIP export: a failed last item is rolled back and the archive stays valid", "[export][zip]")
{
    Fixture f;
    f.cat.at ({ ItemRef::Kind::sample, 3 }).sourceContentHash = sv::contracts::hashText (std::string (32, 'f'));   // last item: changed source
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = f.plan();
    const auto rep = runExport (plan, f.request(), *fsys, src);
    REQUIRE (rep.state == JobState::completedWithErrors);
    CHECK (rep.items[2].code == errc::sourceChanged);
    Spec spec;
    spec.entries = {
        { "Zip Pack/", "" }, { "Zip Pack/Drums/", "" }, { "Zip Pack/B\xC3\xA4sse/", "" },
        { "Zip Pack/Drums/kick.wav", sv::pathToUtf8 (f.lib / "kick.wav") },
        { "Zip Pack/Drums/snare.wav", sv::pathToUtf8 (f.lib / "snare.wav") },
        { "Zip Pack/sonic-vault-manifest.json", "" },
    };
    spec.manifest = "Zip Pack/sonic-vault-manifest.json";
    const int rc = readBack (f.out / "Zip Pack.zip", spec, f.tmp.path);
    if (rc == -1) SKIP ("python3 was not found when configuring; the independent read-back did not run");
    CHECK (rc == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("ZIP export: destination failures leave no archive and no staging file", "[export][zip][faults]")
{
    Fixture f;
    FaultFs fsys;
    CopyItemSource src (fsys);
    const auto plan = f.plan();
    SECTION ("disk full")
    {
        fsys.faults().diskFullAfterBytes = 20000;
        const auto rep = runExport (plan, f.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::diskFull);
    }
    SECTION ("final rename fails")
    {
        fsys.faults().failFinalRename = true;
        const auto rep = runExport (plan, f.request(), fsys, src);
        CHECK (rep.state == JobState::failed);
    }
    SECTION ("existing archive without confirmation")
    {
        std::ofstream (f.out / "Zip Pack.zip") << "not ours";
        const auto rep = runExport (plan, f.request(), fsys, src);
        CHECK (rep.destinationError.code == errc::destinationExists);
        CHECK (readBytes (f.out / "Zip Pack.zip") == "not ours");
        fs::remove (f.out / "Zip Pack.zip");
    }
    CHECK (listNames (f.out).empty());
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("ZIP export: replacing an archive needs the confirmation", "[export][zip]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto plan = f.plan();
    std::ofstream (f.out / "Zip Pack.zip") << "old archive";
    const auto pf = preflight (plan, f.out, TargetKind::zip, f.request().guard, *fsys);
    REQUIRE (pf.targetExists);
    auto req = f.request();
    req.replace = confirmReplace (pf);
    const auto rep = runExport (plan, req, *fsys, src);
    REQUIRE (rep.state == JobState::completed);
    CHECK (listNames (f.out) == std::vector<std::string> { "Zip Pack.zip" });
    CHECK (readBytes (f.out / "Zip Pack.zip").substr (0, 4) == std::string ("PK\x03\x04", 4));
    CHECK (snapshot (f.lib) == f.before);
}

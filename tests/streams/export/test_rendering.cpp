// Rendering through the C4 mock and the C6 cache (architecture §4.1), and format preservation: copies
// keep rate, depth, channels and metadata; only an explicit target converts, and only what does not
// conform. Every export here is checked by prototypes/export/validate_export.py (Python wave, zipfile,
// its own RIFF reader, and ffprobe when installed), not only by sv_export's own code.
#include "ExportTestSupport.h"
#include "sv/export/Rendering.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <cstdlib>

using namespace svtest::exp;

namespace {

/** C4 mock (contracts: "copies a synthetic tone"): checks the source, then writes a tone at the
 *  requested format with the source's duration. */
class MockRenderer final : public Renderer
{
public:
    std::atomic<int> calls { 0 };
    bool shouldFail = false;
    std::string version() const override { return "mock-renderer/0"; }
    Result<void> render (const PlannedItem& p, const OutputFormat& f, const fs::path& out) override
    {
        ++calls;
        if (shouldFail) return fail (errc::renderFailed, "mock renderer told to fail");
        if (! fs::exists (p.info.sourcePath)) return fail (errc::sourceMissing, "source missing");
        if (sv::contracts::hashText (contentHashHex (p.info.sourcePath)) != p.info.sourceContentHash) return fail (errc::sourceChanged, "source changed");
        const double seconds = (double) p.info.frames / p.info.sampleRate;
        auto tone = svtest::sine (220.0 + (double) (std::hash<std::string> {} (p.info.recipeHash) % 400), 0.5, seconds, (int) f.sampleRate, f.channels);
        svtest::WavOptions o;
        o.bits = f.bitDepth;
        o.isFloat = f.isFloat;
        svtest::writeWav (out, tone, (int) f.sampleRate, f.channels, o);
        return {};
    }
};

int validate (const fs::path& exportPath, const fs::path& sourceMap)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return -1;
    const auto script = svtest::sourceDir() / "prototypes/export/validate_export.py";
    const std::string cmd = "\"" + python + "\" -I \"" + sv::pathToUtf8 (script) + "\" \"" + sv::pathToUtf8 (exportPath)
                            + "\" --source-map \"" + sv::pathToUtf8 (sourceMap) + "\"";
    return std::system (cmd.c_str());
}

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::map<std::string, std::string> before;
    std::unique_ptr<RenderCache> cache;
    fs::path sourceMap;

    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("Format Pack", {}, NodeKind::packProject);
        const auto drums = tree.add ("Drums", root);
        const auto tones = tree.add ("Tones", root);
        svtest::WavOptions smpl;
        smpl.smplRoot = 36;
        svtest::WavOptions acid;
        acid.bits = 24;
        acid.acidTempo = 174.0f;
        acid.acidRoot = 41;
        auto add = [&] (NodeId node, std::int64_t id, const char* name, std::vector<float> data, int rate, int ch, svtest::WavOptions o)
        {
            const auto file = lib / name;
            svtest::writeWav (file, data, rate, ch, o);
            ItemInfo i;
            i.ref = { ItemRef::Kind::sample, id };
            i.name = sv::pathToUtf8 (file.stem());
            i.originalFileName = name;
            i.sourcePath = file;
            i.sourceContentHash = sv::contracts::hashText (contentHashHex (file));
            i.sourcePcmHash = pcmHashOf (file);
            i.sampleRate = rate; i.bitDepth = o.bits; i.isFloat = o.isFloat; i.channels = ch;
            i.frames = (std::int64_t) (data.size() / (std::size_t) ch);
            i.bytes = (std::uint64_t) fs::file_size (file);
            tree.addItem (node, cat.add (i));
        };
        svtest::WavOptions b24; b24.bits = 24;
        svtest::WavOptions b32; b32.bits = 32;
        svtest::WavOptions f32; f32.bits = 32; f32.isFloat = true;
        add (drums, 1, "kick 44k1 16 mono smpl.wav", svtest::sine (55, 0.8, 0.2, 44100), 44100, 1, smpl);
        add (drums, 2, "break 48k 24 stereo acid.wav", svtest::sine (110, 0.5, 0.3, 48000, 2), 48000, 2, acid);
        add (tones, 3, "pad 96k 24 stereo.wav", svtest::sine (220, 0.5, 0.2, 96000, 2), 96000, 2, b24);
        add (tones, 4, "lofi 22k05 16 mono.wav", svtest::sine (330, 0.5, 0.2, 22050), 22050, 1, {});
        add (tones, 5, "air 44k1 float stereo.wav", svtest::sine (440, 0.5, 0.2, 44100, 2), 44100, 2, f32);
        add (tones, 6, "sub 88k2 32 mono.wav", svtest::sine (40, 0.5, 0.2, 88200), 88200, 1, b32);
        tree.addItem (tones, cat.add (makeVirtual (10, "Kick variation", cat.at ({ ItemRef::Kind::sample, 1 }))));
        before = snapshot (lib);

        sv::json::Value m = sv::json::Value::object();
        for (int id = 1; id <= 6; ++id) m.set (std::to_string (id), sv::pathToUtf8 (cat.at ({ ItemRef::Kind::sample, id }).sourcePath));
        sourceMap = tmp.path / "source-map.json";
        std::ofstream (sourceMap) << sv::json::write (m);

        RenderCacheConfig c;
        c.cacheRoot = tmp.path / "Caches";
        c.keptRoot = tmp.path / "Rendered";
        c.indexDir = tmp.path / "AppData";
        c.libraryRoots = { lib };
        auto rc = RenderCache::open (c);
        REQUIRE (rc.ok());
        cache = std::move (*rc);
    }

    ExportPlan plan (AudioTarget audio = {})
    {
        ExportSettings s;
        s.pack.name = "Format Pack";
        s.audio = audio;
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        return *p;
    }

    ExportRequest request (const fs::path& dest, TargetKind kind, const std::string& job)
    {
        ExportRequest r;
        r.destinationParent = dest;
        r.kind = kind;
        r.guard.libraryRoots = { lib };
        r.jobId = job;
        r.createdAt = "2026-12-02T12:00:00.000Z";
        return r;
    }
};

} // namespace

TEST_CASE ("keep: originals are copied unchanged, virtual samples rendered, checked by independent readers", "[export][rendering][formats]")
{
    Fixture f;
    MockRenderer renderer;
    auto fsys = makeRealExportFs();
    const auto plan = f.plan();
    for (const auto& p : plan.items)
        CHECK (p.method == (p.info.ref.kind == ItemRef::Kind::virtualSample ? PlannedItem::Method::render : PlannedItem::Method::copy));
    int n = 0;
    for (auto kind : { TargetKind::folder, TargetKind::zip })
    {
        const std::string job = std::string ("0190c2a1-7e00-7000-8000-0000000000e") + std::to_string (++n);
        RenderingItemSource src (*fsys, *f.cache, renderer, plan.settings.audio, job);
        const auto rep = runExport (plan, f.request (f.out, kind, job), *fsys, src);
        INFO (rep.destinationError.message);
        REQUIRE (rep.state == JobState::completed);
        CHECK (rep.count (ItemState::done) == 7);
        auto m = sv::json::parse (rep.manifestJson);
        REQUIRE (m.has_value());
        const auto& virt = (*m)["items"].items().back();
        CHECK (virt["method"].asString() == "render");
        CHECK (virt["output_format"]["sample_rate"].asNumber() == 44100);   // keep: the source's format
        CHECK (virt["output_format"]["bit_depth"].asNumber() == 16);
        const int rc = validate (rep.target, f.sourceMap);
        if (rc == -1) SKIP ("python3 was not found when configuring; the independent readers did not run");
        CHECK (rc == 0);
        src.releasePins();
        CHECK (f.cache->stats().pinnedEntries == 0);
    }
    CHECK (renderer.calls == 1);   // the second export reused the cached render
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("convert: an explicit target converts only what does not conform", "[export][rendering][formats]")
{
    Fixture f;
    MockRenderer renderer;
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 44100;
    target.bitDepth = 16;
    const auto plan = f.plan (target);
    std::map<std::string, PlannedItem::Method> methods;
    for (const auto& p : plan.items) methods[p.info.name] = p.method;
    CHECK (methods["kick 44k1 16 mono smpl"] == PlannedItem::Method::copy);    // conforms: untouched, smpl kept
    CHECK (methods["break 48k 24 stereo acid"] == PlannedItem::Method::render);
    CHECK (methods["air 44k1 float stereo"] == PlannedItem::Method::render);  // float is not 16-bit integer
    CHECK (methods["Kick variation"] == PlannedItem::Method::render);
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f1";
    RenderingItemSource src (*fsys, *f.cache, renderer, target, job);
    const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, src);
    REQUIRE (rep.state == JobState::completed);
    CHECK (renderer.calls == 6);   // five non-conforming originals and the virtual sample
    auto m = sv::json::parse (rep.manifestJson);
    REQUIRE (m.has_value());
    for (const auto& it : (*m)["items"].items())
    {
        CHECK (it["output_format"]["sample_rate"].asNumber() == 44100);
        CHECK (it["output_format"]["bit_depth"].asNumber() == 16);
        CHECK (it["output_format"]["channels"].asNumber() == it["source_format"]["channels"].asNumber());   // channels kept (0)
        CHECK (it["output_format"]["dither"].asString() == (it["method"].asString() == "render" ? "tpdf" : "none"));
    }
    const int rc = validate (rep.target, f.sourceMap);
    if (rc == -1) SKIP ("python3 was not found when configuring; the independent readers did not run");
    CHECK (rc == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("rendering failures are per item; a changed source is caught before rendering", "[export][rendering]")
{
    Fixture f;
    MockRenderer renderer;
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 48000;
    f.cat.at ({ ItemRef::Kind::sample, 3 }).sourceContentHash = sv::contracts::hashText (std::string (32, 'e'));   // the 96k pad: changed
    const auto plan = f.plan (target);
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f2";
    {
        RenderingItemSource src (*fsys, *f.cache, renderer, target, job);
        const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, src);
        REQUIRE (rep.state == JobState::completedWithErrors);
        for (const auto& p : plan.items)
            if (p.info.ref.id == 3) CHECK (rep.items[p.index].code == errc::sourceChanged);
        CHECK (rep.count (ItemState::failed) == 1);
    }
    CHECK (f.cache->stats().pinnedEntries == 0);   // pins released when the source went away
    renderer.shouldFail = true;
    fs::create_directories (f.out / "again");
    const std::string job2 = "0190c2a1-7e00-7000-8000-0000000000f3";
    AudioTarget other = target;
    other.sampleRate = 32000;   // nothing cached for this target
    const auto plan2 = f.plan (other);
    RenderingItemSource src2 (*fsys, *f.cache, renderer, other, job2);
    const auto rep2 = runExport (plan2, f.request (f.out / "again", TargetKind::folder, job2), *fsys, src2);
    REQUIRE (rep2.state == JobState::completedWithErrors);
    for (const auto& p : plan2.items)
        if (p.method == PlannedItem::Method::render) CHECK (rep2.items[p.index].code == errc::renderFailed);
    CHECK (snapshot (f.lib) == f.before);
}

// Rendering through the C4 mock and the C6 cache (architecture §4.1), and format preservation: copies
// keep rate, depth, channels and metadata; only an explicit target converts, and only what does not
// conform. Every export here is checked by prototypes/export/validate_export.py (Python wave, zipfile,
// its own RIFF reader, and ffprobe when installed), not only by sv_export's own code.
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "RenderKeyConformance.h"
#include "sv/export/RenderCache.h"
#include "sv/export/Rendering.h"
#include "sv/export/Preview.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <atomic>
#include <optional>
#include <vector>
#include <cstdlib>
#include <map>

using namespace svtest::exp;

namespace {

} // namespace

// TEST-ONLY stand-in for Stream C's recipe type, which C4 only forward-declares and which is not on develop
// (sv_recipe). Defined here, in this test executable only; sv_export never defines or dereferences it.
// Replaced by sv_recipe's Recipe when Stream C lands.
namespace sv::recipe { struct Recipe { std::string hash; std::string sourcePcmHash; }; }

namespace {

/** C4 render/1.2 mock (contracts: "copies a synthetic tone"). Follows the contract's rules it can check:
 *  the output directory must exist and must not be the source's folder; the source is read whole through
 *  C1; render() and keyFor() refuse a source whose PCM hash is not the recipe's; the output is written
 *  under a temporary name and renamed to <key digest>.<format>; the key is { source pcmHash, recipe hash
 *  or sv-conversion-only/1, settings hash, version }, and keyFor / conversionKeyFor give the same key
 *  without reading audio. The settings hash is the mock's own ("mock-render-settings/1", resolved against
 *  the source as C4 requires), not Stream C's. The audio is a deterministic tone of the source's duration
 *  at the requested format, not a real conversion. */
class MockRenderer final : public sv::contracts::Renderer
{
public:
    std::atomic<int> renders { 0 }, converts { 0 };
    mutable std::atomic<int> keyRequests { 0 };
    std::string failWith;          // non-empty: every render and convert fails with this code
    std::string version = "mock-renderer/1.2";
    std::string keyVersion;        // non-empty: a faulty provider whose keys name this version, unlike its renders
    std::string keyRecipe;         // non-empty: a faulty provider whose keyFor names this recipe hash
    /** As Stream C's FileRenderer: render() and keyFor() keep the source's rate and refuse another one
     *  (unsupported_settings); rate conversion is convert()'s (ADR-0030). */
    bool renderKeepsRate = false;
    std::vector<sv::contracts::RenderSettings> renderCalls, convertCalls;   // the settings of every render() and convert()
    std::vector<std::string> convertSources;                                  // the PCM hash of each convert()'s source

    sv::Result<sv::contracts::RenderKey> keyFor (const sv::contracts::PcmInfo& in, const sv::recipe::Recipe& recipe,
                                                 const sv::contracts::RenderSettings& s) const override
    {
        ++keyRequests;
        if (in.pcmHash != recipe.sourcePcmHash) return fail ("source_mismatch", "the source is not the recipe's source");
        if (auto refused = rateRefused (in, s)) return *refused;
        return keyOf (in, keyRecipe.empty() ? recipe.hash : keyRecipe, s, keyVersion.empty() ? version : keyVersion);
    }
    sv::Result<sv::contracts::RenderKey> conversionKeyFor (const sv::contracts::PcmInfo& in, const sv::contracts::RenderSettings& s) const override
    {
        ++keyRequests;
        return keyOf (in, sv::contracts::conversionOnlyRecipeHash, s, keyVersion.empty() ? version : keyVersion);
    }
    sv::Result<sv::contracts::RenderResult> render (const sv::contracts::PcmSource& source, const sv::recipe::Recipe& recipe,
                                                    const sv::contracts::RenderSettings& s, const fs::path& dir,
                                                    const sv::contracts::CancelToken& cancel) override
    {
        ++renders;
        renderCalls.push_back (s);
        if (source.info().pcmHash != recipe.sourcePcmHash) return fail ("source_mismatch", "the source is not the recipe's source");
        if (auto refused = rateRefused (source.info(), s)) return *refused;
        return write (source, recipe.hash, s, dir, cancel);
    }
    sv::Result<sv::contracts::RenderResult> convert (const sv::contracts::PcmSource& source, const sv::contracts::RenderSettings& s,
                                                     const fs::path& dir, const sv::contracts::CancelToken& cancel) override
    {
        ++converts;
        convertCalls.push_back (s);
        convertSources.push_back (source.info().pcmHash);
        return write (source, sv::contracts::conversionOnlyRecipeHash, s, dir, cancel);
    }

private:
    std::optional<sv::Error> rateRefused (const sv::contracts::PcmInfo& in, const sv::contracts::RenderSettings& s) const
    {
        if (renderKeepsRate && s.sampleRate > 0 && s.sampleRate != (double) in.sampleRate)
            return sv::Error { "unsupported_settings", "sample-rate conversion to " + std::to_string (s.sampleRate) + " Hz is not in this renderer (the render is "
                                                       + std::to_string (in.sampleRate) + " Hz)" };
        return std::nullopt;
    }
    /** Settings resolved against the source ("as rendered" becomes the source's value), then hashed. */
    static std::string settingsHash (const sv::contracts::PcmInfo& in, const sv::contracts::RenderSettings& s)
    {
        const double rate = s.sampleRate > 0 ? s.sampleRate : in.sampleRate;
        const int channels = s.channels > 0 ? s.channels : in.channels;
        return sv::sha256Hex ("mock-render-settings/1\n" + std::to_string ((long long) rate) + "\n" + std::to_string (s.bitDepth) + "\n"
                              + (s.floatOutput ? "float" : "int") + "\n" + std::to_string (channels) + "\n" + s.ditherMode + "\n" + s.format + "\n");
    }
    static sv::contracts::RenderKey keyOf (const sv::contracts::PcmInfo& in, const std::string& recipeHash,
                                           const sv::contracts::RenderSettings& s, const std::string& version)
    {
        return { in.pcmHash, recipeHash, settingsHash (in, s), version };
    }

    sv::Result<sv::contracts::RenderResult> write (const sv::contracts::PcmSource& source, const std::string& recipeHash,
                                                   const sv::contracts::RenderSettings& s, const fs::path& dir,
                                                   const sv::contracts::CancelToken& cancel)
    {
        if (! failWith.empty()) return fail (failWith, "mock renderer told to fail");
        if (cancel.cancelled()) return fail ("cancelled", "cancelled");
        if (! fs::is_directory (dir)) return fail ("output_directory_missing", sv::pathToUtf8 (dir));
        const auto src = sv::utf8ToPath (source.sourceFileUtf8());
        if (! src.empty() && fs::weakly_canonical (src.parent_path()) == fs::weakly_canonical (dir))
            return fail ("output_next_to_source", sv::pathToUtf8 (dir));
        const auto& in = source.info();
        std::vector<std::vector<float>> buf ((std::size_t) in.channels, std::vector<float> (4096));
        std::vector<float*> ptrs;
        for (auto& b : buf) ptrs.push_back (b.data());
        for (std::int64_t at = 0; at < in.frames;)
        {
            auto n = source.read (at, 4096, ptrs.data());
            if (! n) return n.error();
            if (*n == 0) break;
            at += *n;
        }
        const auto key = keyOf (in, recipeHash, s, version);
        const int rate = s.sampleRate > 0 ? (int) s.sampleRate : (int) in.sampleRate;
        const int channels = s.channels > 0 ? s.channels : in.channels;
        const double seconds = (double) in.frames / in.sampleRate;
        auto tone = svtest::sine (220.0 + (double) (std::hash<std::string> {} (recipeHash) % 400), 0.5, seconds, rate, channels);
        svtest::WavOptions o;
        o.bits = s.bitDepth;
        o.isFloat = s.floatOutput;
        const auto digest = sv::contracts::renderKeyDigest (key);
        const auto temp = dir / (digest + ".part");
        const auto file = dir / (digest + "." + s.format);
        svtest::writeWav (temp, tone, rate, channels, o);
        if (! fs::is_regular_file (temp)) return fail ("io_error", "mock renderer could not write " + sv::pathToUtf8 (temp));
        std::error_code ec;
        fs::rename (temp, file, ec);
        if (ec) return fail ("io_error", "mock renderer could not rename " + sv::pathToUtf8 (temp) + ": " + ec.message());
        const auto bytes = readBytes (file);
        sv::contracts::RenderResult r;
        r.key = key;
        r.file = file;
        r.outputSha256 = sv::sha256Hex (bytes);
        r.frames = (std::int64_t) (tone.size() / (std::size_t) channels);
        return r;
    }
};

/** A C4 render/1.1 provider: render and convert work (the mock's), but keyFor and conversionKeyFor are the
 *  contract's defaults, which answer unsupported_operation. */
class Renderer11 final : public sv::contracts::Renderer
{
public:
    MockRenderer inner;
    sv::Result<sv::contracts::RenderResult> render (const sv::contracts::PcmSource& source, const sv::recipe::Recipe& recipe,
                                                    const sv::contracts::RenderSettings& s, const fs::path& dir,
                                                    const sv::contracts::CancelToken& cancel) override
    {
        return inner.render (source, recipe, s, dir, cancel);
    }
    sv::Result<sv::contracts::RenderResult> convert (const sv::contracts::PcmSource& source, const sv::contracts::RenderSettings& s,
                                                     const fs::path& dir, const sv::contracts::CancelToken& cancel) override
    {
        return inner.convert (source, s, dir, cancel);
    }
};

int validate (const fs::path& exportPath, const fs::path& sourceMap)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return -1;
    const auto script = svtest::sourceDir() / "prototypes/export/validate_export.py";
    return runProgram ({ python, "-I", sv::pathToUtf8 (script), sv::pathToUtf8 (exportPath), "--source-map", sv::pathToUtf8 (sourceMap) });
}

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes
    std::unique_ptr<RenderCache> cache;
    fs::path sourceMap;
    std::map<std::int64_t, sv::recipe::Recipe> recipes;   // virtual sample id -> recipe (test stand-in)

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
        recipes[10] = { cat.at ({ ItemRef::Kind::virtualSample, 10 }).recipeHash, cat.at ({ ItemRef::Kind::virtualSample, 10 }).sourcePcmHash };
        before = snapshot (lib); sources.emplace (lib);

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

    std::unique_ptr<RenderingItemSource> source (ExportFs& fs, sv::contracts::Renderer& r, const AudioTarget& target, const std::string& job)
    {
        PcmOpener open = [] (const ItemInfo& i) -> sv::Result<std::unique_ptr<sv::contracts::PcmSource>>
        {
            auto reader = sv::audio::PcmReader::open (i.sourcePath);   // the real C1 provider
            if (! reader) return reader.error();
            return std::unique_ptr<sv::contracts::PcmSource> (std::move (*reader));
        };
        RecipeLookup lookup = [this] (const ItemInfo& i) -> const sv::recipe::Recipe*
        {
            auto it = recipes.find (i.ref.id);
            return it == recipes.end() ? nullptr : &it->second;
        };
        return std::make_unique<RenderingItemSource> (fs, *cache, r, open, lookup, target, job);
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
        auto src = f.source (*fsys, renderer, plan.settings.audio, job);
        const auto rep = runExport (plan, f.request (f.out, kind, job), *fsys, *src);
        INFO (rep.destinationError.message);
        INFO (itemErrors (rep));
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
        src->releasePins();
        CHECK (f.cache->stats().pinnedEntries == 0);
    }
    CHECK (renderer.renders == 1);   // the second export reused the cached render
    CHECK (renderer.converts == 0);  // keep: no original is converted
    CHECK (renderer.keyRequests == 2);   // the key was asked for before each lookup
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
    auto src = f.source (*fsys, renderer, target, job);
    const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, *src);
    INFO (itemErrors (rep));
    REQUIRE (rep.state == JobState::completed);
    CHECK (renderer.converts == 5);   // five non-conforming originals: conversion-only renders (C4 convert)
    CHECK (renderer.renders == 1);    // the virtual sample: C4 render with its recipe
    auto m = sv::json::parse (rep.manifestJson);
    REQUIRE (m.has_value());
    for (const auto& it : (*m)["items"].items())
    {
        CHECK (it["output_format"]["sample_rate"].asNumber() == 44100);
        CHECK (it["output_format"]["bit_depth"].asNumber() == 16);
        CHECK (it["output_format"]["channels"].asNumber() == it["source_format"]["channels"].asNumber());   // channels kept (0)
        // Dither policy (D-55, proposed): a render is dithered only where the word length is really reduced:
        // a recipe's result, a float or longer source, or a resampled one; never a copy.
        const auto& sf = it["source_format"];
        const bool reduces = it["method"].asString() == "render"
                             && (! it["recipe_hash"].asString().empty() || sf["float"].asBool() || sf["bit_depth"].asNumber() > 16 || sf["sample_rate"].asNumber() != 44100);
        INFO (it["source_format"]["sample_rate"].asNumber() << " Hz, " << sf["bit_depth"].asNumber() << " bit, method " << it["method"].asString());
        CHECK (it["output_format"]["dither"].asString() == (reduces ? "tpdf" : "none"));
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
    // The 96k pad's PCM is not what the catalogue pinned (C4 keys renders on the PCM hash), and the
    // virtual sample's recipe is missing.
    f.cat.at ({ ItemRef::Kind::sample, 3 }).sourcePcmHash = sv::contracts::hashText (std::string (32, 'e'));
    f.recipes.erase (10);
    const auto plan = f.plan (target);
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f2";
    {
        auto src = f.source (*fsys, renderer, target, job);
        const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, *src);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completedWithErrors);
        for (const auto& p : plan.items)
        {
            if (p.info.ref.id == 3) CHECK (rep.items[p.index].code == errc::sourceChanged);
            if (p.info.ref.id == 10) CHECK (rep.items[p.index].code == errc::recipeUnavailable);
        }
        CHECK (rep.count (ItemState::failed) == 2);
    }
    CHECK (f.cache->stats().pinnedEntries == 0);   // pins released when the job's source went away

    SECTION ("the renderer's own error reaches the item unchanged")
    {
        renderer.failWith = "unsupported_settings";
        fs::create_directories (f.out / "again");
        const std::string job2 = "0190c2a1-7e00-7000-8000-0000000000f3";
        AudioTarget other = target;
        other.sampleRate = 32000;   // nothing cached for this target
        const auto plan2 = f.plan (other);
        auto src2 = f.source (*fsys, renderer, other, job2);
        const auto rep2 = runExport (plan2, f.request (f.out / "again", TargetKind::folder, job2), *fsys, *src2);
        INFO (itemErrors (rep2));
        // Every item of this plan failed, so no pack is written at all and the job failed (D-52, 22 December: before,
        // a folder holding only a manifest was written and the job was "completed with errors"). Each item still
        // carries the renderer's own error, which is what this section is about.
        REQUIRE (rep2.state == JobState::failed);
        CHECK (rep2.destinationError.code == errc::nothingWritten);
        CHECK (rep2.count (ItemState::done) == 0);
        CHECK (listNames (f.out / "again").empty());
        for (const auto& p : plan2.items)
            if (p.method == PlannedItem::Method::render && p.info.ref.id != 3 && p.info.ref.id != 10)
                CHECK (rep2.items[p.index].code == "unsupported_settings");
    }
    SECTION ("a renderer whose key differs from its render's is refused by C6, never stored under either")
    {
        fs::create_directories (f.out / "mismatch");
        const std::string job3 = "0190c2a1-7e00-7000-8000-0000000000f4";
        AudioTarget other = target;
        other.sampleRate = 22050;
        const auto plan3 = f.plan (other);
        renderer.keyVersion = "not-the-renderers-version";   // keyFor and the render disagree
        const auto entriesBefore = f.cache->stats().cacheEntries;   // the 48k export above stored its renders
        auto src3 = f.source (*fsys, renderer, other, job3);
        const auto rep3 = runExport (plan3, f.request (f.out / "mismatch", TargetKind::folder, job3), *fsys, *src3);
        INFO (itemErrors (rep3));
        std::size_t mismatches = 0;
        for (const auto& p : plan3.items)
            if (p.method == PlannedItem::Method::render && rep3.items[p.index].code == errc::renderMismatch) ++mismatches;
        CHECK (mismatches == 4);   // the 44.1k kick, the 48k break, the 44.1k float and the 88.2k sub: refused by C6
        CHECK (f.cache->stats().cacheEntries == entriesBefore);   // nothing stored under a key it does not match
    }
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("ADR-0030: a virtual sample exported at another rate is rendered at its own rate in float, then converted", "[export][rendering][adr-0030]")
{
    // A renderer like Stream C's: render() keeps the source's rate; only convert() changes it. A virtual
    // sample of the 48 kHz break in a pack converted to 44.1 kHz 16-bit is rendered at 48 kHz in 32-bit
    // float without dither, and that render is converted (rate, word length, dither last). Both are cache
    // entries pinned for the job, under their own keys, recorded as the virtual sample's.
    Fixture f;
    MockRenderer renderer;
    renderer.renderKeepsRate = true;
    auto sections = f.tree.children (f.root);
    REQUIRE (sections.ok());
    const auto drums = sections->front();
    f.tree.addItem (drums, f.cat.add (makeVirtual (11, "Break variation", f.cat.at ({ ItemRef::Kind::sample, 2 }))));
    f.recipes[11] = { f.cat.at ({ ItemRef::Kind::virtualSample, 11 }).recipeHash, f.cat.at ({ ItemRef::Kind::virtualSample, 11 }).sourcePcmHash };
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 44100;
    target.bitDepth = 16;
    const auto plan = f.plan (target);
    const std::string job = "0190c2a1-7e00-7000-8000-00000000ad30";
    auto src = f.source (*fsys, renderer, target, job);
    const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, *src);
    INFO (itemErrors (rep));
    REQUIRE (rep.state == JobState::completed);
    CHECK (rep.count (ItemState::done) == 8);

    // Step one: render() at the render's own rate (0 = as rendered), 32-bit float, no dither.
    std::size_t firstSteps = 0;
    for (const auto& s : renderer.renderCalls)
        if (s.sampleRate == 0 && s.floatOutput && s.bitDepth == 32 && s.ditherMode == "none") ++firstSteps;
    CHECK (firstSteps == 1);
    for (const auto& s : renderer.renderCalls) CHECK ((s.sampleRate == 0 || s.sampleRate == 44100));   // no render() asked to change a rate
    // Two cache entries are the virtual sample's: the float render and its conversion.
    std::vector<IndexedEntry> mine;
    for (const auto& e : f.cache->indexed())
        if (e.subject == ItemRef { ItemRef::Kind::virtualSample, 11 }) mine.push_back (e);
    REQUIRE (mine.size() == 2);
    const auto firstRender = std::find_if (mine.begin(), mine.end(), [] (const IndexedEntry& e) { return e.entry.key.recipeHash != sv::contracts::conversionOnlyRecipeHash; });
    REQUIRE (firstRender != mine.end());
    const auto firstPcm = pcmHashOf (firstRender->entry.file);
    CHECK (firstRender->entry.key.recipeHash == f.cat.at ({ ItemRef::Kind::virtualSample, 11 }).recipeHash);
    // Step two: convert() of that render to 44.1 kHz 16-bit, with dither.
    std::size_t secondSteps = 0;
    for (std::size_t i = 0; i < renderer.convertCalls.size(); ++i)
        if (renderer.convertSources[i] == firstPcm)
        {
            ++secondSteps;
            CHECK (renderer.convertCalls[i].sampleRate == 44100);
            CHECK (renderer.convertCalls[i].bitDepth == 16);
            CHECK_FALSE (renderer.convertCalls[i].floatOutput);
            CHECK (renderer.convertCalls[i].ditherMode == "tpdf");
        }
    CHECK (secondSteps == 1);
    auto m = sv::json::parse (rep.manifestJson);
    REQUIRE (m.has_value());
    bool seen = false;
    for (const auto& item : (*m)["items"].items())
        if (item["name"].asString() == "Break variation")
        {
            seen = true;
            CHECK (item["method"].asString() == "render");
            CHECK (item["output_format"]["sample_rate"].asNumber() == 44100);
            CHECK (item["output_format"]["bit_depth"].asNumber() == 16);
        }
    CHECK (seen);
    const int rc = validate (rep.target, f.sourceMap);
    if (rc == -1) WARN ("python3 was not found when configuring; the independent readers did not run");
    else CHECK (rc == 0);

    // The same pack again: both steps come from the cache.
    src->releasePins();
    const int rendersBefore = renderer.renders, convertsBefore = renderer.converts;
    fs::create_directories (f.out / "again");
    const std::string job2 = "0190c2a1-7e00-7000-8000-00000000ad31";
    auto src2 = f.source (*fsys, renderer, target, job2);
    const auto rep2 = runExport (plan, f.request (f.out / "again", TargetKind::folder, job2), *fsys, *src2);
    INFO (itemErrors (rep2));
    REQUIRE (rep2.state == JobState::completed);
    CHECK (renderer.renders == rendersBefore);
    CHECK (renderer.converts == convertsBefore);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("a 1.1 renderer gives no key: its render items fail, and nothing is rendered, stored or served", "[export][rendering][keys]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 44100;
    target.bitDepth = 16;
    const auto plan = f.plan (target);
    std::size_t renderItems = 0;
    for (const auto& p : plan.items) if (p.method == PlannedItem::Method::render) ++renderItems;
    REQUIRE (renderItems == 6);   // five conversions and the virtual sample

    // A 1.2 renderer first stores every render this plan needs, under its own keys.
    MockRenderer renderer;
    fs::create_directories (f.out / "first");
    {
        const std::string job = "0190c2a1-7e00-7000-8000-0000000000f5";
        auto src = f.source (*fsys, renderer, target, job);
        const auto rep = runExport (plan, f.request (f.out / "first", TargetKind::folder, job), *fsys, *src);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
    }
    const auto stored = f.cache->stats().cacheEntries;
    REQUIRE (stored == renderItems);

    // The same plan through a 1.1 provider. Every render it needs is in the store, under the key it would
    // give, but it cannot say so before rendering, so none is served, none is rendered and nothing new is
    // stored. Copies are unaffected.
    Renderer11 old;
    fs::create_directories (f.out / "second");
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f6";
    auto src = f.source (*fsys, old, target, job);
    const auto rep = runExport (plan, f.request (f.out / "second", TargetKind::folder, job), *fsys, *src);
    INFO (itemErrors (rep));
    REQUIRE (rep.state == JobState::completedWithErrors);
    for (const auto& p : plan.items)
    {
        if (p.method == PlannedItem::Method::render)
        {
            CHECK (rep.items[p.index].state == ItemState::failed);
            CHECK (rep.items[p.index].code == "unsupported_operation");
        }
        else CHECK (rep.items[p.index].state == ItemState::done);
    }
    CHECK (old.inner.renders == 0);
    CHECK (old.inner.converts == 0);
    CHECK (src->rendersRequested() == 0);
    CHECK (f.cache->stats().cacheEntries == stored);
    CHECK (f.cache->stats().pinnedEntries == 0);   // no lookup was made, so no pin was taken
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("a renderer key that names another recipe is refused before any lookup", "[export][rendering][keys]")
{
    Fixture f;
    auto fsys = makeRealExportFs();
    const auto plan = f.plan();   // keep: only the virtual sample is rendered
    MockRenderer renderer;
    renderer.keyRecipe = sv::sha256Hex ("another recipe");
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f7";
    auto src = f.source (*fsys, renderer, plan.settings.audio, job);
    const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, *src);
    INFO (itemErrors (rep));
    REQUIRE (rep.state == JobState::completedWithErrors);
    for (const auto& p : plan.items)
        if (p.method == PlannedItem::Method::render) CHECK (rep.items[p.index].code == errc::renderMismatch);
    CHECK (rep.count (ItemState::failed) == 1);
    CHECK (renderer.renders == 0);
    CHECK (f.cache->stats().cacheEntries == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("C4 1.2: precomputed keys match the render's own key across the export golden set", "[export][rendering][keys]")
{
    // Review 02 (F-8). The golden set here is export's: the six fixture originals (22.05 to 96 kHz, 16 to
    // 32-bit, float, mono and stereo, with smpl and acid chunks) and the virtual sample, each at five
    // settings (as rendered, 44.1/16, 48/24, 96/32 float, mono). It runs over the C4 mock; Stream C's
    // FileRenderer and its 17 golden renders go through the same checkRenderKeys when it lands.
    Fixture f;
    std::vector<std::unique_ptr<sv::contracts::PcmSource>> sources;
    std::map<std::int64_t, const sv::contracts::PcmSource*> byId;
    for (std::int64_t id : { 1, 2, 3, 4, 5, 6 })
    {
        auto reader = sv::audio::PcmReader::open (f.cat.at ({ ItemRef::Kind::sample, id }).sourcePath);
        REQUIRE_OK (reader);
        sources.push_back (std::move (*reader));
        byId[id] = sources.back().get();
    }
    auto settings = [] (double rate, int bits, bool isFloat, int channels, const char* dither)
    {
        sv::contracts::RenderSettings s;
        s.sampleRate = rate; s.bitDepth = bits; s.floatOutput = isFloat; s.channels = channels; s.ditherMode = dither; s.format = "wav";
        return s;
    };
    const std::vector<std::pair<std::string, sv::contracts::RenderSettings>> variants {
        { "as rendered, 24-bit", settings (0, 24, false, 0, "none") },
        { "44.1 kHz 16-bit", settings (44100, 16, false, 0, "tpdf") },
        { "48 kHz 24-bit", settings (48000, 24, false, 0, "tpdf") },
        { "96 kHz 32-bit float", settings (96000, 32, true, 0, "none") },
        { "44.1 kHz 16-bit mono", settings (44100, 16, false, 1, "tpdf") },
    };
    std::vector<KeyCase> cases;
    for (const auto& [id, src] : byId)
    {
        const auto name = f.cat.at ({ ItemRef::Kind::sample, id }).name;
        for (const auto& [label, st] : variants)
        {
            KeyCase c { name + " / " + label, src, nullptr, st, std::nullopt };
            // Mono sources: "mono" resolves to the same settings as keeping their one channel.
            if (label == "44.1 kHz 16-bit mono" && src->info().channels == 1) c.sameKeyAs = name + " / 44.1 kHz 16-bit";
            cases.push_back (c);
        }
    }
    for (const auto& [label, st] : variants)
        cases.push_back ({ "Kick variation (recipe) / " + label, byId[1], &f.recipes.at (10), st,
                           label == "44.1 kHz 16-bit mono" ? std::optional<std::string> ("Kick variation (recipe) / 44.1 kHz 16-bit") : std::nullopt });
    // "As rendered" and the source's own values, written out, are one resolved setting (C4).
    cases.push_back ({ "kick 44k1 16 mono smpl / 44.1 kHz 24-bit mono, written out", byId[1], nullptr, settings (44100, 24, false, 1, "none"),
                       std::string ("kick 44k1 16 mono smpl / as rendered, 24-bit") });
    REQUIRE (cases.size() == 36);

    MockRenderer renderer;
    const auto problems = checkRenderKeys (renderer, cases, f.tmp.path / "conformance");
    std::string text;
    for (const auto& x : problems) text += x.label + ": " + x.what + "\n";
    INFO (text);
    CHECK (problems.empty());
    CHECK (renderer.renders == 5);     // the virtual sample at five settings
    CHECK (renderer.converts == 31);   // six originals at five settings, and the written-out case

    // The check never passes a provider that gives no key before rendering: every case fails, and
    // nothing is rendered.
    Renderer11 old;
    const auto refused = checkRenderKeys (old, cases, f.tmp.path / "conformance-1.1");
    CHECK (refused.size() == cases.size());
    for (const auto& x : refused) CHECK (x.what.find ("unsupported_operation") != std::string::npos);
    CHECK (old.inner.renders == 0);
    CHECK (old.inner.converts == 0);

    // And it notices a provider whose keys disagree with its renders.
    MockRenderer faulty;
    faulty.keyVersion = "not-the-renderers-version";
    const auto disagreeing = checkRenderKeys (faulty, cases, f.tmp.path / "conformance-faulty");
    CHECK (disagreeing.size() >= cases.size());
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("previews: copies are their source, renders go to the cache area for the project, and export reuses them", "[export][rendering][preview]")
{
    // F-22: a preview is what the export will write, before exporting. It never writes into a pack or a
    // library: the exported pack and the library are hashed before and after previews.
    Fixture f;
    MockRenderer renderer;
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 44100;
    target.bitDepth = 16;
    const auto plan = f.plan (target);
    PcmOpener open = [] (const ItemInfo& i) -> sv::Result<std::unique_ptr<sv::contracts::PcmSource>>
    {
        auto reader = sv::audio::PcmReader::open (i.sourcePath);
        if (! reader) return reader.error();
        return std::unique_ptr<sv::contracts::PcmSource> (std::move (*reader));
    };
    RecipeLookup lookup = [&f] (const ItemInfo& i) -> const sv::recipe::Recipe*
    {
        auto it = f.recipes.find (i.ref.id);
        return it == f.recipes.end() ? nullptr : &it->second;
    };
    const std::string project = "0190c2a1-7e00-7000-8000-00000000a001";
    PreviewService previews (*fsys, *f.cache, renderer, open, lookup, target, project);
    std::size_t renders = 0;
    for (const auto& p : plan.items)
    {
        auto pv = previews.preview (p);
        REQUIRE_OK (pv);
        CHECK (pv->method == p.method);
        CHECK (pv->format.sampleRate == 44100);
        if (p.method == PlannedItem::Method::copy)
        {
            CHECK (pv->file == p.info.sourcePath);   // the source itself, read-only
            CHECK_FALSE (pv->cacheEntry.has_value());
        }
        else
        {
            ++renders;
            REQUIRE (pv->cacheEntry.has_value());
            const sv::contracts::PinOwner owner { sv::contracts::PinOwner::Kind::packProject, project };
            CHECK (std::count (pv->cacheEntry->pins.begin(), pv->cacheEntry->pins.end(), owner) == 1);
            // In the cache area, nowhere else. Both sides resolved: the cache records its files under its
            // resolved folder (macOS: /private/var/... for a temporary folder given as /var/...).
            const auto rel = fs::weakly_canonical (pv->file).lexically_relative (fs::weakly_canonical (f.tmp.path / "Caches"));
            INFO (sv::pathToUtf8 (pv->file) << " relative to the cache folder: " << sv::pathToUtf8 (rel));
            CHECK ((! rel.empty() && *rel.begin() != ".."));
        }
    }
    REQUIRE (renders == 6);
    CHECK (renderer.renders + renderer.converts == 6);
    CHECK (f.cache->stats().pinnedEntries == 6);

    // The export reuses every preview render, and previews afterwards change nothing in the pack.
    const std::string job = "0190c2a1-7e00-7000-8000-0000000000f8";
    std::map<std::string, std::string> packBefore;
    {
        auto src = f.source (*fsys, renderer, target, job);
        const auto rep = runExport (plan, f.request (f.out, TargetKind::folder, job), *fsys, *src);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        packBefore = snapshot (rep.target);
        for (const auto& p : plan.items) REQUIRE_OK (previews.preview (p));
        CHECK (snapshot (rep.target) == packBefore);
    }
    CHECK (renderer.renders + renderer.converts == 6);   // nothing rendered twice
    CHECK (previews.rendersRequested() == 6);
    previews.release();
    CHECK (f.cache->stats().pinnedEntries == 0);
    CHECK (snapshot (f.lib) == f.before);
}

TEST_CASE ("previews: errors are the export's errors, and nothing is rendered without a key", "[export][rendering][preview]")
{
    Fixture f;
    Renderer11 old;
    auto fsys = makeRealExportFs();
    AudioTarget target;
    target.mode = AudioTarget::Mode::convert;
    target.sampleRate = 48000;
    auto plan = f.plan (target);
    PreviewService previews (*fsys, *f.cache, old, [] (const ItemInfo& i) -> sv::Result<std::unique_ptr<sv::contracts::PcmSource>>
    {
        auto reader = sv::audio::PcmReader::open (i.sourcePath);
        if (! reader) return reader.error();
        return std::unique_ptr<sv::contracts::PcmSource> (std::move (*reader));
    }, nullptr, target, "0190c2a1-7e00-7000-8000-00000000a002");
    for (const auto& p : plan.items)
    {
        auto pv = previews.preview (p);
        if (p.method == PlannedItem::Method::render)
        {
            REQUIRE_FALSE (pv.ok());
            const auto& code = pv.error().code;
            CHECK ((code == "unsupported_operation" || code == errc::recipeUnavailable));   // the virtual sample has no recipe lookup here
        }
    }
    CHECK (old.inner.renders + old.inner.converts == 0);
    CHECK (f.cache->stats().cacheEntries == 0);
    auto offline = plan.items.front();
    offline.method = PlannedItem::Method::copy;
    offline.info.online = false;
    CHECK (previews.preview (offline).error().code == errc::sourceMissing);
    auto skipped = plan.items.front();
    skipped.skipped = true;
    skipped.skipReason = "collision";
    CHECK (previews.preview (skipped).error().code == errc::notFound);
}

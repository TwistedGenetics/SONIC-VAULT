// The C4 provider's interface as Stream F and the integration rehearsal use it (render/1.2): FileRenderer
// is the contract's Renderer; every entry point is reached through `contracts::Renderer&`; the key
// given before rendering is the render's own key (also through the base class); the file is named
// after the key's digest; the documented errors of the base-class calls. The interface is described in
// docs/parallel/review-03/stream-C.md ("FileRenderer: the C4 provider's interface").
#include "EditorTestSupport.h"
#include "sv/contracts/Render.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>
#include <type_traits>

using namespace sv::render;
namespace c = sv::contracts;
namespace rc = sv::recipe;

// ---- compile-time shape (a change here is a contract change: the lead's, render/1.x)
static_assert (std::is_base_of_v<c::Renderer, FileRenderer>);
static_assert (std::is_constructible_v<FileRenderer>);
static_assert (std::is_constructible_v<FileRenderer, std::vector<std::filesystem::path>>);
static_assert (std::is_constructible_v<FileRenderer, std::vector<std::filesystem::path>, RenderOptions>);
static_assert (std::is_same_v<decltype (&FileRenderer::keyFor),
                              sv::Result<c::RenderKey> (FileRenderer::*) (const c::PcmInfo&, const rc::Recipe&, const c::RenderSettings&) const>);
static_assert (std::is_same_v<decltype (&FileRenderer::conversionKeyFor),
                              sv::Result<c::RenderKey> (FileRenderer::*) (const c::PcmInfo&, const c::RenderSettings&) const>);
static_assert (std::is_same_v<decltype (&FileRenderer::render),
                              sv::Result<c::RenderResult> (FileRenderer::*) (const c::PcmSource&, const rc::Recipe&, const c::RenderSettings&,
                                                                            const std::filesystem::path&, const c::CancelToken&)>);
static_assert (std::is_same_v<decltype (&FileRenderer::convert),
                              sv::Result<c::RenderResult> (FileRenderer::*) (const c::PcmSource&, const c::RenderSettings&,
                                                                            const std::filesystem::path&, const c::CancelToken&)>);

namespace {

SourcePcm stereoPcm (std::int64_t frames, int rate)
{
    const auto ints = svtest::editor::integerSignal ("lcg", frames, 2, 7);
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) p.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    return p;
}

} // namespace

TEST_CASE ("render/1.2 interface: through contracts::Renderer the key before rendering is the render's key and names the file", "[editor][render][contracts][interface]")
{
    const MemoryPcmSource src (stereoPcm (20000, 44100));
    rc::Recipe r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", src.info().pcmHash, 44100, 2, 20000 });
    r.region = { 1000, 18000, true, false };
    r.level.gainDb = -3;
    r.pitch.transposeSemitones = 2;
    FileRenderer impl;
    c::Renderer& renderer = impl;   // how Stream F holds it (sv::exp::RenderingItemSource, renderToCache)
    const c::CancelToken never;
    svtest::TempDir tmp;
    c::RenderSettings s;
    s.bitDepth = 16;
    s.ditherMode = "tpdf";

    auto key = renderer.keyFor (src.info(), r, s);
    REQUIRE (key);
    CHECK (key->rendererVersion == "0.3.1");          // a repitch: ADR-0045
    CHECK (key->sourcePcmHash == src.info().pcmHash);
    CHECK (key->recipeHash == rc::recipeHash (r));
    auto out = renderer.render (src, r, s, tmp.path, never);
    REQUIRE (out);
    CHECK (out->key == *key);
    CHECK (out->file.filename().string() == c::renderKeyDigest (*key) + ".wav");
    CHECK (out->file.parent_path() == tmp.path);
    CHECK (out->outputSha256 == svtest::editor::fileSha256 (out->file));
    CHECK (out->frames == outputFrames (r));

    // the same render through the provider's own type: the same key, the same bytes
    svtest::TempDir tmp2;
    auto again = impl.render (src, r, s, tmp2.path, never);
    REQUIRE (again);
    CHECK (again->key == out->key);
    CHECK (again->outputSha256 == out->outputSha256);

    // conversion-only: the key's recipe hash is the contract's constant
    c::RenderSettings conv;
    conv.sampleRate = 48000;
    auto ck = renderer.conversionKeyFor (src.info(), conv);
    REQUIRE (ck);
    CHECK (ck->recipeHash == c::conversionOnlyRecipeHash);
    CHECK (ck->rendererVersion == "0.3.1");           // a change of rate: ADR-0045
    svtest::TempDir tmp3;
    auto cv = renderer.convert (src, conv, tmp3.path, never);
    REQUIRE (cv);
    CHECK (cv->key == *ck);
    CHECK (cv->file.filename().string() == c::renderKeyDigest (*ck) + ".wav");
}

TEST_CASE ("render/1.2 interface: the base-class calls raise the contract's error codes and write nothing", "[editor][render][contracts][interface]")
{
    const MemoryPcmSource src (stereoPcm (8000, 44100));
    const rc::Recipe r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", src.info().pcmHash, 44100, 2, 8000 });
    svtest::TempDir lib;
    FileRenderer impl ({ lib.path });
    c::Renderer& renderer = impl;
    const c::CancelToken never;
    svtest::TempDir tmp;
    auto code = [] (const auto& result) { return result ? std::string ("ok") : result.error().code; };

    CHECK (code (renderer.render (src, r, {}, tmp.path / "missing", never)) == "output_directory_missing");
    CHECK (code (renderer.render (src, r, {}, lib.path, never)) == "output_in_library");
    std::filesystem::create_directories (lib.path / "sub");
    CHECK (code (renderer.convert (src, {}, lib.path / "sub", never)) == "output_in_library");
    c::RenderSettings mp3;
    mp3.format = "mp3";
    CHECK (code (renderer.keyFor (src.info(), r, mp3)) == "unsupported_settings");
    CHECK (code (renderer.render (src, r, mp3, tmp.path, never)) == "unsupported_settings");
    rc::Recipe stretched = r;
    stretched.time.mode = rc::TimeMode::ratio;
    stretched.time.ratio = 2.0;
    CHECK (code (renderer.keyFor (src.info(), stretched, {})) == "unsupported_stage");
    rc::Recipe other = r;
    other.source.audioHash = "xxh3-128:00000000000000000000000000000000";
    CHECK (code (renderer.keyFor (src.info(), other, {})) == "source_changed");
    rc::Recipe shorter = r;
    shorter.source.frames = 7999;
    shorter.region.endFrame = 7999;
    CHECK (code (renderer.keyFor (src.info(), shorter, {})) == "source_mismatch");
    rc::Recipe broken = r;
    broken.region.endFrame = 9000;   // beyond the source
    CHECK (code (renderer.keyFor (src.info(), broken, {})) == "invalid_recipe");
    c::CancelToken cancelled;
    cancelled.cancel();
    CHECK (code (renderer.render (src, r, {}, tmp.path, cancelled)) == "cancelled");
    CHECK (code (renderer.convert (src, {}, tmp.path, cancelled)) == "cancelled");
    // nothing was written anywhere (no file, no partial file)
    CHECK (std::filesystem::is_empty (tmp.path));
    CHECK (std::filesystem::is_empty (lib.path / "sub"));
}

TEST_CASE ("render/1.2: renders of one key at the same time all succeed with the same bytes and leave one file", "[editor][render][contracts][determinism]")
{
    // CI run 49190494666 (Windows): one of two concurrent renders of the same key failed. Windows refuses to
    // replace a destination that another thread is replacing or has open; the renderer now takes a file
    // already in place with exactly its bytes as itself and retries otherwise (Renderer.cpp, encodeAndWrite).
    const MemoryPcmSource src (stereoPcm (24000, 48000));
    rc::Recipe r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", src.info().pcmHash, 48000, 2, 24000 });
    r.level.gainDb = -2.5;
    r.envelope.fadeOut = { 3000, rc::Curve::equalPower, std::nullopt };
    svtest::TempDir tmp;
    constexpr int threads = 8, rounds = 4;
    std::string expected;
    {
        svtest::TempDir once;
        FileRenderer f;
        auto x = f.render (src, r, {}, once.path, c::CancelToken {});
        REQUIRE (x);
        expected = x->outputSha256;
    }
    int failures = 0, wrong = 0;
    std::string firstError;
    for (int round = 0; round < rounds; ++round)
    {
        std::vector<std::string> sha (threads), err (threads);
        std::vector<std::thread> pool;
        for (int t = 0; t < threads; ++t)
            pool.emplace_back ([&, t]
            {
                FileRenderer f;
                const c::CancelToken never;
                auto x = f.render (src, r, {}, tmp.path, never);
                if (x) sha[(std::size_t) t] = x->outputSha256;
                else err[(std::size_t) t] = x.error().code + ": " + x.error().message;
            });
        for (auto& th : pool) th.join();
        for (int t = 0; t < threads; ++t)
        {
            if (! err[(std::size_t) t].empty()) { ++failures; if (firstError.empty()) firstError = err[(std::size_t) t]; }
            else if (sha[(std::size_t) t] != expected) ++wrong;
        }
    }
    INFO ("first error: " << firstError);
    CHECK (failures == 0);
    CHECK (wrong == 0);
    std::vector<std::string> names;
    for (const auto& e : std::filesystem::directory_iterator (tmp.path)) names.push_back (e.path().filename().string());
    REQUIRE (names.size() == 1);   // no partial file left behind
    CHECK (svtest::editor::fileSha256 (tmp.path / names[0]) == expected);
}

TEST_CASE ("render/1.2: a render already in place under its key is kept; a destination that cannot be replaced is write_failed and leaves nothing", "[editor][render][contracts]")
{
    const MemoryPcmSource src (stereoPcm (12000, 44100));
    const rc::Recipe r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", src.info().pcmHash, 44100, 2, 12000 });
    FileRenderer renderer;
    const c::CancelToken never;
    svtest::TempDir tmp;
    auto first = renderer.render (src, r, {}, tmp.path, never);
    REQUIRE (first);
    // mark the file as old: a second render of the same key must leave it as it is
    const auto old = std::filesystem::last_write_time (first->file) - std::chrono::hours (1);
    std::filesystem::last_write_time (first->file, old);
    auto second = renderer.render (src, r, {}, tmp.path, never);
    REQUIRE (second);
    CHECK (second->file == first->file);
    CHECK (second->outputSha256 == first->outputSha256);
    // compared outside Catch2's decomposition: libc++'s file_time_type counts in __int128, which Catch2
    // cannot print (macOS build of run 49197603845)
    const bool notRewritten = std::filesystem::last_write_time (first->file) == old;
    CHECK (notRewritten);
    std::size_t entries = 0;
    for (const auto& e : std::filesystem::directory_iterator (tmp.path)) { (void) e; ++entries; }
    CHECK (entries == 1);

    // the key's file name taken by a folder: the rename cannot succeed
    svtest::TempDir blocked;
    auto key = renderer.keyFor (src.info(), r, {});
    REQUIRE (key);
    const auto dest = blocked.path / (c::renderKeyDigest (*key) + ".wav");
    std::filesystem::create_directories (dest / "inside");
    auto refused = renderer.render (src, r, {}, blocked.path, never);
    REQUIRE_FALSE (refused);
    CHECK (refused.error().code == "write_failed");
    std::vector<std::string> names;
    for (const auto& e : std::filesystem::directory_iterator (blocked.path)) names.push_back (e.path().filename().string());
    CHECK (names == std::vector<std::string> { dest.filename().string() });   // only the folder: no partial file
}

TEST_CASE ("render/1.4 (D-59, ADR-0037): without a source root every key is the one of render/1.3, so renders made before stay valid; with one only the settings hash differs", "[editor][render][d59]")
{
    // The digests were computed with the sources of 3e40c8d6 (render/1.3, the build the owner has), by a program compiled from them alone.
    const char* const keys13[] = { "77131387b9b92448c645e414a8ad12fc0eda08bddd269a0b09af14490dcdf7ed",     // nothing to write
                                   "450e14c47132e2c9ee915c5135dccb670b85e11ede2158364533b2c3e6eeb09f",     // a loop
                                   "4f4443b6aec301f1e7b84ef2d825d0831c5e62548e43639036a91b8e1493e066" };   // a loop and the recipe's own root
    auto r = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", "xxh3-128:00112233445566778899aabbccddeeff", 44100, 2, 88200 });
    r.pitch.transposeSemitones = 3;
    r.region.endFrame = 44100;
    sv::contracts::PcmInfo info;
    info.pcmHash = r.source.audioHash;
    info.sampleRate = 44100;
    info.channels = 2;
    info.frames = 88200;
    const sv::render::FileRenderer renderer;
    for (int c = 0; c < 3; ++c)
    {
        INFO ("case " << c);
        if (c >= 1) { r.loop.enabled = true; r.loop.startFrame = 0; r.loop.endFrame = 44100; r.loop.mode = sv::recipe::LoopMode::forward; }
        if (c == 2) r.pitch.rootNote = sv::recipe::Nullable<sv::recipe::RootNote>::of ({ 48, sv::recipe::RootSource::user });
        sv::contracts::RenderSettings s;
        s.bitDepth = 16;
        s.ditherMode = "tpdf";
        s.writeRecipeMetadata = true;
        const auto without = renderer.keyFor (info, r, s);
        REQUIRE (without.ok());
        // ADR-0045: a repitch has a new renderer version, on purpose. Everything else in the key is as render/1.3 made it.
        CHECK (without->rendererVersion == "0.3.1");
        auto as13 = *without;
        as13.rendererVersion = "0.3.0";
        CHECK (sv::contracts::renderKeyDigest (as13) == keys13[c]);
        s.sourceRoot = 40;
        const auto with = renderer.keyFor (info, r, s);
        REQUIRE (with.ok());
        CHECK (with->recipeHash == without->recipeHash);
        CHECK ((with->settingsHash == without->settingsHash) == (c == 2));                 // the recipe's own root wins
        s.writeRecipeMetadata = false;                                                    // an intermediate render states nothing
        const auto intermediate = renderer.keyFor (info, r, s);
        s.sourceRoot.reset();
        REQUIRE (intermediate.ok());
        CHECK (intermediate->settingsHash == renderer.keyFor (info, r, s)->settingsHash);
    }
}

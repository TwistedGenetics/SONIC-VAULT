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
    CHECK (key->rendererVersion == std::string (rendererVersion));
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

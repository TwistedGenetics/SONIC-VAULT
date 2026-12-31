// tg.slicefit/2 with the tail gap as a value of recipe 1.1 and as stage 5b of the real renderer (Review 11, section 4; ADR-0041). Hidden: RenderOptions::enableSlices, which
// nothing in the app sets. tg.slicefit/1 stays as it is; the two are told apart by the recipe's hash, and so by every render key.
#include "EditorTestSupport.h"
#include "sv/dsp/Fades.h"
#include "sv/dsp/SliceFit.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "sv/render/SliceStage.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <set>

using namespace sv::recipe;
using namespace sv::render;
using namespace svtest::editor;
namespace fs = std::filesystem;
using Planar = std::vector<std::vector<double>>;

namespace {

SourcePcm noise (int rate, int channels, std::int64_t frames, std::int64_t seed)
{
    SourcePcm pcm { rate, std::vector<std::vector<float>> ((std::size_t) channels) };
    const auto s = integerSignal ("lcg", frames, channels, seed);
    for (std::size_t i = 0; i < s.size(); ++i) pcm.channels[i % (std::size_t) channels].push_back ((float) (s[i] / 32768.0));
    return pcm;
}
Recipe sliced (const SourcePcm& pcm, std::vector<std::int64_t> markers, double from, double to, std::string_view method, SliceTail tail = SliceTail::gap)
{
    auto r = makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (pcm), pcm.sampleRate, (int) pcm.channels.size(), pcm.frames() });
    setSlices (r, slicePointsOf (r.region, markers), from, to, tail, method);
    return r;
}
RenderOptions hidden() { RenderOptions o; o.enableSlices = true; return o; }
bool sameBits (const Planar& a, const Planar& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t c = 0; c < a.size(); ++c) if (a[c].size() != b[c].size() || std::memcmp (a[c].data(), b[c].data(), a[c].size() * sizeof (double)) != 0) return false;
    return true;
}
Planar region (const SourcePcm& pcm, const Recipe& r)
{
    Planar p;
    for (const auto& c : pcm.channels) p.emplace_back (c.begin() + r.region.startFrame, c.begin() + r.region.endFrame);
    return p;
}
Planar direct (const SourcePcm& pcm, const Recipe& r, int version)
{
    sv::dsp::SliceFitRequest q { pcm.sampleRate, r.region.endFrame - r.region.startFrame, *r.time.sourceBpm / *r.time.targetBpm, *r.time.slicePoints,
                                 *r.time.tail == SliceTail::repeat ? sv::dsp::SliceTail::repeat : sv::dsp::SliceTail::gap, version };
    for (auto& p : q.starts) p -= r.region.startFrame;
    Planar out;
    REQUIRE (sv::dsp::applySliceFit (q, region (pcm, r), out).ok());
    return out;
}

} // namespace

TEST_CASE ("slices in the renderer: hidden; nothing renders them unless a test asks for it", "[editor][render][v11][slice-render]")
{
    STATIC_REQUIRE_FALSE (writeSchema11);
    STATIC_REQUIRE_FALSE (RenderOptions {}.enableSlices);
    const auto pcm = noise (44100, 2, 30000, 5);
    MemoryPcmSource source (pcm);
    for (const auto method : { slicesMethod, slicesMethod2 })
    {
        const auto r = sliced (pcm, { 9000, 17001 }, 100, 80, method);
        for (const auto& e : { renderAudio (pcm, r).error().code, renderSource (source, r).error().code, FileRenderer().keyFor (source.info(), r, {}).error().code, checkRenderable (r).front().code })
            CHECK (e == "unsupported_stage");
        CHECK (checkRenderable (r, hidden()).empty());
    }
    // the option does nothing else: a recipe without slices gives the same bytes and key
    auto plain = makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (pcm), 44100, 2, 30000 });
    plain.envelope.fadeOut.frames = 500;
    CHECK (sameBits (renderAudio (pcm, plain)->channels, renderAudio (pcm, plain, hidden())->channels));
    CHECK (sv::contracts::renderKeyText (*FileRenderer().keyFor (source.info(), plain, {})) == sv::contracts::renderKeyText (*FileRenderer ({}, hidden()).keyFor (source.info(), plain, {})));
}

TEST_CASE ("slices in the renderer: /2 with a gap equals the Python reference, through recipe and renderer", "[editor][render][v11][slice-render]")
{
    const auto older = readJson (dataDir() / "slicefit2_reference.json"), ref = readJson (dataDir() / "slicefit2_gap_reference.json");
    int renders = 0, refused = 0;
    double worst = 0;
    // The three older gap renders have slices of 3 to 19 ms. Since Review 12 (25 ms before a gap: Review 13) the renderer refuses them and names the slice (GAP-FADE-RULES.md); as renders of the method they stay in test_slicefit2.cpp.
    for (const auto& c : older["renders"].items())
    {
        if (c["tail"].asString() != "gap") continue;
        std::vector<std::int64_t> starts;
        for (const auto& s : c["starts"].items()) starts.push_back ((std::int64_t) s.asNumber (0));
        const auto pcm = noise ((int) c["rate"].asNumber (0), 1, (std::int64_t) c["frames"].asNumber (0), 1);
        auto r = sliced (pcm, starts, 1, 1, slicesMethod2);
        r.time.mode = TimeMode::ratio; r.time.ratio = std::stod (c["ratio"].asString()); r.time.sourceBpm.reset(); r.time.targetBpm.reset();
        const auto out = renderAudio (pcm, r, hidden());
        REQUIRE_FALSE (out.ok());
        CHECK (out.error().code == (std::stod (c["ratio"].asString()) > 1 ? "slices_short" : "slices_attack"));
        const auto& bad = ref["older"].items()[(std::size_t) refused++]["touched"].items();
        CHECK (out.error().message.rfind ("slice " + std::to_string ((int) bad[0].asNumber (0)) + " (", 0) == 0);
        CHECK ((out.error().message.find ("(and " + std::to_string (bad.size() - 1) + " more slice") != std::string::npos) == (bad.size() > 1));
    }
    CHECK (refused == 3);
    for (const auto& c : ref["renders"].items())
    {
        const auto pcm = noise ((int) c["rate"].asNumber (0), 1, (std::int64_t) c["frames"].asNumber (0), (std::int64_t) c["seed"].asNumber (0));
        std::vector<std::int64_t> starts;
        for (const auto& s : c["starts"].items()) starts.push_back ((std::int64_t) s.asNumber (0));
        auto r = sliced (pcm, starts, 1, 1, slicesMethod2);
        r.time.mode = TimeMode::ratio; r.time.ratio = std::stod (c["ratio"].asString()); r.time.sourceBpm.reset(); r.time.targetBpm.reset();
        const auto out = renderAudio (pcm, r, hidden());
        REQUIRE (out.ok());
        CHECK (out->frames() == (std::int64_t) c["out"].items().back().asNumber (0));
        CHECK (outputFrames (r) == out->frames());
        CHECK (out->methods == std::vector<std::string> { "tg.slicefit/2" });
        for (const auto& s : c["samples"].items()) worst = std::max (worst, std::abs (out->channels[0][(std::size_t) s.items()[0].asNumber (0)] - std::stod (s.items()[1].asString())));
        ++renders;
    }
    CHECK (renders == 8);
    CHECK (worst < 1e-12);
}

TEST_CASE ("slices in the renderer: each version makes its own sound, /1 as ever, from memory and from a source, whole and cropped", "[editor][render][v11][slice-render]")
{
    int count = 0;
    for (const int rate : { 8000, 44100, 48000, 96000 })
        for (const int channels : { 1, 2 })
            for (const double to : { 200.0, 125.0, 100.0, 80.0, 50.0 })
            {
                const std::int64_t frames = rate * 2 / 3;
                const auto pcm = noise (rate, channels, frames, rate + channels);
                MemoryPcmSource source (pcm);
                struct Kind { std::string_view method; int version; SliceTail tail; };
                for (const auto& k : { Kind { slicesMethod, 1, SliceTail::gap }, Kind { slicesMethod, 1, SliceTail::repeat }, Kind { slicesMethod2, 2, SliceTail::gap } })
                {
                    INFO (rate << " Hz, " << channels << " ch, to " << to << ", " << k.method);
                    auto r = sliced (pcm, { frames / 5, frames / 4, frames / 2 + 1, frames * 4 / 5 }, 100, to, k.method, k.tail);
                    if (count % 2)
                    {   // a crop: the points are set for it
                        r.region.startFrame = 100; r.region.endFrame = frames - 77;
                        setSlices (r, slicePointsOf (r.region, { frames / 5, frames / 4, frames / 2 + 1, frames * 4 / 5 }), 100, to, k.tail, k.method);
                    }
                    const auto a = renderAudio (pcm, r, hidden()), b = renderSource (source, r, hidden());
                    REQUIRE (a.ok()); REQUIRE (b.ok());
                    CHECK (sameBits (a->channels, direct (pcm, r, k.version)));
                    CHECK (sameBits (a->channels, b->channels));
                    CHECK (a->frames() == outputFrames (r));
                    CHECK (a->methods == (to == 100 ? std::vector<std::string> {} : std::vector<std::string> { std::string (k.method) }));
                    if (to == 100) CHECK (sameBits (a->channels, region (pcm, r)));
                    for (const auto p : *r.time.slicePoints)
                    {   // where a slice's first frame is heard
                        const auto o = *sourceToOutputBoundary (r, p);
                        CHECK (outputToSourceBoundary (r, o) == p);
                        CHECK (a->channels[0][(std::size_t) o] == (double) pcm.channels[0][(std::size_t) p]);
                    }
                    CHECK (sourceToOutputBoundary (r, r.region.endFrame) == a->frames());
                    ++count;
                }
            }
    CHECK (count == 120);
}

TEST_CASE ("slices in the renderer: keys and files of /1 and /2 are apart; the source is not touched", "[editor][render][v11][slice-render]")
{
    svtest::TempDir tmp;
    fs::create_directories (tmp.path / "library");
    const auto wav = tmp.path / "library" / "break.wav";
    writeWav16 (wav, integerSignal ("lcg", 30000, 2, 8), 44100, 2);
    const auto before = fileSha256 (wav);
    const auto pcm = noise (44100, 2, 30000, 8);
    MemoryPcmSource source (pcm);
    const auto one = sliced (pcm, { 9000, 17001 }, 100, 80, slicesMethod), two = sliced (pcm, { 9000, 17001 }, 100, 80, slicesMethod2);
    CHECK (recipeHash (one) != recipeHash (two));
    CHECK (canonicalJson (two).size() == canonicalJson (one).size());                    // the pinned version is the only difference
    CHECK (*parse (canonicalJson (two)).recipe == two);
    FileRenderer renderer ({ tmp.path / "library" }, hidden());
    std::set<std::string> keys, files, sounds;
    for (int round = 0; round < 2; ++round)
    {
        fs::create_directories (tmp.path / ("out" + std::to_string (round)));
        for (const auto* r : { &one, &two })
        {
            const auto key = renderer.keyFor (source.info(), *r, {});
            REQUIRE (key.ok());
            keys.insert (sv::contracts::renderKeyText (*key));
            const auto done = renderer.render (source, *r, {}, tmp.path / ("out" + std::to_string (round)), {});
            REQUIRE (done.ok());
            CHECK (sv::contracts::renderKeyText (done->key) == sv::contracts::renderKeyText (*key));
            files.insert (done->file.filename().string());
            sounds.insert (fileSha256 (done->file));
        }
    }
    CHECK (keys.size() == 2); CHECK (files.size() == 2); CHECK (sounds.size() == 2);      // and the second round gave the same two
    CHECK (fileSha256 (wav) == before);
}

TEST_CASE ("slices in the renderer: with the edit's own fades, gain and effects after them, every fade still ends in an exact zero", "[editor][render][v11][slice-render][b6]")
{
    const auto pcm = noise (44100, 2, 40000, 21);
    const std::vector<std::int64_t> markers { 5000, 6400, 20001, 38800 };        // 6400 was 5200 and 38800 was 39000: slices of 4.5 and 22.7 ms before a gap are refused since Reviews 12 and 13 (test_slice_gapfade.cpp)
    for (const double to : { 125.0, 91.0, 50.0 })
        for (const std::int64_t fade : { 0, 1, 700, 30000 })
        {
            INFO ("to " << to << ", fades of " << fade);
            auto r = sliced (pcm, markers, 100, to, slicesMethod2);
            const auto alone = direct (pcm, r, 2);
            const auto n = (std::int64_t) alone[0].size();
            r.envelope.fadeIn.frames = r.envelope.fadeOut.frames = fade;
            r.envelope.fadeIn.curve = Curve::equalPower; r.envelope.fadeOut.curve = Curve::sCurve;
            r.level.gainDb = -6;
            if (fade > n) { CHECK (checkRenderable (r, hidden()).front().code == "fade_too_long"); continue; }
            const auto out = renderAudio (pcm, r, hidden());
            REQUIRE (out.ok());
            // the stages in their order, by hand
            auto want = alone;
            for (auto& c : want)
            {
                sv::dsp::applyFadeIn (c.data(), n, fade, sv::dsp::FadeCurve::equalPower, 0.0);
                sv::dsp::applyFadeOut (c.data(), n, fade, sv::dsp::FadeCurve::sCurve, 0.0);
                double most = 0;
                for (std::size_t k = 0; k < c.size(); ++k) most = std::max (most, std::abs (c[k] * std::pow (10.0, -0.3) - out->channels[(std::size_t) (&c - want.data())][k]));
                CHECK (most < 1e-15);
            }
            const auto X = sv::dsp::sliceFitTailFadeFrames (44100);
            std::vector<std::int64_t> s = *r.time.slicePoints; s.push_back (40000);
            std::int64_t faded = 0;
            for (std::size_t i = 0; i + 1 < s.size(); ++i)
            {
                const auto o = *sourceToOutputBoundary (r, s[i]), e = *sourceToOutputBoundary (r, s[i + 1]), m = s[i + 1] - s[i], heard = std::min (m, e - o);
                for (const auto& c : out->channels)
                {
                    for (std::int64_t k = heard - 1; k < e - o; ++k) CHECK (c[(std::size_t) (o + k)] == 0.0);        // the fade's last frame, and all of the gap
                    if (e - o > m) { ++faded; CHECK (c[(std::size_t) (o + m - std::min (X, m / 2) - 1)] != 0.0); }
                }
            }
            CHECK ((faded > 0) == (to < 100));
        }
}

TEST_CASE ("slices in the renderer: what the stage refuses, the renderer refuses with the reason, and a stop is a stop", "[editor][render][v11][slice-render]")
{
    const auto pcm = noise (44100, 1, 20000, 3);
    const auto good = sliced (pcm, { 9000 }, 100, 80, slicesMethod2);
    const auto code = [&] (auto change) { auto r = good; change (r); const auto out = renderAudio (pcm, r, hidden()); return out.ok() ? std::string ("ok") : out.error().code; };
    CHECK (code ([] (Recipe&) {}) == "ok");
    CHECK (code ([] (Recipe& r) { r.time.tail = SliceTail::repeat; }) == "invalid_recipe");             // research only
    CHECK (code ([] (Recipe& r) { r.engine.algorithms.stretcher = "tg.slicefit/3"; }) == "invalid_recipe");
    CHECK (code ([] (Recipe& r) { r.engine.algorithms.stretcher.reset(); }) == "invalid_recipe");
    CHECK (code ([] (Recipe& r) { r.region.reverse = true; }) == "slices_combination");
    CHECK (code ([] (Recipe& r) { r.pitch.transposeSemitones = 1; }) == "slices_combination");
    CHECK (code ([] (Recipe& r) { r.time.targetBpm = 40; }) == "slices_ratio");
    CHECK (code ([] (Recipe& r) { r.time.slicePoints = std::vector<std::int64_t> { 0, 19999 }; }) == "slices_too_close");
    CHECK (code ([] (Recipe& r) { r.region.startFrame = 5; }) == "invalid_recipe");
    int polls = 0;
    CancelCheck stop { &polls, [] (const void* p) { return ++*static_cast<int*> (const_cast<void*> (p)) > 2; } };
    const auto stopped = renderAudio (pcm, good, hidden(), stop);
    REQUIRE_FALSE (stopped.ok());
    CHECK (stopped.error().code == "cancelled");
}

// INTEGRATION BRANCH ONLY (docs/parallel/INTEGRATION-TESTS.md, row "Rendering"; lead, 14 December 2026): Stream F's
// provider-neutral C4 render/1.2 conformance check
// (tests/streams/export/RenderKeyConformance.h, checkRenderKeys) over Stream C's 17 golden render cases,
// copied verbatim from tests/streams/editor/test_golden.cpp (case definitions checked identical at C f1f7dd1), with C's FileRenderer.
// Moves to tests/integration/ when the streams are accepted into develop. Drafted in rehearsal 1 (handover/2026-12-13/rehearsal).
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "../export/RenderKeyConformance.h"
#include <catch2/catch_test_macros.hpp>
#include <deque>
#include <functional>
#include <iostream>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {
/** A conversion-only render (convert(), DSP-SPECIFICATIONS §9) of one of the test's sources. */
struct Conversion
{
    std::string name;
    bool libmDependent;   // a sample-rate change: r8brain
    int sourceRate;
    int sourceChannels;
    std::function<void (RenderSettings&)> setup;
    bool proposed = false;
};

struct Case
{
    std::string name;
    bool libmDependent;
    std::function<void (rc::Recipe&, RenderSettings&)> setup;
    bool proposed = false;
};

} // namespace

TEST_CASE ("integration: F's render-key conformance check over C's 17 golden renders", "[integration][conformance]")
{
    const auto ints = svtest::editor::integerSignal ("lcg", 30000, 2, 101);
    SourcePcm pcm;
    pcm.sampleRate = 44100;
    pcm.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) pcm.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    const MemoryPcmSource src (pcm);
    const auto base = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (pcm), 44100, 2, 30000 });
    const std::vector<Case> cases = {
        { "neutral, 24-bit", false, [] (rc::Recipe&, RenderSettings&) {} },
        { "region, reverse, fades, gain, peak normalise, 24-bit", false, [] (rc::Recipe& r, RenderSettings&)
          { r.region = { 1000, 28000, true, false }; r.envelope.fadeIn = { 2000, rc::Curve::exponential, 0.4 };
            r.envelope.fadeOut = { 3000, rc::Curve::logarithmic, -0.5 }; r.level.gainDb = -4.5; r.level.normalise = { rc::NormaliseMode::peak, -0.3, std::nullopt }; } },
        { "true-peak normalise -1 dBTP, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.level.normalise = { rc::NormaliseMode::truePeak, -1.0, std::nullopt }; } },
        { "TPDF dither, 16-bit, -30 dB", false, [] (rc::Recipe& r, RenderSettings& s) { r.level.gainDb = -30; s.bitDepth = 16; s.ditherMode = "tpdf"; } },
        { "loop crossfade, equal power, float", false, [] (rc::Recipe& r, RenderSettings& s)
          { r.loop = { true, 5000, 25000, rc::LoopMode::forward, 3000, rc::Curve::equalPower }; s.floatOutput = true; s.bitDepth = 32; } },
        { "proposed: DC removal and mid, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.region.dcRemove = true; r.channels.mode = rc::ChannelMode::mid; }, true },
        { "proposed: loudness -20 LUFS, ceiling -1 dBTP, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.level.normalise = { rc::NormaliseMode::loudness, -20.0, -1.0 }; }, true },
        { "eq: low shelf 80 Hz +4 dB, peak 1 kHz -6 dB Q 2, high pass 30 Hz, 24-bit", false, [] (rc::Recipe& r, RenderSettings&)
          { r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt,
                                   rc::EqParams { std::nullopt, { { rc::EqBandKind::lowShelf, 80.0, 4.0, 0.7 }, { rc::EqBandKind::peak, 1000.0, -6.0, 2.0 },
                                                                  { rc::EqBandKind::highpass, 30.0, 0.0, 0.707 } } } }); } },
        { "stereo width 1.6, then eq high shelf 8 kHz -3 dB, float", false, [] (rc::Recipe& r, RenderSettings& s)
          { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 1.6, std::nullopt } });
            r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt,
                                   rc::EqParams { rc::EqPhase::minimum, { { rc::EqBandKind::highShelf, 8000.0, -3.0, 0.707 } } } });
            s.floatOutput = true; s.bitDepth = 32; } },
        { "repitch +7 st, 24-bit", true, [] (rc::Recipe& r, RenderSettings&) { r.pitch.transposeSemitones = 7; } },
        { "repitch -5 st 37 ct, reverse, loop crossfade, float", true, [] (rc::Recipe& r, RenderSettings& s)
          { r.pitch.transposeSemitones = -5; r.pitch.fineCents = 37; r.region.reverse = true;
            r.loop = { true, 6000, 24000, rc::LoopMode::forward, 1500, rc::Curve::linear }; s.floatOutput = true; s.bitDepth = 32; } },
    };

    const std::vector<Conversion> conversions = {
        { "convert 44.1 -> 48 kHz, 24-bit", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 48000; } },
        { "convert 44.1 -> 96 kHz, 16-bit TPDF", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 96000; s.bitDepth = 16; s.ditherMode = "tpdf"; } },
        { "convert 48 -> 44.1 kHz, float", true, 48000, 2, [] (RenderSettings& s) { s.sampleRate = 44100; s.floatOutput = true; s.bitDepth = 32; } },
        { "convert 96 -> 48 kHz, 24-bit", true, 96000, 2, [] (RenderSettings& s) { s.sampleRate = 48000; } },
        { "proposed: convert stereo -> mono, 44.1 -> 48 kHz, 24-bit", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 48000; s.channels = 1; }, true },
        { "proposed: convert mono -> stereo, 24-bit", false, 44100, 1, [] (RenderSettings& s) { s.channels = 2; }, true },
    };

    std::deque<rc::Recipe> recipes;           // stable addresses for the cases
    std::deque<MemoryPcmSource> sources;
    std::vector<svtest::exp::KeyCase> plain, proposed;
    for (const auto& c : cases)
    {
        rc::Recipe r = base;
        RenderSettings s;
        c.setup (r, s);
        recipes.push_back (r);
        (c.proposed ? proposed : plain).push_back ({ c.name, &src, &recipes.back(), s, std::nullopt });
    }
    for (const auto& c : conversions)
    {
        SourcePcm p;
        p.sampleRate = c.sourceRate;
        p.channels.assign ((std::size_t) c.sourceChannels, {});
        for (std::size_t i = 0; i < ints.size(); i += 2)
            for (int ch = 0; ch < c.sourceChannels; ++ch) p.channels[(std::size_t) ch].push_back ((float) ints[i + (std::size_t) ch] / 32768.0f);
        sources.emplace_back (std::move (p));
        RenderSettings s;
        c.setup (s);
        (c.proposed ? proposed : plain).push_back ({ c.name, &sources.back(), nullptr, s, std::nullopt });
    }
    REQUIRE (plain.size() + proposed.size() == 17);
    svtest::TempDir tmp;
    FileRenderer normal ({}, {});
    RenderOptions withProposed;
    withProposed.enableProposedMethods = true;
    FileRenderer prop ({}, withProposed);
    auto problems = svtest::exp::checkRenderKeys (normal, plain, tmp.path / "plain");
    const auto more = svtest::exp::checkRenderKeys (prop, proposed, tmp.path / "proposed");
    problems.insert (problems.end(), more.begin(), more.end());
    std::string text;
    for (const auto& x : problems) text += x.label + ": " + x.what + "\n";
    std::cout << "conformance over C's golden set: " << plain.size() << " plain + " << proposed.size() << " proposed cases, "
              << problems.size() << " problems\n" << text << std::flush;
    INFO (text);
    CHECK (problems.empty());
}

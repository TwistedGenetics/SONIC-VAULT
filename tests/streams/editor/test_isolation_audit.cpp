// Isolation audit (D-51 §6, D-52, D-53; reviewer package docs/parallel/review-04/stream-2.md, item 4): every
// editor/DSP function that is NOT validated is refused with the options the app uses. The app builds its
// renderers with default options (app/gui/AppModel.cpp "const render::FileRenderer renderer;" and
// EditorDocument.cpp "render::RenderOptions {}"); tools/check_proposed_methods_off.cmake proves by a source check
// that nothing under app/, modules/ or tools/ turns enableProposedMethods on. This test proves the other half:
// with those default options each unvalidated function is refused, and nothing is rendered approximately.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <functional>

using namespace sv::render;
namespace rc = sv::recipe;

TEST_CASE ("isolation audit: every unvalidated editor/DSP function is refused with the app's default options", "[editor][isolation]")
{
    // the defaults themselves
    CHECK_FALSE (RenderOptions {}.enableProposedMethods);
    CHECK_FALSE (RenderOptions {}.acceptVersionMismatch);
    CHECK_FALSE (channelsByDefault);   // tg.channels/1 held (DSP-SPECIFICATIONS 2.1)

    SourcePcm p;
    p.sampleRate = 44100;
    p.channels.assign (2, std::vector<float> (4410));
    for (int c = 0; c < 2; ++c)
        for (std::size_t n = 0; n < 4410; ++n) p.channels[(std::size_t) c][n] = (float) (0.3 * std::sin (0.05 * (double) n + c));
    const rc::Recipe base = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), 44100, 2, 4410 });
    REQUIRE (renderAudio (p, base).ok());

    const char* id = "11111111-2222-4333-8444-555555555555";
    struct Item { std::string function; std::string status; std::function<void (rc::Recipe&)> ask; };
    const std::vector<Item> items = {
        { "DC removal (tg.dc-remove/1)", "proposed, not reviewed", [] (rc::Recipe& r) { r.region.dcRemove = true; } },
        { "channel mode mono_sum (tg.channels/1)", "held: (Ca) not met as written", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::monoSum; } },
        { "channel mode left", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::left; } },
        { "channel mode right", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::right; } },
        { "channel mode swap", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::swap; } },
        { "channel mode mid", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::mid; } },
        { "channel mode side", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::side; } },
        { "polarity inversion", "held with tg.channels/1", [] (rc::Recipe& r) { r.channels.invertPolarity = std::vector<bool> { true, false }; } },
        { "pitch shift keeping the length", "no stretcher passes S-5", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; r.pitch.mode = rc::PitchMode::shift; } },
        { "pitch shift keeping the formants", "no stretcher passes S-5", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 3; r.pitch.mode = rc::PitchMode::shiftFormant; } },
        { "time stretch by ratio", "no stretcher passes S-5", [] (rc::Recipe& r) { r.time.mode = rc::TimeMode::ratio; r.time.ratio = 1.5; } },
        { "effect filter, 48 dB per octave", "outside tg.svf/1 (Review 09)", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::lowpass, 1000, 0, 48 } }); } },
        { "effect compressor", "not implemented", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.comp/1", std::nullopt, rc::CompressorParams {} }); } },
        { "effect saturation", "not implemented", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.sat/1", std::nullopt, rc::SaturationParams {} }); } },
        { "effect soft clip", "not implemented", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.softclip/1", std::nullopt, rc::SoftClipParams {} }); } },
        { "effect transient shaper, 24 dB", "outside tg.transient/1 (Review 09)", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.transient/1", std::nullopt, rc::TransientParams { 24, 0, std::nullopt } }); } },
        { "eq, linear phase", "not implemented", [id] (rc::Recipe& r) { rc::EqParams e; e.phase = rc::EqPhase::linear; r.effects.push_back ({ id, false, "tg.eq.biquad/1", std::nullopt, e }); } },
        { "stereo width with bass mono", "not implemented", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 1.2, 120.0 } }); } },
        { "vintage sampler, S950 style", "rate not decided", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.vintage/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::s950, 0.0, 1.0 } }); } },
        { "vintage sampler, Amiga style", "rate not decided", [id] (rc::Recipe& r) { r.effects.push_back ({ id, false, "tg.vintage/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::amiga, 0.0, 1.0 } }); } },
        { "amplitude envelope", "not implemented", [] (rc::Recipe& r) { r.envelope.amp = rc::Nullable<rc::AmpEnvelope>::of ({}); } },
        { "loudness normalisation (tg.loudness/1)", "proposed, not reviewed", [] (rc::Recipe& r) { r.level.normalise = { rc::NormaliseMode::loudness, -14.0, -1.0 }; } },
    };
    int refused = 0;
    for (const auto& it : items)
    {
        rc::Recipe r = base;
        it.ask (r);
        const auto out = renderAudio (p, r);                 // default options, as the app
        const auto errs = checkRenderable (r);               // what the editor shows before rendering
        INFO (it.function);
        CHECK_FALSE (out.ok());
        CHECK_FALSE (errs.empty());
        const std::string code = out.ok() ? "RENDERED" : out.error().code;
        // refused for being unvalidated or unimplemented, not by accident of an invalid test recipe
        CHECK ((code == "unsupported_stage" || code == "unsupported_algorithm"));
        refused += out.ok() ? 0 : 1;
        std::printf ("isolation: %-42s | %-30s | default options: %s\n", it.function.c_str(), it.status.c_str(), code.c_str());
    }
    // convert(): a channel change is refused by default
    const bool c21 = checkConversion (44100, 2, 44100, 1).ok(), c12 = checkConversion (44100, 1, 44100, 2).ok();
    CHECK_FALSE (c21);
    CHECK_FALSE (c12);
    std::printf ("isolation: %-42s | %-30s | default options: %s\n", "convert() 2 -> 1 and 1 -> 2 channels", "held with tg.channels/1", (c21 || c12) ? "ACCEPTED" : "unsupported_settings");
    std::printf ("isolation: %d of %zu unvalidated recipe functions refused with default options; convert() channel changes refused: %s\n", refused, items.size(), (c21 || c12) ? "NO" : "yes");
    CHECK (refused == (int) items.size());
}

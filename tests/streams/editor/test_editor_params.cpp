// PB, the parameter controls (fades, gain, the equaliser's bands, stereo width) as EditorController commands:
// each value goes into its recipe stage as one labelled undo step, and Undo restores the exact recipe before
// it; the ranges offered are the schema's (read from schema/recipe.schema.json and probed against
// validation); a refused value changes nothing and gives validation's or the renderer's reason. The rendered
// output of one fade, one gain and one eq band is checked against expectations written out here from the
// method definitions (tg.fade/1, the gain law, the cookbook peak band's gain at its centre frequency), not
// computed with the renderer's own functions.
#include "EditorTestSupport.h"
#include "SineFit.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/ParameterRanges.h"
#include "sv/recipe/NumberText.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace sv::editor;
namespace rc = sv::recipe;
namespace rd = sv::render;

namespace {

constexpr double pi = 3.14159265358979323846;

std::shared_ptr<rd::SourcePcm> pcmOf (std::int64_t frames, int rate, const std::function<double (int ch, std::int64_t n)>& f)
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = rate;
    p->channels.assign (2, std::vector<float> ((std::size_t) frames));
    for (int c = 0; c < 2; ++c)
        for (std::int64_t n = 0; n < frames; ++n) p->channels[(std::size_t) c][(std::size_t) n] = (float) f (c, n);
    return p;
}

std::shared_ptr<rd::SourcePcm> tonePcm (double hz = 1000, std::int64_t frames = 88200, int rate = 44100)
{
    return pcmOf (frames, rate, [=] (int c, std::int64_t n) { return (0.25 + 0.1 * c) * std::sin (2 * pi * hz * (double) n / rate + 0.3 * c); });
}

rc::Recipe neutralFor (const rd::SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}

const StageView& stageOf (const EditorView& v, const std::string& n)
{
    for (const auto& s : v.stagesBefore) if (s.number == n) return s;
    for (const auto& s : v.stagesAfter) if (s.number == n) return s;
    throw std::runtime_error ("no stage " + n);
}

// one command, one undo step with that title, Undo back to the exact recipe before it, Redo forward again
void oneStep (EditorController& c, const Command& command, const std::string& title, const std::function<void (const rc::Recipe&)>& expect)
{
    INFO (command.name << " " << command.a << " " << command.b << " \"" << command.text << "\"");
    const auto before = c.session().recipeHash();
    const auto depth = c.session().undoDepth();
    const auto a = c.apply (command);
    REQUIRE (a.kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK (c.view().history.back().first == title);
    expect (c.recipe());
    const auto after = c.session().recipeHash();
    REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == before);
    REQUIRE (c.apply (cmd ("redo")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == after);
}

// a refused command: nothing changes, the reason contains `why`
void refused (EditorController& c, const Command& command, const std::string& why)
{
    INFO (command.name << " " << command.a << " " << command.b << " \"" << command.text << "\"");
    const auto before = c.session().recipeHash();
    const auto depth = c.session().undoDepth();
    const auto a = c.apply (command);
    CHECK (a.kind == Applied::Kind::refused);
    REQUIRE_FALSE (a.errors.empty());
    INFO (a.errors[0]);
    CHECK (a.errors[0].find (why) != std::string::npos);
    CHECK (c.session().recipeHash() == before);
    CHECK (c.session().undoDepth() == depth);
}

rc::Effect effectOf (rc::EffectParams p, const char* id, const char* algorithm)
{
    rc::Effect e;
    e.id = id;
    e.algorithm = algorithm;
    e.params = std::move (p);
    return e;
}

} // namespace

TEST_CASE ("params: the controls' ranges are the schema's, and validation accepts each bound and refuses beyond it", "[editor][params]")
{
    const auto schema = svtest::editor::readJson (svtest::sourceDir() / "schema" / "recipe.schema.json");
    const auto& defs = schema["$defs"];
    auto range = [] (const sv::json::Value& v) { return ParameterRange { v["minimum"].asNumber (NAN), v["maximum"].asNumber (NAN) }; };
    auto same = [] (ParameterRange a, ParameterRange b) { return a.lo == b.lo && a.hi == b.hi; };
    const auto& band = defs["fx_eq"]["properties"]["params"]["properties"]["bands"];
    CHECK (same (range (schema["properties"]["level"]["properties"]["gain_db"]), gainDbRange));
    CHECK (same (range (defs["fade"]["properties"]["shape"]), fadeShapeRange));
    CHECK (same (range (band["items"]["properties"]["freq_hz"]), eqFreqRange));
    CHECK (same (range (band["items"]["properties"]["gain_db"]), eqGainRange));
    CHECK (same (range (band["items"]["properties"]["q"]), eqQRange));
    CHECK (band["maxItems"].asNumber() == (double) eqMaxBands);
    CHECK (same (range (defs["fx_stereo_width"]["properties"]["params"]["properties"]["width"]), widthRange));
    CHECK (defs["fade"]["properties"]["frames"]["minimum"].asNumber (NAN) == 0);

    auto pcm = tonePcm();
    const auto base = neutralFor (*pcm);
    auto valid = [] (const rc::Recipe& r) { return rc::validate (r).empty(); };
    const double eps = 1e-9;
    for (const auto& [lo, hi, set] : std::vector<std::tuple<double, double, std::function<void (rc::Recipe&, double)>>> {
             { gainDbRange.lo, gainDbRange.hi, [] (rc::Recipe& r, double v) { r.level.gainDb = v; } },
             { fadeShapeRange.lo, fadeShapeRange.hi, [] (rc::Recipe& r, double v) { r.envelope.fadeOut = { 10, rc::Curve::exponential, v }; } },
             { eqFreqRange.lo, eqFreqRange.hi, [] (rc::Recipe& r, double v) { r.effects = { effectOf (rc::EqParams { std::nullopt, { { rc::EqBandKind::peak, v, 0, 1 } } }, "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50", "tg.eq.biquad/1") }; } },
             { eqGainRange.lo, eqGainRange.hi, [] (rc::Recipe& r, double v) { r.effects = { effectOf (rc::EqParams { std::nullopt, { { rc::EqBandKind::peak, 1000, v, 1 } } }, "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50", "tg.eq.biquad/1") }; } },
             { eqQRange.lo, eqQRange.hi, [] (rc::Recipe& r, double v) { r.effects = { effectOf (rc::EqParams { std::nullopt, { { rc::EqBandKind::peak, 1000, 0, v } } }, "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50", "tg.eq.biquad/1") }; } },
             { widthRange.lo, widthRange.hi, [] (rc::Recipe& r, double v) { r.effects = { effectOf (rc::StereoWidthParams { v, std::nullopt }, "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50", "tg.width/1") }; } } })
    {
        INFO ("range " << lo << " .. " << hi);
        auto r = base;
        set (r, lo); CHECK (valid (r));
        set (r, hi); CHECK (valid (r));
        set (r, lo - eps * std::max (1.0, std::abs (lo))); CHECK_FALSE (valid (r));
        set (r, hi + eps * std::max (1.0, std::abs (hi))); CHECK_FALSE (valid (r));
    }
    auto r = base;
    r.effects = { effectOf (rc::EqParams { std::nullopt, std::vector<rc::EqBand> (eqMaxBands) }, "0f5b0c8e-1d0b-4b4e-9a53-1b7d2c3e4f50", "tg.eq.biquad/1") };
    CHECK (valid (r));
    std::get<rc::EqParams> (r.effects[0].params).bands.emplace_back();
    CHECK_FALSE (valid (r));
}

TEST_CASE ("params: fade lengths, curves and tension: value in, stage 8 out, one labelled undo step; Undo restores", "[editor][params]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    auto v = c.view();
    CHECK (v.outputFrames == 88200);
    CHECK (v.sampleRate == 44100);
    CHECK (v.fadeOutValue.frames == 0);
    CHECK (v.fadeOutValue.curve == "linear");

    oneStep (c, cmd ("fade-out", 6615, 0, "equal_power"), "Fade out 150 ms", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeOut == rc::Fade { 6615, rc::Curve::equalPower, std::nullopt });
        CHECK (r.envelope.fadeIn == rc::Fade {});
    });
    CHECK (c.session().undoLabel() == "Fade out 150 ms\teq. power");   // the detail (the view shows "now" for the current step)
    CHECK (stageOf (c.view(), "8").value == "out 150 ms \xc2\xb7 6,615 fr \xc2\xb7 eq. power");
    CHECK (stageOf (c.view(), "8").on);
    oneStep (c, cmd ("fade-in", 441), "Fade in 10 ms", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeIn == rc::Fade { 441, rc::Curve::linear, std::nullopt });   // empty text: the curve as it was
        CHECK (r.envelope.fadeOut.frames == 6615);
    });
    // the curve alone, then its tension (exponential and logarithmic only)
    oneStep (c, cmd ("fade-out", 6615, 0, "exponential"), "Fade out curve", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeOut == rc::Fade { 6615, rc::Curve::exponential, std::nullopt });
    });
    oneStep (c, cmd ("fade-out", 6615, 0, "exponential 0.4"), "Fade out tension", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeOut == rc::Fade { 6615, rc::Curve::exponential, 0.4 });
    });
    CHECK (c.session().undoLabel() == "Fade out tension\t+0.40");
    CHECK (c.view().fadeOutValue.shape == 0.4);
    CHECK (c.view().fadeOutValue.curve == "exponential");
    oneStep (c, cmd ("fade-out", 6615, 0, "logarithmic"), "Fade out curve", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeOut == rc::Fade { 6615, rc::Curve::logarithmic, 0.4 });   // the tension stays for logarithmic
    });
    oneStep (c, cmd ("fade-out", 6615, 0, "s_curve 0.4"), "Fade out curve", [] (const rc::Recipe& r)
    {
        CHECK (r.envelope.fadeOut == rc::Fade { 6615, rc::Curve::sCurve, std::nullopt });   // not kept for an S-curve
    });
    // the longest fade is the output (88,200 frames here); 0 takes it away
    oneStep (c, cmd ("fade-out", 88200), "Fade out 2000 ms", [] (const rc::Recipe& r) { CHECK (r.envelope.fadeOut.frames == 88200); });
    oneStep (c, cmd ("fade-out", 0), "Fade out 0 ms", [] (const rc::Recipe& r) { CHECK (r.envelope.fadeOut.frames == 0); });

    // a fade set from the controls replaces what a switched-off Fades row remembered
    REQUIRE (c.apply (cmd ("fade-out", 2646, 0, "equal_power")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("stage", 0, 0, "8")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("fade-in", 100)).kind == Applied::Kind::recipe);
    CHECK (c.apply (cmd ("stage", 1, 0, "8")).kind == Applied::Kind::view);   // already on: nothing older comes back
    CHECK (c.recipe().envelope.fadeIn.frames == 100);
    CHECK (c.recipe().envelope.fadeOut.frames == 0);
}

TEST_CASE ("params: gain in dB: value in, stage 9 out, one labelled undo step; Undo restores", "[editor][params]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    oneStep (c, cmd ("gain", 0, 0, "-4.5"), "Gain \xe2\x88\x92" "4.5 dB", [] (const rc::Recipe& r) { CHECK (r.level.gainDb == -4.5); });
    CHECK (stageOf (c.view(), "9").value == "\xe2\x88\x92" "4.5 dB");
    CHECK (stageOf (c.view(), "9").on);
    CHECK (c.view().gainDb == -4.5);
    oneStep (c, cmd ("gain", 0, 0, "\xe2\x88\x92" "96"), "Gain \xe2\x88\x92" "96.0 dB", [] (const rc::Recipe& r) { CHECK (r.level.gainDb == -96); });   // the window's minus sign
    oneStep (c, cmd ("gain", 0, 0, "48"), "Gain +48.0 dB", [] (const rc::Recipe& r) { CHECK (r.level.gainDb == 48); });
    oneStep (c, cmd ("gain", 0, 0, "0.05"), "Gain +0.1 dB", [] (const rc::Recipe& r) { CHECK (r.level.gainDb == 0.05); });   // stored exactly, shown to 0.1 dB
    // switched off and set again: the value set wins over the one remembered
    REQUIRE (c.apply (cmd ("stage", 0, 0, "9")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("gain", 0, 0, "-2")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("stage", 0, 0, "9")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("stage", 1, 0, "9")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().level.gainDb == -2);
}

TEST_CASE ("params: eq bands and stereo width: value in, stage 6 out, one labelled undo step; Undo restores", "[editor][params]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Equaliser")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
    auto v = c.view();
    REQUIRE (v.effects.size() == 2);
    CHECK (v.effects[0].editable);
    CHECK (v.effects[0].bands.empty());
    CHECK (v.effects[1].editable);
    CHECK (v.effects[1].width == 1.0);

    oneStep (c, cmd ("eq-band", 0, 0, "peak 1000 6 0.707"), "Add equaliser band 1", [] (const rc::Recipe& r)
    {
        const auto& eq = std::get<rc::EqParams> (r.effects[0].params);
        REQUIRE (eq.bands.size() == 1);
        CHECK (eq.bands[0] == rc::EqBand { rc::EqBandKind::peak, 1000, 6, 0.707 });
    });
    CHECK (c.session().undoLabel() == "Add equaliser band 1\tPeak 1 kHz +6.0 dB");
    oneStep (c, cmd ("eq-band", 1, 0, "highpass 40 0 0.707"), "Add equaliser band 2", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::EqParams> (r.effects[0].params).bands.size() == 2);
    });
    oneStep (c, cmd ("eq-band", 0, 0, "low_shelf 120 \xe2\x88\x92" "3.5 0.9"), "Equaliser band 1", [] (const rc::Recipe& r)
    {
        const auto& eq = std::get<rc::EqParams> (r.effects[0].params);
        CHECK (eq.bands[0] == rc::EqBand { rc::EqBandKind::lowShelf, 120, -3.5, 0.9 });
        CHECK (eq.bands[1].kind == rc::EqBandKind::highpass);
    });
    CHECK (c.view().effects[0].bands.size() == 2);
    CHECK (c.view().effects[0].detail == "Low shelf 120 Hz \xe2\x88\x92" "3.5 dB \xc2\xb7 High-pass 40 Hz \xc2\xb7 12 dB/oct");
    oneStep (c, cmd ("eq-band-remove", 0, 0), "Remove equaliser band 1", [] (const rc::Recipe& r)
    {
        const auto& eq = std::get<rc::EqParams> (r.effects[0].params);
        REQUIRE (eq.bands.size() == 1);
        CHECK (eq.bands[0].kind == rc::EqBandKind::highpass);
        CHECK (r.effects[0].id.size() == 36);   // the effect itself (id, algorithm) is unchanged
        CHECK (r.effects[0].algorithm == "tg.eq.biquad/1");
    });
    oneStep (c, cmd ("width", 0, 1, "1.5"), "Stereo width 150 %", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::StereoWidthParams> (r.effects[1].params).width == 1.5);
    });
    CHECK (c.view().effects[1].detail == "150 %");
    oneStep (c, cmd ("width", 0, 1, "0"), "Stereo width 0 %", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::StereoWidthParams> (r.effects[1].params).width == 0);
    });
    // up to eight bands (the schema's maxItems)
    for (std::size_t k = std::get<rc::EqParams> (c.recipe().effects[0].params).bands.size(); k < eqMaxBands; ++k)
        REQUIRE (c.apply (cmd ("eq-band", (std::int64_t) k, 0, "peak 2000 1 1")).kind == Applied::Kind::recipe);
    refused (c, cmd ("eq-band", (std::int64_t) eqMaxBands, 0, "peak 2000 1 1"), "at most 8 are allowed");
}

TEST_CASE ("params: refused values change nothing and give validation's or the renderer's reason", "[editor][params]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Equaliser")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("eq-band", 0, 0, "peak 1000 6 1")).kind == Applied::Kind::recipe);

    refused (c, cmd ("fade-out", 88201), "fade_out.frames (88201) is longer than the output (88200 frames)");   // the renderer's rule
    refused (c, cmd ("fade-in", -1), "/envelope/fade_in/frames");                                               // validation's
    refused (c, cmd ("fade-out", 100, 0, "exponential 1.5"), "/envelope/fade_out/shape");
    refused (c, cmd ("fade-out", 100, 0, "cubic"), "is not a fade curve");
    refused (c, cmd ("fade-out", 100, 0, "exponential x"), "is not a number");
    refused (c, cmd ("gain", 0, 0, "48.5"), "/level/gain_db");
    refused (c, cmd ("gain", 0, 0, "-96.01"), "/level/gain_db");
    refused (c, cmd ("gain", 0, 0, "loud"), "is not a number");
    refused (c, cmd ("gain", 0, 0, "+3"), "is not a number");      // JSON number text: the window writes "3"
    refused (c, cmd ("eq-band", 0, 0, "peak 22050 6 1"), "at or above the Nyquist frequency");
    refused (c, cmd ("eq-band", 0, 0, "peak 5 6 1"), "freq_hz");
    refused (c, cmd ("eq-band", 0, 0, "peak 1000 37 1"), "gain_db");
    refused (c, cmd ("eq-band", 0, 0, "peak 1000 6 0.01"), "/q");
    refused (c, cmd ("eq-band", 0, 0, "highpass 1000 6 0.707"), "a high- or low-pass band has no gain");
    refused (c, cmd ("eq-band", 0, 0, "bell 1000 6 1"), "is not a band kind");
    refused (c, cmd ("eq-band", 0, 0, "peak 1000 6"), "a band is");
    refused (c, cmd ("eq-band", 3, 0, "peak 1000 6 1"), "no band 4");
    refused (c, cmd ("eq-band-remove", 1, 0), "no band 2");
    refused (c, cmd ("eq-band", 0, 1, "peak 1000 6 1"), "Stereo width has no bands");
    refused (c, cmd ("width", 0, 0, "1"), "Equaliser has no width");
    refused (c, cmd ("width", 0, 1, "2.5"), "/width");
    refused (c, cmd ("width", 0, 7, "1"), "no such effect");
    // switching Fades or Gain on with nothing to restore says what to do
    EditorController fresh (neutralFor (*pcm), pcm);
    refused (fresh, cmd ("stage", 1, 0, "8"), "click the Fades row");
    refused (fresh, cmd ("stage", 1, 0, "9"), "click the Gain row");
}

TEST_CASE ("params: a fade's bound is the output's length, also when the pitch changes it (regression)", "[editor][params][session]")
{
    // until 14 December EditSession bounded a fade by the region's length in source frames: a sample pitched
    // down an octave (twice as long) refused a valid fade, and one pitched up accepted a fade the renderer refuses
    auto pcm = tonePcm (1000, 44100);
    EditSession down (neutralFor (*pcm), pcm);
    REQUIRE (down.setTranspose (-12, 0).changed);
    const auto longer = rd::outputFrames (down.recipe());
    REQUIRE (longer > 44100 + 1000);
    CHECK (down.setFadeOut (longer, rc::Curve::linear).changed);
    CHECK (down.setFadeIn (44100 + 1000, rc::Curve::linear).changed);
    CHECK_FALSE (down.setFadeOut (longer + 1, rc::Curve::linear).ok());
    CHECK (rd::checkRenderable (down.recipe()).empty());

    EditSession up (neutralFor (*pcm), pcm);
    REQUIRE (up.setTranspose (12, 0).changed);
    const auto shorter = rd::outputFrames (up.recipe());
    REQUIRE (shorter < 44100);
    CHECK (up.setFadeOut (shorter, rc::Curve::linear).changed);
    const auto r = up.setFadeOut (shorter + 1, rc::Curve::linear);
    REQUIRE_FALSE (r.ok());
    CHECK (r.errors[0].message == "longer than the output (" + std::to_string (shorter) + " frames)");
    // a region made shorter than the output's fade shortens the fade to the new output, in the same step
    REQUIRE (up.setFadeOut (shorter, rc::Curve::linear).ok());
    const auto res = up.setEndMarker (22050);
    REQUIRE (res.ok());
    CHECK (up.recipe().envelope.fadeOut.frames == rd::outputFrames (up.recipe()));
    CHECK (rd::checkRenderable (up.recipe()).empty());
}

TEST_CASE ("params: rendered output of a fade, a gain and an eq band against analytic expectations", "[editor][params][render]")
{
    SECTION ("fade-out: tg.fade/1's exponential curve, written out here, on a constant signal")
    {
        // a constant 0.5 (exact in float), so each output frame is 0.5 x the fade's gain at that frame
        auto pcm = pcmOf (44100, 44100, [] (int, std::int64_t) { return 0.5; });
        EditorController c (neutralFor (*pcm), pcm);
        const std::int64_t N = 4410;
        REQUIRE (c.apply (cmd ("fade-out", N, 0, "exponential 0.4")).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("fade-in", 441, 0, "s_curve")).kind == Applied::Kind::recipe);
        const auto out = c.renderForAudition();
        REQUIRE (out);
        REQUIRE (out->frames() == 44100);
        const double k = 5 * std::pow (4.0, 0.4);
        auto expo = [k] (double x) { return (std::exp (k * x) - 1) / (std::exp (k) - 1); };   // DSP-SPECIFICATIONS: slow start
        auto scurve = [] (double x) { return (1 - std::cos (pi * x)) / 2; };
        double worst = 0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::int64_t n = 0; n < 44100; ++n)
            {
                double g = 1;
                if (n < 441) g *= scurve ((double) n / 441);                       // fade-in: frame n gets g(n / N)
                if (n >= 44100 - N) g *= expo ((double) (44100 - 1 - n) / (double) N);   // fade-out: frame L-1-k gets g(k / N)
                worst = std::max (worst, std::abs (out->channels[ch][(std::size_t) n] - 0.5 * g));
            }
        INFO ("largest difference " << worst);
        CHECK (worst < 1e-12);
        CHECK (out->channels[0][44099] == 0.0);   // the last frame is silent
        CHECK (out->channels[0][0] == 0.0);       // and the first
    }
    SECTION ("gain: every sample times 10^(dB / 20)")
    {
        auto pcm = tonePcm (330);
        EditorController c (neutralFor (*pcm), pcm);
        REQUIRE (c.apply (cmd ("gain", 0, 0, "-4.5")).kind == Applied::Kind::recipe);
        const auto out = c.renderForAudition();
        REQUIRE (out);
        const double g = std::pow (10.0, -4.5 / 20.0);
        double worst = 0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t n = 0; n < (std::size_t) pcm->frames(); ++n)
                worst = std::max (worst, std::abs (out->channels[ch][n] - (double) pcm->channels[ch][n] * g));
        INFO ("largest difference " << worst);
        CHECK (worst < 1e-14);
    }
    SECTION ("eq: a peak band's gain at its centre frequency is its gain (the cookbook band, sine fit)")
    {
        // RBJ's peaking band H(s) = (s^2 + s A/Q + 1) / (s^2 + s/(A Q) + 1), A = 10^(G/40), is A^2 = 10^(G/20) at
        // s = j, and the bilinear design maps that to f0 exactly: a steady sine at f0 comes out G dB louder
        for (const auto& [f0, gainDb, q] : std::vector<std::tuple<double, double, double>> { { 1000, 6, 0.707 }, { 3150, -9.5, 2.5 }, { 120, 12, 0.5 } })
        {
            INFO ("peak " << f0 << " Hz " << gainDb << " dB Q " << q);
            auto pcm = tonePcm (f0, 88200);
            EditorController c (neutralFor (*pcm), pcm);
            REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Equaliser")).kind == Applied::Kind::recipe);
            REQUIRE (c.apply (cmd ("eq-band", 0, 0, "peak " + rc::canonicalNumber (f0) + " " + rc::canonicalNumber (gainDb) + " " + rc::canonicalNumber (q))).kind
                     == Applied::Kind::recipe);
            const auto out = c.renderForAudition();
            REQUIRE (out);
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                std::vector<double> in (pcm->channels[ch].begin(), pcm->channels[ch].end());
                const auto a = svtest::sinefit::fitMiddle (in, f0, 44100), b = svtest::sinefit::fitMiddle (out->channels[ch], f0, 44100);
                const double measured = 20 * std::log10 (b.amplitude / a.amplitude);
                INFO ("channel " << ch << ": " << measured << " dB");
                CHECK (std::abs (measured - gainDb) < 1e-4);
                CHECK (std::abs (b.frequency - f0) < 1e-6);
            }
        }
    }
    SECTION ("stereo width: the mid kept, the side times w")
    {
        auto pcm = tonePcm (440);
        EditorController c (neutralFor (*pcm), pcm);
        REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("width", 0, 0, "1.5")).kind == Applied::Kind::recipe);
        const auto out = c.renderForAudition();
        REQUIRE (out);
        double worst = 0;
        for (std::size_t n = 0; n < (std::size_t) pcm->frames(); ++n)
        {
            const double L = pcm->channels[0][n], R = pcm->channels[1][n], mid = (L + R) / 2, side = (L - R) / 2;
            worst = std::max ({ worst, std::abs (out->channels[0][n] - (mid + 1.5 * side)), std::abs (out->channels[1][n] - (mid - 1.5 * side)) });
        }
        INFO ("largest difference " << worst);
        CHECK (worst < 1e-15);
    }
}

TEST_CASE ("params: the vintage sampler's style, drive and mix (tg.vintage/1): value in, stage 6 out, one labelled undo step; unmeasured styles refused", "[editor][params][vintage]")
{
    auto pcm = tonePcm();
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Vintage sampler")).kind == Applied::Kind::recipe);
    REQUIRE (c.recipe().effects.size() == 1);
    CHECK (c.recipe().effects[0].algorithm == "tg.vintage/1");
    CHECK (c.recipe().effects[0].params == rc::EffectParams { rc::VintageSamplerParams { rc::SamplerMachine::sp1200, 0.0, 1.0 } });
    auto v = c.view();
    CHECK (v.refusals.empty());
    REQUIRE (v.effects.size() == 1);
    CHECK (v.effects[0].editable);
    CHECK (v.effects[0].unavailable.empty());
    REQUIRE (v.effects[0].vintage.has_value());
    CHECK (v.effects[0].vintage->machine == "sp1200");
    CHECK (v.effects[0].detail == "SP-1200 style \xc2\xb7 drive 0.00");

    oneStep (c, cmd ("vintage", 0, 0, "mpc60 0 1"), "Vintage sampler style", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::VintageSamplerParams> (r.effects[0].params) == rc::VintageSamplerParams { rc::SamplerMachine::mpc60, 0.0, 1.0 });
    });
    oneStep (c, cmd ("vintage", 0, 0, "mpc60 0.3 1"), "Vintage sampler drive 0.30", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::VintageSamplerParams> (r.effects[0].params).drive == 0.3);
    });
    oneStep (c, cmd ("vintage", 0, 0, "mpc60 0.3 0.7"), "Vintage sampler mix 70 %", [] (const rc::Recipe& r)
    {
        CHECK (std::get<rc::VintageSamplerParams> (r.effects[0].params).mix == 0.7);
    });
    CHECK (c.view().effects[0].detail == "MPC60 style \xc2\xb7 drive 0.30 \xc2\xb7 mix 70 %");
    CHECK (c.renderForAudition().ok());

    // the styles renderer 0.3.0 does not define are refused with its reason; the schema's ranges by validation
    refused (c, cmd ("vintage", 0, 0, "s950 0.3 1"), "the S950 style");
    refused (c, cmd ("vintage", 0, 0, "amiga 0.3 1"), "the Amiga style");
    refused (c, cmd ("vintage", 0, 0, "s3000 0.3 1"), "is not a vintage style");
    refused (c, cmd ("vintage", 0, 0, "sp1200 1.5 1"), "/drive");
    refused (c, cmd ("vintage", 0, 0, "sp1200 0.5 -0.1"), "/mix");
    refused (c, cmd ("vintage", 0, 0, "sp1200 0.5"), "a vintage setting is");
    refused (c, cmd ("vintage", 0, 0, "sp1200 x 1"), "are numbers");
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Equaliser")).kind == Applied::Kind::recipe);
    refused (c, cmd ("vintage", 0, 1, "sp1200 0 1"), "Equaliser has no style");

    // a recipe asking for an unmeasured style (it can arrive by import) can be changed to a measured one
    auto r = neutralFor (*pcm);
    r.effects.push_back ({ "2c8f3b51-4d66-5e7f-9a01-b2c3d4e5f6a7", false, "tg.vintage/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::s950, 0.2, 1.0 } });
    EditorController imported (r, pcm);
    v = imported.view();
    REQUIRE (v.refusals.size() == 1);
    CHECK (v.effects[0].editable);
    CHECK_FALSE (v.effects[0].unavailable.empty());
    oneStep (imported, cmd ("vintage", 0, 0, "s1000 0.2 1"), "Vintage sampler style", [] (const rc::Recipe& rr)
    {
        CHECK (std::get<rc::VintageSamplerParams> (rr.effects[0].params).machine == rc::SamplerMachine::s1000);
    });
    CHECK (imported.view().refusals.empty());
}

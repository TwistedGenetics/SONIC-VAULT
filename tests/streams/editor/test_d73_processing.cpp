// D-73 (Review 12, rulings 4 to 7 and section 4) for the filter tg.svf/1 and the transient shaper tg.transient/1, both still hidden: the filter's near-silence rule at
// its border, the whole chain, Redo without a second question, what a list says of an edit it cannot make, and the peak of the edit as it is now.
#include "EffectTestSupport.h"
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Eq.h"
#include "sv/dsp/Fades.h"
#include "sv/dsp/LoopCrossfade.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/dsp/Svf.h"
#include "sv/dsp/Transient.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/Headroom.h"
#include "sv/editor/NotPlayed.h"
#include <algorithm>
#include <mutex>
#include <thread>

using namespace svtest::effects;
using namespace sv::editor;
namespace dsp = sv::dsp;

namespace {

constexpr double border = 0x1p-100;
rc::Effect filter (rc::FilterShape s, double fc, double r, int slope, bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", bypass, "tg.svf/1", std::nullopt, rc::FilterParams { s, fc, r, slope } }; }
rc::Effect shaper (double a, double s, double p, bool bypass = false) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", bypass, "tg.transient/1", std::nullopt, rc::TransientParams { a, s, p } }; }
rc::Effect width (double w) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4c", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { w, std::nullopt } }; }
rc::Effect eq() { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4d", false, "tg.eq.biquad/1", std::nullopt, rc::EqParams { std::nullopt, { { rc::EqBandKind::peak, 300, 6, 1.4 } } } }; }
const auto shapes = { rc::FilterShape::lowpass, rc::FilterShape::highpass, rc::FilterShape::bandpass, rc::FilterShape::notch };
Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {}) { Command c; c.name = std::move (name); c.a = a; c.b = b; c.text = std::move (text); return c; }
bool applies (EditorController& c, const Command& x) { return c.apply (x).kind == Applied::Kind::recipe; }

} // namespace

TEST_CASE ("filter near silence: it is a rule of the filter at 2^-100, not a pass-through; both signs, both channels, normal floats too", "[editor][dsp][filter][d73]")
{
    // one frame alone: the first value out of the high-pass and the notch is (1 - k a2 - a3) x or (1 - k a2) x, so the border can be met from both sides
    for (const auto shape : { dsp::SvfShape::highpass, dsp::SvfShape::notch, dsp::SvfShape::lowpass, dsp::SvfShape::bandpass })
        for (const double sign : { 1.0, -1.0 })
        {
            dsp::Svf unit (shape, 1000, 0.3, 12, 44100);
            const double first = unit.process (1.0);              // the factor of the first frame
            REQUIRE (first > 0);
            const double at = border / first;
            const auto one = [&] (double x) { dsp::Svf f (shape, 1000, 0.3, 12, 44100); return f.process (sign * x); };
            CHECK (one (at * (1 - 1e-12)) == 0);                  // just under: exactly 0, although the input is an ordinary 32-bit float's size
            CHECK_FALSE (std::signbit (one (at * (1 - 1e-12))));
            CHECK (std::abs (one (at * (1 + 1e-12))) >= border);  // just over: kept, with its sign
            CHECK (std::signbit (one (at * (1 + 1e-12))) == (sign < 0));
        }
    // whole sounds, through the renderer. 2^-101 is a normal float (the smallest is 2^-126), and a source may hold it
    for (const auto shape : shapes)
        for (const int slope : { 12, 24 })
        {
            const auto e = filter (shape, 1000, 0, slope);
            std::vector<float> l = noise (4410, 5, 0x1p-101f), r = noise (4410, 9);
            const auto quiet = renderWith (toPcm ({ l, l }), { e });
            REQUIRE (quiet.ok());
            for (const auto& c : quiet->channels) CHECK (std::all_of (c.begin(), c.end(), [] (double v) { return v == 0 && ! std::signbit (v); }));
            // stereo: a loud right side changes nothing on a quiet left side, and the other way round
            const auto mixed = renderWith (toPcm ({ l, r }), { e }), turned = renderWith (toPcm ({ r, l }), { e }), alone = renderWith (toPcm ({ r }), { e });
            REQUIRE ((mixed.ok() && turned.ok() && alone.ok()));
            CHECK (sameBits (mixed->channels[0], quiet->channels[0]));
            CHECK (sameBits (mixed->channels[1], alone->channels[0]));
            CHECK (sameBits (turned->channels[0], alone->channels[0]));
            // turned over gives turned over, and nothing that comes out lies between 0 and the border
            for (float& v : r) v = -v;
            const auto minus = renderWith (toPcm ({ r }), { e });
            REQUIRE (minus.ok());
            bool mirrored = true, clear = true;
            for (std::size_t n = 0; n < minus->channels[0].size(); ++n)
            {
                mirrored = mirrored && minus->channels[0][n] == -alone->channels[0][n];
                clear = clear && (alone->channels[0][n] == 0 || std::abs (alone->channels[0][n]) >= border);
            }
            CHECK (mirrored);
            CHECK (clear);
        }
}

TEST_CASE ("bypass and no stage: the source's own values to the last bit, tiny ones, -0 and values over full scale included, alone and in a chain", "[editor][render][filter][transient][d73]")
{
    auto l = noise (6000, 5), r = noise (6000, 9);
    const float special[] { 0.0f, -0.0f, 0x1p-149f, -0x1p-149f, 0x1p-126f, -0x1.fffffcp-127f, 0x1p-101f, 1.0f, -1.0f, 1.5f, -7.25f };
    for (std::size_t i = 0; i < std::size (special); ++i) { l[10 + i * 7] = special[i]; r[11 + i * 5] = -special[i]; }
    const auto pcm = toPcm ({ l, r });
    const auto before = rd::pcmHash (pcm);
    Channels want { { l.begin(), l.end() }, { r.begin(), r.end() } };
    std::vector<std::vector<rc::Effect>> chains { {} };
    for (const auto shape : shapes) for (int slope : { 12, 24 }) chains.push_back ({ filter (shape, 500, 1, slope, true) });
    chains.push_back ({ shaper (12, -12, 0.1, true) });
    chains.push_back ({ shaper (0, 0, 0.5) });                        // on, neutral
    chains.push_back ({ filter (rc::FilterShape::notch, 500, 1, 24, true), shaper (12, 12, 0.5, true) });
    chains.push_back ({ shaper (0, 0, 1), filter (rc::FilterShape::lowpass, 20, 1, 12, true) });
    for (const auto& c : chains)
    {
        const auto out = renderWith (pcm, c);
        REQUIRE (out.ok());
        for (std::size_t k = 0; k < 2; ++k) CHECK (sameBits (out->channels[k], want[k]));
        CHECK (out->peakBeforeNormalise == 7.25);
    }
    CHECK (rd::pcmHash (pcm) == before);
}

TEST_CASE ("whole chain: repitch, Akai, reverse, crop, equaliser, width, filter, shaper, loop, fades, gain and normalise: each stage once, in the recipe's order", "[editor][render][filter][transient][akai][d73]")
{
    // What the chain must give is put together here from the stages' own functions, after a render that has only region, pitch and time. chain.py does the same without them.
    const auto pcm = toPcm ({ noise (22050, 5, 0.7f), noise (22050, 9, 0.7f) });
    const auto f = filter (rc::FilterShape::lowpass, 700, 0.8, 24);
    const auto t = shaper (9, -6, 0.4);
    const std::vector<std::vector<rc::Effect>> chains { { f }, { t }, { f, t }, { t, f }, { eq(), f, width (1.7), t }, { t, width (0.2), f, eq() } };
    struct Base { std::int64_t semitones; double ratio; bool reverse; };
    std::vector<std::string> made;
    for (const auto& b : { Base { 0, 0, false }, Base { 4, 0, true }, Base { 0, 1.4, false }, Base { -5, 0.8, true } })
    {
        auto plain = recipeFor (pcm);
        plain.region.startFrame = 300;
        plain.region.endFrame = 21000;
        plain.region.reverse = b.reverse;
        plain.pitch.transposeSemitones = b.semitones;
        if (b.ratio > 0) { plain.time.mode = rc::TimeMode::ratio; plain.time.ratio = b.ratio; plain.time.algorithm = rc::TimeAlgorithm::akaiClassic; plain.time.akai = rc::AkaiParams {}; plain.time.akai->cycleLength = 400; }
        const auto base = rd::renderAudio (pcm, plain);
        REQUIRE (base.ok());
        for (const auto& chain : chains)
            for (const bool normalise : { false, true })
            {
                auto r = plain;
                r.effects = chain;
                r.loop.enabled = true;
                r.loop.startFrame = 5000;
                r.loop.endFrame = 15000;
                r.loop.crossfadeFrames = 500;
                r.loop.crossfadeCurve = rc::Curve::linear;
                r.envelope.fadeIn.frames = 200;
                r.envelope.fadeOut.frames = 900;
                r.level.gainDb = 5;
                if (normalise) { r.level.normalise.mode = rc::NormaliseMode::peak; r.level.normalise.target = 0; }
                const auto got = rd::renderAudio (pcm, r);
                REQUIRE (got.ok());
                REQUIRE (got->loop.has_value());
                auto want = base->channels;
                const double rate = (double) base->sampleRate;
                for (const auto& e : chain)
                {
                    if (e.algorithm == "tg.svf/1") for (auto& c : want) dsp::applySvf (c, dsp::SvfShape::lowpass, 700, 0.8, 24, rate);
                    else if (e.algorithm == "tg.transient/1") dsp::applyTransient (want, 9, -6, 0.4, rate);
                    else if (e.algorithm == "tg.width/1") dsp::applyStereoWidth (want[0], want[1], std::get<rc::StereoWidthParams> (e.params).width);
                    else for (auto& c : want) dsp::applyEqBand (c, dsp::EqKind::peak, 300, 6, 1.4, rate);
                }
                double most = 0;
                const auto frames = (std::int64_t) want[0].size();
                const auto fade = (std::int64_t) std::llround (500.0 * (double) (got->loop->second - got->loop->first) / 10000.0);
                bool loopKnown = false;                            // the crossfade's output length is rounded by the renderer: one frame either way
                const auto afterEffects = want;
                for (const auto xf : { fade, fade - 1, fade + 1 })
                {
                    want = afterEffects;
                    most = 0;
                    for (auto& c : want)
                    {
                        dsp::applyLoopCrossfade (c.data(), frames, got->loop->first, got->loop->second, xf, dsp::FadeCurve::linear);
                        dsp::applyFadeIn (c.data(), frames, 200, dsp::FadeCurve::linear, 0);
                        dsp::applyFadeOut (c.data(), frames, 900, dsp::FadeCurve::linear, 0);
                        for (auto& v : c) { v *= dsp::det::dbToGain (5); most = std::max (most, std::abs (v)); }
                    }
                    if (normalise) for (auto& c : want) for (auto& v : c) v *= dsp::det::dbToGain (0) / most;
                    loopKnown = sameBits (got->channels[0], want[0]) && sameBits (got->channels[1], want[1]);
                    if (loopKnown) break;
                }
                INFO (b.semitones << " " << b.ratio << " " << chain.size() << " " << chain[0].algorithm << " " << normalise);
                CHECK (loopKnown);
                // normalised to exactly 0 dBFS: that is full scale, and not over it
                const auto p = rd::peakReport (*got);
                CHECK (p.notFinite == 0);
                if (normalise) { CHECK (p.overFullScale == 0); CHECK (std::abs (p.peak - 1) < 1e-15); }
                made.push_back (hashOf (got->channels));
                // every effect switched off is the edit without effects
                auto none = r, off = r;
                none.effects.clear();
                for (auto& e : off.effects) e.bypass = true;
                CHECK (hashOf (rd::renderAudio (pcm, none)->channels) == hashOf (rd::renderAudio (pcm, off)->channels));
            }
    }
    std::sort (made.begin(), made.end());
    CHECK (std::adjacent_find (made.begin(), made.end()) == made.end());          // every one of the 48 is another sound: order, width and place all count
}

TEST_CASE ("Redo asks nothing for the step that was confirmed, and for nothing else: another state, stage, value or method is asked about", "[editor][controller][d73]")
{
    struct NoControls { NoControls() { shaperHasControls = false; } ~NoControls() { shaperHasControls = true; } } hiddenAsBefore;      // D-77: the shaper has controls; this is about a stage that has none
    auto pcm = std::make_shared<rd::SourcePcm> (toPcm ({ noise (44100, 5, 0.3f), noise (44100, 9, 0.3f) }));
    auto r = recipeFor (*pcm);
    // two shapers: since D-74 the filter has controls, its switch works both ways and is not asked about (test_effects_without_controls.cpp)
    r.effects = { shaper (3, 1, 0.2), shaper (6, -3, 0.5) };
    r.effects[0].id = "0c6270f9-3f9b-5ced-8d6d-18f970136a4a";
    const auto offFirst = cmd ("effect", 0, 0), offShaper = cmd ("effect", 0, 1), redo = cmd ("redo"), undo = cmd ("undo");
    {
        EditorController c (r, pcm);
        REQUIRE_FALSE (c.warningBefore (offFirst).empty());
        CHECK (c.stageWarnedOf (offFirst) == "transient shaper");
        CHECK (c.stageWarnedOf (offShaper) == "transient shaper");
        CHECK (c.warningBefore (redo).empty());                    // nothing to redo
        c.confirmed (offFirst);
        CHECK (c.recipe() == r);                                   // a yes changes nothing by itself
        REQUIRE (applies (c, offFirst));
        const auto off = c.recipe();
        for (int i = 0; i < 3; ++i)
        {
            REQUIRE (applies (c, undo));
            REQUIRE (c.recipe() == r);
            CHECK (c.warningBefore (redo).empty());
            CHECK (c.warningBefore (cmd ("history", 1)).empty());
            CHECK_FALSE (c.warningBefore (offFirst).empty());     // the switch itself is a new command: asked about each time
            CHECK_FALSE (c.warningBefore (offShaper).empty());
            REQUIRE (applies (c, redo));
            REQUIRE (c.recipe() == off);
        }
        // another state of the same edit: the same switch, and nobody said yes there
        REQUIRE (applies (c, undo));
        REQUIRE (applies (c, cmd ("gain", 0, 0, "-3")));
        REQUIRE (applies (c, offFirst));
        REQUIRE (applies (c, undo));
        CHECK_FALSE (c.warningBefore (redo).empty());
        CHECK (c.stageWarnedOf (redo) == "transient shaper");
        CHECK_FALSE (c.warningBefore (cmd ("history", 2)).empty());
        CHECK (c.warningBefore (cmd ("history", 0)).empty());      // back is Undo
        // said yes to there: from then on that step too
        const auto here = c.recipe();
        c.confirmed (redo);
        CHECK (c.recipe() == here);
        CHECK (c.warningBefore (redo).empty());
        REQUIRE (applies (c, redo));
    }
    {
        // several steps at once in the history: each switch among them counts, ordinary steps do not
        EditorController c (r, pcm);
        c.confirmed (offFirst);
        for (const auto& x : { offFirst, cmd ("gain", 0, 0, "-3"), offShaper, cmd ("gain", 0, 0, "-6") }) REQUIRE (applies (c, x));
        REQUIRE (applies (c, cmd ("history", 0)));
        CHECK (c.warningBefore (cmd ("history", 1)).empty());
        CHECK (c.warningBefore (cmd ("history", 2)).empty());
        CHECK_FALSE (c.warningBefore (cmd ("history", 3)).empty());
        CHECK (c.stageWarnedOf (cmd ("history", 4)) == "transient shaper");
        CHECK (c.warningBefore (cmd ("history", 99)) == c.warningBefore (cmd ("history", 4)));
    }
    {
        // the yes belongs to this open edit: the same edit opened again, another value, another method
        EditorController first (r, pcm);
        first.confirmed (offFirst);
        REQUIRE (applies (first, offFirst));
        auto other = r;
        std::get<rc::TransientParams> (other.effects[0].params).attackDb = 3.1;
        for (const auto& start : { r, other })
        {
            EditorController c (start, pcm);
            REQUIRE (applies (c, offFirst));
            REQUIRE (applies (c, undo));
            CHECK_FALSE (c.warningBefore (redo).empty());
        }
        other.effects[0].algorithm = "tg.transient/9";                   // cannot be made here: the switch is refused, so there is no step to redo
        EditorController later (other, pcm);
        later.confirmed (offFirst);
        CHECK_FALSE (applies (later, offFirst));
        CHECK (later.warningBefore (redo).empty());
        CHECK (later.recipe() == other);
    }
    {
        // a switched-off effect that has controls was never asked about, and Redo of it is not
        auto e = recipeFor (*pcm);
        for (const auto& effect : { width (1.5), filter (rc::FilterShape::lowpass, 900, 0.4, 24) })
        {
            e.effects = { effect };
            EditorController c (e, pcm);
            CHECK (c.warningBefore (offFirst).empty());
            REQUIRE (applies (c, offFirst));
            REQUIRE (applies (c, undo));
            CHECK (c.warningBefore (redo).empty());
        }
    }
}

TEST_CASE ("a list names the original of an edit it cannot make, says where it is, and never that it was played", "[editor][d73]")
{
    const auto there = notPlayed ("Dark edit", "effect filter pins tg.svf/2", "Amen_170.wav", true);
    for (const auto* part : { "Cannot play", "Dark edit", "processed edit is not available", "original, Amen_170.wav", "separate sample in your library", "Reason: effect filter pins tg.svf/2" }) CHECK (there.find (part) != std::string::npos);
    const auto away = notPlayed ("Dark edit", "x", "Amen_170.wav", false);
    CHECK (away.find ("Amen_170.wav, is not available either") != std::string::npos);
    CHECK (away.find ("in your library") == std::string::npos);
    const auto unknown = notPlayed ("Dark edit", "x", "", false);
    CHECK (unknown.find ("riginal") == std::string::npos);
    CHECK (unknown.find ("Reason: x") != std::string::npos);
}

TEST_CASE ("headroom: the number belongs to the edit as it is now; 0 dBFS fits, one step more is over, silence is silent, what is not a number fails", "[editor][render][d73]")
{
    using S = Headroom::State;
    const auto of = [] (Channels c) { rd::RenderedAudio a; a.sampleRate = 44100; a.channels = std::move (c); return rd::peakReport (a); };
    Headroom h;
    CHECK (h.state() == S::nothing);
    CHECK_FALSE (h.measured ("", of ({ { 0.5 } })));                  // nothing was asked for
    CHECK (h.report() == nullptr);
    struct Case { Channels c; S s; };
    int i = 0;
    for (const auto& k : { Case { { { 0.5, 1.0 }, { -1.0, 0 } }, S::fits }, Case { { { std::nextafter (1.0, 2.0) } }, S::over }, Case { { { 0 }, { std::nextafter (-1.0, -2.0) } }, S::over },
                           Case { { { 0.25 } }, S::fits }, Case { { { 0, -0.0 } }, S::silent }, Case { { {} }, S::silent }, Case { { { 0x1p-1000 } }, S::fits },
                           Case { { { 0.1, std::nan ("") } }, S::failed }, Case { { { std::numeric_limits<double>::infinity() } }, S::failed }, Case { { { 0.1 }, { -std::numeric_limits<double>::infinity() } }, S::failed } })
    {
        const auto id = std::to_string (++i);
        h.wanted (id);
        CHECK (h.state() == S::measuring);
        CHECK (h.report() == nullptr);                                 // the old number is gone at once
        CHECK_FALSE (h.measured (std::to_string (i - 1), of ({ { 0.5 } })));
        CHECK (h.state() == S::measuring);
        CHECK (h.measured (id, of (k.c)));
        CHECK (h.state() == k.s);
        CHECK ((h.report() == nullptr) == (k.s == S::failed));
        CHECK (h.reason().empty() == (k.s != S::failed));
    }
    // a failed render has no number, and an old failure does not touch the new edit
    h.wanted ("a");
    CHECK (h.failed ("a", "it cannot be rendered"));
    CHECK (h.state() == S::failed);
    CHECK (h.report() == nullptr);
    h.wanted ("b");
    CHECK_FALSE (h.failed ("a", "late"));
    CHECK (h.state() == S::measuring);
    CHECK (h.measured ("b", of ({ { 2.0 } })));
    CHECK (h.state() == S::over);
    h.wanted ("b");                                                   // asked again: the same sound, the number stays
    CHECK (h.state() == S::over);
    h.wanted ("a");                                                   // back to the one that failed: tried again
    CHECK (h.state() == S::measuring);
    CHECK (h.measured ("a", of ({ { 0.5 } })));
    CHECK (h.state() == S::fits);
}

TEST_CASE ("headroom: real renders on several workers, answers in any order, some cancelled or refused: never another edit's number", "[editor][render][filter][transient][d73]")
{
    const auto pcm = toPcm ({ noise (8000, 5), noise (8000, 9) });
    std::vector<std::pair<std::string, rc::Recipe>> edits;
    std::map<std::string, std::optional<rd::PeakReport>> truth;       // made one after the other, before any race
    for (int i = 0; i < 24; ++i)
    {
        auto r = recipeFor (pcm);
        r.effects = { filter (rc::FilterShape::highpass, 200 + 100 * i, 0.9, i % 5 == 4 ? 18 : 12), shaper (6, 0, 0.5) };        // every fifth: a slope that is refused
        r.level.gainDb = -i * 1.5;
        if (i % 7 == 3) r.region.endFrame = 1 + i;                    // very short
        const auto id = rc::recipeHash (r);
        const auto a = rd::renderAudio (pcm, r);
        CHECK (a.ok() == (i % 5 != 4));
        truth[id] = a.ok() ? std::optional (rd::peakReport (*a)) : std::nullopt;
        edits.emplace_back (id, r);
    }
    struct Answer { std::string id; std::optional<rd::PeakReport> report; std::string why; };
    std::mutex m;
    std::vector<Answer> inbox;
    std::vector<std::thread> workers;
    Headroom h;
    int shown = 0, stale = 0;
    const auto handle = [&]
    {
        std::vector<Answer> got;
        { const std::lock_guard<std::mutex> l (m); got.swap (inbox); }
        std::reverse (got.begin(), got.end());                        // the newest first, so that old ones come late
        for (const auto& a : got)
        {
            const bool mine = a.id == h.id();
            const bool taken = a.report ? h.measured (a.id, *a.report) : h.failed (a.id, a.why);
            CHECK (taken == mine);
            (taken ? shown : stale) += 1;
            if (const auto* p = h.report()) { const auto& t = truth.at (h.id()); REQUIRE (t.has_value()); CHECK (p->peak == t->peak); CHECK (p->overFullScale == t->overFullScale); }
            else CHECK ((h.state() == Headroom::State::measuring || ! truth.at (h.id()).has_value()));
        }
    };
    for (int round = 0; round < 3; ++round)
        for (const auto& [id, r] : edits)
        {
            h.wanted (id);
            CHECK (h.id() == id);
            workers.emplace_back ([&, id = id, r = r]
            {
                const auto a = rd::renderAudio (pcm, r);
                Answer x { id, a.ok() ? std::optional (rd::peakReport (*a)) : std::nullopt, a.ok() ? std::string() : a.error().message };
                const std::lock_guard<std::mutex> l (m);
                inbox.push_back (std::move (x));
            });
            if (workers.size() % 3 == 0) handle();
        }
    for (auto& w : workers) w.join();
    handle();
    CHECK (h.id() == edits.back().first);
    CHECK (h.state() != Headroom::State::measuring);                  // the last edit has its answer
    CHECK (shown > 0);
    CHECK (stale > 0);
}

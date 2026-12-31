// The fade before a gap of tg.slicefit/2 and the refusal of slices that are too short for it (Review 12, section 1, ruling 2): tests/dsp/slicefit2/GAP-FADE-RULES.md, criteria G1 to G3, G5, G7, G8,
// G10. The rule and the places are worked out here from the text, not taken from the plan. G4, G6 and G9 are about breaks: gapfade.py.
#include "BreakGenerator.h"
#include "EditorTestSupport.h"
#include "sv/dsp/SliceFit.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/SliceStage.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>

using namespace sv::recipe;
using namespace sv::render;
using namespace svtest::editor;
using Planar = std::vector<std::vector<double>>;

namespace {

constexpr double pi = 3.14159265358979323846;
bool same (double a, double b) { return std::memcmp (&a, &b, sizeof a) == 0; }
bool zero (double v) { return same (v, 0.0); }
std::int64_t rhe (double v) { return (std::int64_t) std::nearbyint (v); }

struct Part { std::int64_t s, m, o, d, heard, fade; bool touched; };
std::vector<Part> parts (std::int64_t rate, std::int64_t frames, double ratio, const std::vector<std::int64_t>& starts)
{
    std::vector<Part> out;
    for (std::size_t i = 0; i < starts.size(); ++i)
    {
        const auto e = i + 1 < starts.size() ? starts[i + 1] : frames;
        Part p { starts[i], e - starts[i], rhe ((double) starts[i] * ratio), 0, 0, 0, false };
        p.d = rhe ((double) e * ratio) - p.o;
        p.heard = std::min (p.m, p.d);
        p.fade = p.d == p.m ? 0 : p.d > p.m ? std::min (rhe ((double) rate * 0.015), p.m / 2) : std::min (rhe ((double) rate * 0.003), p.d / 2);
        p.touched = p.fade > 0 && p.heard - p.fade < rhe ((double) rate / 100);
        out.push_back (p);
    }
    return out;
}

Recipe recipeOf (std::int64_t rate, int channels, std::int64_t frames, double ratio, const std::vector<std::int64_t>& starts, std::string_view method = slicesMethod2)
{
    auto r = makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", "xxh3-128:" + std::string (32, '0'), rate, channels, frames });
    setSlices (r, starts, 100, 100, SliceTail::gap, method);
    r.time.mode = TimeMode::ratio; r.time.ratio = ratio; r.time.sourceBpm.reset(); r.time.targetBpm.reset();
    return r;
}

/** 0 full level, 1 slow sine, 2 alternating, 3 noise, 4 square: the most a fade can be loaded with, and the least. */
Planar sound (int kind, std::int64_t frames, std::int64_t rate, int channels, std::uint64_t seed)
{
    svtest::breaks::Rng rng (seed);
    Planar p;
    for (int c = 0; c < channels; ++c)
    {
        const double phase = 2 * pi * rng.uniform(), hz = 20 + 200 * rng.uniform();
        std::vector<double> x ((std::size_t) frames);
        for (std::int64_t k = 0; k < frames; ++k)
        {
            const double v = std::sin (phase + 2 * pi * hz * (double) k / (double) rate);
            x[(std::size_t) k] = kind == 0 ? 1.0 : kind == 1 ? v : kind == 2 ? (k & 1 ? -1.0 : 1.0) : kind == 3 ? 0.9 * rng.symmetric() : std::copysign (1.0, v);
        }
        p.push_back (std::move (x));
    }
    return p;
}

struct Seen { int accepted = 0, refused = 0, touchedSlices = 0; std::int64_t steps = 0; double used = 0, added = 0, most = 0; int bad = 0; };

/** One sound and one set of points through the render stage. Everything that GAP-FADE-RULES.md asks of it. */
void look (Seen& seen, std::int64_t rate, double ratio, const std::vector<std::int64_t>& starts, const Planar& in)
{
    const auto frames = (std::int64_t) in[0].size();
    const auto plan = parts (rate, frames, ratio, starts);
    const auto r = recipeOf (rate, (int) in.size(), frames, ratio, starts);
    const auto text = canonicalJson (r);
    auto out = in;
    std::vector<std::string> methods;
    const auto done = applySliceStage (r, out, methods);
    if (std::any_of (plan.begin(), plan.end(), [] (const Part& p) { return p.m < 2 || p.d < 2; }) && ratio != 1) { seen.bad += done.ok() || done.error().code != "slices_too_close" || out != in; return; }
    const auto first = ratio == 1 ? plan.end() : std::find_if (plan.begin(), plan.end(), [] (const Part& p) { return p.touched; });
    if (first != plan.end())
    {   // G7: refused, the first one named, nothing changed
        ++seen.refused;
        const auto more = std::count_if (first + 1, plan.end(), [] (const Part& p) { return p.touched; });
        seen.touchedSlices += (int) more + 1;
        const auto name = "slice " + std::to_string (first - plan.begin() + 1) + " (";
        const bool right = ! done.ok() && done.error().code == "slices_attack" && done.error().message.rfind (name, 0) == 0
                        && (done.error().message.find ("(and " + std::to_string (more) + " more slice") != std::string::npos) == (more > 0);
        seen.bad += ! right || out != in || ! methods.empty() || canonicalJson (r) != text || sliceRatioQualified (r) || checkSliceStage (r).size() != 1;
        return;
    }
    ++seen.accepted;
    if (! done.ok()) { ++seen.bad; return; }
    if (ratio == 1) { seen.bad += out != in || ! methods.empty(); return; }                          // G8
    const auto attack = rhe ((double) rate / 100);
    for (std::size_t c = 0; c < in.size(); ++c)
        for (std::size_t i = 0; i < plan.size(); ++i)
        {
            const auto& p = plan[i];
            const double *x = in[c].data() + p.s, *y = out[c].data() + p.o;
            for (std::int64_t k = 0; k < p.heard - p.fade; ++k) seen.bad += ! same (x[k], y[k]);        // G5 and the first half of G6
            seen.bad += p.fade > 0 && p.heard - p.fade < attack;
            if (p.fade > 0) for (std::int64_t k = p.heard - 1; k < p.d; ++k) seen.bad += ! zero (y[k]); // G2
            if (i + 1 < plan.size()) seen.bad += ! same (y[p.d], x[p.m]);                              // G3
            for (std::int64_t k = std::max<std::int64_t> (1, p.heard - p.fade); p.fade > 0 && k < p.heard; ++k)
            {   // G1
                const double own = std::abs (x[k] - x[k - 1]), most = std::max (std::abs (x[k]), std::abs (x[k - 1])), step = std::abs (y[k] - y[k - 1]);
                seen.used = std::max (seen.used, step / (own + pi / (2.0 * (double) p.fade) * most + 1e-15));
                if (p.d > p.m && most > 0) { seen.added = std::max (seen.added, (step - own) / most * (double) rate / 1000); seen.most = std::max (seen.most, pi / (2.0 * (double) (attack - 1)) * (double) rate / 1000); }
                ++seen.steps;
            }
        }
}

void judge (const Seen& s, const char* what)
{
    INFO (what);
    CHECK (s.bad == 0);
    CHECK (s.used <= 1.0);
    // GAP-FADE-RULES.md says 0.157 a millisecond, worked out for a fade of 10 ms. floor (m / 2) may be one frame less: 79 frames at 8 kHz give 0.1591. G1 itself, by the real length, holds. D73-B.md, section 2.
    CHECK (s.added <= s.most);
    std::printf ("gap fade, %s: %d accepted, %d refused (%d slices); G1 uses %.4f of its limit in %lld steps; a fade adds at most %.4f of the level a millisecond (written: 0.157; possible: %.4f)\n", what, s.accepted, s.refused, s.touchedSlices, s.used,
                 (long long) s.steps, s.added, s.most);
}

} // namespace

TEST_CASE ("slice gap fade: every length of slice and slot around the limits is refused or kept as the rule says", "[editor][slicefit][gapfade]")
{
    Seen seen;
    for (const std::int64_t rate : { 8000, 11025, 44100 })
        for (std::int64_t m = rate * 8 / 1000; m <= rate * 34 / 1000; m += rate == 44100 ? 13 : 1)
            for (const double ratio : { 0.5, 0.6180339, 0.8, 0.9, 1.0, 1.01, 1.1, 1.25, 2.0 })
                look (seen, rate, ratio, { 0, 4 * m, 5 * m }, sound ((int) (m % 5), 9 * m, rate, 1, (std::uint64_t) m));
    // to the frame: 881 frames at 44.1 kHz fade from frame 441 on, 880 from 440
    for (const std::int64_t m : { 879, 880, 881, 882 })
    {
        const auto r = recipeOf (44100, 1, 10000, 1.25, { 0, 5000, 5000 + m });
        CHECK (checkSliceStage (r).empty() == (m >= 881));
        look (seen, 44100, 1.25, { 0, 5000, 5000 + m }, sound (3, 10000, 44100, 1, 1));
    }
    judge (seen, "every length");
    CHECK (seen.accepted > 1000); CHECK (seen.refused > 1000);
}

TEST_CASE ("slice gap fade: rates, the ends of the range, mono and stereo", "[editor][slicefit][gapfade]")
{
    Seen seen;
    for (const std::int64_t rate : { 8000, 22050, 44100, 48000, 88200, 96000, 192000 })
        for (const double ratio : { 0.5, std::nextafter (0.5, 1.0), 0.8, std::nextafter (1.0, 0.0), 1.0, std::nextafter (1.0, 2.0), 1.0001, 1.25, std::nextafter (2.0, 0.0), 2.0 })
            for (int kind = 0; kind < 5; ++kind)
            {
                const auto ms = [&] (std::int64_t t) { return rate * t / 1000; };
                const std::vector<std::int64_t> wide { 0, ms (27), ms (60), ms (150) }, tight { 0, ms (40), ms (52), ms (57), ms (120) };
                const auto stereo = sound (kind, ms (260), rate, 2, (std::uint64_t) (rate + kind));
                for (const auto* starts : { &wide, &tight })
                {
                    look (seen, rate, ratio, *starts, stereo);
                    look (seen, rate, ratio, *starts, { stereo[0] });
                    CHECK (checkSliceStage (recipeOf (rate, 1, ms (260), ratio, *starts)).empty() == checkSliceStage (recipeOf (rate, 2, ms (260), ratio, *starts)).empty());
                    auto two = stereo; Planar one { stereo[1] };                      // a channel comes out the same alone and beside another
                    std::vector<std::string> methods;
                    if (applySliceStage (recipeOf (rate, 2, ms (260), ratio, *starts), two, methods).ok())
                    {
                        REQUIRE (applySliceStage (recipeOf (rate, 1, ms (260), ratio, *starts), one, methods).ok());
                        CHECK (two[1] == one[0]);
                    }
                }
            }
    judge (seen, "rates and ends");
    CHECK (seen.accepted > 500); CHECK (seen.refused > 300);
}

TEST_CASE ("slice gap fade: markers as a person sets them: at random, crowded, two close together", "[editor][slicefit][gapfade]")
{
    Seen seen;
    svtest::breaks::Rng rng (20261231);
    const auto below = [&] (std::int64_t n) { return (std::int64_t) (rng.uniform() * (double) n); };
    for (int round = 0; round < 1500; ++round)
    {
        const std::int64_t rate = std::vector<std::int64_t> { 8000, 11025, 16000 }[(std::size_t) round % 3], frames = rate + below (rate);
        std::vector<std::int64_t> starts { 0 };
        const int count = 2 + (int) below (round % 4 == 0 ? 60 : 8);
        for (int i = 0; i < count; ++i) starts.push_back (1 + below (frames - 1));
        if (round % 5 == 1) starts.push_back (std::min (frames - 1, starts.back() + 1 + below (rate / 40)));
        if (round % 5 == 2) for (auto& s : starts) s -= s % (rate / 8);                       // on a grid
        std::sort (starts.begin(), starts.end());
        starts.erase (std::unique (starts.begin(), starts.end()), starts.end());
        if (starts.size() < 2) continue;
        look (seen, rate, round % 7 == 0 ? 1.0 : 0.5 + 1.5 * rng.uniform(), starts, sound (round % 5, frames, rate, 1 + round % 2, (std::uint64_t) round));
    }
    judge (seen, "a person's markers");
    CHECK (seen.accepted > 400); CHECK (seen.refused > 400);
}

TEST_CASE ("slice gap fade: at ratio 1 the sound is the source, also through the whole renderer; /1 and the method itself are as they were", "[editor][slicefit][gapfade][render]")
{
    SourcePcm pcm { 44100, { {}, {} } };
    const auto s = integerSignal ("lcg", 20000, 2, 77);
    for (std::size_t i = 0; i < s.size(); ++i) pcm.channels[i % 2].push_back ((float) (s[i] / 32768.0));
    RenderOptions hidden; hidden.enableSlices = true;
    auto r = recipeOf (44100, 2, 20000, 1.0, { 0, 100, 101, 5000, 5003, 19999 });
    r.source.audioHash = pcmHash (pcm);
    const auto out = renderAudio (pcm, r, hidden);
    REQUIRE (out.ok());
    CHECK (out->methods.empty());
    bool identical = out->frames() == 20000;
    for (std::size_t c = 0; c < 2; ++c) for (std::size_t i = 0; identical && i < 20000; ++i) identical = same (out->channels[c][i], (double) pcm.channels[c][i]);
    CHECK (identical);

    // a slice of 200 frames: used, it is refused; the method itself still gives what it gave (its references: test_slicefit2.cpp)
    auto close = recipeOf (44100, 2, 20000, 1.25, { 0, 5000, 5200 });
    close.source.audioHash = pcmHash (pcm);
    const auto why = renderAudio (pcm, close, hidden);
    REQUIRE_FALSE (why.ok());
    CHECK (why.error().code == "slices_attack");
    CHECK (why.error().message == "slice 2 (0.113 s from the start of the sound) is too short for this tempo: it is 4.5 ms long, and its fade would reach into its first 10 ms; it needs at least 20 ms");
    CHECK (inPlainWords (why.error(), close) == why.error().message);
    Planar x { std::vector<double> (20000, 0.5) }, y;
    CHECK (sv::dsp::applySliceFit ({ 44100, 20000, 1.25, { 0, 5000, 5200 }, sv::dsp::SliceTail::gap, 2 }, x, y).ok());
    auto one = close;
    one.engine.algorithms.stretcher = std::string (slicesMethod);
    CHECK (renderAudio (pcm, one, hidden).ok());
    // the shorter slot has its own number
    auto fast = recipeOf (44100, 2, 20000, 0.5, { 0, 5000, 6000 });
    CHECK (checkSliceStage (fast).front().message == "slice 2 (0.113 s from the start of the sound) is too short for this tempo: it is 11.3 ms long at the new tempo, and its fade would reach into its first 10 ms; it needs at least 13 ms");
}

TEST_CASE ("slice gap fade: which tempos may be called tested", "[editor][slicefit][gapfade]")
{
    const auto qualified = [] (double ratio, std::string_view method = slicesMethod2) { return sliceRatioQualified (recipeOf (44100, 1, 40000, ratio, { 0, 20000 }, method)); };
    for (const double yes : { 0.8, 0.9, 1.0, 1.1, 1.25 }) CHECK (qualified (yes));
    for (const double no : { 0.5, 0.67, std::nextafter (0.8, 0.0), std::nextafter (1.25, 2.0), 1.5, 2.0 }) { CHECK_FALSE (qualified (no)); CHECK (checkSliceStage (recipeOf (44100, 1, 40000, no, { 0, 20000 })).empty()); }
    CHECK_FALSE (qualified (1.1, slicesMethod));                                            // B5 of /1 is FAIL
}

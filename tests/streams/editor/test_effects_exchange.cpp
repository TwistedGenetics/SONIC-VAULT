// D-70 (Review 10; ADR-0042): the exchange while a sound plays, with the filter, the transient shaper and the Classic Akai stretch in the edit, by the editor's own
// renders and the engine. Both clips are known frame by frame, so what the device gets is compared with them, not with another run of the engine.
#include "EffectTestSupport.h"
#include "sv/editor/EditorDocument.h"
#include <algorithm>
#include <cstdio>

using namespace svtest::effects;
using sv::editor::EditorDocument;
using sv::engine::AuditionEngine;

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr int block = 256, fade = 240;                   // 5 ms at 48 kHz; at 44.1 kHz the engine's own count is asked to be no longer
rc::Effect filter (rc::FilterShape s, double fc, double r, int slope) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.svf/1", std::nullopt, rc::FilterParams { s, fc, r, slope } }; }
rc::Effect shaper (double a, double s) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.transient/1", std::nullopt, rc::TransientParams { a, s, 0.5 } }; }

std::shared_ptr<rd::SourcePcm> breakSound()               // eight hits of a tone with noise, full scale
{
    auto x = noise (88200, 5, 0.3f);
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        const double t = (double) (n % 11025) / 44100;
        x[n] = (float) (std::exp (-t / 0.06) * (0.69 * std::sin (2 * pi * 180 * t) + (double) x[n]));
    }
    return std::make_shared<rd::SourcePcm> (toPcm ({ x }));
}
std::shared_ptr<rd::SourcePcm> bassSound()
{
    std::vector<float> x;
    for (int n = 0; n < 88200; ++n) x.push_back ((float) std::sin (2 * pi * 55 * n / 44100.0));
    return std::make_shared<rd::SourcePcm> (toPcm ({ x }));
}

struct Edit { std::string name; std::vector<rc::Effect> effects; double akai = 0, gain = 0; std::int64_t start = 0; };
rc::Recipe recipeOf (const rd::SourcePcm& p, const Edit& e)
{
    auto r = recipeFor (p);
    r.effects = e.effects; r.level.gainDb = e.gain; r.region.startFrame = e.start;
    if (e.akai > 0) { r.time.mode = rc::TimeMode::ratio; r.time.ratio = e.akai; r.time.algorithm = rc::TimeAlgorithm::akaiClassic; r.time.akai = rc::AkaiParams {}; r.time.akai->cycleLength = 400; }
    return r;
}

} // namespace

TEST_CASE ("exchange with a filter, a shaper or a stretch: always equal power, a crop and a gain change too", "[editor][d3][d70]")
{
    const auto pcm = breakSound();
    for (const auto& fx : { filter (rc::FilterShape::lowpass, 900, 0.4, 24), shaper (6, -3) })
    {
        const auto with = recipeOf (*pcm, { "", { fx } }), louder = recipeOf (*pcm, { "", { fx }, 0, -3 }), plain = recipeOf (*pcm, { "", {} }), cropped = recipeOf (*pcm, { "", { fx }, 0, 0, 500 });
        for (const auto& [a, b] : { std::pair { &with, &louder }, { &with, &plain }, { &plain, &with }, { &with, &cropped }, { &with, &with } })
        {
            CHECK_FALSE (sv::editor::sameSoundSamePlace (*a, *b));
            CHECK_FALSE (sv::editor::sameSoundOtherCrop (*a, *b));
        }
    }
}

TEST_CASE ("exchange with a filter, a shaper or a stretch: the place is kept, nothing is played twice, at most 3.01 dB more for at most 5 ms", "[editor][d3][d70][akai]")
{
    using S = rc::FilterShape;
    const auto low = filter (S::lowpass, 900, 0.4, 24), high = filter (S::highpass, 200, 0.2, 12), band = filter (S::bandpass, 400, 0.5, 24), notch = filter (S::notch, 180, 0.3, 24), loud = filter (S::lowpass, 180, 1, 24), hit = shaper (12, -12), hold = shaper (-12, 12);
    const std::vector<Edit> edits { { "plain", {} }, { "low-pass", { low } }, { "low-pass, gain -3", { low }, 0, -3 }, { "high-pass", { high } }, { "band-pass", { band } }, { "notch", { notch } }, { "low-pass at resonance 1", { loud } },
                                    { "shaper +12 -12", { hit } }, { "shaper -12 +12", { hold } }, { "filter and shaper", { low, hit } }, { "low-pass, cropped", { low }, 0, 0, 3000 },
                                    { "Akai x1.5", {}, 1.5 }, { "Akai x0.7", {}, 0.7 }, { "Akai x1.5, low-pass", { low }, 1.5 }, { "Akai x1.5, shaper", { hit }, 1.5 } };
    double most = 0, mostRaw = 0, placeOff = 0, highest = 0; int longest = 0, runs = 0; std::string where;
    for (const auto& pcm : { breakSound(), bassSound() })
    {
        std::vector<sv::engine::ClipPtr> clips { EditorDocument::originalClip (*pcm, 44100, 2) };
        std::vector<std::string> names { "B, the original" };
        for (const auto& e : edits) { auto c = EditorDocument::processedClip (pcm, recipeOf (*pcm, e), 44100, 1); REQUIRE (c.ok()); clips.push_back (*c); names.push_back (e.name); }
        for (std::size_t from = 0; from < clips.size(); ++from)
            for (std::size_t to = 0; to < clips.size(); ++to)
                for (const std::int64_t begin : { 20000, 33070, 44099 })                // in a decay, just before a hit's end, one frame before a hit
                {
                    const auto &a = *clips[from], &b = *clips[to];
                    AuditionEngine e;
                    e.prepare (44100, block);
                    std::vector<float> l ((std::size_t) block), r ((std::size_t) block), got;
                    float* out[2] { l.data(), r.data() };
                    auto take = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { e.process (out, 2, block); got.insert (got.end(), l.begin(), l.end()); } };
                    e.play (clips[from], false, begin);
                    take (6);
                    const std::int64_t at = begin + 6 * block;
                    e.exchangeAtPlace (clips[to], false, AuditionEngine::Place::source, AuditionEngine::Curve::equalPower);
                    got.clear();
                    take (4);
                    const double place = (a.timeline.at ((double) at) - b.timeline.start) / b.timeline.step;
                    auto j = (std::int64_t) std::floor (place + 0.5);
                    if (std::abs (place - std::floor (place) - 0.5) < 1e-6 && j + 4 * block <= b.frames() && std::abs ((double) got.back() - (double) b.samples[(std::size_t) (j + 4 * block - 1)]) > 1e-5) --j;      // exactly between two frames: either is the nearest
                    placeOff = std::max (placeOff, std::abs (b.timeline.at ((double) j) - a.timeline.at ((double) at)) / std::abs (b.timeline.step));
                    auto clipAt = [] (const sv::engine::AudioClip& c, std::int64_t f) { return f >= 0 && f < c.frames() ? (double) c.samples[(std::size_t) f] : 0.0; };
                    double peakOut = 0, peakIn = 0; int last = 0; bool finite = true, within = true;
                    for (int i = 0; i < 4 * block; ++i)
                    {
                        const double x = clipAt (a, at + i), y = clipAt (b, j + i), z = (double) got[(std::size_t) i];
                        finite = finite && std::isfinite (z);
                        if (std::abs (z - y) > 1e-5) last = i + 1;
                        within = within && std::abs (z) <= std::sqrt (x * x + y * y) + 1e-5;       // the most that a cos + b sin can be: any other frame of either clip breaks it
                        if (i < fade) { peakOut = std::max (peakOut, std::abs (z)); peakIn = std::max ({ peakIn, std::abs (x), std::abs (y) }); }
                    }
                    INFO (names[from] << " to " << names[to] << " at " << at);
                    CHECK (finite);
                    CHECK (within);
                    CHECK (last <= fade);                   // after that it is the new clip at its place, frame by frame
                    ++runs;
                    longest = std::max (longest, last);
                    highest = std::max (highest, peakOut);
                    if (peakIn > 1e-3 && peakOut / peakIn > most) { most = peakOut / peakIn; mostRaw = peakOut; where = names[from] + " to " + names[to]; }
                }
    }
    std::printf ("exchange with filter, shaper, stretch: %d switches; at most %+.3f dB over the louder of the two (%s, to %.2f of full scale), for at most %d frames; place within %.2f of a frame of the new clip; highest value %.2f of full scale (%+.1f dBFS)\n",
                 runs, 20 * std::log10 (most), where.c_str(), mostRaw, longest, placeOff, highest, 20 * std::log10 (highest));
    CHECK (most <= std::sqrt (2.0) + 1e-5);
    CHECK (placeOff <= 0.5 + 1e-9);
}

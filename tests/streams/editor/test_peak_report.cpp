// D-71 (Review 11, section 5): the measurement a peak and clip display before playing would show (D71-D-CONTROLS.md). Against counts made here from outside, against what
// the encoder really writes, and against sounds whose peak is known. No interface uses it yet.
#include "EffectTestSupport.h"
#include "sv/render/Encode.h"
#include "sv/render/PeakReport.h"
#include <algorithm>

using namespace svtest::effects;

namespace {
rd::RenderedAudio audio (Channels c) { rd::RenderedAudio a; a.sampleRate = 44100; a.channels = std::move (c); return a; }
rd::EncodeStats written (const rd::RenderedAudio& a, int bits)
{
    rd::EncodeStats s;
    (void) rd::encodeWav (a, { a.sampleRate, bits, bits == 32, (int) a.channels.size(), "none", "wav", {} }, &s);
    return s;
}
void sameAsWritten (const rd::RenderedAudio& a)
{
    const auto p = rd::peakReport (a);
    CHECK (p.clipped16 == written (a, 16).clippedSamples);
    CHECK (p.clipped24 == written (a, 24).clippedSamples);
    CHECK (p.overFullScale == written (a, 32).overSamples);
    CHECK (p.samples == a.frames() * (std::int64_t) a.channels.size());
}
} // namespace

TEST_CASE ("peak report: over full scale and clipped are two things, at the exact borders", "[editor][render][d71]")
{
    const double s16 = 1.0 / 32768, s24 = 1.0 / 8388608;
    struct Case { double x; int over, c16, c24; };
    for (const auto& k : { Case { 1.0, 0, 1, 1 }, Case { -1.0, 0, 0, 0 }, Case { std::nextafter (1.0, 2), 1, 1, 1 }, Case { std::nextafter (-1.0, -2), 1, 0, 0 },
                           Case { 1 - s16, 0, 0, 0 }, Case { 1 - s16 / 2, 0, 1, 0 }, Case { std::nextafter (1 - s16 / 2, 0), 0, 0, 0 }, Case { 1 - s24, 0, 1, 0 }, Case { 1 - s24 / 2, 0, 1, 1 },
                           Case { -1 - s16 / 2, 1, 0, 1 }, Case { -1 - s16, 1, 1, 1 }, Case { 0.989, 0, 0, 0 }, Case { 4.0, 1, 1, 1 }, Case { 0.0, 0, 0, 0 } })
    {
        const auto a = audio ({ { 0.0, k.x, 0.0 } });
        const auto p = rd::peakReport (a);
        INFO ("x - 1 = " << k.x - 1);
        CHECK (p.overFullScale == k.over);
        CHECK (p.clipped16 == k.c16);
        CHECK (p.clipped24 == k.c24);
        CHECK (p.peak == std::abs (k.x));
        CHECK (p.frame == (k.x == 0 ? -1 : 1));
        sameAsWritten (a);
    }
}

TEST_CASE ("peak report: place, channel, silence, an empty sound, and what is not finite", "[editor][render][d71]")
{
    auto p = rd::peakReport (audio ({ { 0.1, -0.5, 0.5 }, { 0.2, 0.75, -0.75 } }));
    CHECK (p.peak == 0.75);
    CHECK (p.channel == 1);
    CHECK (p.frame == 1);
    for (const auto& a : { audio ({}), audio ({ {} }), audio ({ { 0.0, -0.0 } }) }) { p = rd::peakReport (a); CHECK (p.peak == 0); CHECK (p.frame == -1); CHECK (std::isinf (rd::levelDb (p.peak))); }
    p = rd::peakReport (audio ({ { 0.5, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() } }));
    CHECK (p.notFinite == 2);
    CHECK (p.peak == 0.5);
}

TEST_CASE ("peak report: of real renders with the filter and the shaper, equal to the files; the render itself is not touched", "[editor][render][filter][transient][d71]")
{
    const auto pcm = toPcm ({ noise (44100, 5), noise (44100, 9) });
    const rc::Effect f { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::highpass, 9000, 1, 24 } };
    const rc::Effect t { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.transient/1", std::nullopt, rc::TransientParams { 12, 12, 0.5 } };
    for (const auto& chain : { std::vector<rc::Effect> {}, { f }, { t }, { f, t } })
        for (double gain : { 0.0, -12.0, -40.0 })
        {
            auto r = recipeFor (pcm);
            r.effects = chain;
            r.level.gainDb = gain;
            const auto a = rd::renderAudio (pcm, r);
            REQUIRE (a.ok());
            const auto before = hashOf (a->channels);
            const auto p = rd::peakReport (*a);
            CHECK (hashOf (a->channels) == before);
            double most = 0;
            for (const auto& c : a->channels) for (double v : c) most = std::max (most, std::abs (v));
            CHECK (p.peak == most);
            CHECK (std::abs (a->channels[(std::size_t) p.channel][(std::size_t) p.frame]) == most);
            CHECK (p.truePeak >= p.peak);
            CHECK (p.notFinite == 0);
            sameAsWritten (*a);
            std::cout << "peak: " << chain.size() << " stages, gain " << gain << " dB: " << rd::levelDb (p.peak) << " dBFS, true peak " << rd::levelDb (p.truePeak) << ", over " << p.overFullScale << ", clipped at 16 bits "
                      << p.clipped16 << " of " << p.samples << "\n";
        }
    // the gain comes after the stages: a loud filter turned down by the person fits, and the report says so
    auto r = recipeFor (pcm);
    r.effects = { f, t };
    r.level.gainDb = -40;
    const auto quiet = rd::renderAudio (pcm, r);
    REQUIRE (quiet.ok());
    CHECK (rd::peakReport (*quiet).overFullScale == 0);
}

TEST_CASE ("peak report: the bound of an equal-power exchange", "[editor][render][d71]")
{
    CHECK (std::abs (rd::levelDb (rd::exchangePeakBound (1, 1)) - 3.0102999566) < 1e-9);
    CHECK (rd::exchangePeakBound (0.5, 0) == 0.5);
    for (double a : { 0.1, 1.0, 6.86 })
        for (double b : { 0.0, 0.3, 1.0, 28.0 })
        {
            double most = 0;
            for (int i = 0; i <= 10000; ++i) { const double w = 1.5707963267948966 * i / 10000; most = std::max (most, a * std::sin (w) + b * std::cos (w)); }
            CHECK (most <= rd::exchangePeakBound (a, b) * (1 + 1e-12));
            CHECK (most > rd::exchangePeakBound (a, b) * 0.9999999);
        }
}

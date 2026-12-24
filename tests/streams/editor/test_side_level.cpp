// D-63 (owner decision R06-07): the side against the middle, and which text a sound gets. Expected values are written down from the
// definition, not taken from the code: S = k M gives 20 log10 k; two unrelated channels of one level give 0 dB; one silent channel gives 0 dB.
#include "sv/dsp/SideLevel.h"
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>

using sv::dsp::StereoContent;
using sv::dsp::measureSideLevel;

namespace {
constexpr int n = 96000;
double tone (int i) { return 0.4 * std::sin (6.283185307179586 * 440 * i / 48000.0); }           // whole periods in n
double other (int i) { return 0.4 * std::sin (6.283185307179586 * 1000 * i / 48000.0); }          // the same level, no relation
sv::dsp::SideLevel of (const std::function<double (int)>& l, const std::function<double (int)>& r)
{
    std::vector<float> a ((std::size_t) n), b ((std::size_t) n);
    for (int i = 0; i < n; ++i) { a[(std::size_t) i] = (float) l (i); b[(std::size_t) i] = (float) r (i); }
    return *measureSideLevel (a.data(), b.data(), n);
}
sv::dsp::SideLevel withSide (double db, double loud = 1) { const double k = std::pow (10, db / 20); return of ([=] (int i) { return loud * (tone (i) + k * other (i)); }, [=] (int i) { return loud * (tone (i) - k * other (i)); }); }
} // namespace

TEST_CASE ("Side level: the measure is the side's energy against the middle's, at any loudness", "[width][sidelevel]")
{
    for (const double db : { 6.0, 0.0, -12.0, -24.0, -31.0, -45.0 })
        for (const double loud : { 1.0, 0.01 })
        {
            INFO (db << " dB, loudness " << loud);
            CHECK (std::abs (withSide (db, loud * 0.4).decibels() - db) < 0.01);
        }
}

TEST_CASE ("Side level: both sides of the limit, and the kinds of file that must not be confused", "[width][sidelevel]")
{
    CHECK (withSide (sv::dsp::littleStereoDb + 0.5).content() == StereoContent::stereo);
    CHECK (withSide (sv::dsp::littleStereoDb - 0.5).content() == StereoContent::little);
    const auto none = [] (int) { return 0.0; };
    const auto minus = [] (int i) { return -tone (i); };
    CHECK (of (tone, other).content() == StereoContent::stereo);                                    // independent left and right
    CHECK (std::abs (of (tone, other).decibels()) < 0.01);
    CHECK (withSide (-12).content() == StereoContent::stereo);                                       // a wide break
    CHECK (of (tone, tone).content() == StereoContent::same);                                        // dual mono
    CHECK (withSide (-60).content() == StereoContent::little);                                       // almost mono: not called mono
    CHECK (of ([] (int i) { return tone (i) + (i == 5000 ? 1.0 / 8388608 : 0.0); }, tone).content() == StereoContent::little);   // one step of 24 bit in one frame
    CHECK (of (tone, none).content() == StereoContent::stereo);                                      // one silent channel
    CHECK (std::abs (of (none, tone).decibels()) < 0.01);
    CHECK (of (tone, minus).content() == StereoContent::stereo);                                     // opposite channels: no middle at all
    CHECK (std::isinf (of (tone, minus).decibels()));
    CHECK (of (none, none).content() == StereoContent::silent);
    CHECK (measureSideLevel (nullptr, nullptr, 0)->content() == StereoContent::silent);
    // very quiet, about -100 dBFS: as wide or as narrow as when it is loud
    CHECK (withSide (-3, 2.5e-5).content() == StereoContent::stereo);
    CHECK (withSide (-40, 2.5e-5).content() == StereoContent::little);
    // an offset is not stereo
    CHECK (of ([] (int i) { return tone (i) + 0.1; }, tone).content() == StereoContent::little);
    CHECK (of ([] (int) { return 0.1; }, [] (int) { return 0.1; }).content() == StereoContent::silent);
}

TEST_CASE ("Side level: the limit's reason, computed: at 200 % the channels differ by less than 1 dB and are alike to more than 0.99", "[width][sidelevel]")
{
    const double r = std::pow (10, sv::dsp::littleStereoDb / 20);
    CHECK (20 * std::log10 ((1 + 2 * r) / (1 - 2 * r)) < 1.0);
    CHECK ((1 - 4 * r * r) / (1 + 4 * r * r) > 0.99);
}

TEST_CASE ("Side level: a measurement that is no longer wanted stops", "[width][sidelevel]")
{
    const std::vector<float> a (n, 0.1f);
    const std::atomic<bool> cancelled { true };
    CHECK_FALSE (measureSideLevel (a.data(), a.data(), n, &cancelled).has_value());
}

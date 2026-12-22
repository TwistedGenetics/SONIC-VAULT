// sv_dsp: deterministic maths against the C library, fade curves against their written definitions,
// zero crossings against analytically known positions.
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Fades.h"
#include "sv/dsp/Stretcher.h"
#include "sv/dsp/ZeroCrossing.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include <tuple>
#include <vector>

using namespace sv::dsp;

namespace {
double ulpsApart (double a, double b)
{
    if (a == b) return 0;
    return std::abs (a - b) / (std::nextafter (std::abs (b), INFINITY) - std::abs (b));
}
} // namespace

TEST_CASE ("deterministic exp, sin and dB gain agree with the C library to a few ulp", "[editor][dsp][detmath]")
{
    std::mt19937_64 g (20261201);
    std::uniform_real_distribution<double> ex (-40.0, 40.0), sx (0.0, det::halfPi), db (-96.0, 48.0);
    double worstExp = 0, worstSin = 0, worstDb = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const double x = ex (g), s = sx (g), d = db (g);
        worstExp = std::max (worstExp, ulpsApart (det::exp (x), std::exp (x)));
        worstSin = std::max (worstSin, ulpsApart (det::sinQuarter (s), std::sin (s)));
        worstDb = std::max (worstDb, ulpsApart (det::dbToGain (d), std::pow (10.0, d / 20.0)));
    }
    INFO ("worst ulp: exp " << worstExp << ", sin " << worstSin << ", dB gain " << worstDb);
    CHECK (worstExp <= 4);
    CHECK (worstSin <= 4);
    CHECK (worstDb <= 64);   // dB -> gain goes through x * ln(10)/20, whose rounding is amplified by up to |x ln10/20| ~ 11
    // exact points
    CHECK (det::exp (0.0) == 1.0);
    CHECK (det::sinQuarter (0.0) == 0.0);
    CHECK (std::abs (det::sinQuarter (det::halfPi) - 1.0) <= 2.3e-16);   // within 1 ulp of 1
    CHECK (det::dbToGain (0.0) == 1.0);
    CHECK (std::abs (det::dbToGain (-6.020599913279624) - 0.5) < 1e-15);
    CHECK (det::exp (-800.0) == 0.0);
    CHECK (std::isfinite (det::exp (800.0)));
    // folding
    CHECK (std::abs (det::sinQuarter (-0.3) + std::sin (0.3)) < 1e-15);
    CHECK (std::abs (det::sinQuarter (2.5) - std::sin (2.5)) < 1e-15);
}

TEST_CASE ("deterministic tan agrees with the C library over the K-weighting design range", "[editor][dsp][detmath]")
{
    // det::tan = sinQuarter(x) / sinQuarter(pi/2 - x) (seventh increment, for tg.loudness/1). Bound set
    // before measuring: each sine within 4 ulp, the quotient 0.5 ulp, and the rounding of pi/2 - x
    // amplified by x / (pi/2 - x) <= 3.2 on [0, 1.2]: 16 ulp. The K-weighting uses x = pi f0 / fs <= 0.66.
    std::mt19937_64 g (20261202);
    std::uniform_real_distribution<double> tx (0.0, 1.2);
    double worst = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const double x = tx (g);
        worst = std::max (worst, ulpsApart (det::tan (x), std::tan (x)));
    }
    INFO ("worst ulp: tan " << worst);
    CHECK (worst <= 16);
    CHECK (det::tan (0.0) == 0.0);
}

TEST_CASE ("fade curves follow their written definitions (tg.fade/1)", "[editor][dsp][fades]")
{
    const double pi = 3.14159265358979323846;
    auto expoRef = [] (double x, double shape) { const double k = 5.0 * std::pow (4.0, shape); return (std::exp (k * x) - 1) / (std::exp (k) - 1); };
    for (double shape : { -1.0, -0.3, 0.0, 0.4, 1.0 })
        for (int i = 0; i <= 1000; ++i)
        {
            const double x = i / 1000.0;
            CHECK (std::abs (fadeGain (FadeCurve::linear, shape, x) - x) == 0);
            CHECK (std::abs (fadeGain (FadeCurve::equalPower, shape, x) - std::sin (pi / 2 * x)) < 1e-15);
            CHECK (std::abs (fadeGain (FadeCurve::sCurve, shape, x) - (1 - std::cos (pi * x)) / 2) < 1e-15);
            CHECK (std::abs (fadeGain (FadeCurve::exponential, shape, x) - expoRef (x, shape)) < 1e-13);
            CHECK (std::abs (fadeGain (FadeCurve::logarithmic, shape, x) - (1 - expoRef (1 - x, shape))) < 1e-13);
        }
    for (auto c : { FadeCurve::linear, FadeCurve::equalPower, FadeCurve::exponential, FadeCurve::logarithmic, FadeCurve::sCurve })
    {
        CHECK (fadeGain (c, 0.0, 0.0) == 0.0);
        CHECK (std::abs (fadeGain (c, 0.0, 1.0) - 1.0) < 1e-15);
        double prev = -1;
        bool monotonic = true;
        for (int i = 0; i <= 100000; ++i) { const double v = fadeGain (c, 0.0, i / 100000.0); monotonic &= v >= prev; prev = v; }
        CHECK (monotonic);
    }
    // equal power: fade-in^2 + fade-out^2 = 1 across a crossfade
    for (int i = 0; i <= 100; ++i)
    {
        const double a = fadeGain (FadeCurve::equalPower, 0, i / 100.0), b = fadeGain (FadeCurve::equalPower, 0, 1 - i / 100.0);
        CHECK (std::abs (a * a + b * b - 1) < 1e-15);
    }
    // shape 0: -22 dB at the midpoint for the exponential curve (k = 5)
    CHECK (std::abs (20 * std::log10 (fadeGain (FadeCurve::exponential, 0, 0.5)) - 20 * std::log10 ((std::exp (2.5) - 1) / (std::exp (5.0) - 1))) < 1e-12);
}

TEST_CASE ("fade placement: first fade-in and last fade-out frames are silent; fade-out mirrors fade-in", "[editor][dsp][fades]")
{
    const std::int64_t n = 1000;
    std::vector<double> ones (n, 1.0);
    auto in = ones, out = ones;
    applyFadeIn (in.data(), n, 100, FadeCurve::linear, 0);
    applyFadeOut (out.data(), n, 100, FadeCurve::linear, 0);
    CHECK (in[0] == 0.0);
    CHECK (in[1] == 1.0 / 100);
    CHECK (in[99] == 99.0 / 100);
    CHECK (in[100] == 1.0);
    CHECK (out[n - 1] == 0.0);
    CHECK (out[n - 2] == 1.0 / 100);
    CHECK (out[n - 100] == 99.0 / 100);
    CHECK (out[n - 101] == 1.0);
    // reverse(fade_in(x)) == fade_out(reverse(x)), bit for bit, for every curve
    std::mt19937 g (7);
    std::uniform_real_distribution<double> u (-1, 1);
    std::vector<double> x (n);
    for (auto& v : x) v = u (g);
    for (auto c : { FadeCurve::linear, FadeCurve::equalPower, FadeCurve::exponential, FadeCurve::logarithmic, FadeCurve::sCurve })
    {
        auto a = x, b = x;
        applyFadeIn (a.data(), n, 357, c, 0.4);
        std::reverse (a.begin(), a.end());
        std::reverse (b.begin(), b.end());
        applyFadeOut (b.data(), n, 357, c, 0.4);
        CHECK (a == b);
    }
    // zero-length fades change nothing
    auto z = x;
    applyFadeIn (z.data(), n, 0, FadeCurve::sCurve, 0);
    applyFadeOut (z.data(), n, 0, FadeCurve::sCurve, 0);
    CHECK (z == x);
}

TEST_CASE ("zero crossings are found at analytically known boundaries", "[editor][dsp][zero]")
{
    // sin(2 pi f n / rate + phi): crosses zero rising where the phase passes 2 pi k
    const int rate = 48000;
    const double f = 437.0, phi = 0.3;
    const std::int64_t frames = 4800;
    std::vector<float> l (frames), r (frames);
    for (std::int64_t n = 0; n < frames; ++n)
    {
        l[(std::size_t) n] = (float) std::sin (2 * 3.14159265358979323846 * f * n / rate + phi);
        r[(std::size_t) n] = 0.5f * l[(std::size_t) n];
    }
    const float* chans[] = { l.data(), r.data() };
    const PlanarView v { chans, 2, frames };
    // analytic rising crossings: the first frame with phase >= 2 pi k
    std::vector<std::int64_t> rising, falling;
    for (int k = 1; k < 50; ++k)
    {
        const double up = (2 * 3.14159265358979323846 * k - phi) * rate / (2 * 3.14159265358979323846 * f);
        const double down = ((2 * k - 1) * 3.14159265358979323846 - phi) * rate / (2 * 3.14159265358979323846 * f);
        if (std::ceil (up) < frames) rising.push_back ((std::int64_t) std::ceil (up));
        if (std::ceil (down) < frames) falling.push_back ((std::int64_t) std::ceil (down));
    }
    std::vector<std::int64_t> foundRising, foundFalling;
    for (std::int64_t i = 1; i < frames; ++i)
    {
        if (isZeroCrossing (v, i, Slope::rising)) foundRising.push_back (i);
        if (isZeroCrossing (v, i, Slope::falling)) foundFalling.push_back (i);
    }
    CHECK (foundRising == rising);
    CHECK (foundFalling == falling);
    // nearest search: from just after a rising crossing, within 5 frames, any slope
    const auto c = rising[3];
    CHECK (nearestZeroCrossing (v, c + 4, 5) == c);
    CHECK (nearestZeroCrossing (v, c - 4, 5) == c);
    CHECK_FALSE (nearestZeroCrossing (v, c + 20, 5).has_value());
    CHECK (nextZeroCrossing (v, c, +1, frames, Slope::rising) == rising[4]);
    CHECK (nextZeroCrossing (v, c, -1, frames, Slope::rising) == rising[2]);
    CHECK (nextZeroCrossing (v, c, +1, frames, Slope::falling) == falling[(std::size_t) (std::lower_bound (falling.begin(), falling.end(), c) - falling.begin())]);
    // a single channel probe gives the same positions here; out-of-range boundaries are never crossings
    CHECK (isZeroCrossing (v, c, Slope::rising, { 1 }));
    CHECK_FALSE (isZeroCrossing (v, 0, Slope::any));
    CHECK_FALSE (isZeroCrossing (v, frames, Slope::any));
    CHECK_FALSE (isZeroCrossing (v, c, Slope::any, { 2 }));
    // ties go to the earlier boundary; a run of zeros does not cross; silence entered from below does
    std::vector<float> t { 1, -1, 1, 0, 0, 0, -1, -1, 0, 0 };
    const float* tc[] = { t.data() };
    const PlanarView tv { tc, 1, (std::int64_t) t.size() };
    CHECK (nearestZeroCrossing (tv, 2, 3) == 2);
    CHECK (nearestZeroCrossing (tv, 1, 0) == 1);      // falling at boundary 1
    CHECK (nearestZeroCrossing (tv, 4, 0) == std::nullopt);
    CHECK (isZeroCrossing (tv, 6, Slope::falling));
    CHECK (isZeroCrossing (tv, 8, Slope::rising));
    CHECK_FALSE (isZeroCrossing (tv, 9, Slope::any));
}

namespace {
// A test-only implementation of the stretch adapter: repeats or drops frames (nearest neighbour).
// It exercises the interface contract (caller-decided length, monotonic position mapping); it is
// not a candidate algorithm.
class NearestFrameStretcher : public OfflineStretcher
{
public:
    StretchInfo info() const override { return { "test.nearest/1", "test-only", true, false }; }
    bool process (const StretchRequest& r, const double* const* in, std::int64_t inFrames, double* const* out, std::int64_t outFrames,
                  const std::atomic<bool>* cancel) override
    {
        if (r.pitchRatio != 1.0 || (cancel && cancel->load())) return false;
        ratio = (double) outFrames / (double) inFrames;
        for (int c = 0; c < r.channels; ++c)
            for (std::int64_t i = 0; i < outFrames; ++i) out[c][i] = in[c][std::min<std::int64_t> (inFrames - 1, (std::int64_t) ((double) i / ratio))];
        return true;
    }
    double mapPosition (double inputFrame) const override { return inputFrame * ratio; }
private:
    double ratio = 1;
};
} // namespace

TEST_CASE ("the stretch adapter contract: caller-decided length, monotonic mapping, refusal", "[editor][dsp][stretch]")
{
    NearestFrameStretcher s;
    std::vector<double> a (1000), b (1000), x (1250), y (1250);
    for (int i = 0; i < 1000; ++i) { a[(std::size_t) i] = i; b[(std::size_t) i] = -i; }
    const double* in[] = { a.data(), b.data() };
    double* out[] = { x.data(), y.data() };
    StretchRequest r { 44100, 2, 1.25, 1.0, false, true };
    const auto outFrames = (std::int64_t) std::nearbyint (1000 * r.timeRatio);
    REQUIRE (outFrames == 1250);
    REQUIRE (s.process (r, in, 1000, out, outFrames, nullptr));
    CHECK (x.front() == 0);
    CHECK (x.back() == 999);
    CHECK (y[625] == -500);
    CHECK (s.mapPosition (400) == 500);
    std::atomic<bool> cancelled { true };
    CHECK_FALSE (s.process (r, in, 1000, out, outFrames, &cancelled));
    r.pitchRatio = 2;
    CHECK_FALSE (s.process (r, in, 1000, out, outFrames, nullptr));
    CHECK (s.info().deterministic);
}

#include "sv/dsp/ColumnPeaks.h"

TEST_CASE ("column peaks from PCM: every frame in exactly one column, min and max exact at any zoom", "[editor][dsp][peaks]")
{
    std::mt19937 g (5);
    std::uniform_real_distribution<float> u (-1, 1);
    std::vector<float> x (10007);
    for (auto& v : x) v = u (g);
    for (auto [start, end, columns] : { std::tuple<std::int64_t, std::int64_t, int> { 0, 10007, 640 }, { 123, 4567, 1000 }, { 500, 520, 640 }, { 9000, 10007, 3 } })
    {
        const auto p = columnPeaks (x.data(), (std::int64_t) x.size(), start, end, columns);
        REQUIRE ((int) p.size() == columns);
        const std::int64_t len = end - start;
        std::int64_t covered = 0;
        for (int k = 0; k < columns; ++k)
        {
            const std::int64_t a = start + k * len / columns, b = start + (k + 1) * len / columns;
            covered += b - a;
            if (b == a) { REQUIRE (p[(std::size_t) k].min == x[(std::size_t) a]); continue; }
            REQUIRE (p[(std::size_t) k].min == *std::min_element (x.begin() + a, x.begin() + b));
            REQUIRE (p[(std::size_t) k].max == *std::max_element (x.begin() + a, x.begin() + b));
        }
        CHECK (covered == len);
    }
    CHECK (columnPeaks (x.data(), (std::int64_t) x.size(), 50, 50, 10).empty());
}

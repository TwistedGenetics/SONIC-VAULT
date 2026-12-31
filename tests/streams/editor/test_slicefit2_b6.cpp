// B6 of tg.slicefit/2 as accepted in Review 11, section 4: in the turned region no step between two frames is greater than the slice's own greatest step plus 4 A / X
// (A: the slice's highest value, X: 15 ms), and every fade ends in an exact zero. The regions are worked out here from SLICEFIT2-SPEC.md, not taken from the plan.
// It is a check of continuity. It says nothing about what is audible.
#include "EditorTestSupport.h"
#include "BreakGenerator.h"
#include "sv/dsp/SliceFit.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <limits>

using namespace sv::dsp;
using Planar = std::vector<std::vector<double>>;

namespace {

constexpr double pi = 3.14159265358979323846;
bool zero (double v) { const double z = 0.0; return std::memcmp (&v, &z, sizeof v) == 0; }      // +0, not -0
bool same (double a, double b) { return std::memcmp (&a, &b, sizeof a) == 0; }

struct Seen { double most = 0; std::int64_t steps = 0; void at (double step, double limit) { ++steps; if (limit > 0) most = std::max (most, step / limit); else if (step > 0) most = 1e9; } };

/** Largest part of the limit that was used, by place. Above 1 is a failure (except gapFade, which has another limit: see there). */
struct Result6
{
    Seen before, entry, crossed, straight, terminal, both;      // H-1 to H; the first X frames; the other cross-fades; between them; the last X frames of the slot; a turn inside those
    Seen gapFade;                                               // tail gap: its fade alone, against the slice's step + 4 A / X. Not a turned region: reported
    double gapOwn = 0;                                          // the same against the fade's own slope, step + (pi / 2) A / f
    std::int64_t tails = 0, gaps = 0, cuts = 0, badZero = 0, badPeak = 0, badStart = 0, badSilence = 0, changed = 0;
    double nextStart = 0;                                       // greatest step from a faded slot's last frame into the next slice
    void check (const char* what) const
    {
        INFO (what);
        for (const auto* s : { &before, &entry, &crossed, &straight, &terminal, &both }) CHECK (s->most <= 1.0);
        CHECK (gapOwn <= 1.0);
        CHECK (badZero == 0); CHECK (badPeak == 0); CHECK (badStart == 0); CHECK (badSilence == 0); CHECK (changed == 0);
        std::printf ("B6 %s: %lld turned tails; part of the limit used: H-1/H %.3f, first turn %.3f, later turns %.3f, between %.3f, last fade %.3f, turn in the last fade %.3f (%lld steps)\n", what, (long long) tails,
                     before.most, entry.most, crossed.most, straight.most, terminal.most, both.most, (long long) both.steps);
    }
};

void look (Result6& r, const SliceFitRequest& q, const Planar& in, const Planar& out)
{
    const auto X = (std::int64_t) std::nearbyint ((double) q.sampleRate * 15 / 1000), fifty = (std::int64_t) std::nearbyint ((double) q.sampleRate * 50 / 1000), F = (std::int64_t) std::nearbyint ((double) q.sampleRate * 3 / 1000);
    REQUIRE (out.size() == in.size());
    for (std::size_t c = 0; c < in.size(); ++c)
        for (std::size_t i = 0; i < q.starts.size(); ++i)
        {
            const bool last = i + 1 == q.starts.size();
            const auto s = q.starts[i], e = last ? q.frames : q.starts[i + 1], o = (std::int64_t) std::nearbyint ((double) s * q.ratio), oe = (std::int64_t) std::nearbyint ((double) e * q.ratio), m = e - s, d = oe - o;
            const double *x = in[c].data() + s, *y = out[c].data() + o;
            r.badStart += ! same (x[0], y[0]) && ! (d < m && d < 2) && ! (std::min (m, d) < 2);
            double step = 0, A = 0;
            for (std::int64_t k = 0; k < m; ++k) { A = std::max (A, std::abs (x[k])); if (k > 0) step = std::max (step, std::abs (x[k] - x[k - 1])); }
            for (std::int64_t k = 0; k < d; ++k) r.badPeak += ! (std::abs (y[k]) <= A * (1 + 1e-14));
            if (d == m) { for (std::int64_t k = 0; k < m; ++k) r.changed += ! same (x[k], y[k]); continue; }
            if (! last) r.nextStart = std::max (r.nextStart, std::abs (y[d] - y[d - 1]));
            if (! last) r.badStart += ! same (y[d], in[c][(std::size_t) e]);
            r.badZero += ! zero (y[d - 1]);                                     // the slot ends in silence, whatever its tail
            const auto T = std::min (fifty, m / 2);
            const bool turned = d > m && q.tail == SliceTail::repeat && T >= 2 * X && d - m >= X;
            const double limit = step + 4 * A / (double) X;
            if (! turned)
            {
                const auto sounding = std::min (m, d), f = d < m ? std::min (F, d / 2) : std::min (X, m / 2);
                r.badZero += ! zero (y[sounding - 1]);
                for (std::int64_t k = sounding; k < d; ++k) r.badSilence += ! zero (y[k]);
                for (std::int64_t k = 0; k < sounding - f; ++k) r.changed += ! same (x[k], y[k]);
                if (d < m) { ++r.cuts; continue; }
                ++r.gaps;
                for (std::int64_t k = std::max<std::int64_t> (1, m - f); k < m; ++k)
                {
                    const double st = std::abs (y[k] - y[k - 1]);
                    r.gapFade.at (st, limit);
                    if (A > 0) r.gapOwn = std::max (r.gapOwn, st / (step + (f == 1 ? 1.0 : pi / 2 / (double) (f - 1)) * A));
                }
                continue;
            }
            ++r.tails;
            const auto H = m - X;
            for (std::int64_t k = 0; k < H; ++k) r.changed += ! same (x[k], y[k]);
            for (std::int64_t k = H; k < d; ++k)
            {
                const auto t = (k - H) % (T - X);                               // since the last leg began
                const bool cross = t < X, end = k >= d - X;
                const double st = std::abs (y[k] - y[k - 1]);
                (k == H ? r.before : k < m ? r.entry : end && cross ? r.both : end ? r.terminal : cross ? r.crossed : r.straight).at (st, limit);
            }
        }
}

/** The sounds that load the limit: hardly a step of their own, and the most to cross-fade between; and the opposite. */
Planar sound (int kind, std::int64_t frames, std::int64_t X, std::uint64_t seed, int channels = 1)
{
    svtest::breaks::Rng rng (seed);
    Planar p;
    for (int c = 0; c < channels; ++c)
    {
        const double phase = 2 * pi * rng.uniform(), length = (0.7 + 7 * rng.uniform()) * (double) X, dc = rng.symmetric();
        std::vector<double> x ((std::size_t) frames);
        for (std::int64_t k = 0; k < frames; ++k)
            x[(std::size_t) k] = kind == 0 ? 1.0 : kind == 1 ? std::sin (phase + 2 * pi * (double) k / length) : kind == 2 ? (k & 1 ? -1.0 : 1.0) : kind == 3 ? 0.9 * rng.symmetric()
                               : kind == 4 ? std::clamp (dc + std::sin (phase + 2 * pi * (double) k / length), -1.0, 1.0) : std::copysign (1.0, std::sin (phase + 2 * pi * (double) k / length));
        p.push_back (std::move (x));
    }
    return p;
}
constexpr int kinds = 6;

} // namespace

TEST_CASE ("slicefit/2 B6: every length of slice and gap around the turns, the last fade on every place of a turn", "[editor][slicefit][b6]")
{
    Result6 r;
    for (const std::int64_t rate : { 1000, 2000 })                              // X = 15 and 30: small enough for every case
    {
        const std::int64_t X = rate * 15 / 1000;
        for (std::int64_t m = 4 * X - 3; m <= 8 * X; m += rate == 1000 ? 1 : 7)
            for (std::int64_t d = m + X - 2; d <= 2 * m; ++d)
            {
                const SliceFitRequest q { rate, 2 * m, (double) d / (double) m, { 0, m }, SliceTail::repeat, 2 };
                const auto in = sound ((int) ((m + d) % kinds), q.frames, X, (std::uint64_t) (m * 1000 + d));
                Planar out;
                REQUIRE (applySliceFit (q, in, out).ok());
                look (r, q, in, out);
            }
    }
    r.check ("every length");
    CHECK (r.tails > 5000); CHECK (r.gaps > 100);                               // both sides of 4 X and of a gap of X
    CHECK (r.both.steps > 10000);
}

TEST_CASE ("slicefit/2 B6: rates to 768 kHz, ratios to the ends, stereo", "[editor][slicefit][b6]")
{
    Result6 r;
    const double justOver = std::nextafter (1.0, 2.0), justUnder = std::nextafter (1.0, 0.0);
    for (const std::int64_t rate : { 1000, 8000, 11025, 22050, 44100, 48000, 88200, 96000, 192000, 384000, 768000 })
    {
        const auto X = sliceFitTailFadeFrames (rate);
        for (const double ratio : { 0.5, 0.8, justUnder, justOver, 1.0001, 1.1, 1.25, 1.37, 1.75, std::nextafter (2.0, 0.0), 2.0 })
            for (int kind = 0; kind < kinds; ++kind)
            {
                const SliceFitRequest q { rate, 26 * X, ratio, { 0, 4 * X, 5 * X, 5 * X + 4, 9 * X + 4, 17 * X }, SliceTail::repeat, 2 };
                const auto in = sound (kind, q.frames, X, (std::uint64_t) (rate + kind), 2);
                Planar out;
                INFO (rate << " Hz, x" << ratio << ", sound " << kind);
                REQUIRE (applySliceFit (q, in, out).ok());
                look (r, q, in, out);
            }
    }
    r.check ("rates, ratios, stereo");
    CHECK (r.tails > 1000); CHECK (r.cuts > 100); CHECK (r.gaps > 1000);
    std::printf ("B6 between slots: the greatest step from a silent end into the next slice is %.3f: that slice's own first value, never changed\n", r.nextStart);
}

TEST_CASE ("slicefit/2 B6: very short slices end in an exact zero, and what the fade of half a slice does there is known", "[editor][slicefit][b6]")
{
    for (const std::int64_t rate : { 44100, 96000 })
        for (const std::int64_t m : { std::int64_t (2), std::int64_t (3), std::int64_t (4), std::int64_t (5), rate / 1000, rate / 400, rate / 200, rate / 100, rate * 15 / 1000, rate / 50, rate * 30 / 1000, rate * 59 / 1000 })
        {
            Result6 r;
            for (int kind = 0; kind < kinds; ++kind)
                for (const auto tail : { SliceTail::gap, SliceTail::repeat })
                    for (const double ratio : { 1.5, 2.0 })
                    {
                        const SliceFitRequest q { rate, 6 * m, ratio, { 0, m, 2 * m, 3 * m, 5 * m }, tail, 2 };
                        const auto in = sound (kind, q.frames, sliceFitTailFadeFrames (rate), (std::uint64_t) (m + kind));
                        Planar out;
                        REQUIRE (applySliceFit (q, in, out).ok());
                        look (r, q, in, out);
                    }
            INFO (rate << " Hz, " << m << " frames");
            CHECK (r.badZero == 0); CHECK (r.badPeak == 0); CHECK (r.badStart == 0); CHECK (r.badSilence == 0); CHECK (r.changed == 0); CHECK (r.gapOwn <= 1.0);
            for (const auto* s : { &r.before, &r.entry, &r.crossed, &r.straight, &r.terminal, &r.both }) CHECK (s->most <= 1.0);
            std::printf ("B6 short slices, %lld Hz, %lld frames (%.2f ms): %lld gaps, %lld turned tails; the gap's fade uses %.2f of 'own step + 4 A / X', %.3f of its own slope\n", (long long) rate, (long long) m,
                         1000.0 * (double) m / (double) rate, (long long) r.gaps, (long long) r.tails, r.gapFade.most, r.gapOwn);
        }
}

TEST_CASE ("slicefit/2 B6: nothing to render, and slices of no length, are refused and leave the output alone", "[editor][slicefit][b6]")
{
    const Planar had { { 42.0 } };
    const auto code = [&] (const SliceFitRequest& q, const Planar& in)
    {
        Planar out = had;
        const auto r = applySliceFit (q, in, out);
        CHECK (out == had);
        return r.ok() ? std::string ("ok") : r.error().code;
    };
    const Planar x { std::vector<double> (1000, 0.5) };
    for (const auto tail : { SliceTail::gap, SliceTail::repeat })
    {
        CHECK (code ({ 44100, 0, 1.25, { 0 }, tail, 2 }, { {} }) == "slices_format");
        CHECK (code ({ 44100, 0, 1.25, {}, tail, 2 }, { {} }) == "slices_format");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 500 }, tail, 2 }, {}) == "slices_format");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 500 }, tail, 2 }, { {} }) == "slices_format");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 500 }, tail, 2 }, { x[0], std::vector<double> (999) }) == "slices_format");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 500, 500 }, tail, 2 }, x) == "slices_order");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 999 }, tail, 2 }, x) == "slices_too_close");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 1 }, tail, 2 }, x) == "slices_too_close");
        CHECK (code ({ 44100, 1000, 0.5, { 0, 2 }, tail, 2 }, x) == "slices_too_close");
        CHECK (code ({ 44100, 1000, 1.25, { 0, 1000 }, tail, 2 }, x) == "slices_outside");
        CHECK (code ({ 44100, 1000, std::nextafter (2.0, 3.0), { 0, 500 }, tail, 2 }, x) == "slices_ratio");
        CHECK (code ({ 44100, 1000, std::nextafter (0.5, 0.0), { 0, 500 }, tail, 2 }, x) == "slices_ratio");
        CHECK (code ({ 44100, 1000, std::numeric_limits<double>::quiet_NaN(), { 0, 500 }, tail, 2 }, x) == "slices_ratio");
    }
}

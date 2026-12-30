// Break to tempo by slices, tg.slicefit/2 (docs/research/editor/SLICEFIT2-SPEC.md): B1 to B4 and B6 to B8. B5 is tests/dsp/slicefit2/judge.py (run once); B9 is the owner's ears.
// tg.slicefit/1 has its own unchanged tests (test_slicefit.cpp).
#include "EditorTestSupport.h"
#include "slicefit/HeldOutBreaks.h"
#include "sv/dsp/SliceFit.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <limits>

using namespace sv::dsp;
using Planar = std::vector<std::vector<double>>;

namespace {

bool sameBits (double a, double b) { return std::memcmp (&a, &b, sizeof a) == 0; }
bool sameBits (const Planar& a, const Planar& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t c = 0; c < a.size(); ++c)
        if (a[c].size() != b[c].size() || (! a[c].empty() && std::memcmp (a[c].data(), b[c].data(), a[c].size() * sizeof (double)) != 0)) return false;
    return true;
}
Planar noise (std::int64_t frames, int channels, std::uint64_t seed)
{
    svtest::breaks::Rng rng (seed);
    Planar p ((std::size_t) channels, std::vector<double> ((std::size_t) frames));
    for (auto& c : p) for (auto& x : c) x = 0.9 * rng.symmetric();
    return p;
}
std::int64_t integer (const sv::json::Value& v) { return (std::int64_t) v.asNumber (-1); }
SliceFitRequest second (SliceFitRequest q) { q.version = 2; return q; }

struct Checked { std::int64_t cut = 0, gaps = 0, tails = 0, turns = 0, identical = 0; };

/** From the specification, not from the plan. `first`: what tg.slicefit/1 makes of the same request. */
Checked check (const SliceFitRequest& q, const Planar& in, const Planar& out, const Planar& first)
{
    Checked n;
    const auto X = (std::int64_t) std::nearbyint ((double) q.sampleRate * 15 / 1000), fifty = (std::int64_t) std::nearbyint ((double) q.sampleRate * 50 / 1000);
    std::int64_t changed = 0, other = 0, badEnd = 0, badSilence = 0, tooLoud = 0, badStep = 0;
    REQUIRE (out.size() == in.size());
    for (std::size_t c = 0; c < in.size(); ++c)
    {
        REQUIRE (out[c].size() == first[c].size());                       // B1: the places are those of /1, which has the reference
        for (std::size_t i = 0; i < q.starts.size(); ++i)
        {
            const auto s = q.starts[i], e = i + 1 == q.starts.size() ? q.frames : q.starts[i + 1];
            const auto o = (std::int64_t) std::nearbyint ((double) s * q.ratio), oe = (std::int64_t) std::nearbyint ((double) e * q.ratio), m = e - s, d = oe - o;
            const double* x = in[c].data() + s;
            const double* y = out[c].data() + o;
            if (d <= m) { ++n.cut; for (std::int64_t k = 0; k < d; ++k) other += ! sameBits (y[k], first[c][(std::size_t) (o + k)]); n.identical += d; continue; }
            const bool tail = q.tail == SliceTail::repeat && std::min (fifty, m / 2) >= 2 * X && d - m >= X;
            const auto kept = tail ? m - X : m - std::min (X, m / 2);
            REQUIRE (kept >= (m + 1) / 2);                                // at least the first half, with the attack
            for (std::int64_t k = 0; k < kept; ++k) changed += ! sameBits (x[k], y[k]);
            n.identical += kept;
            double step = 0, top = 0;
            for (std::int64_t k = 0; k < m; ++k) { top = std::max (top, std::abs (x[k])); if (k > 0) step = std::max (step, std::abs (x[k] - x[k - 1])); }
            for (std::int64_t k = 0; k < d; ++k) tooLoud += std::abs (y[k]) > top * (1 + 1e-14);
            badEnd += y[(tail ? d : m) - 1] != 0.0;
            if (! tail) { ++n.gaps; for (std::int64_t k = m; k < d; ++k) badSilence += ! sameBits (y[k], 0.0); continue; }
            ++n.tails;
            n.turns += 1 + (d - m) / (std::min (fifty, m / 2) - X);
            for (std::int64_t k = m - X; k < d; ++k) badStep += std::abs (y[k] - y[k - 1]) > step + 4 * top / (double) X;
        }
    }
    CHECK (changed == 0); CHECK (other == 0); CHECK (badEnd == 0); CHECK (badSilence == 0); CHECK (tooLoud == 0); CHECK (badStep == 0);
    return n;
}

} // namespace

TEST_CASE ("slicefit/2: whole renders equal the Python reference within 1e-12", "[editor][slicefit]")
{
    CHECK (sliceFitTailFadeFrames (44100) == 662); CHECK (sliceFitTailFadeFrames (48000) == 720); CHECK (sliceFitTailFadeFrames (96000) == 1440); CHECK (sliceFitTailFadeFrames (1000) == 15);
    const auto ref = svtest::editor::readJson (svtest::editor::dataDir() / "slicefit2_reference.json");
    double worst = 0;
    std::int64_t compared = 0, tails = 0;
    for (const auto& c : ref["renders"].items())
    {
        SliceFitRequest q { integer (c["rate"]), integer (c["frames"]), std::stod (c["ratio"].asString()), {}, c["tail"].asString() == "repeat" ? SliceTail::repeat : SliceTail::gap, 2 };
        for (const auto& s : c["starts"].items()) q.starts.push_back (integer (s));
        Planar in (1), out;
        for (auto v : svtest::editor::integerSignal ("lcg", q.frames, 1, integer (c["seed"]))) in[0].push_back (v / 32768.0);
        REQUIRE (applySliceFit (q, in, out).ok());
        const auto plan = planSliceFit (q);
        const auto& want = c["out"].items();
        REQUIRE (plan->slices.size() + 1 == want.size());
        std::int64_t here = 0;
        for (std::size_t i = 0; i < plan->slices.size(); ++i) { CHECK (plan->slices[i].output == integer (want[i])); here += plan->slices[i].leg > 0; }
        CHECK (here == integer (c["tails"]));
        tails += here;
        REQUIRE ((std::int64_t) out[0].size() == integer (want.back()));
        for (const auto& s : c["samples"].items()) { worst = std::max (worst, std::abs (out[0][(std::size_t) integer (s.items()[0])] - std::stod (s.items()[1].asString()))); ++compared; }
    }
    std::printf ("slicefit/2 against the Python reference: %lld samples of 10 renders, %lld repeated tails, largest difference %.3g\n", (long long) compared, (long long) tails, worst);
    CHECK (tails > 10);
    CHECK (worst < 1e-12);
}

TEST_CASE ("slicefit/2 B1, B2, B3, B6, B7: development breaks; only the tail before a longer slot differs from /1", "[editor][slicefit]")
{
    auto set = svtest::slicefit::developmentDense();
    for (auto& b : svtest::slicefit::developmentSeparated()) set.push_back (std::move (b));
    Checked all;
    for (const auto& b : set)
        for (const double ratio : { 0.5, 0.8, 0.9, 136.0 / 170, 1.1, 1.25, 2.0 })
            for (const auto tail : { SliceTail::gap, SliceTail::repeat })
            {
                INFO (b.name << " ratio " << ratio << (tail == SliceTail::gap ? " gap" : " repeat"));
                SliceFitRequest q { b.rate, (std::int64_t) b.pcm[0].size(), ratio, { 0 }, tail };
                for (auto at : b.onsets) if (at > 0) q.starts.push_back (at);
                Planar in, out, again, first;
                for (const auto& c : b.pcm) in.emplace_back (c.begin(), c.end());
                REQUIRE (applySliceFit (q, in, first).ok());
                REQUIRE (applySliceFit (second (q), in, out).ok());
                REQUIRE (applySliceFit (second (q), in, again).ok());
                CHECK (sameBits (out, again));
                if (ratio < 1) CHECK (sameBits (out, first));
                const auto n = check (q, in, out, first);
                all.cut += n.cut; all.gaps += n.gaps; all.tails += n.tails; all.turns += n.turns; all.identical += n.identical;
            }
    std::printf ("slicefit/2: %lld slices cut as in /1, %lld with a gap, %lld with a repeated tail (%lld turns), %lld frames bit-identical\n", (long long) all.cut, (long long) all.gaps, (long long) all.tails,
                 (long long) all.turns, (long long) all.identical);
    CHECK (all.cut > 0); CHECK (all.gaps > 0); CHECK (all.tails > 0); CHECK (all.turns > all.tails);
}

TEST_CASE ("slicefit/2 B4: at ratio 1 the output is the input bit for bit", "[editor][slicefit]")
{
    auto in = noise (5000, 2, 3);
    in[0][7] = -0.0; in[1][4999] = 5e-324; in[0][4999] = std::numeric_limits<double>::quiet_NaN();
    for (const auto tail : { SliceTail::gap, SliceTail::repeat })
    {
        Planar out;
        REQUIRE (applySliceFit ({ 44100, 5000, 1.0, { 0, 1, 2, 3, 2500, 4999 }, tail, 2 }, in, out).ok());
        CHECK (sameBits (in, out));
    }
}

TEST_CASE ("slicefit/2 B7: channels turn at the same frames, and the bytes are known", "[editor][slicefit]")
{
    const auto in = noise (60000, 2, 11);
    for (const double ratio : { 1.1, 1.7 })
    {
        const SliceFitRequest q { 44100, 60000, ratio, { 0, 9000, 21000, 50000 }, SliceTail::repeat, 2 };
        Planar both, left, right, twin;
        REQUIRE (applySliceFit (q, in, both).ok());
        REQUIRE (applySliceFit (q, { in[0] }, left).ok());
        REQUIRE (applySliceFit (q, { in[1] }, right).ok());
        CHECK (sameBits (both, { left[0], right[0] }));
        REQUIRE (applySliceFit (q, { in[0], in[0] }, twin).ok());
        CHECK (sameBits (Planar { twin[0] }, Planar { twin[1] }));
    }
    std::vector<double> x;
    for (auto v : svtest::editor::integerSignal ("lcg", 40000, 1, 77)) x.push_back (v / 32768.0);
    sv::Sha256 all;
    for (const double ratio : { 0.8, 1.25 })
        for (const auto tail : { SliceTail::gap, SliceTail::repeat })
        {
            Planar out;
            REQUIRE (applySliceFit ({ 44100, 40000, ratio, { 0, 5000, 9999, 20001, 20400, 31000 }, tail, 2 }, { x }, out).ok());
            all.update (out[0].data(), out[0].size() * sizeof (double));
        }
    const auto digest = all.digest();
    CHECK (sv::toHex (digest.data(), digest.size()) == "4d9d3f4673249c5f7c45e6669d1c68d4ac91fefb10675f5ab085e80b924ce6c4");
}

TEST_CASE ("slicefit/2 B8: 100 random marker sets: nothing read outside the slice, refusals as in /1", "[editor][slicefit]")
{
    svtest::breaks::Rng rng (90211);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::int64_t refused = 0, tails = 0;
    for (int set = 0; set < 100; ++set)
    {
        const std::int64_t rates[] = { 8000, 44100, 48000, 96000 };
        SliceFitRequest q;
        q.sampleRate = rates[set % 4];
        q.frames = 2000 + (std::int64_t) (rng.uniform() * 120000);
        q.ratio = 0.5 + 1.5 * rng.uniform();
        q.tail = set % 2 ? SliceTail::repeat : SliceTail::gap;
        q.starts = { 0 };
        const auto count = 1 + (int) (rng.uniform() * (set % 3 ? 8 : 60));
        for (int i = 0; i < count; ++i) q.starts.push_back (1 + (std::int64_t) (rng.uniform() * (double) (q.frames - 1)));
        std::sort (q.starts.begin(), q.starts.end());
        q.starts.erase (std::unique (q.starts.begin(), q.starts.end()), q.starts.end());
        INFO ("set " << set);
        const auto in = noise (q.frames, 1, 3000 + (std::uint64_t) set);
        Planar out { { 42.0 } }, first;
        const auto done = applySliceFit (second (q), in, out), one = applySliceFit (q, in, first);
        REQUIRE (done.ok() == one.ok());
        if (! done) { ++refused; CHECK (done.error().code == one.error().code); CHECK (out == Planar { { 42.0 } }); continue; }
        tails += check (q, in, out, first).tails;
        const auto plan = planSliceFit (second (q));
        for (const auto& c : plan->slices)
        {
            Planar alone { std::vector<double> ((std::size_t) q.frames, nan) }, result;
            std::copy_n (in[0].begin() + c.source, c.material, alone[0].begin() + c.source);
            REQUIRE (applySliceFit (second (q), alone, result).ok());
            CHECK (std::memcmp (result[0].data() + c.output, out[0].data() + c.output, (std::size_t) c.slot * sizeof (double)) == 0);
        }
    }
    std::printf ("slicefit/2: 100 random marker sets, %lld refused as too close, %lld repeated tails\n", (long long) refused, (long long) tails);
    CHECK (refused < 60);
    CHECK (tails > 20);
}

TEST_CASE ("slicefit/2: a steady level stays without a step through every turn, at every length of the gap", "[editor][slicefit]")
{
    std::int64_t turns = 0;
    for (std::int64_t frames = 24000; frames <= 24000 + 2 * 2204; frames += 7)
    {
        const Planar flat { std::vector<double> ((std::size_t) frames, 0.7) };
        const SliceFitRequest q { 44100, frames, 1.9, { 0, 12000 }, SliceTail::repeat };
        Planar out, first;
        REQUIRE (applySliceFit (q, flat, first).ok());
        REQUIRE (applySliceFit (second (q), flat, out).ok());
        turns += check (q, flat, out, first).turns;
    }
    CHECK (turns > 1000);
    Planar out { { 1.0 } };
    for (const int version : { 0, 3, -1 })
    {
        const auto r = applySliceFit ({ 44100, 1000, 0.8, { 0, 500 }, {}, version }, noise (1000, 1, 5), out);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "slices_format");
        CHECK (out == Planar { { 1.0 } });
    }
}

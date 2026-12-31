// Break to tempo by slices, tg.slicefit/1 (docs/research/editor/SLICEFIT-SPEC.md): criteria B1 to B4 and B6 to B8, measured on the stage's own input
// and output, and every refusal. B5 is sv_slicefit_heldout (run once); B9 is the owner's ears.
#include "EditorTestSupport.h"
#include "slicefit/HeldOutBreaks.h"
#include "sv/dsp/DetMath.h"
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

Planar planar (const svtest::breaks::Break& b)
{
    Planar p;
    for (const auto& c : b.pcm) p.emplace_back (c.begin(), c.end());
    return p;
}

SliceFitRequest requestOf (const svtest::breaks::Break& b, double ratio, SliceTail tail)
{
    SliceFitRequest q { b.rate, (std::int64_t) b.pcm[0].size(), ratio, { 0 }, tail };
    for (auto at : b.onsets) if (at > 0) q.starts.push_back (at);
    return q;
}

Planar noise (std::int64_t frames, int channels, std::uint64_t seed)
{
    svtest::breaks::Rng rng (seed);
    Planar p ((std::size_t) channels, std::vector<double> ((std::size_t) frames));
    for (auto& c : p) for (auto& x : c) x = 0.9 * rng.symmetric();
    return p;
}

std::int64_t integer (const sv::json::Value& v) { return (std::int64_t) v.asNumber (-1); }   // whole numbers below 2^53

struct Checked { std::int64_t slices = 0, cut = 0, gaps = 0, tails = 0, turns = 0, identical = 0; };

/** B2, B3, B6 and the silence after each slice, from the definitions and not from the plan's own fade and tail values. */
Checked check (const SliceFitRequest& q, const Planar& in, const Planar& out)
{
    Checked n;
    const auto F = (std::int64_t) std::nearbyint ((double) q.sampleRate * 3 / 1000);
    const auto T = (std::int64_t) std::nearbyint ((double) q.sampleRate * 50 / 1000);
    std::int64_t bad = 0, badEnd = 0, badTurn = 0, badSilence = 0, tooLoud = 0;
    for (std::size_t c = 0; c < in.size(); ++c)
        for (std::size_t i = 0; i < q.starts.size(); ++i)
        {
            const bool last = i + 1 == q.starts.size();
            const auto s = q.starts[i], e = last ? q.frames : q.starts[i + 1];
            const auto o = (std::int64_t) std::nearbyint ((double) s * q.ratio), oe = (std::int64_t) std::nearbyint ((double) e * q.ratio);
            const auto m = e - s, d = oe - o;
            const double* x = in[c].data() + s;
            const double* y = out[c].data() + o;
            const auto L = std::min (T, m / 4) - 1;
            const bool tail = q.tail == SliceTail::repeat && d > m && L >= F + 1 && d - m >= F + 1;
            // B3 (and B2: it starts at o): bit-identical up to its fade or the end of its material
            const auto same = d == m || tail ? m : d < m ? d - std::min (F, d / 2) : m - std::min (F, m / 2);
            REQUIRE (same >= 1);
            for (std::int64_t k = 0; k < same; ++k) bad += ! sameBits (x[k], y[k]);
            n.identical += same;
            ++n.slices;
            double step = 0, top = 0;
            for (std::int64_t k = 0; k < m; ++k) { top = std::max (top, std::abs (x[k])); if (k > 0) step = std::max (step, std::abs (x[k] - x[k - 1])); }
            for (std::int64_t k = 0; k < d; ++k) tooLoud += std::abs (y[k]) > top;
            if (d == m) continue;
            // B6: every fade ends at 0, and after it there is silence
            std::int64_t end = d < m ? d : m;
            if (d < m) ++n.cut;
            else if (! tail) ++n.gaps;
            else
            {
                ++n.tails;
                const auto g = d - m;
                end = m + (g > L && g % L > 0 && g % L <= F ? g - g % L : g);
                for (std::int64_t turn = m - 1; turn < end - 1; turn += L)
                {
                    ++n.turns;
                    badTurn += std::abs (y[turn] - y[turn - 1]) > step || std::abs (y[turn + 1] - y[turn]) > step;
                }
            }
            badEnd += y[end - 1] != 0.0;
            for (std::int64_t k = end; k < d; ++k) badSilence += ! sameBits (y[k], 0.0);
        }
    CHECK (bad == 0);
    CHECK (badEnd == 0);
    CHECK (badTurn == 0);
    CHECK (badSilence == 0);
    CHECK (tooLoud == 0);
    return n;
}

} // namespace

TEST_CASE ("slicefit: the fade is 3 ms at every rate, rounded half to even", "[editor][slicefit]")
{
    for (const auto& [rate, frames] : { std::pair<int, int> { 1000, 3 }, { 8000, 24 }, { 11025, 33 }, { 22050, 66 }, { 44100, 132 }, { 48000, 144 }, { 88200, 265 },
                                        { 96000, 288 }, { 176400, 529 }, { 192000, 576 }, { 768000, 2304 }, { 1500, 4 }, { 2500, 8 } })
    {
        INFO (rate);
        CHECK (sliceFitFadeFrames (rate) == frames);
    }
}

TEST_CASE ("slicefit B1, B2: length and positions equal the Python reference; whole renders within 1e-12", "[editor][slicefit]")
{
    const auto ref = svtest::editor::readJson (svtest::editor::dataDir() / "slicefit_reference.json");
    auto frames = [] (const sv::json::Value& v) { std::vector<std::int64_t> out; for (const auto& x : v.items()) out.push_back (integer (x)); return out; };
    int positions = 0;
    for (const auto& c : ref["positions"].items())
    {
        const auto plan = planSliceFit ({ integer (c["rate"]), integer (c["frames"]), std::stod (c["ratio"].asString()), frames (c["starts"]), SliceTail::gap });
        REQUIRE (plan.ok());
        const auto want = frames (c["out"]);
        REQUIRE (plan->slices.size() + 1 == want.size());
        for (std::size_t i = 0; i < plan->slices.size(); ++i) { CHECK (plan->slices[i].output == want[i]); CHECK (plan->slices[i].slot == want[i + 1] - want[i]); }
        CHECK (plan->outputFrames == want.back());
        ++positions;
    }
    CHECK (positions == 78);
    double worst = 0;
    std::int64_t compared = 0;
    for (const auto& c : ref["renders"].items())
    {
        SliceFitRequest q { integer (c["rate"]), integer (c["frames"]), std::stod (c["ratio"].asString()), frames (c["starts"]),
                            c["tail"].asString() == "repeat" ? SliceTail::repeat : SliceTail::gap };
        Planar in (1), out;
        for (auto v : svtest::editor::integerSignal ("lcg", q.frames, 1, integer (c["seed"]))) in[0].push_back (v / 32768.0);
        REQUIRE (applySliceFit (q, in, out).ok());
        const auto plan = planSliceFit (q);
        const auto want = frames (c["out"]);
        REQUIRE ((std::int64_t) out[0].size() == want.back());
        const auto& slices = c["slices"].items();
        REQUIRE (slices.size() == plan->slices.size());
        for (std::size_t i = 0; i < slices.size(); ++i)
        {
            CHECK (plan->slices[i].sounding == integer (slices[i].items()[0]));
            CHECK (plan->slices[i].fade == integer (slices[i].items()[1]));
        }
        for (const auto& s : c["samples"].items())
        {
            worst = std::max (worst, std::abs (out[0][(std::size_t) integer (s.items()[0])] - std::stod (s.items()[1].asString())));
            ++compared;
        }
    }
    std::printf ("slicefit against the Python reference: %d position cases exact; %lld samples of 10 renders, largest difference %.3g\n", positions, (long long) compared, worst);
    CHECK (worst < 1e-12);
}

TEST_CASE ("slicefit B1: exact halves go to the even frame, compared with whole-number arithmetic", "[editor][slicefit]")
{
    // tests/dsp/slicefit/halves.py: places whose true position is an exact half, short and up to 15 minutes at 44.1 kHz. No floating point in the reference
    const auto data = svtest::editor::readJson (svtest::editor::dataDir() / "slicefit_halves.json");
    int count = 0, wrong = 0, even = 0;
    for (const auto& c : data["cases"].items())
    {
        const double ratio = std::stod (c.items()[0].asString());
        const auto frames = integer (c.items()[1]), want = integer (c.items()[2]);
        const auto got = sliceFitPosition (frames, ratio);
        if (got != want) { ++wrong; UNSCOPED_INFO (frames << " x " << ratio << ": " << got << ", not " << want); }
        even += want % 2 == 0;
        ++count;
        // and as the length of a whole plan
        if (frames > 1000 && frames < 50000) { const auto p = planSliceFit ({ 44100, frames, ratio, { 0, 500 }, SliceTail::gap }); REQUIRE (p.ok()); CHECK (p->outputFrames == want); }
    }
    CHECK (count > 1000);
    CHECK (even > count / 2);
    CHECK (wrong == 0);
}

TEST_CASE ("slicefit B2, B3, B6, B7: development breaks, five tempos, both tails", "[editor][slicefit]")
{
    auto set = svtest::slicefit::developmentDense();
    for (auto& b : svtest::slicefit::developmentSeparated()) set.push_back (std::move (b));
    Checked all;
    for (const auto& b : set)
        for (const double ratio : { 0.5, 0.8, 0.9, 136.0 / 170, 1.1, 1.25, 2.0 })
            for (const auto tail : { SliceTail::gap, SliceTail::repeat })
            {
                INFO (b.name << " ratio " << ratio << (tail == SliceTail::gap ? " gap" : " repeat"));
                const auto q = requestOf (b, ratio, tail);
                const auto in = planar (b);
                Planar out, again;
                REQUIRE (applySliceFit (q, in, out).ok());
                REQUIRE (applySliceFit (q, in, again).ok());
                CHECK (sameBits (out, again));
                CHECK ((std::int64_t) out[0].size() == (std::int64_t) std::nearbyint ((double) q.frames * ratio));
                const auto n = check (q, in, out);
                all.slices += n.slices; all.cut += n.cut; all.gaps += n.gaps; all.tails += n.tails; all.turns += n.turns; all.identical += n.identical;
            }
    std::printf ("slicefit: %lld slices (%lld cut, %lld with a gap, %lld with a repeated tail, %lld turning points), %lld frames bit-identical\n",
                 (long long) all.slices, (long long) all.cut, (long long) all.gaps, (long long) all.tails, (long long) all.turns, (long long) all.identical);
    CHECK (all.cut > 0); CHECK (all.gaps > 0); CHECK (all.tails > 0); CHECK (all.turns > all.tails);
}

TEST_CASE ("slicefit B4: at ratio 1 the output is the input bit for bit, however close the markers", "[editor][slicefit]")
{
    auto in = noise (5000, 2, 3);
    in[0][7] = -0.0; in[1][4999] = 5e-324; in[0][4999] = std::numeric_limits<double>::quiet_NaN();
    for (const auto tail : { SliceTail::gap, SliceTail::repeat })
        for (const auto& starts : { std::vector<std::int64_t> { 0, 1 }, std::vector<std::int64_t> { 0, 1, 2, 3, 2500, 4999 } })
        {
            Planar out;
            REQUIRE (applySliceFit ({ 44100, 5000, 170.0 / 170.0, starts, tail }, in, out).ok());
            CHECK (sameBits (in, out));
        }
}

TEST_CASE ("slicefit B7: both channels are cut at the same frames, equal channels stay equal, and the bytes are known", "[editor][slicefit]")
{
    const auto b = svtest::slicefit::developmentDense()[0];
    sv::Sha256 all;
    for (const double ratio : { 0.8, 1.25 })
    {
        const auto q = requestOf (b, ratio, SliceTail::repeat);
        auto in = noise (q.frames, 2, 11);
        Planar both, left, right, twin;
        REQUIRE (applySliceFit (q, in, both).ok());
        REQUIRE (applySliceFit (q, { in[0] }, left).ok());
        REQUIRE (applySliceFit (q, { in[1] }, right).ok());
        CHECK (sameBits (both, { left[0], right[0] }));
        REQUIRE (applySliceFit (q, { in[0], in[0] }, twin).ok());
        CHECK (sameBits (Planar { twin[0] }, Planar { twin[1] }));
    }
    // integer input and DetMath only: the same bytes on every platform (Linux here; macOS and Windows when CI runs there)
    std::vector<double> x;
    for (auto v : svtest::editor::integerSignal ("lcg", 40000, 1, 77)) x.push_back (v / 32768.0);
    for (const double ratio : { 0.8, 1.25 })
        for (const auto tail : { SliceTail::gap, SliceTail::repeat })
        {
            Planar out;
            REQUIRE (applySliceFit ({ 44100, 40000, ratio, { 0, 5000, 9999, 20001, 20400, 31000 }, tail }, { x }, out).ok());
            all.update (out[0].data(), out[0].size() * sizeof (double));
        }
    const auto digest = all.digest();
    CHECK (sv::toHex (digest.data(), digest.size()) == "4ebbff001c99a9f734d14255beedcd3ec0f983775bb489ef4a5bd79f42e1ffdc");
}

TEST_CASE ("slicefit B8: 100 random marker sets: positions in order, nothing read outside the region or outside the slice", "[editor][slicefit]")
{
    svtest::breaks::Rng rng (90210);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::int64_t refused = 0, turns = 0;
    for (int set = 0; set < 100; ++set)
    {
        const std::int64_t rates[] = { 8000, 44100, 48000, 96000 };
        SliceFitRequest q;
        q.sampleRate = rates[set % 4];
        q.frames = 2000 + (std::int64_t) (rng.uniform() * 120000);
        q.ratio = 0.5 + 1.5 * rng.uniform();
        q.tail = set % 2 ? SliceTail::repeat : SliceTail::gap;
        q.starts = { 0 };
        const auto count = 1 + (int) (rng.uniform() * 60);
        for (int i = 0; i < count; ++i) q.starts.push_back (1 + (std::int64_t) (rng.uniform() * (double) (q.frames - 1)));
        std::sort (q.starts.begin(), q.starts.end());
        q.starts.erase (std::unique (q.starts.begin(), q.starts.end()), q.starts.end());
        INFO ("set " << set);
        const auto in = noise (q.frames, 1, 1000 + (std::uint64_t) set);
        Planar out { { 42.0 } };
        const auto done = applySliceFit (q, in, out);
        if (! done) { ++refused; CHECK (done.error().code == "slices_too_close"); CHECK (out == Planar { { 42.0 } }); continue; }
        const auto plan = planSliceFit (q);
        std::int64_t at = 0;
        for (const auto& c : plan->slices) { CHECK (c.output == at); at += c.slot; CHECK (c.sounding <= c.slot); }
        CHECK (at == plan->outputFrames);
        turns += check (q, in, out).turns;
        // only slice i keeps its sound, everything else is NaN: a frame read outside the slice shows in its slot
        for (std::size_t i = 0; i < plan->slices.size(); ++i)
        {
            const auto& c = plan->slices[i];
            Planar one { std::vector<double> ((std::size_t) q.frames, nan) }, result;
            std::copy_n (in[0].begin() + c.source, c.material, one[0].begin() + c.source);
            REQUIRE (applySliceFit (q, one, result).ok());
            CHECK (std::memcmp (result[0].data() + c.output, out[0].data() + c.output, (std::size_t) c.slot * sizeof (double)) == 0);
        }
    }
    std::printf ("slicefit: 100 random marker sets, %lld refused as too close, %lld turning points\n", (long long) refused, (long long) turns);
    CHECK (refused < 60);
}

TEST_CASE ("slicefit: a steady level makes no step at a turn, and no tail turns inside the last fade", "[editor][slicefit]")
{
    // a constant has no step of its own, so any change of level at a turning frame would show
    Planar flat { std::vector<double> (40000, 0.7) };
    std::int64_t turns = 0;
    for (std::int64_t frames = 24000; frames <= 24000 + 2 * 2204; frames += 7)
    {
        flat[0].assign ((std::size_t) frames, 0.7);
        SliceFitRequest q { 44100, frames, 1.9, { 0, 12000 }, SliceTail::repeat };
        Planar out;
        REQUIRE (applySliceFit (q, flat, out).ok());
        turns += check (q, flat, out).turns;
    }
    CHECK (turns > 1000);
}

TEST_CASE ("slicefit: the shortest slices", "[editor][slicefit]")
{
    // 2 frames in, 2 out at least; the first frame of a slice always survives
    const Planar in { { 0.5, 0.4, 0.3, 0.2, 0.1, 0.6 } };
    Planar out;
    REQUIRE (applySliceFit ({ 44100, 6, 1.5, { 0, 2, 4 }, SliceTail::repeat }, in, out).ok());
    CHECK (out == Planar { { 0.5, 0.0, 0.0, 0.3, 0.0, 0.0, 0.1, 0.0, 0.0 } });
    REQUIRE (applySliceFit ({ 44100, 6, 0.67, { 0, 3 }, SliceTail::gap }, in, out).ok());
    CHECK (out == Planar { { 0.5, 0.0, 0.2, 0.0 } });
}

TEST_CASE ("slicefit: refusals name the reason and leave the output as it was", "[editor][slicefit]")
{
    const auto in = noise (1000, 2, 5);
    const Planar before { { 1.0, 2.0 } };
    auto code = [&] (SliceFitRequest q, const Planar& x) { Planar out = before; const auto r = applySliceFit (q, x, out); CHECK (out == before); return r.ok() ? std::string() : r.error().code; };
    using V = std::vector<std::int64_t>;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK (code ({ 44100, 1000, 0.8, {}, {} }, in) == "slices_none");
    CHECK (code ({ 44100, 1000, 0.8, { 0 }, {} }, in) == "slices_none");
    CHECK (code ({ 44100, 1000, 1.0, { 0 }, {} }, in) == "slices_none");
    CHECK (code ({ 44100, 1000, 0.8, { 1, 500 }, {} }, in) == "slices_start");
    CHECK (code ({ 44100, 1000, 0.8, { 0, 500, 500 }, {} }, in) == "slices_order");
    CHECK (code ({ 44100, 1000, 0.8, { 0, 500, 400 }, {} }, in) == "slices_order");
    CHECK (code ({ 44100, 1000, 0.8, { 0, 1000 }, {} }, in) == "slices_outside");
    CHECK (code ({ 44100, 1000, 0.8, { 0, -5 }, {} }, in) == "slices_outside");
    CHECK (code ({ 44100, 1000, 0.4999, { 0, 500 }, {} }, in) == "slices_ratio");
    CHECK (code ({ 44100, 1000, 2.0001, { 0, 500 }, {} }, in) == "slices_ratio");
    CHECK (code ({ 44100, 1000, nan, { 0, 500 }, {} }, in) == "slices_ratio");
    CHECK (code ({ 44100, 1000, 0.5, { 0, 500, 501 }, {} }, in) == "slices_too_close");     // one frame of material
    CHECK (code ({ 44100, 1000, 0.5, { 0, 500, 502 }, {} }, in) == "slices_too_close");     // one frame at the new tempo
    CHECK (code ({ 44100, 1000, 1.5, { 0, 999 }, {} }, in) == "slices_too_close");          // the last slice too
    CHECK (code ({ 999, 1000, 0.8, { 0, 500 }, {} }, in) == "slices_format");
    CHECK (code ({ 44100, 0, 0.8, { 0, 500 }, {} }, in) == "slices_format");
    CHECK (code ({ 44100, 1000, 0.8, { 0, 500 }, {} }, {}) == "slices_format");
    CHECK (code ({ 44100, 1000, 0.8, { 0, 500 }, {} }, { in[0], std::vector<double> (999) }) == "slices_format");
    V many;
    for (int i = 0; i < 4097; ++i) many.push_back (i * 10);
    const auto big = noise (50000, 1, 6);
    CHECK (code ({ 44100, 50000, 0.8, many, {} }, big) == "slices_too_many");
    many.pop_back();
    Planar out;
    CHECK (applySliceFit ({ 44100, 50000, 0.8, many, {} }, big, out).ok());
    CHECK (applySliceFit ({ 44100, 1000, 0.5, { 0, 500 }, {} }, in, out).ok());
    CHECK (applySliceFit ({ 44100, 1000, 2.0, { 0, 500 }, {} }, in, out).ok());

    // cancelled in the second channel: still nothing written
    struct Poll { int left; } poll { 1 };
    out = before;
    const auto r = applySliceFit ({ 44100, 1000, 0.8, { 0, 500 }, {} }, in, out, [] (const void* p) { return const_cast<Poll*> (static_cast<const Poll*> (p))->left-- <= 0; }, &poll);
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == "cancelled");
    CHECK (out == before);
}

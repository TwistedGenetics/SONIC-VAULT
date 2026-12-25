// Renderer 0.2.0 stages: repitch (r8brain), baked loop crossfade (ported from Paula's Revenge) and
// TPDF dither, each against analytic expectations, plus determinism.
#include "EditorTestSupport.h"
#include "sv/dsp/LoopCrossfade.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Encode.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <thread>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

constexpr double pi = 3.14159265358979323846;

SourcePcm sinePcm (double hz, double amplitude, std::int64_t frames, int rate, int channels = 2)
{
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    for (int c = 0; c < channels; ++c)
        for (std::int64_t n = 0; n < frames; ++n)
            p.channels[(std::size_t) c][(std::size_t) n] = (float) (amplitude * std::sin (2 * pi * hz * (double) n / rate + 0.3 * c));
    return p;
}

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

// Frequency from rising zero crossings (linear interpolation between samples), over [from, to).
double measureHz (const std::vector<double>& x, double rate, std::size_t from, std::size_t to)
{
    double first = -1, last = -1;
    int count = 0;
    for (std::size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            const double t = (double) (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0) first = t;
            last = t;
            ++count;
        }
    return count > 1 ? (count - 1) * rate / (last - first) : 0;
}

double rms (const std::vector<double>& x, std::size_t from, std::size_t to)
{
    double s = 0;
    for (std::size_t i = from; i < to; ++i) s += x[i] * x[i];
    return std::sqrt (s / (double) (to - from));
}

} // namespace

TEST_CASE ("repitch: frequency scales by 2^(st/12), length by its inverse, level is kept", "[editor][render][repitch]")
{
    struct Case { double hz; int semitones; double cents; };
    for (const Case c : { Case { 441, 12, 0 }, Case { 441, -7, 0 }, Case { 300, 5, 37 }, Case { 1000, 0, 25 }, Case { 1000, -24, 0 }, Case { 220, 19, -50 } })
    {
        INFO (c.semitones << " st " << c.cents << " ct from " << c.hz << " Hz");
        const auto p = sinePcm (c.hz, 0.5, 44100, 44100);
        auto r = recipeFor (p);
        r.pitch.transposeSemitones = c.semitones;
        r.pitch.fineCents = c.cents;
        const auto out = renderAudio (p, r);
        REQUIRE (out.ok());
        const double rho = std::pow (2.0, (c.semitones + c.cents / 100.0) / 12.0);
        const auto& y = out.value().channels[0];
        CHECK ((double) y.size() == std::nearbyint (44100.0 / rho));
        CHECK (std::abs (pitchRatio (r) - rho) <= 4e-16 * rho);
        // the middle 80 %, away from the edges' filter transients
        const auto a = y.size() / 10, b = y.size() - y.size() / 10;
        const double hz = measureHz (y, 44100, a, b);
        CHECK (std::abs (hz / (c.hz * rho) - 1) < 2e-5);                       // < 0.04 cents
        CHECK (std::abs (20 * std::log10 (rms (y, a, b) / (0.5 / std::sqrt (2.0)))) < 0.01);   // dB
        CHECK (out.value().methods.front() == std::string (repitchResampler));
    }
}

TEST_CASE ("repitch: content pushed above Nyquist is removed, not folded back", "[editor][render][repitch]")
{
    const auto p = sinePcm (15000, 0.5, 44100, 44100, 1);
    auto r = recipeFor (p);
    r.pitch.transposeSemitones = 12;                     // 30 kHz at 44.1 kHz
    const auto out = renderAudio (p, r);
    REQUIRE (out.ok());
    const auto& y = out.value().channels[0];
    const double level = rms (y, y.size() / 10, y.size() - y.size() / 10);
    INFO ("residual " << 20 * std::log10 (level + 1e-300) << " dBFS");
    CHECK (level < 1e-5);                                // below -100 dBFS (an alias would be a 14.1 kHz tone at -9 dBFS)
}

TEST_CASE ("repitch: markers and loops map through region, reverse and pitch; renders are deterministic", "[editor][render][repitch][determinism]")
{
    const auto p = sinePcm (330, 0.5, 44100, 44100);
    auto r = recipeFor (p);
    r.pitch.transposeSemitones = 12;
    r.loop = { true, 11025, 33075, rc::LoopMode::forward, 0, rc::Curve::linear };
    const auto out = renderAudio (p, r);
    REQUIRE (out.ok());
    CHECK (out.value().frames() == 22050);
    CHECK (out.value().loop == std::make_pair<std::int64_t, std::int64_t> (5512, 16538));   // 5512.5 and 16537.5, half to even
    r.region = { 1000, 41000, true, false };
    CHECK (sourceToOutputBoundary (r, 41000) == 0);
    CHECK (sourceToOutputBoundary (r, 1000) == 20000);
    CHECK (outputToSourceBoundary (r, 20000) == 1000);
    CHECK (outputFrames (r) == 20000);
    // byte-identical across repeated and concurrent renders (same build and platform; r8brain designs its
    // filters with the C library's maths, so other platforms are compared in CI, not assumed)
    svtest::TempDir tmp;
    const MemoryPcmSource src (p);
    std::string hashes[4];
    for (int i = 0; i < 2; ++i) { FileRenderer f; CancelToken c; auto x = f.render (src, r, {}, tmp.path, c); REQUIRE (x.ok()); hashes[i] = x.value().outputSha256; }
    std::thread t0 ([&] { FileRenderer f; CancelToken c; auto x = f.render (src, r, {}, tmp.path, c); if (x) hashes[2] = x.value().outputSha256; });
    std::thread t1 ([&] { FileRenderer f; CancelToken c; auto x = f.render (src, r, {}, tmp.path, c); if (x) hashes[3] = x.value().outputSha256; });
    t0.join(); t1.join();
    CHECK (hashes[0] == hashes[1]);
    CHECK (hashes[2] == hashes[0]);
    CHECK (hashes[3] == hashes[0]);
    WARN ("repitch render SHA-256 on this build: " << hashes[0]);   // compared across compilers by hand, recorded in the report
}

TEST_CASE ("loop crossfade: the port matches Paula's Revenge's formula and the curves are as defined", "[editor][render][loop]")
{
    // Paula's Revenge prv::crossfadeLoop (SampleTools.cpp, e9348ec), transcribed as the reference on int16
    auto paula = [] (std::vector<std::int16_t> d, int ls, int le, int fade)
    {
        auto clip16 = [] (double v) { return (std::int16_t) std::clamp ((int) std::lround (v), -32768, 32767); };
        for (int k = 0; k < fade; ++k)
        {
            const double t = (k + 1) / (double) fade;
            const int dst = le - fade + k, src = ls - fade + k;
            d[(std::size_t) dst] = clip16 (d[(std::size_t) dst] * (1.0 - t) + d[(std::size_t) src] * t);
        }
        return d;
    };
    const auto ints = svtest::editor::integerSignal ("lcg", 8000, 1, 3);
    std::vector<double> x (ints.begin(), ints.end());
    const int ls = 1500, le = 6100, fade = 700;
    auto linear = x;
    REQUIRE (sv::dsp::applyLoopCrossfade (linear.data(), 8000, ls, le, fade, sv::dsp::FadeCurve::linear));
    const auto ref = paula (ints, ls, le, fade);
    for (int i = 0; i < 8000; ++i) REQUIRE (std::lround (linear[(std::size_t) i]) == ref[(std::size_t) i]);
    // outside the fade nothing changes; the last frame before the loop end is the frame before the loop start
    for (int i = 0; i < le - fade; ++i) REQUIRE (linear[(std::size_t) i] == x[(std::size_t) i]);
    for (int i = le; i < 8000; ++i) REQUIRE (linear[(std::size_t) i] == x[(std::size_t) i]);
    CHECK (linear[(std::size_t) le - 1] == x[(std::size_t) ls - 1]);
    // equal power: cos / sin weights
    auto power = x;
    REQUIRE (sv::dsp::applyLoopCrossfade (power.data(), 8000, ls, le, fade, sv::dsp::FadeCurve::equalPower));
    for (int k = 0; k < fade; ++k)
    {
        const double t = (k + 1) / (double) fade;
        const double want = x[(std::size_t) (le - fade + k)] * std::cos (pi / 2 * t) + x[(std::size_t) (ls - fade + k)] * std::sin (pi / 2 * t);
        REQUIRE (std::abs (power[(std::size_t) (le - fade + k)] - want) <= 1e-15 * 65536);
    }
    // no room: refused, nothing changed
    auto untouched = x;
    CHECK_FALSE (sv::dsp::applyLoopCrossfade (untouched.data(), 8000, 600, 6100, 700, sv::dsp::FadeCurve::linear));
    CHECK_FALSE (sv::dsp::applyLoopCrossfade (untouched.data(), 8000, 1500, 2700, 700, sv::dsp::FadeCurve::linear));
    CHECK (untouched == x);
}

TEST_CASE ("loop crossfade in the renderer: applied at the mapped loop, after reverse and repitch", "[editor][render][loop]")
{
    const auto p = sinePcm (437, 0.5, 30000, 44100);
    for (bool reverse : { false, true })
        for (int semitones : { 0, 7 })
        {
            INFO ("reverse " << reverse << ", " << semitones << " st");
            auto r = recipeFor (p);
            r.region.reverse = reverse;
            r.pitch.transposeSemitones = semitones;
            r.loop = { true, 9000, 21000, rc::LoopMode::forward, 0, rc::Curve::equalPower };
            const auto plain = renderAudio (p, r);
            REQUIRE (plain.ok());
            r.loop.crossfadeFrames = 2000;
            const auto faded = renderAudio (p, r);
            REQUIRE (faded.ok());
            const auto [a, b] = *faded.value().loop;
            const auto xf = semitones ? (std::int64_t) std::nearbyint (2000 / std::pow (2.0, semitones / 12.0)) : 2000;
            for (std::size_t c = 0; c < 2; ++c)
            {
                auto want = plain.value().channels[c];
                REQUIRE (sv::dsp::applyLoopCrossfade (want.data(), (std::int64_t) want.size(), a, b, xf, sv::dsp::FadeCurve::equalPower));
                CHECK (faded.value().channels[c] == want);
            }
        }
}

TEST_CASE ("TPDF dither: error mean 0, variance 1/4 LSB^2, input-independent; deterministic from the render key", "[editor][render][dither]")
{
    auto stats = [] (double lsbValue, bool dither, std::uint64_t seed, double& mean, double& var, double& maxAbs)
    {
        RenderedAudio a;
        a.sampleRate = 44100;
        a.channels.assign (2, std::vector<double> (200000, lsbValue / 32768.0));
        ResolvedSettings s { 44100, 16, false, 2, dither ? "tpdf" : "none" };
        const auto bytes = encodeWav (a, s, nullptr, seed);
        double sum = 0, sum2 = 0;
        maxAbs = 0;
        const std::size_t n = (bytes.size() - 44) / 2;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto q = (std::int16_t) (bytes[44 + 2 * i] | (bytes[45 + 2 * i] << 8));
            const double e = q - lsbValue;
            sum += e; sum2 += e * e;
            maxAbs = std::max (maxAbs, std::abs (e));
        }
        mean = sum / (double) n;
        var = sum2 / (double) n - mean * mean;
        return bytes;
    };
    double mean, var, maxAbs;
    for (double v : { 0.0, 0.3, 0.5, -0.77, 1000.25 })
    {
        INFO ("input " << v << " LSB");
        stats (v, true, 12345, mean, var, maxAbs);
        CHECK (std::abs (mean) < 0.005);          // 400,000 samples: standard error 0.0008
        CHECK (std::abs (var - 0.25) < 0.01);
        CHECK (maxAbs <= 1.5);
    }
    stats (0.3, false, 0, mean, var, maxAbs);
    CHECK (std::abs (mean + 0.3) < 1e-9);        // without dither 0.3 LSB rounds to 0 every time
    CHECK (var < 1e-9);
    const auto a = stats (0.3, true, 1, mean, var, maxAbs), b = stats (0.3, true, 1, mean, var, maxAbs), c = stats (0.3, true, 2, mean, var, maxAbs);
    CHECK (a == b);
    CHECK (a != c);
    // the seed follows the render key, not the renderer version
    const RenderKey k1 { "s", "r1", "x", "0.2.0" }, k2 { "s", "r2", "x", "0.2.0" }, k3 { "s", "r1", "x", "9.9.9" };
    CHECK (ditherSeed (k1) != ditherSeed (k2));
    CHECK (ditherSeed (k1) == ditherSeed (k3));
    // through the file renderer: dithered renders repeat exactly and have their own key
    svtest::TempDir tmp;
    const auto p = sinePcm (100, 0.001, 20000, 44100);   // -60 dBFS: where dither matters
    const MemoryPcmSource src (p);
    const auto r = recipeFor (p);
    RenderSettings s;
    s.bitDepth = 16;
    s.ditherMode = "tpdf";
    FileRenderer f;
    CancelToken cancel;
    const auto d1 = f.render (src, r, s, tmp.path, cancel), d2 = f.render (src, r, s, tmp.path, cancel);
    s.ditherMode = "none";
    const auto plain = f.render (src, r, s, tmp.path, cancel);
    REQUIRE ((d1.ok() && d2.ok() && plain.ok()));
    CHECK (d1.value().outputSha256 == d2.value().outputSha256);
    CHECK (d1.value().outputSha256 != plain.value().outputSha256);
    CHECK (sv::contracts::renderKeyDigest (d1.value().key) != sv::contracts::renderKeyDigest (plain.value().key));
}

TEST_CASE ("proposed DC removal and channel modes: refused by default (channel modes unless channelsByDefault), exact to their definitions when enabled", "[editor][render][proposed]")
{
    SourcePcm p;
    p.sampleRate = 44100;
    p.channels.assign (2, std::vector<float> (10000));
    for (int n = 0; n < 10000; ++n)
    {
        p.channels[0][(std::size_t) n] = (float) (0.25 + 0.5 * std::sin (2 * pi * 123.4 * n / 44100));
        p.channels[1][(std::size_t) n] = (float) (-0.1 + 0.3 * std::sin (2 * pi * 777.0 * n / 44100 + 1.0));
    }
    const auto base = recipeFor (p);
    auto withMode = [&] (rc::ChannelMode m) { auto r = base; r.channels.mode = m; return r; };
    // default: refused
    auto dc = base;
    dc.region.dcRemove = true;
    CHECK (renderAudio (p, dc).error().code == "unsupported_stage");
    {
        // tg.channels/1 renders by default only if channelsByDefault (DSP-SPECIFICATIONS 2.1; held)
        const auto byDefault = renderAudio (p, withMode (rc::ChannelMode::mid));
        CHECK (byDefault.ok() == channelsByDefault);
        if (! byDefault.ok()) CHECK (byDefault.error().code == "unsupported_stage");
    }
    RenderOptions on;
    on.enableProposedMethods = true;
    // DC removal (spec §1): zero mean, waveform shape unchanged
    {
        const auto out = renderAudio (p, dc, on);
        REQUIRE (out.ok());
        for (int c = 0; c < 2; ++c)
        {
            const auto& y = out.value().channels[(std::size_t) c];
            double mean = 0;
            for (double v : y) mean += v;
            CHECK (std::abs (mean / (double) y.size()) < 1e-15);
            for (std::size_t n = 0; n < y.size(); n += 97)
                REQUIRE (std::abs ((y[n] - y[0]) - ((double) p.channels[(std::size_t) c][n] - (double) p.channels[(std::size_t) c][0])) < 1e-15);
        }
    }
    // channel modes (spec §2), bit for bit
    const auto& L = p.channels[0];
    const auto& R = p.channels[1];
    auto render = [&] (const rc::Recipe& r) { auto o = renderAudio (p, r, on); REQUIRE (o.ok()); return o.value().channels; };
    const auto mid = render (withMode (rc::ChannelMode::mid)), side = render (withMode (rc::ChannelMode::side));
    const auto mono = render (withMode (rc::ChannelMode::monoSum)), left = render (withMode (rc::ChannelMode::left));
    const auto right = render (withMode (rc::ChannelMode::right)), swapped = render (withMode (rc::ChannelMode::swap));
    REQUIRE ((mid.size() == 1 && side.size() == 1 && mono.size() == 1 && left.size() == 1 && swapped.size() == 2));
    for (std::size_t n = 0; n < L.size(); ++n)
    {
        REQUIRE (mid[0][n] == ((double) L[n] + (double) R[n]) / 2.0);
        REQUIRE (side[0][n] == ((double) L[n] - (double) R[n]) / 2.0);
        REQUIRE (mid[0][n] + side[0][n] == (double) L[n]);
        REQUIRE (mid[0][n] - side[0][n] == (double) R[n]);
        REQUIRE (mono[0][n] == mid[0][n]);
        REQUIRE ((left[0][n] == (double) L[n] && right[0][n] == (double) R[n]));
        REQUIRE ((swapped[0][n] == (double) R[n] && swapped[1][n] == (double) L[n]));
    }
    auto flipped = base;
    flipped.channels.invertPolarity = std::vector<bool> { false, true };
    const auto fl = render (flipped);
    for (std::size_t n = 0; n < L.size(); n += 13) REQUIRE ((fl[0][n] == (double) L[n] && fl[1][n] == -(double) R[n]));
    // modes that do not apply are refused
    CHECK (renderAudio (p, withMode (rc::ChannelMode::monoToStereo), on).error().code == "channel_mode_mismatch");
    auto tooMany = withMode (rc::ChannelMode::mid);
    tooMany.channels.invertPolarity = std::vector<bool> { true, true };
    CHECK (renderAudio (p, tooMany, on).error().code == "polarity_mismatch");
    SourcePcm m1;
    m1.sampleRate = 44100;
    m1.channels = { L };
    auto toStereo = recipeFor (m1);
    toStereo.channels.mode = rc::ChannelMode::monoToStereo;
    const auto st = renderAudio (m1, toStereo, on);
    REQUIRE (st.ok());
    CHECK ((st.value().channels.size() == 2 && st.value().channels[0] == st.value().channels[1]));
    toStereo.channels.mode = rc::ChannelMode::swap;
    CHECK (renderAudio (m1, toStereo, on).error().code == "channel_mode_mismatch");
}

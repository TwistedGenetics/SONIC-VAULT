// Round 4 engineering answers Q1 (clipping) and Q2 (DC offset): signals with known answers.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/analysis/Features.h"
#include <algorithm>
#include <atomic>
#include <thread>
#include <tuple>

using namespace svtest;
using Catch::Matchers::WithinAbs;
namespace an = sv::analysis;

namespace {
std::vector<float> quantise (std::vector<float> x, int bits)
{
    const double scale = std::ldexp (1.0, bits - 1);
    for (auto& v : x) v = (float) (std::clamp ((double) std::lround ((double) v * scale), -scale, scale - 1.0) / scale);
    return x;
}
an::Features measure (const std::vector<float>& x, int rate, int channels, an::SourceFormat f)
{
    an::Analyser a (rate, channels, f);
    a.add (x.data(), (std::int64_t) x.size() / channels);
    return a.finish();
}
std::vector<float> clipped (std::vector<float> x, float limit = 1.0f)
{
    for (auto& v : x) v = std::clamp (v, -limit, limit);
    return x;
}
std::vector<float> interleave (const std::vector<float>& l, const std::vector<float>& r)
{
    std::vector<float> o (l.size() * 2);
    for (std::size_t i = 0; i < l.size(); ++i) { o[2 * i] = l[i]; o[2 * i + 1] = r[i]; }
    return o;
}
/** An 808-style kick: a decaying low sine with a fast pitch drop, starting at phase 0. */
std::vector<float> kick (double gain, double seconds, int rate)
{
    std::vector<float> x ((std::size_t) (seconds * rate));
    double phase = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate;
        const double hz = 50 + 120 * std::exp (-t / 0.02);
        phase += 2 * pi * hz / rate;
        x[i] = (float) (gain * std::exp (-t / 0.12) * std::sin (phase));
    }
    return x;
}
} // namespace

TEST_CASE ("Clipping plateaus are same-polarity flat tops, not threshold crossings (round 4, Q1)", "[analysis][clipping][round4]")
{
    for (int rate : { 44100, 48000, 96000 })
        for (int bits : { 16, 24, 0 })                 // 0 = 32-bit float
        {
            INFO ("rate " << rate << ", " << (bits ? std::to_string (bits) + "-bit" : std::string ("float")));
            const an::SourceFormat fmt { bits, bits == 0, false };
            auto q = [&] (std::vector<float> x) { return bits ? quantise (std::move (x), bits) : x; };

            // Alternating full-scale samples: opposite polarities never join one plateau.
            {
                std::vector<float> x ((std::size_t) rate / 10);
                for (std::size_t i = 0; i < x.size(); ++i) x[i] = (i & 1) ? -1.0f : 1.0f;
                const auto f = measure (q (x), rate, 1, fmt);
                CHECK (f.hardClipEvents == 0);
                CHECK (f.maxFullScaleRun == 1);
                CHECK (f.clipStatus == "full_scale_peak");
            }
            // A normalised sub (40 Hz scaled so its largest sample is full scale): crests touch full
            // scale smoothly.
            {
                auto x = sine (40, 1.0, 1.0, rate);
                float m = 0; for (float v : x) m = std::max (m, std::abs (v));
                for (auto& v : x) v /= m;
                const auto f = measure (q (x), rate, 1, fmt);
                CHECK (f.hardClipEvents == 0);
                CHECK (f.clipStatus == "full_scale_peak");
            }
            // A sine driven 3x into full scale: two flat tops per cycle, ~78 % of samples flat, each
            // plateau ~3.9 ms at 100 Hz (asin bound: 1 - 2/pi * asin(1/3) of every half-cycle).
            {
                const auto f = measure (q (clipped (sine (100, 3.0, 1.0, rate))), rate, 1, fmt);
                CHECK (f.clipStatus == "suspected_hard_clipping");
                CHECK (f.hardClipEvents >= 198);
                CHECK (f.hardClipEvents <= 201);
                CHECK_THAT (f.clipEventDensity, WithinAbs (200.0, 2.0));
                CHECK_THAT (f.clipAffectedPercent, WithinAbs (100.0 * (1.0 - 2.0 / pi * std::asin (1.0 / 3.0)), 1.0));
                CHECK_THAT (f.clipLongestMs, WithinAbs (5.0 * (1.0 - 2.0 / pi * std::asin (1.0 / 3.0)), 0.1));
            }
            // A full-scale square wave is indistinguishable from clipping: reported as suspected
            // (a heuristic), never as definite.
            {
                std::vector<float> x ((std::size_t) rate);
                for (std::size_t i = 0; i < x.size(); ++i) x[i] = (i / (std::size_t) (rate / 200)) % 2 ? -1.0f : 1.0f;
                const auto f = measure (q (x), rate, 1, fmt);
                CHECK (f.clipStatus == "suspected_hard_clipping");
                CHECK (f.hardClipEvents >= 3);
            }
            // Intentional soft saturation that stays below full scale: not clipping.
            {
                auto x = sine (100, 1.0, 1.0, rate);
                for (auto& v : x) v = (float) (0.97 * std::tanh (4.0 * v));
                const auto f = measure (q (x), rate, 1, fmt);
                CHECK (f.hardClipEvents == 0);
                CHECK (f.clipStatus != "suspected_hard_clipping");
            }
        }
}

TEST_CASE ("Clipped transients are measured per channel; float overs and lossy sources are not called clipping (round 4, Q1)", "[analysis][clipping][round4]")
{
    const int rate = 48000;
    const an::SourceFormat pcm24 { 24, false, false };
    // A kick driven 4x into the limit on the left channel only.
    const auto left = quantise (clipped (kick (4.0, 0.5, rate)), 24);
    const auto right = quantise (kick (0.5, 0.5, rate), 24);
    const auto f = measure (interleave (left, right), rate, 2, pcm24);
    REQUIRE (f.channels.size() == 2);
    CHECK (f.channels[0].clipEvents >= 3);
    CHECK (f.channels[1].clipEvents == 0);
    CHECK (f.channels[1].fullScaleSamples == 0);
    CHECK (f.clipStatus == "suspected_hard_clipping");
    CHECK (f.channels[0].peak > f.channels[1].peak);
    REQUIRE (f.channels[0].truePeakDbtp);
    CHECK (f.truePeakDbtp);

    // A float file with samples above 1.0 is not clipped in the file (it would be in fixed point).
    CHECK (measure (sine (200, 1.5, 0.5, rate), rate, 1, { 32, true, false }).clipStatus == "over_full_scale_float");
    // Lossy sources reaching full scale cannot establish clipping.
    CHECK (measure (clipped (sine (200, 3.0, 0.5, rate)), rate, 1, { 0, false, true }).clipStatus == "inconclusive");
    // A float crest just over the threshold but never flat is a threshold crossing, not a plateau.
    {
        auto x = sine (40, 0.99999, 1.0, rate);
        const auto g = measure (x, rate, 1, { 32, true, false });
        CHECK (g.hardClipEvents == 0);
    }
}

TEST_CASE ("DC offset: per channel, quiet passages, and short low sounds not mistaken for offset (round 4, Q2)", "[analysis][dc][round4]")
{
    const int rate = 48000;
    const an::DcThresholds t;   // 0.001 / 0.005 / 0.010 / 0.020, provisional

    // A steady 100 Hz tone with 0.02 offset: measured over many whole cycles.
    {
        const auto f = measure (sine (100, 0.5, 2.0, rate, 1, 0.02), rate, 1, {});
        CHECK_THAT (f.dcOffset, WithinAbs (0.02, 0.0005));
        CHECK (f.dcMethod == "whole_file");
        CHECK (an::dcLevel (f.dcOffset, f.dcUncertainty, t) >= an::DcLevel::warning);
    }
    // Offset in near-silent passages is measured there (it persists in silence).
    {
        auto x = silence (0.5, rate);
        for (auto& v : x) v = 0.006f;
        auto burst = sine (440, 0.5, 0.2, rate, 1, 0.006);
        append (x, burst);
        const auto f = measure (x, rate, 1, {});
        CHECK (f.dcMethod == "quiet_passages");
        CHECK_THAT (f.dcOffset, WithinAbs (0.006, 0.0002));
        CHECK (an::dcLevel (f.dcOffset, f.dcUncertainty, t) == an::DcLevel::potential);
    }
    // A short 808 kick (decaying, starting at phase 0) has an asymmetric mean but no offset: the
    // incomplete-cycle bound keeps it below "potential".
    {
        const auto x = kick (0.9, 0.4, rate);
        const auto f = measure (x, rate, 1, {});
        double mean = 0; for (float v : x) mean += v; mean /= (double) x.size();
        CHECK (std::abs (mean) > 0.002);                                  // the naive mean would say "offset"
        CHECK (an::dcLevel (f.dcOffset, f.dcUncertainty, t) < an::DcLevel::potential);
    }
    // Half a cycle of 30 Hz (an incomplete low-frequency cycle): the mean is large, the bound larger.
    {
        const auto f = measure (sine (30, 0.8, 1.0 / 60.0, rate), rate, 1, {});
        CHECK (std::abs (f.dcOffset) > 0.1);
        CHECK (an::dcLevel (f.dcOffset, f.dcUncertainty, t) == an::DcLevel::none);
    }
    // Each channel independently: offset on the right only.
    {
        const auto f = measure (interleave (sine (200, 0.4, 1.0, rate), sine (200, 0.4, 1.0, rate, 1, 0.012)), rate, 2, {});
        REQUIRE (f.channels.size() == 2);
        CHECK_THAT (f.channels[0].dc, WithinAbs (0.0, 0.0005));
        CHECK_THAT (f.channels[1].dc, WithinAbs (0.012, 0.0005));
        CHECK_THAT (f.dcOffset, WithinAbs (0.012, 0.0005));               // the channel with the larger lower bound
        CHECK (an::dcLevel (f.channels[1].dc, f.channels[1].dcUncertainty, t) == an::DcLevel::warning);
    }
    // Thresholds are configurable.
    CHECK (an::dcLevel (0.004, 0.0, { 0.001, 0.002, 0.003, 0.010 }) == an::DcLevel::warning);
    CHECK (an::dcLevel (-0.03, 0.0, t) == an::DcLevel::significant);
}

// ---- SV-R31: libebur128 (1.2.6) thread safety -------------------------------------------------------
// ebur128_init rewrites file-scope tables (relative_gate_factor, minus_twenty_decibels,
// histogram_energy_boundaries[0], and in histogram mode the whole histogram tables) on every call,
// while ebur128_add_frames_float, ebur128_loudness_global and ebur128_loudness_range read them. In a
// scan, one worker starting a file initialises while others measure: a data race that
// ThreadSanitizer reports (minimal reproduction: this test under SV_TSAN). The results must also be
// identical whether files are measured one at a time or in parallel.
TEST_CASE ("Loudness, true peak and loudness range are identical measured in parallel and serially (SV-R31)", "[analysis][loudness][threads]")
{
    struct Job { std::vector<float> x; int rate, channels; };
    std::vector<Job> jobs;
    for (int i = 0; i < 24; ++i)
    {
        const int rate = i % 3 == 0 ? 44100 : i % 3 == 1 ? 48000 : 96000, ch = 1 + i % 2;
        const double secs = 0.5 + 0.25 * (i % 7);                 // 0.5 to 2 s; a few over 3 s for the range below
        std::vector<float> x ((std::size_t) (secs * rate) * (std::size_t) ch);
        for (std::size_t n = 0; n < x.size() / (std::size_t) ch; ++n)
            for (int c = 0; c < ch; ++c)
                x[n * (std::size_t) ch + (std::size_t) c] = (float) ((0.1 + 0.03 * i) * std::sin (2 * pi * (60.0 + 37.0 * i + 11.0 * c) * (double) n / rate));
        jobs.push_back ({ std::move (x), rate, ch });
    }
    for (int i = 0; i < 3; ++i)                                       // long enough for a loudness range
    {
        std::vector<float> x ((std::size_t) (4.5 * 48000));
        for (std::size_t n = 0; n < x.size(); ++n) x[n] = (float) ((0.05 + 0.2 * (double) n / (double) x.size()) * std::sin (2 * pi * 220.0 * (double) n / 48000));
        jobs.push_back ({ std::move (x), 48000, 1 });
    }
    auto measure = [] (const Job& j)
    {
        an::Analyser a (j.rate, j.channels, {});
        for (std::size_t from = 0; from < j.x.size(); from += 4096 * (std::size_t) j.channels)
            a.add (j.x.data() + from, (std::int64_t) (std::min<std::size_t> (4096 * (std::size_t) j.channels, j.x.size() - from) / (std::size_t) j.channels));
        const auto f = a.finish();
        return std::tuple { f.loudnessLufs, f.truePeakDbtp, f.loudnessRangeLu };
    };
    std::vector<std::tuple<std::optional<double>, std::optional<double>, std::optional<double>>> serial, parallel (jobs.size());
    for (const auto& j : jobs) serial.push_back (measure (j));
    for (int round = 0; round < 3; ++round)
    {
        std::atomic<std::size_t> next { 0 };
        std::vector<std::thread> pool;
        for (int t = 0; t < 8; ++t)
            pool.emplace_back ([&] { for (std::size_t k; (k = next++) < jobs.size();) parallel[k] = measure (jobs[k]); });
        for (auto& t : pool) t.join();
        for (std::size_t k = 0; k < jobs.size(); ++k)
        {
            INFO ("job " << k << ", round " << round);
            CHECK (parallel[k] == serial[k]);                         // bit-identical, not just close
        }
    }
    CHECK (std::get<2> (serial.back()).has_value());                  // the range was measured
}

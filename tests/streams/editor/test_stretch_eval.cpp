// S-5 harness, exercised end to end on the in-house WSOLA evaluation baseline (not a product choice)
// and on a nearest-frame reference that is exact at ratio 1. The guards are sanity bounds around the
// values measured (docs/research/editor/S5-EVALUATION-PLAN.md §7; the spectral guard's history is
// next to it below), not acceptance
// criteria: S-5 compares candidates, it does not pass or fail them here.
#include "eval/OnsetInstrument.h"
#include "eval/StretchHarness.h"
#include "eval/WsolaBaseline.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

using namespace svtest::eval;

namespace {
// With SV_S5_DUMP=<dir>: the spectral and transient test signals as raw float64 and this test's
// tg.eval.lsd/1 and tg.eval.onset/1 values, for tools/check_lsd.py (SciPy) and tools/check_onsets.py.
void dumpSignals (const StretchReport& r)
{
    const char* dir = std::getenv ("SV_S5_DUMP");
    if (! dir) return;
    std::ostringstream name;
    std::string algorithm = r.algorithm;
    std::replace (algorithm.begin(), algorithm.end(), '/', '-');
    name << algorithm << "_x" << r.ratio;
    auto write = [&] (const std::string& file, const std::vector<double>& y)
    { std::ofstream (std::string (dir) + "/" + file, std::ios::binary).write ((const char*) y.data(), (std::streamsize) (y.size() * sizeof (double))); };
    write ("lsd_in.f64", r.spectralInput);
    write ("lsd_out_" + name.str() + ".f64", r.spectralOutput);
    std::ofstream (std::string (dir) + "/lsd_measures.tsv", std::ios::app) << std::setprecision (17) << "lsd_out_" << name.str() << ".f64\t" << r.spectralDistanceDb << "\t"
                                                                         << r.spectralBandsCompared << "\n";
    write ("onset_out_" + name.str() + ".f64", r.transientOutput);
    std::ostringstream list;
    for (std::size_t i = 0; i < r.onsets.size(); ++i) list << (i ? "," : "") << r.onsets[i];
    std::ofstream (std::string (dir) + "/onset_measures.tsv", std::ios::app) << std::setprecision (17) << "onset_out_" << name.str() << ".f64\t" << r.ratio << "\t"
                                                                           << r.rate << "\t" << list.str() << "\t" << r.onsetRecall << "\t"
                                                                           << r.onsetMedianErrorMs << "\t" << r.onsetP95ErrorMs << "\n";
}
} // namespace

TEST_CASE ("S-5 harness: length, pitch, transients and spectrum measured for a stretcher", "[editor][stretch][s5]")
{
    std::ostringstream table;
    table << std::setprecision (10) << "algorithm ratio | length err | pitch err (ct) | onsets tg.eval.onset/1: detected, recall, median, p95 (ms) | attack in/out (ms) | pre-echo (dB) | LSD tg.eval.lsd/1 (dB)\n";
    auto row = [&] (const StretchReport& r)
    {
        table << r.algorithm << " x" << r.ratio << " | " << r.lengthError << " | " << r.pitchErrorCents << " | " << r.onsetsDetected << ", " << r.onsetRecall << ", "
              << r.onsetMedianErrorMs << ", " << r.onsetP95ErrorMs << " | " << r.attackInMs << " / " << r.attackOutMs << " | " << r.preEchoDb
              << " | " << r.spectralDistanceDb << " (" << r.spectralBandsCompared << " bands)\n";
    };
    NearestFrame nearest;
    const auto ref = evaluate (nearest, 1.0);
    row (ref);
    REQUIRE (ref.processed);
    CHECK (ref.lengthError == 0);
    CHECK (std::abs (ref.pitchErrorCents) < 0.01);
    CHECK (ref.spectralDistanceDb < 0.01);
    CHECK (ref.onsetRecall == 1.0);

    WsolaBaseline wsola;
    CHECK_FALSE (wsola.process ({ 44100, 1, 1.25, 1.5, false, true }, nullptr, 0, nullptr, 0, nullptr));   // time only
    for (double ratio : { 0.5, 0.8, 1.0, 1.25, 2.0 })
    {
        const auto r = evaluate (wsola, ratio);
        row (r);
        INFO ("ratio " << ratio);
        REQUIRE (r.processed);
        CHECK (r.lengthError == 0);
        CHECK (std::abs (r.pitchErrorCents) < 5.0);
        CHECK (r.onsetRecall >= 0.85);
        // tg.eval.lsd/1 (the harness's own instrument, lead decision E-103). The guard is 4.0 dB, its value from
        // the first measurement; it is not raised again (history in S5-EVALUATION-PLAN.md §7: 3.0 dB guess,
        // 4.0 dB, 6.0 dB when the product's spectrum changed, back to 4.0 dB with the independent instrument).
        CHECK (r.spectralDistanceDb < 4.0);
        dumpSignals (r);
    }
    WARN (table.str());
}

// The onset instrument against analytic onsets: decaying cosine bursts whose first sample is their
// largest, so the true onset is that sample and tg.eval.onset/1 must return it exactly.
TEST_CASE ("S-5 onset instrument tg.eval.onset/1: analytic onsets are found to the sample", "[editor][stretch][s5][onset]")
{
    const double pi = 3.14159265358979323846;
    for (int rate : { 44100, 48000 })
    {
        INFO ("rate " << rate);
        auto burst = [&] (std::vector<double>& x, std::int64_t at, double amplitude)
        {
            for (std::int64_t i = 0; i < (std::int64_t) (0.05 * rate) && at + i < (std::int64_t) x.size(); ++i)
                x[(std::size_t) (at + i)] += amplitude * std::cos (2 * pi * 1000.0 * (double) i / rate) * std::exp (-(double) i / (0.01 * rate));
        };
        std::vector<std::int64_t> truth;
        for (int k = 0; k < 8; ++k) truth.push_back (5000 + 9973LL * k + 17);   // not on the hop grid
        const auto length = (std::size_t) (truth.back() + rate / 2);

        // on silence
        std::vector<double> silent (length, 0.0);
        for (auto a : truth) burst (silent, a, 0.7);
        CHECK (svtest::eval::onset::detect (silent, rate) == truth);

        // on a noise floor 40 dB below the bursts: the noise's own level changes are far below 10 dB
        std::vector<double> noisy (length, 0.0);
        std::mt19937 g (5);
        std::uniform_real_distribution<double> u (-0.007, 0.007);
        for (auto& v : noisy) v = u (g);
        for (auto a : truth) burst (noisy, a, 0.7);
        CHECK (svtest::eval::onset::detect (noisy, rate) == truth);

        // level independence: the thresholds are relative
        std::vector<double> quiet = silent;
        for (auto& v : quiet) v *= 0.01;
        CHECK (svtest::eval::onset::detect (quiet, rate) == truth);

        // two rises 20 ms apart give one onset (the first); 40 ms apart give two
        std::vector<double> close (length, 0.0);
        burst (close, 10000, 0.7);
        burst (close, 10000 + (std::int64_t) (0.020 * rate), 0.7);
        CHECK (svtest::eval::onset::detect (close, rate) == std::vector<std::int64_t> { 10000 });
        std::vector<double> apart (length, 0.0);
        burst (apart, 10000, 0.7);
        burst (apart, 10000 + (std::int64_t) (0.040 * rate), 0.7);
        CHECK (svtest::eval::onset::detect (apart, rate) == std::vector<std::int64_t> { 10000, 10000 + (std::int64_t) (0.040 * rate) });

        // a sustained tone fading in by 30 dB over 500 ms rises 0.4 dB per window: no onset
        std::vector<double> fade ((std::size_t) rate);
        for (std::size_t n = 0; n < fade.size(); ++n)
        {
            const double t = (double) n / rate, gainDb = -30.0 + 30.0 * std::min (1.0, t / 0.5);
            fade[n] = std::pow (10.0, gainDb / 20) * 0.5 * std::sin (2 * pi * 440.0 * t);
        }
        CHECK (svtest::eval::onset::detect (fade, rate).empty());

        // the hop: round(1.5 ms)
        CHECK (svtest::eval::onset::hopOf (rate) == (rate == 44100 ? 66 : 72));
    }
}

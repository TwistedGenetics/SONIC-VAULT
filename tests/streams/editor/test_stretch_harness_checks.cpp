// Checks of the S-5 harness's own instruments against analytic fixtures, with no stretcher in the path
// (S5-EVALUATION-PLAN.md §10, targets written first in 6006bb34):
//  (H1) the two T2 instruments (zero crossings, four-parameter fit) on known-frequency sines at 44.1 and 48 kHz;
//  (S1) tg.eval.stereo/1's correlation against cos(phi); (S2) its time difference against known delays.
// These tests do not touch the gating S-5 test (test_stretch_eval.cpp), its thresholds or its verdict.
#include "eval/StereoInstrument.h"
#include "eval/StretchHarness.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr double kPi = 3.14159265358979323846;
}

TEST_CASE ("S-5 harness check (H1): the T2 instruments give a known sine's frequency within 0.01 cents at 44.1 and 48 kHz", "[editor][harness]")
{
    const double semis = std::pow (2.0, 7.0 / 12.0);
    const double freqs[] = { 220.0, 440.0 / semis, 440.0, 440.0 * semis, 880.0, 440.0 * std::pow (2.0, 1.186 / 1200.0), 440.0 * std::pow (2.0, -0.739 / 1200.0) };
    int fixtures = 0;
    for (int rate : { 44100, 48000 })
    {
        double worstZc = 0, worstFit = 0;
        for (double f : freqs)
            for (double r : { 0.5, 0.8, 1.25, 2.0 })
                for (double phi : { 0.0, 0.7, 2.1 })
                {
                    const auto n = (std::size_t) std::nearbyint (2.0 * rate * r);
                    std::vector<double> x (n);
                    for (std::size_t i = 0; i < n; ++i) x[i] = 0.5 * std::sin (2 * kPi * f * (double) i / rate + phi);
                    const double zc = 1200 * std::log2 (svtest::eval::detail::frequency (x, rate) / f);
                    const double fit = 1200 * std::log2 (svtest::sinefit::fitMiddle (x, f, rate).frequency / f);
                    // the fit started from the nominal 440 Hz, as evaluate() starts it, for the two detuned tones
                    const double fitNominal = std::abs (f - 440.0) < 1.0 ? 1200 * std::log2 (svtest::sinefit::fitMiddle (x, 440.0, rate).frequency / f) : fit;
                    INFO (rate << " Hz, f " << f << ", ratio " << r << ", phase " << phi << ": zero crossings " << zc << " cents, fit " << fit << " cents, fit from 440 Hz " << fitNominal);
                    CHECK (std::abs (zc) <= 0.01);
                    CHECK (std::abs (fit) <= 0.01);
                    CHECK (std::abs (fitNominal) <= 0.01);
                    worstZc = std::max (worstZc, std::abs (zc));
                    worstFit = std::max ({ worstFit, std::abs (fit), std::abs (fitNominal) });
                    ++fixtures;
                }
        std::printf ("harness (H1) %d Hz: largest error, zero crossings %.3g cents, four-parameter fit %.3g cents\n", rate, worstZc, worstFit);
    }
    std::printf ("harness (H1): %d fixtures per instrument\n", fixtures);
    CHECK (fixtures == 168);
}

TEST_CASE ("tg.eval.stereo/1 checks (S1, S2): correlation is cos(phi) within 0.001; time difference within 0.005 ms of the delay", "[editor][harness]")
{
    using namespace svtest::eval::stereo;
    double worstCorr = 0, worstDelay = 0;
    for (int rate : { 44100, 48000 })
    {
        // 441 Hz over a whole number of cycles in the middle 80 %: 704 cycles of 88,000 frames, 735 of 100,000
        const std::size_t n = rate == 44100 ? 88000 : 100000;
        for (double phi : { 0.0, kPi / 3, kPi / 2, 2 * kPi / 3, kPi })
        {
            std::vector<double> l (n), r (n);
            for (std::size_t i = 0; i < n; ++i)
            {
                l[i] = std::sin (2 * kPi * 441.0 * (double) i / rate);
                r[i] = std::sin (2 * kPi * 441.0 * (double) i / rate + phi);
            }
            const double c = correlation (l, r);
            INFO (rate << " Hz, phi " << phi << ": correlation " << c);
            CHECK (std::abs (c - std::cos (phi)) <= 0.001);
            worstCorr = std::max (worstCorr, std::abs (c - std::cos (phi)));
        }
        std::vector<double> centres;
        for (double t : clickTimes) centres.push_back (t * rate);
        for (double delay : { 0.0, 0.1, 0.25, 0.5, 1.0 })
        {
            const auto p = clickPair (rate, delay);
            const auto d = timeDifferenceMs (p[0], p[1], rate, centres);
            REQUIRE (d.has_value());
            INFO (rate << " Hz, delay " << delay << " ms: measured " << *d);
            CHECK (std::abs (*d - delay) <= 0.005);
            worstDelay = std::max (worstDelay, std::abs (*d - delay));
        }
        const auto set = stereoSet (rate);
        std::printf ("tg.eval.stereo/1 %d Hz: the stereo set's own correlation %.6f\n", rate, correlation (set[0], set[1]));
        // a silent channel has no time difference (ERROR, never a pass)
        auto silent = clickPair (rate, 0.5);
        std::fill (silent[1].begin(), silent[1].end(), 0.0);
        CHECK_FALSE (timeDifferenceMs (silent[0], silent[1], rate, centres).has_value());
    }
    std::printf ("tg.eval.stereo/1 (S1): largest correlation error %.3g; (S2): largest time-difference error %.3g ms\n", worstCorr, worstDelay);
}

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

// The fit is started at the fixture's own frequency here. evaluate() starts it at the nominal frequency, which is
// the case below.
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
                    INFO (rate << " Hz, f " << f << ", ratio " << r << ", phase " << phi << ": zero crossings " << zc << " cents, fit " << fit << " cents");
                    CHECK (std::abs (zc) <= 0.01);
                    CHECK (std::abs (fit) <= 0.01);
                    worstZc = std::max (worstZc, std::abs (zc));
                    worstFit = std::max (worstFit, std::abs (fit));
                    ++fixtures;
                }
        std::printf ("harness (H1) %d Hz: largest error, zero crossings %.3g cents, four-parameter fit %.3g cents\n", rate, worstZc, worstFit);
    }
    std::printf ("harness (H1): %d fixtures per instrument\n", fixtures);
    CHECK (fixtures == 168);
}

// FINDING (22 December 2026, S5-EVALUATION-PLAN.md §10.3): started at the nominal frequency, as evaluate() and
// evaluateShift() start it, the four-parameter fit (the criterion's T2 instrument, pitchFitCents) does not converge
// when the tone is about a cent away and the record is long. The first run (f4cc4c0c) failed 6 of these fixtures by
// 18 to 199 cents; the zero-crossing instrument, which the gating S-5 test uses, was within 2.1e-05 cents on all.
// This is the regression test for that finding. It is GATING (lead, 22 December 2026): a known defect in an acceptance
// instrument fails the run until it is fixed, so the tree has four intended failures, not three. The instrument
// (SineFit.h) is NOT changed here: its fix (start the fit from the zero-crossing estimate) waits for the independent reviewer.
TEST_CASE ("S-5 harness FINDING (H1): the four-parameter fit started at the nominal 440 Hz, as evaluate() starts it, on tones detuned by +1.186 and -0.739 cents", "[editor][harness]")
{
    int fixtures = 0, wrong = 0;
    double worst = 0;
    for (int rate : { 44100, 48000 })
        for (double cents : { 1.186, -0.739 })
            for (double r : { 0.5, 0.8, 1.25, 2.0 })
                for (double phi : { 0.0, 0.7, 2.1 })
                {
                    const double f = 440.0 * std::pow (2.0, cents / 1200.0);
                    const auto n = (std::size_t) std::nearbyint (2.0 * rate * r);
                    std::vector<double> x (n);
                    for (std::size_t i = 0; i < n; ++i) x[i] = 0.5 * std::sin (2 * kPi * f * (double) i / rate + phi);
                    const double err = 1200 * std::log2 (svtest::sinefit::fitMiddle (x, 440.0, rate).frequency / f);
                    const double zc = 1200 * std::log2 (svtest::eval::detail::frequency (x, rate) / f);
                    const double cyclesOff = std::abs (f - 440.0) * 0.8 * (double) n / rate;   // the start's phase drift over the fitted span
                    ++fixtures;
                    worst = std::max (worst, std::abs (err));
                    if (std::abs (err) > 0.01)
                    {
                        ++wrong;
                        std::printf ("harness FINDING: %d Hz, 440 Hz %+.3f cents, %.2f s, phase %.1f: fit from 440 Hz off by %+.4f cents (zero crossings %+.2g cents; start drifts %.2f cycles over the span)\n",
                                     rate, cents, (double) n / rate, phi, err, zc, cyclesOff);
                    }
                    INFO (rate << " Hz, " << cents << " cents, ratio " << r << ", phase " << phi << ": fit from 440 Hz off by " << err << " cents");
                    CHECK (std::abs (err) <= 0.01);
                    CHECK (std::abs (zc) <= 0.01);
                }
    std::printf ("harness FINDING (H1): the fit started at 440 Hz is wrong at %d of %d detuned fixtures, largest error %.4g cents\n", wrong, fixtures, worst);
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

// (L1), (L2) of S5-EVALUATION-PLAN.md §11 (written first in f65eb584): MEASUREMENTS of where the four-parameter
// fit, started at the nominal frequency, stops converging. They assert only that the zero crossings stay right
// and that the fixture count is as written; the fit's failures are counted and printed, not asserted, because the
// gating regression test for the finding is the case above. SineFit.h is not changed.
namespace {
/** Steps first..last of the (L1) range (0.50 + 0.02 x step cycles; 0 to 25 in all: 3,328 fixtures). Two cases share
 *  them only to stay well inside the test time limit under the sanitizers (454 s of 600 s in CI run 27). */
void measureL1 (int first, int last)
{
    int fixtures = 0, zcWrong = 0;
    double lastAllRight = 0, firstAllWrong = 0;
    bool anyWrongSoFar = false;
    std::vector<std::pair<double, int>> perDrift;
    for (int step = first; step <= last; ++step)
    {
        const double d = 0.50 + 0.02 * step;
        int wrong = 0, count = 0;
        for (int rate : { 44100, 48000 })
            for (double f0 : { 440.0, 880.0 })
                for (double seconds : { 2.0, 4.0 })
                    for (double sign : { 1.0, -1.0 })
                        for (int k = 0; k < 8; ++k)
                        {
                            const double f = f0 + sign * d / (0.8 * seconds), phi = k * kPi / 4;
                            const auto n = (std::size_t) std::nearbyint (seconds * rate);
                            std::vector<double> x (n);
                            for (std::size_t i = 0; i < n; ++i) x[i] = 0.5 * std::sin (2 * kPi * f * (double) i / rate + phi);
                            const double err = 1200 * std::log2 (svtest::sinefit::fitMiddle (x, f0, rate).frequency / f);
                            const double zc = 1200 * std::log2 (svtest::eval::detail::frequency (x, rate) / f);
                            wrong += std::abs (err) <= 0.01 ? 0 : 1;   // NaN counts as wrong
                            zcWrong += std::abs (zc) <= 0.01 ? 0 : 1;
                            ++count;
                            ++fixtures;
                        }
        perDrift.push_back ({ d, wrong });
        std::printf ("harness (L1): drift %.2f cycles: fit wrong at %d of %d fixtures\n", d, wrong, count);
        if (wrong > 0) anyWrongSoFar = true;
        if (! anyWrongSoFar) lastAllRight = d;
    }
    for (auto it = perDrift.rbegin(); it != perDrift.rend() && it->second == 128; ++it) firstAllWrong = it->first;
    std::printf ("harness (L1), %.2f to %.2f cycles: %d fixtures; in this range no fixture wrong up to and including %.2f cycles (0 = the first already is); every fixture wrong from %.2f cycles (0 = none)\n", 0.50 + 0.02 * first, 0.50 + 0.02 * last, fixtures, lastAllRight, firstAllWrong);
    CHECK (fixtures == 128 * (last - first + 1));
    CHECK (zcWrong == 0);
}
}

TEST_CASE ("S-5 harness measurement (L1): where the fit started at the nominal frequency stops converging, 0.50 to 0.74 cycles", "[editor][harness]") { measureL1 (0, 12); }
TEST_CASE ("S-5 harness measurement (L1): where the fit started at the nominal frequency stops converging, 0.76 to 1.00 cycles", "[editor][harness]") { measureL1 (13, 25); }

TEST_CASE ("S-5 harness measurement (L2): the fit started at the nominal frequency, 880 Hz +1.186 cents at 48 kHz", "[editor][harness]")
{
    // (L2) the +12 st case of 48 kHz: 880 Hz +1.186 cents, 2 s, the fit started at 880 Hz
    int wrong = 0;
    for (int k = 0; k < 8; ++k)
    {
        const double f = 880.0 * std::pow (2.0, 1.186 / 1200.0), phi = k * kPi / 4;
        std::vector<double> x (96000);
        for (std::size_t i = 0; i < x.size(); ++i) x[i] = 0.5 * std::sin (2 * kPi * f * (double) i / 48000.0 + phi);
        const double err = 1200 * std::log2 (svtest::sinefit::fitMiddle (x, 880.0, 48000).frequency / f);
        const double zc = 1200 * std::log2 (svtest::eval::detail::frequency (x, 48000) / f);
        wrong += std::abs (err) <= 0.01 ? 0 : 1;
        CHECK (std::abs (zc) <= 0.01);
        std::printf ("harness (L2): 48000 Hz, 880 Hz +1.186 cents, 2 s, phase %d pi/4: fit from 880 Hz reads %+.4f cents against the nominal (error %+.4f); zero crossings read %+.4f\n",
                     k, err + 1.186, err, zc + 1.186);
    }
    std::printf ("harness (L2): the fit is wrong at %d of 8 phases (drift %.2f cycles)\n", wrong, 880.0 * (std::pow (2.0, 1.186 / 1200.0) - 1) * 1.6);
}

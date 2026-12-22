// Evaluation of the PROPOSED correction for finding H1 (reviewer package docs/parallel/review-04/stream-C.md):
// the four-parameter fit started from the zero-crossing estimate (eval/SineFitProposal.h), on the fixtures of
// S5-EVALUATION-PLAN.md §10.1 (H1), §11 (L1, L2) and on noisy tones. Evidence for the reviewer only: the T2
// instrument (SineFit.h as evaluate() calls it), the S-5 test and the gating H1 finding test are not touched.
// The pure-sine cases assert the proposal's own result; the noisy cases are recorded, not asserted.
#include "eval/SineFitProposal.h"
#include "eval/StereoInstrument.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr double kPi = 3.14159265358979323846;

std::vector<double> sine (double f, int rate, double seconds, double phi)
{
    std::vector<double> x ((std::size_t) std::nearbyint (seconds * rate));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = 0.5 * std::sin (2 * kPi * f * (double) i / rate + phi);
    return x;
}
double cents (double got, double f) { return 1200 * std::log2 (got / f); }
}

TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, on the H1, L1 and L2 fixtures", "[editor][harness][h1proposal]")
{
    using svtest::eval::proposal::fitMiddleFromZeroCrossings;
    // (H1) the 168 fixtures; the nominal frequency passed is 440 Hz for the tones near it, else the tone's own
    int n1 = 0, wrong1 = 0;
    double worst1 = 0;
    const double semis = std::pow (2.0, 7.0 / 12.0);
    for (int rate : { 44100, 48000 })
        for (double f : { 220.0, 440.0 / semis, 440.0, 440.0 * semis, 880.0, 440.0 * std::pow (2.0, 1.186 / 1200.0), 440.0 * std::pow (2.0, -0.739 / 1200.0) })
            for (double r : { 0.5, 0.8, 1.25, 2.0 })
                for (double phi : { 0.0, 0.7, 2.1 })
                {
                    const auto x = sine (f, rate, 2.0 * r, phi);
                    const double e = cents (fitMiddleFromZeroCrossings (x, std::abs (f - 440.0) < 1.0 ? 440.0 : f, rate).frequency, f);
                    worst1 = std::max (worst1, std::abs (e));
                    wrong1 += std::abs (e) <= 0.01 ? 0 : 1;
                    ++n1;
                }
    std::printf ("H1 proposal, the (H1) fixtures: wrong at %d of %d, largest error %.3g cents\n", wrong1, n1, worst1);
    CHECK (n1 == 168);
    CHECK (wrong1 == 0);

    // (L1) the 3,328 drift fixtures, 0.50 to 1.00 cycles, and beyond them 1.5, 2, 5 and 20 cycles (832 more)
    int n2 = 0, wrong2 = 0, n3 = 0, wrong3 = 0, nominalWrong3 = 0;
    double worst2 = 0, worst3 = 0;
    auto drift = [&] (double d, int& n, int& wrong, double& worst, int* nominalWrong)
    {
        for (int rate : { 44100, 48000 })
            for (double f0 : { 440.0, 880.0 })
                for (double seconds : { 2.0, 4.0 })
                    for (double sign : { 1.0, -1.0 })
                        for (int k = 0; k < 8; ++k)
                        {
                            const double f = f0 + sign * d / (0.8 * seconds);
                            const auto x = sine (f, rate, seconds, k * kPi / 4);
                            const double e = cents (fitMiddleFromZeroCrossings (x, f0, rate).frequency, f);
                            worst = std::max (worst, std::abs (e));
                            wrong += std::abs (e) <= 0.01 ? 0 : 1;
                            if (nominalWrong) *nominalWrong += std::abs (cents (svtest::sinefit::fitMiddle (x, f0, rate).frequency, f)) <= 0.01 ? 0 : 1;
                            ++n;
                        }
    };
    for (int step = 0; step <= 25; ++step) drift (0.50 + 0.02 * step, n2, wrong2, worst2, nullptr);
    for (double d : { 1.5, 2.0, 5.0, 20.0 }) drift (d, n3, wrong3, worst3, &nominalWrong3);
    std::printf ("H1 proposal, the (L1) fixtures 0.50 to 1.00 cycles: wrong at %d of %d, largest error %.3g cents\n", wrong2, n2, worst2);
    std::printf ("H1 proposal, drifts of 1.5, 2, 5 and 20 cycles: wrong at %d of %d, largest error %.3g cents (the instrument as it is, started at the nominal: wrong at %d of %d)\n",
                 wrong3, n3, worst3, nominalWrong3, n3);
    CHECK (n2 == 3328);
    CHECK (wrong2 == 0);
    CHECK (wrong3 == 0);

    // (L2) 880 Hz +1.186 cents at 48 kHz, 2 s
    int wrong4 = 0;
    double worst4 = 0;
    for (int k = 0; k < 8; ++k)
    {
        const double f = 880.0 * std::pow (2.0, 1.186 / 1200.0);
        const double e = cents (fitMiddleFromZeroCrossings (sine (f, 48000, 2.0, k * kPi / 4), 880.0, 48000).frequency, f);
        worst4 = std::max (worst4, std::abs (e));
        wrong4 += std::abs (e) <= 0.01 ? 0 : 1;
    }
    std::printf ("H1 proposal, the (L2) fixture: wrong at %d of 8 phases, largest error %.3g cents\n", wrong4, worst4);
    CHECK (wrong4 == 0);
}

TEST_CASE ("H1 proposal evaluation, recorded only: noisy and two-tone signals, the three ways of measuring T2 side by side", "[editor][harness][h1proposal]")
{
    using svtest::eval::proposal::fitMiddleFromZeroCrossings;
    // 440 Hz detuned by +1.186 cents, 4 s (the failing case), with uniform noise at -40, -20 and -6 dB re the tone's
    // peak, and with a second tone at 3 x f, -20 dB. Nothing is asserted: these are not sines, and which reading is
    // "right" for such a signal is the reviewer's question. The frequency reported is against the fundamental.
    struct Kind { const char* name; double noise; double third; };
    for (const Kind kind : { Kind { "noise -40 dB", 0.01, 0.0 }, Kind { "noise -20 dB", 0.1, 0.0 }, Kind { "noise -6 dB", 0.5, 0.0 }, Kind { "third harmonic -20 dB", 0.0, 0.1 } })
        for (int rate : { 44100, 48000 })
        {
            double wNom = 0, wProp = 0, wZc = 0;
            int badNom = 0, badProp = 0, badZc = 0;
            for (int k = 0; k < 8; ++k)
            {
                const double f = 440.0 * std::pow (2.0, 1.186 / 1200.0);
                auto x = sine (f, rate, 4.0, k * kPi / 4);
                svtest::eval::stereo::SplitMix g { (std::uint64_t) (1000 + k) };
                for (std::size_t i = 0; i < x.size(); ++i)
                    x[i] += 0.5 * kind.noise * g.next() + 0.5 * kind.third * std::sin (2 * kPi * 3 * f * (double) i / rate + 0.3);
                const double eNom = cents (svtest::sinefit::fitMiddle (x, 440.0, rate).frequency, f);
                const double eProp = cents (fitMiddleFromZeroCrossings (x, 440.0, rate).frequency, f);
                const double eZc = cents (svtest::eval::detail::frequency (x, rate), f);
                wNom = std::max (wNom, std::abs (eNom)); wProp = std::max (wProp, std::abs (eProp)); wZc = std::max (wZc, std::abs (eZc));
                badNom += std::abs (eNom) <= 0.01 ? 0 : 1; badProp += std::abs (eProp) <= 0.01 ? 0 : 1; badZc += std::abs (eZc) <= 0.01 ? 0 : 1;
            }
            std::printf ("H1 proposal, %s, %d Hz, 8 phases: largest error (cents) and count beyond 0.01: fit from nominal %.4g (%d), fit from zero crossings %.4g (%d), zero crossings alone %.4g (%d)\n",
                         kind.name, rate, wNom, badNom, wProp, badProp, wZc, badZc);
        }
    SUCCEED();
}

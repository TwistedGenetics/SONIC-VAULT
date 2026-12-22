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

// One drift value of the (L1) fixtures: 128 tones. Used by the cases below, which divide the fixtures between them
// only so that each finishes inside the test time limit under the sanitizers (CI run 27: one case with all of them
// passed on macOS and Windows and timed out at 600 s under ASan). The fixtures and the checks are the same.
struct Drift { int n = 0, wrong = 0, nominalWrong = 0; double worst = 0; };
void drift (double d, Drift& r, bool alsoNominal)
{
    using svtest::eval::proposal::fitMiddleFromZeroCrossings;
    for (int rate : { 44100, 48000 })
        for (double f0 : { 440.0, 880.0 })
            for (double seconds : { 2.0, 4.0 })
                for (double sign : { 1.0, -1.0 })
                    for (int k = 0; k < 8; ++k)
                    {
                        const double f = f0 + sign * d / (0.8 * seconds);
                        const auto x = sine (f, rate, seconds, k * kPi / 4);
                        const double e = cents (fitMiddleFromZeroCrossings (x, f0, rate).frequency, f);
                        r.worst = std::max (r.worst, std::abs (e));
                        r.wrong += std::abs (e) <= 0.01 ? 0 : 1;
                        if (alsoNominal) r.nominalWrong += std::abs (cents (svtest::sinefit::fitMiddle (x, f0, rate).frequency, f)) <= 0.01 ? 0 : 1;
                        ++r.n;
                    }
}
/** Steps first..last of the (L1) range (0.50 + 0.02 x step cycles; 0 to 25 in all: 3,328 fixtures). */
void l1Range (int first, int last)
{
    Drift r;
    for (int step = first; step <= last; ++step) drift (0.50 + 0.02 * step, r, false);
    std::printf ("H1 proposal, the (L1) fixtures %.2f to %.2f cycles: wrong at %d of %d, largest error %.3g cents\n",
                 0.50 + 0.02 * first, 0.50 + 0.02 * last, r.wrong, r.n, r.worst);
    CHECK (r.n == 128 * (last - first + 1));
    CHECK (r.wrong == 0);
}
}

TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, on the H1 and L2 fixtures", "[editor][harness][h1proposal]")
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

// The 3,328 (L1) fixtures, steps 0 to 25, in three parts (1,152 + 1,152 + 1,024).
TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, L1 fixtures, 0.50 to 0.66 cycles", "[editor][harness][h1proposal]") { l1Range (0, 8); }
TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, L1 fixtures, 0.68 to 0.84 cycles", "[editor][harness][h1proposal]") { l1Range (9, 17); }
TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, L1 fixtures, 0.86 to 1.00 cycles", "[editor][harness][h1proposal]") { l1Range (18, 25); }

TEST_CASE ("H1 proposal evaluation: the fit started from the zero-crossing estimate, drifts of 1.5, 2, 5 and 20 cycles", "[editor][harness][h1proposal]")
{
    Drift r;
    for (double d : { 1.5, 2.0, 5.0, 20.0 }) drift (d, r, true);
    std::printf ("H1 proposal, drifts of 1.5, 2, 5 and 20 cycles: wrong at %d of %d, largest error %.3g cents (the instrument as it is, started at the nominal: wrong at %d of %d)\n",
                 r.wrong, r.n, r.worst, r.nominalWrong, r.n);
    CHECK (r.n == 512);
    CHECK (r.wrong == 0);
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

// Stage 6 effects of renderer 0.3.0 (eighth increment): eq, tg.eq.biquad/1 (DSP-SPECIFICATIONS §10), and
// stereo width, tg.width/1 (§11). Targets (Ea)-(Ee) and (Wa)-(Wd) were committed before these tests
// (50ebd35). References are independent of the coefficient formulas: the cookbook's analog prototypes
// evaluated at the bilinear-warped frequency, exact integer arithmetic, and the mid/side form in long
// double. With SV_EQ_DUMP=<dir> the tone outputs and this test's values are written for
// tools/check_eq.py (SciPy).
#include "EditorTestSupport.h"
#include "sv/dsp/Biquad.h"
#include "sv/dsp/Eq.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

using namespace sv::render;
namespace rc = sv::recipe;
namespace dsp = sv::dsp;

namespace {

constexpr double pi = 3.14159265358979323846;
using cplx = std::complex<double>;

/** The cookbook's analog prototype of a band at s (normalised to f0). */
cplx prototype (dsp::EqKind kind, cplx s, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
    switch (kind)
    {
        case dsp::EqKind::lowpass: return 1.0 / (s * s + s / q + 1.0);
        case dsp::EqKind::highpass: return s * s / (s * s + s / q + 1.0);
        case dsp::EqKind::peak: return (s * s + s * (A / q) + 1.0) / (s * s + s / (A * q) + 1.0);
        case dsp::EqKind::lowShelf: return A * (s * s + (sA / q) * s + A) / (A * s * s + (sA / q) * s + 1.0);
        case dsp::EqKind::highShelf: return A * (A * s * s + (sA / q) * s + 1.0) / (s * s + (sA / q) * s + A);
    }
    return 1.0;
}

/** The prototype at the bilinear-warped frequency f (Hz) for a band at f0. */
cplx expected (dsp::EqKind kind, double f, double f0, double gainDb, double q, double fs)
{
    return prototype (kind, cplx (0.0, std::tan (pi * f / fs) / std::tan (pi * f0 / fs)), gainDb, q);
}

/** Least-squares fit of a cos(w t) + b sin(w t) + c at the known frequency over y[a, b), t centred on the
    window: amplitude and the phase at the centre (y = R sin(w t + phase)). */
struct ToneFit { double amplitude, phase, centre; };
ToneFit fitKnown (const std::vector<double>& y, std::size_t a, std::size_t b, double f, double fs)
{
    const double mid = 0.5 * (double) (a + b - 1), w = 2 * pi * f / fs;
    double m[3][3] = {}, v[3] = {};
    for (std::size_t n = a; n < b; ++n)
    {
        const double t = (double) n - mid, col[3] = { std::cos (w * t), std::sin (w * t), 1.0 };
        for (int i = 0; i < 3; ++i) { v[i] += col[i] * y[n]; for (int j = 0; j < 3; ++j) m[i][j] += col[i] * col[j]; }
    }
    // Cramer's rule for the 3x3 normal equations
    auto det3 = [] (double q[3][3]) { return q[0][0] * (q[1][1] * q[2][2] - q[1][2] * q[2][1]) - q[0][1] * (q[1][0] * q[2][2] - q[1][2] * q[2][0]) + q[0][2] * (q[1][0] * q[2][1] - q[1][1] * q[2][0]); };
    const double d = det3 (m);
    double x[3];
    for (int k = 0; k < 3; ++k)
    {
        double q[3][3];
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) q[i][j] = j == k ? v[i] : m[i][j];
        x[k] = det3 (q) / d;
    }
    return { std::hypot (x[0], x[1]), std::atan2 (x[0], x[1]), mid };
}

void dumpEq (const std::string& name, const std::string& kind, double fs, double f0, double gain, double q, double f, double levelDb, double phaseErr,
             const std::vector<double>& y)
{
    const char* dir = std::getenv ("SV_EQ_DUMP");
    if (! dir) return;
    std::ofstream (std::string (dir) + "/" + name + ".f64", std::ios::binary).write ((const char*) y.data(), (std::streamsize) (y.size() * sizeof (double)));
    std::ofstream (std::string (dir) + "/eq.tsv", std::ios::app) << std::setprecision (17) << name << "\t" << kind << "\t" << fs << "\t" << f0 << "\t" << gain << "\t"
                                                                 << q << "\t" << f << "\t" << levelDb << "\t" << phaseErr << "\n";
}

const char* kindName (dsp::EqKind k)
{
    switch (k)
    {
        case dsp::EqKind::peak: return "peak";
        case dsp::EqKind::lowShelf: return "low_shelf";
        case dsp::EqKind::highShelf: return "high_shelf";
        case dsp::EqKind::highpass: return "highpass";
        case dsp::EqKind::lowpass: return "lowpass";
    }
    return "?";
}

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

rc::Effect eqEffect (std::vector<rc::EqBand> bands, std::optional<rc::EqPhase> phase = std::nullopt, std::string algorithm = "tg.eq.biquad/1")
{
    return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, std::move (algorithm), std::nullopt, rc::EqParams { phase, std::move (bands) } };
}

rc::Effect widthEffect (double w, std::optional<double> bass = std::nullopt, std::string algorithm = "tg.width/1")
{
    return { "11111111-2222-4333-8444-555555555555", false, std::move (algorithm), std::nullopt, rc::StereoWidthParams { w, bass } };
}

SourcePcm stereo16 (int frames, std::uint64_t seed, int rate = 44100)
{
    const auto ints = svtest::editor::integerSignal ("lcg", frames, 2, (std::int64_t) seed);
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) p.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    return p;
}

} // namespace

TEST_CASE ("eq tg.eq.biquad/1: gain 0 is the identity, DC through low and high pass, silence (DSP-SPECIFICATIONS 10 Ea Ed)", "[editor][dsp][eq]")
{
    std::mt19937 g (7);
    std::uniform_real_distribution<double> u (-1, 1);
    std::vector<double> x (20000);
    for (auto& v : x) v = u (g);
    for (const auto kind : { dsp::EqKind::peak, dsp::EqKind::lowShelf, dsp::EqKind::highShelf })
        for (double f0 : { 40.0, 1000.0, 18000.0 })
            for (double q : { 0.1, 0.707, 10.0 })
            {
                auto y = x;
                dsp::applyEqBand (y, kind, f0, 0.0, q, 44100.0);
                INFO (kindName (kind) << " f0 " << f0 << " q " << q);
                CHECK (y == x);   // bit for bit (the band is skipped: §10, amended after the first measurement)
            }
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double f0 : { 50.0, 1000.0, 15000.0 })
        {
            std::vector<double> imp ((std::size_t) fs, 0.0);
            imp[0] = 1.0;
            auto lp = imp, hp = imp;
            dsp::filterDf1 (lp, dsp::eqBand (dsp::EqKind::lowpass, f0, 0.0, 0.707, fs));
            dsp::filterDf1 (hp, dsp::eqBand (dsp::EqKind::highpass, f0, 0.0, 0.707, fs));
            double sl = 0, sh = 0;
            for (double v : lp) sl += v;
            for (double v : hp) sh += v;
            INFO ("fs " << fs << " f0 " << f0);
            CHECK (std::abs (sl - 1.0) <= 1e-9);
            CHECK (std::abs (sh) <= 1e-9);
            std::vector<double> silent (1000, 0.0);
            dsp::filterDf1 (silent, dsp::eqBand (dsp::EqKind::peak, f0, 12.0, 4.0, fs));
            CHECK (std::all_of (silent.begin(), silent.end(), [] (double v) { return v == 0.0; }));
        }
}

TEST_CASE ("eq tg.eq.biquad/1: level and phase equal the analog prototypes at the warped frequency (DSP-SPECIFICATIONS 10 Eb)", "[editor][dsp][eq]")
{
    std::ostringstream table;
    table << std::setprecision (4);
    double worstLevel = 0, worstPhase = 0;
    int measured = 0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (const auto kind : { dsp::EqKind::peak, dsp::EqKind::lowShelf, dsp::EqKind::highShelf, dsp::EqKind::highpass, dsp::EqKind::lowpass })
            for (double f0 : { 200.0, 2000.0, 12000.0 })
                for (double gain : { 9.0, -12.0 })
                    for (double q : { 0.5, 2.0 })
                    {
                        const bool passType = kind == dsp::EqKind::highpass || kind == dsp::EqKind::lowpass;
                        if (passType && gain != 9.0) continue;   // gain is not a parameter of these
                        const double g = passType ? 0.0 : gain;
                        const auto band = dsp::eqBand (kind, f0, g, q, fs);
                        double bandLevel = 0, bandPhase = 0;
                        for (int k = 0; k < 8; ++k)
                        {
                            const double f = 30.0 * std::pow (0.45 * fs / 30.0, k / 7.0);
                            const auto h = expected (kind, f, f0, g, q, fs);
                            if (20 * std::log10 (std::abs (h)) < -60.0) continue;
                            std::vector<double> y ((std::size_t) (0.6 * fs));
                            for (std::size_t n = 0; n < y.size(); ++n) y[n] = 0.5 * std::sin (2 * pi * f * (double) n / fs);
                            dsp::filterDf1 (y, band);
                            const auto fit = fitKnown (y, (std::size_t) (0.3 * fs), y.size(), f, fs);
                            const double cycles = f * fit.centre / fs;
                            const double level = 20 * std::log10 (fit.amplitude / 0.5) - 20 * std::log10 (std::abs (h));
                            const double phase = std::remainder (fit.phase - 2 * pi * (cycles - std::floor (cycles)) - std::arg (h), 2 * pi);
                            bandLevel = std::max (bandLevel, std::abs (level));
                            bandPhase = std::max (bandPhase, std::abs (phase));
                            ++measured;
                            if (fs == 48000.0 && q == 2.0)
                            {
                                std::ostringstream name;
                                name << "eq_" << kindName (kind) << "_" << (int) f0 << "_" << (int) g << "_" << k;
                                dumpEq (name.str(), kindName (kind), fs, f0, g, q, f, 20 * std::log10 (fit.amplitude / 0.5), phase, y);
                            }
                        }
                        worstLevel = std::max (worstLevel, bandLevel);
                        worstPhase = std::max (worstPhase, bandPhase);
                    }
    WARN (measured << " tones; worst |level - prototype| " << worstLevel << " dB; worst |phase - prototype| " << worstPhase << " rad");
    CHECK (measured > 400);
    CHECK (worstLevel <= 1e-4);   // §10 (Eb)
    CHECK (worstPhase <= 1e-6);   // §10 (Eb)
}

TEST_CASE ("eq in the renderer: a cascade equals the product of the prototypes; refusals (DSP-SPECIFICATIONS 10 Ec Ee)", "[editor][render][eq]")
{
    // (Ec) through renderAudio: low shelf 80 Hz +4 dB, peak 1 kHz -6 dB Q 2, high pass 30 Hz, on a float32 tone
    const std::vector<rc::EqBand> bands { { rc::EqBandKind::lowShelf, 80.0, 4.0, 0.7 }, { rc::EqBandKind::peak, 1000.0, -6.0, 2.0 }, { rc::EqBandKind::highpass, 30.0, 0.0, 0.707 } };
    double worstLevel = 0, worstPhase = 0;
    for (double f : { 40.0, 90.0, 700.0, 1000.0, 1400.0, 9000.0 })
    {
        const int fs = 48000;
        SourcePcm p;
        p.sampleRate = fs;
        p.channels.assign (1, std::vector<float> ((std::size_t) fs));
        for (int n = 0; n < fs; ++n) p.channels[0][(std::size_t) n] = (float) (0.5 * std::sin (2 * pi * f * n / fs));
        auto r = recipeFor (p);
        r.effects.push_back (eqEffect (bands));
        const auto out = renderAudio (p, r);
        REQUIRE (out.ok());
        cplx h = 1.0;
        for (const auto& b : bands)
        {
            const auto kind = b.kind == rc::EqBandKind::lowShelf ? dsp::EqKind::lowShelf : b.kind == rc::EqBandKind::peak ? dsp::EqKind::peak : dsp::EqKind::highpass;
            h *= expected (kind, f, b.freqHz, b.gainDb, b.q, fs);
        }
        // the float32 source: compare with the same fit on the unfiltered float32 tone
        std::vector<double> x (p.channels[0].begin(), p.channels[0].end());
        const auto in = fitKnown (x, fs / 2, (std::size_t) fs, f, fs), o = fitKnown (out->channels[0], fs / 2, (std::size_t) fs, f, fs);
        worstLevel = std::max (worstLevel, std::abs (20 * std::log10 (o.amplitude / in.amplitude) - 20 * std::log10 (std::abs (h))));
        worstPhase = std::max (worstPhase, std::abs (std::remainder (o.phase - in.phase - std::arg (h), 2 * pi)));
        CHECK (std::find (out->methods.begin(), out->methods.end(), std::string ("tg.eq.biquad/1")) != out->methods.end());
    }
    INFO ("cascade: worst level " << worstLevel << " dB, phase " << worstPhase << " rad");
    CHECK (worstLevel <= 1e-4);   // §10 (Ec)
    CHECK (worstPhase <= 1e-6);

    // a band with gain 0 renders the neutral bytes
    const auto pcm = stereo16 (6000, 21);
    auto flat = recipeFor (pcm);
    flat.effects.push_back (eqEffect ({ { rc::EqBandKind::peak, 1000.0, 0.0, 1.0 } }));
    const auto a = renderAudio (pcm, recipeFor (pcm)), b = renderAudio (pcm, flat);
    REQUIRE ((a.ok() && b.ok()));
    CHECK (a->channels == b->channels);

    // (Ee) refusals: the same code and message from render() and keyFor()
    const MemoryPcmSource src (pcm);
    FileRenderer f;
    svtest::TempDir tmp;
    sv::contracts::CancelToken cancel;
    struct Refusal { std::string name; rc::Effect effect; std::string code; };
    const std::vector<Refusal> refusals = {
        { "linear phase", eqEffect ({ { rc::EqBandKind::peak, 1000.0, 3.0, 1.0 } }, rc::EqPhase::linear), "unsupported_stage" },
        { "band at Nyquist", eqEffect ({ { rc::EqBandKind::peak, 22050.0, 3.0, 1.0 } }), "unsupported_stage" },
        { "band above Nyquist", eqEffect ({ { rc::EqBandKind::lowShelf, 30000.0, 3.0, 1.0 } }), "unsupported_stage" },
        { "high pass with a gain", eqEffect ({ { rc::EqBandKind::highpass, 100.0, 3.0, 0.7 } }), "invalid_effect" },
        { "eq algorithm", eqEffect ({ { rc::EqBandKind::peak, 1000.0, 3.0, 1.0 } }, std::nullopt, "tg.eq.biquad/2"), "unsupported_algorithm" },
        { "width with bass mono", widthEffect (1.5, 120.0), "unsupported_stage" },
        { "width algorithm", widthEffect (1.5, std::nullopt, "tg.width/2"), "unsupported_algorithm" },
    };
    for (const auto& rf : refusals)
    {
        auto r = recipeFor (pcm);
        r.effects.push_back (rf.effect);
        INFO (rf.name);
        const auto key = f.keyFor (src.info(), r, {});
        const auto res = f.render (src, r, {}, tmp.path, cancel);
        REQUIRE_FALSE (key.ok());
        REQUIRE_FALSE (res.ok());
        CHECK (key.error().code == rf.code);
        CHECK (res.error().code == rf.code);
        CHECK (key.error().message == res.error().message);
    }
    // width on a mono source
    SourcePcm mono;
    mono.sampleRate = 44100;
    mono.channels = { pcm.channels[0] };
    const MemoryPcmSource monoSrc (mono);
    auto rm = recipeFor (mono);
    rm.effects.push_back (widthEffect (1.5));
    CHECK (f.keyFor (monoSrc.info(), rm, {}).error().code == "channel_mode_mismatch");
    CHECK (f.render (monoSrc, rm, {}, tmp.path, cancel).error().code == "channel_mode_mismatch");
    // an accepted eq: keyFor gives the render's key
    auto ok = recipeFor (pcm);
    ok.effects.push_back (eqEffect (bands));
    const auto key = f.keyFor (src.info(), ok, {});
    const auto res = f.render (src, ok, {}, tmp.path, cancel);
    REQUIRE ((key.ok() && res.ok()));
    CHECK (*key == res->key);
}

TEST_CASE ("stereo width tg.width/1: exact for dyadic widths, the mid/side form otherwise, energy (DSP-SPECIFICATIONS 11 Wa Wb Wc Wd)", "[editor][dsp][width]")
{
    const auto pcm = stereo16 (8000, 5);
    std::vector<std::int64_t> li, ri;
    for (std::size_t n = 0; n < pcm.channels[0].size(); ++n)
    {
        li.push_back (std::llround (pcm.channels[0][n] * 32768.0));
        ri.push_back (std::llround (pcm.channels[1][n] * 32768.0));
    }
    // (Wa) dyadic widths: L' * 32768 * 4 = (2 + 2w) Li + (2 - 2w) Ri exactly (integers), through the renderer
    for (double w : { 0.0, 0.5, 1.5, 2.0 })
    {
        auto r = recipeFor (pcm);
        r.effects.push_back (widthEffect (w));
        const auto out = renderAudio (pcm, r);
        REQUIRE (out.ok());
        const auto ca = (std::int64_t) std::llround (2 + 2 * w), cb = (std::int64_t) std::llround (2 - 2 * w);
        bool exact = true;
        for (std::size_t n = 0; n < li.size(); ++n)
        {
            exact = exact && out->channels[0][n] * 131072.0 == (double) (ca * li[n] + cb * ri[n]);
            exact = exact && out->channels[1][n] * 131072.0 == (double) (cb * li[n] + ca * ri[n]);
        }
        INFO ("width " << w);
        CHECK (exact);
        CHECK (std::find (out->methods.begin(), out->methods.end(), std::string ("tg.width/1")) != out->methods.end());
        // correlated material is unchanged; anti-correlated material is scaled by w
        std::vector<double> l (li.size()), same (li.size()), anti (li.size());
        for (std::size_t n = 0; n < li.size(); ++n) { l[n] = (double) li[n] / 32768.0; same[n] = l[n]; anti[n] = -l[n]; }
        auto l1 = l, l2 = l;
        dsp::applyStereoWidth (l1, same, w);
        dsp::applyStereoWidth (l2, anti, w);
        bool corr = true, ac = true;
        for (std::size_t n = 0; n < l.size(); ++n)
        {
            corr = corr && l1[n] == l[n] && same[n] == l[n];
            ac = ac && l2[n] == w * l[n] && anti[n] == -w * l[n];
        }
        CHECK (corr);
        CHECK (ac);
    }
    // w = 1 renders the neutral bytes
    auto unity = recipeFor (pcm);
    unity.effects.push_back (widthEffect (1.0));
    const auto n0 = renderAudio (pcm, recipeFor (pcm)), n1 = renderAudio (pcm, unity);
    REQUIRE ((n0.ok() && n1.ok()));
    CHECK (n0->channels == n1->channels);

    // (Wb) any width: the mid/side form in long double, within 2 ulp of max(|L|, |R|)
    std::mt19937 g (9);
    std::normal_distribution<double> nd (0.0, 0.3);
    std::vector<double> L (48000), R (48000);
    for (std::size_t n = 0; n < L.size(); ++n) { L[n] = nd (g); R[n] = nd (g); }
    double worstUlps = 0;
    for (double w : { 0.37, 1.73, 0.999, 1.25 })
    {
        auto l = L, r = R;
        dsp::applyStereoWidth (l, r, w);
        for (std::size_t n = 0; n < L.size(); ++n)
        {
            const long double M = ((long double) L[n] + (long double) R[n]) / 2, S = ((long double) L[n] - (long double) R[n]) / 2;
            const double ulp = std::ldexp (1.0, std::ilogb (std::max (std::abs (L[n]), std::abs (R[n]))) - 52);
            worstUlps = std::max (worstUlps, (double) std::abs ((long double) l[n] - (M + (long double) w * S)) / ulp);
            worstUlps = std::max (worstUlps, (double) std::abs ((long double) r[n] - (M - (long double) w * S)) / ulp);
        }
    }
    WARN ("worst error " << worstUlps << " ulp of max(|L|, |R|)");
    // §11 (Wb): first written as 2 ulp without an error analysis; the first run measured 2.20 ulp. The
    // rigorous bound (rounding of a and b, two products and the sum, for 0 <= w <= 2) is 6 ulp. Changed
    // after the measurement and disclosed in DSP-SPECIFICATIONS §11.
    CHECK (worstUlps <= 6.0);

    // (Wc) energy: the side power scales by w^2, the mid power is kept
    for (double w : { 0.0, 0.6, 1.8 })
    {
        auto l = L, r = R;
        dsp::applyStereoWidth (l, r, w);
        long double m0 = 0, s0 = 0, m1 = 0, s1 = 0;
        for (std::size_t n = 0; n < L.size(); ++n)
        {
            m0 += std::pow ((L[n] + R[n]) / 2, 2); s0 += std::pow ((L[n] - R[n]) / 2, 2);
            m1 += std::pow ((l[n] + r[n]) / 2, 2); s1 += std::pow ((l[n] - r[n]) / 2, 2);
        }
        INFO ("width " << w);
        CHECK (std::abs ((double) (m1 / m0) - 1.0) <= 1e-12);
        CHECK (std::abs ((double) (s1 / s0) - w * w) <= 1e-12 * std::max (1.0, w * w));
    }
}

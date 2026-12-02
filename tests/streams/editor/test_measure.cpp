// tg.truepeak/1 against libebur128 (an independent BS.1770 implementation) and analytic signals;
// true-peak normalisation; tg.spectrum/1 calibration, frequency placement, bounded work, determinism.
#include "sv/dsp/DetMath.h"
#include "sv/dsp/Spectrum.h"
#include "sv/dsp/TruePeak.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <ebur128.h>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr double pi = 3.14159265358979323846;

double ebur128TruePeak (const std::vector<double>& x, unsigned rate)
{
    ebur128_state* st = ebur128_init (1, rate, EBUR128_MODE_TRUE_PEAK);
    ebur128_add_frames_double (st, x.data(), x.size());
    double tp = 0;
    ebur128_true_peak (st, 0, &tp);
    ebur128_destroy (&st);
    return tp;
}

std::vector<double> sine (double hz, double amp, double phase, int rate, int n)
{
    std::vector<double> x ((std::size_t) n);
    for (int i = 0; i < n; ++i) x[(std::size_t) i] = amp * std::sin (2 * pi * hz * i / rate + phase);
    return x;
}

double db (double x) { return 20 * std::log10 (x); }

// 10 ms raised-cosine ends: an abrupt start or end is a real step whose reconstruction overshoots
// (see the edge test), which is not what the tone tests measure
std::vector<double> tapered (std::vector<double> x, int rate)
{
    const auto t = (std::size_t) (0.01 * rate);
    for (std::size_t i = 0; i < t && i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (pi * (double) i / (double) t);
        x[i] *= w;
        x[x.size() - 1 - i] *= w;
    }
    return x;
}

} // namespace

TEST_CASE ("deterministic log agrees with the C library", "[editor][dsp][detmath]")
{
    std::mt19937_64 g (3);
    std::uniform_real_distribution<double> e (-300, 300);
    double worst = 0;
    for (int i = 0; i < 100000; ++i)
    {
        const double x = std::pow (10.0, e (g) / 10.0);
        worst = std::max (worst, std::abs (sv::dsp::det::log (x) - std::log (x)) / std::max (1.0, std::abs (std::log (x))));
    }
    INFO ("worst relative error " << worst);
    CHECK (worst < 4e-16);
    CHECK (sv::dsp::det::log (1.0) == 0.0);
    CHECK (std::abs (sv::dsp::det::gainToDb (0.5) + 6.020599913279624) < 1e-13);
}

TEST_CASE ("true peak: inter-sample peaks found, never below the sample peak, agrees with libebur128", "[editor][dsp][truepeak]")
{
    const int rate = 48000;
    // fs/4 at 45 degrees: samples at +/-0.707, the waveform reaches 1.0 between them
    const auto quarter = tapered (sine (rate / 4.0, 1.0, pi / 4, rate, 4800), rate);   // peaks fall on oversampled points
    double samplePeak = 0;
    for (double v : quarter) samplePeak = std::max (samplePeak, std::abs (v));
    CHECK (std::abs (db (samplePeak) + 3.0103) < 0.001);
    const double tp = sv::dsp::truePeak (quarter.data(), (std::int64_t) quarter.size());
    INFO ("fs/4 at 45 degrees: " << db (tp) << " dBTP");
    CHECK (std::abs (db (tp)) < 0.01);
    // tones of known amplitude at random phases: the analytic true peak is the amplitude. A 4x meter may
    // under-read by up to cos(pi f / 4 fs); it must not over-read beyond the interpolator's ripple.
    std::mt19937 g (11);
    std::uniform_real_distribution<double> ph (0, 2 * pi);
    double worstOver = -1, worstUnderMargin = 1e9, worstEbur = 0;
    for (double hz : { 997.0, 5011.0, 9973.0, 12000.0, 15013.0, 18000.0 })
        for (int k = 0; k < 8; ++k)
        {
            const auto x = tapered (sine (hz, 0.5, ph (g), rate, 4800), rate);
            const double ours = db (sv::dsp::truePeak (x.data(), (std::int64_t) x.size()) / 0.5);    // re the amplitude
            const double bound = db (std::cos (pi * hz / (4.0 * rate)));                            // <= 0
            worstOver = std::max (worstOver, ours);
            worstUnderMargin = std::min (worstUnderMargin, ours - bound);
            if (hz <= rate / 4.0) worstEbur = std::max (worstEbur, std::abs (ours - db (ebur128TruePeak (x, rate) / 0.5)));
            if (k == 0) WARN (hz << " Hz: ours " << ours << " dB, libebur128 " << db (ebur128TruePeak (x, rate) / 0.5) << " dB, 4x bound " << bound << " dB (re amplitude)");
        }
    CHECK (worstOver < 0.01);            // no over-read beyond 0.01 dB
    CHECK (worstUnderMargin > -0.01);    // never below the 4x sampling bound (minus 0.01 dB)
    CHECK (worstEbur < 0.1);             // up to fs/4, within 0.1 dB of libebur128
    // an abrupt start is a step: its reconstruction rings above the sample values (as playback from
    // silence would), so a chopped sample can read higher than its tone; both meters see it
    {
        const auto hard = sine (997.0, 0.5, 1.2, rate, 4800);
        CHECK (sv::dsp::truePeak (hard.data(), (std::int64_t) hard.size()) > 0.5 * 1.05);
        WARN ("abrupt start: ours " << db (sv::dsp::truePeak (hard.data(), (std::int64_t) hard.size()) / 0.5) << " dB, libebur128 "
              << db (ebur128TruePeak (hard, rate) / 0.5) << " dB (re the amplitude)");
    }
    // noise and a square wave: never below the sample peak; close to libebur128
    std::normal_distribution<double> nd (0, 0.2);
    std::vector<double> noise (48000);
    for (auto& v : noise) v = nd (g);
    std::vector<double> square (4800);
    for (std::size_t i = 0; i < square.size(); ++i) square[i] = (i / 37) % 2 ? 0.5 : -0.5;
    for (const auto* x : { &noise, &square })
    {
        const double ours = sv::dsp::truePeak (x->data(), (std::int64_t) x->size());
        double sp = 0;
        for (double v : *x) sp = std::max (sp, std::abs (v));
        CHECK (ours >= sp);
        WARN ("noise/square: ours " << db (ours) << " dBTP, libebur128 " << db (ebur128TruePeak (*x, rate)) << " dBTP, sample peak " << db (sp));
        CHECK (std::abs (db (ours) - db (ebur128TruePeak (*x, rate))) < 0.5);
    }
    // float input path gives the same value as double for exactly representable data
    std::vector<float> f (square.begin(), square.end());
    CHECK (sv::dsp::truePeak (f.data(), (std::int64_t) f.size()) == sv::dsp::truePeak (square.data(), (std::int64_t) square.size()));
}

TEST_CASE ("true-peak normalisation sets the true peak to the target; every render reports its true peak", "[editor][render][truepeak]")
{
    sv::render::SourcePcm p;
    p.sampleRate = 48000;
    const auto x = sine (11000.0, 0.3, 0.7, 48000, 24000);
    p.channels = { std::vector<float> (x.begin(), x.end()), std::vector<float> (x.begin(), x.end()) };
    auto r = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", sv::render::pcmHash (p), 48000, 2, 24000 });
    r.level.normalise = { sv::recipe::NormaliseMode::truePeak, -1.0, std::nullopt };
    const auto out = sv::render::renderAudio (p, r);
    REQUIRE (out.ok());
    CHECK (std::abs (out.value().truePeak - std::pow (10.0, -1.0 / 20.0)) < 1e-12);
    const std::vector<double> y = out.value().channels[0];
    CHECK (std::abs (db (ebur128TruePeak (y, 48000)) + 1.0) < 0.25);
    // a peak-normalised render of the same tone reads above its sample-peak target in true peak
    r.level.normalise = { sv::recipe::NormaliseMode::peak, -1.0, std::nullopt };
    const auto pk = sv::render::renderAudio (p, r);
    REQUIRE (pk.ok());
    CHECK (pk.value().truePeak > std::pow (10.0, -1.0 / 20.0));
}

TEST_CASE ("spectrum: a full-scale sine reads 0 dB in its band; levels, noise and silence as defined", "[editor][dsp][spectrum]")
{
    const int rate = 44100;
    std::vector<const float*> ptr (1);
    // 60 Hz is restored (taken out in the third increment, when tg.spectrum/1 read it at -2.85 dB)
    for (double hz : { 60.0, 440.0, 1000.0, 3150.0, 12500.0 })
        for (double level : { 0.0, -20.0 })
        {
            std::vector<float> x (44100);
            for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10.0, level / 20) * std::sin (2 * pi * hz * (double) i / rate));
            ptr[0] = x.data();
            const sv::dsp::PlanarView v { ptr.data(), 1, (std::int64_t) x.size() };
            std::vector<double> edges;
            sv::dsp::SpectrumSettings s;
            s.fftSize = 4096;
            s.bands = 48;
            const auto sp = sv::dsp::spectrum (v, rate, 0, (std::int64_t) x.size(), s, &edges);
            REQUIRE (sp.size() == 48);
            const auto top = (std::size_t) (std::max_element (sp.begin(), sp.end()) - sp.begin());
            INFO (hz << " Hz at " << level << " dB: band " << edges[top] << " - " << edges[top + 1] << " Hz reads " << sp[top] << " dB");
            CHECK ((edges[top] <= hz * 1.03 && edges[top + 1] >= hz / 1.03));   // its own band (or next to an edge)
            // the main lobe may straddle two bands: their power sum is the tone's level
            double sum = std::pow (10.0, sp[top] / 10);
            if (top > 0) sum += std::pow (10.0, sp[top - 1] / 10);
            if (top + 1 < sp.size()) sum += std::pow (10.0, sp[top + 1] / 10);
            CHECK (std::abs (10 * std::log10 (sum) - level) < 0.2);
            WARN (hz << " Hz at " << level << " dB: its band reads " << sp[top] << " dB, with its neighbours " << 10 * std::log10 (sum) << " dB");
        }
    // silence: the floor
    std::vector<float> z (8192, 0.0f);
    ptr[0] = z.data();
    const auto sz = sv::dsp::spectrum ({ ptr.data(), 1, 8192 }, rate, 0, 8192);
    for (float v : sz) CHECK (v == -200.0f);
}

TEST_CASE ("spectrogram: a sweep rises column by column; work and memory bounded by the columns; deterministic", "[editor][dsp][spectrum]")
{
    const int rate = 44100;
    const std::int64_t n = (std::int64_t) rate * 120;   // two minutes
    std::vector<float> x ((std::size_t) n);
    double phase = 0;
    for (std::int64_t i = 0; i < n; ++i)
    {
        const double hz = 100.0 * std::pow (100.0, (double) i / (double) n);   // 100 Hz -> 10 kHz, exponential
        phase += 2 * pi * hz / rate;
        x[(std::size_t) i] = (float) (0.5 * std::sin (phase));
    }
    std::vector<const float*> ptr { x.data() };
    const sv::dsp::PlanarView v { ptr.data(), 1, n };
    sv::dsp::SpectrumSettings s;
    const auto sg = sv::dsp::spectrogram (v, rate, 0, n, 200, s);
    REQUIRE (sg.columns == 200);
    REQUIRE (sg.db.size() == (std::size_t) 200 * (std::size_t) sg.bands);
    CHECK (sg.fftSizesUsed >= 1);
    CHECK (sg.fftSizesUsed <= 10);
    CHECK (sg.fftsComputed <= (std::int64_t) 200 * s.maxFramesPerColumn * sg.fftSizesUsed);
    int previous = -1, rises = 0;
    for (int c = 0; c < 200; ++c)
    {
        const auto* col = &sg.db[(std::size_t) c * (std::size_t) sg.bands];
        const int top = (int) (std::max_element (col, col + sg.bands) - col);
        rises += top >= previous;
        previous = top;
    }
    CHECK (rises == 200);   // never goes down
    const auto again = sv::dsp::spectrogram (v, rate, 0, n, 200, s);
    CHECK (again.db == sg.db);
    // zoomed in: the same call over a short range
    const auto zoom = sv::dsp::spectrogram (v, rate, 1000000, 1004410, 50, s);
    CHECK (zoom.columns == 50);
    CHECK (zoom.fftsComputed <= (std::int64_t) 50 * s.maxFramesPerColumn * zoom.fftSizesUsed);
}

// Review 02 (E-115): tg.truepeak/1 against an independent high-accuracy reference. The reference is
// tools/check_truepeak.py (NumPy, FFT zero-padding of the zero-extended signal by 64x plus parabolic
// refinement, i.e. ideal band-limited reconstruction), written separately from the production code. This
// test writes the signals, tg.truepeak/1 and libebur128 with SV_TP_DUMP=<dir>; here it checks the EBU Tech
// 3341 true-peak expectations (tests 15-19: -6.0 dBTP, +3.0 dBTP, tolerance +0.2/-0.4 dB) and that no
// reading is below the sample peak.
TEST_CASE ("true peak: EBU Tech 3341 true-peak signals; signals for the independent reference (Review 02)", "[editor][dsp][truepeak]")
{
    const int rate = 48000;
    struct Case { std::string name; std::vector<double> x; std::optional<double> ebuExpectedDb; };
    std::vector<Case> cases;
    // EBU Tech 3341 tests 15-19 (stereo in the document; one channel here): fs/4, fs/4, fs/6, fs/8 at 0.5 FS
    // (expected -6.0 dBTP) and fs/4 at 1.41 FS (+3.0 dBTP), phases where the peak falls between samples
    cases.push_back ({ "ebu15_fs4_0.5", sine (rate / 4.0, 0.5, pi / 4, rate, 4800), -6.0 });
    cases.push_back ({ "ebu16_fs4_0.5_phase", sine (rate / 4.0, 0.5, pi / 8, rate, 4800), -6.0 });
    cases.push_back ({ "ebu17_fs6_0.5", sine (rate / 6.0, 0.5, pi / 6, rate, 4800), -6.0 });
    cases.push_back ({ "ebu18_fs8_0.5", sine (rate / 8.0, 0.5, pi / 8, rate, 4800), -6.0 });
    cases.push_back ({ "ebu19_fs4_1.41", sine (rate / 4.0, 1.41, pi / 4, rate, 4800), 3.0 });
    // near Nyquist, at the phase that hides the peak most (between samples)
    for (double frac : { 0.40, 0.45, 0.48, 0.49 })
        cases.push_back ({ "tone_" + std::to_string ((int) std::lround (frac * 100)) + "pct_fs", tapered (sine (frac * rate, 0.5, pi / 2 + pi * frac, rate, 9600), rate), std::nullopt });
    // impulses: a single sample, two equal adjacent samples, alternating pair, a step
    auto impulse = [] (std::initializer_list<double> v) { std::vector<double> x (4096, 0.0); std::size_t i = 2048; for (double s : v) x[i++] = s; return x; };
    cases.push_back ({ "impulse_single", impulse ({ 0.5 }), std::nullopt });
    cases.push_back ({ "impulse_pair_same", impulse ({ 0.5, 0.5 }), std::nullopt });
    cases.push_back ({ "impulse_pair_opposite", impulse ({ 0.5, -0.5 }), std::nullopt });
    std::vector<double> step (4096, 0.0);
    for (std::size_t i = 2048; i < step.size(); ++i) step[i] = 0.5;
    cases.push_back ({ "step", step, std::nullopt });
    // noise: the signal of the 0.29 dB disagreement (same generator and order as the test above) and a second seed
    {
        std::mt19937 g (11);
        std::uniform_real_distribution<double> ph (0, 2 * pi);
        for (int k = 0; k < 6 * 8; ++k) (void) ph (g);   // the tones' phases drawn before the noise above
        std::normal_distribution<double> nd (0, 0.2);
        std::vector<double> noise (48000);
        for (auto& v : noise) v = nd (g);
        cases.push_back ({ "noise_gauss_0.2_seed11", noise, std::nullopt });
        std::mt19937 g2 (12345);
        for (auto& v : noise) v = nd (g2);
        cases.push_back ({ "noise_gauss_0.2_seed12345", noise, std::nullopt });
    }
    const char* dir = std::getenv ("SV_TP_DUMP");
    for (const auto& c : cases)
    {
        const double ours = sv::dsp::truePeak (c.x.data(), (std::int64_t) c.x.size()), theirs = ebur128TruePeak (c.x, rate);
        double sp = 0;
        for (double v : c.x) sp = std::max (sp, std::abs (v));
        INFO (c.name << ": tg.truepeak/1 " << db (ours) << " dBTP, libebur128 " << db (theirs) << ", sample peak " << db (sp));
        CHECK (ours >= sp);
        if (c.ebuExpectedDb)
        {
            CHECK (db (ours) <= *c.ebuExpectedDb + 0.2);
            CHECK (db (ours) >= *c.ebuExpectedDb - 0.4);
        }
        if (dir)
        {
            std::ofstream (std::string (dir) + "/" + c.name + ".f64", std::ios::binary).write ((const char*) c.x.data(), (std::streamsize) (c.x.size() * sizeof (double)));
            std::ofstream (std::string (dir) + "/truepeak.tsv", std::ios::app) << std::setprecision (17) << c.name << "\t" << rate << "\t" << ours << "\t" << theirs << "\t" << sp << "\n";
        }
    }
}

// Resampling quality of the repitch stage (r8brain-free-src 7.7, CDSPResampler24, oneshot), measured
// as DSP-SPECIFICATIONS.md §6 specifies, against analytic references: a sine of known amplitude and
// frequency (fitted with the IEEE 1057 four-parameter sine fit, so frequency is measured, not assumed)
// and an impulse at a known time. The checks are the §6 targets (a)-(i), each written and committed
// before the measurement that checks it; every measured value is printed. With SV_RESAMPLE_DUMP=<dir>
// the raw float64 outputs and this test's values (measures.tsv) are written, so
// tools/check_resampling.py can measure them independently with NumPy/SciPy.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr std::array<int, 3> rates { 44100, 48000, 96000 };

struct Fit { double amplitude = 0, frequency = 0, dc = 0, residualRms = 0; };

// Solves the 4x4 system m x = v (Gaussian elimination, partial pivoting).
std::array<double, 4> solve4 (std::array<std::array<double, 4>, 4> m, std::array<double, 4> v)
{
    for (int c = 0; c < 4; ++c)
    {
        int p = c;
        for (int r = c + 1; r < 4; ++r) if (std::abs (m[(std::size_t) r][(std::size_t) c]) > std::abs (m[(std::size_t) p][(std::size_t) c])) p = r;
        std::swap (m[(std::size_t) c], m[(std::size_t) p]);
        std::swap (v[(std::size_t) c], v[(std::size_t) p]);
        for (int r = c + 1; r < 4; ++r)
        {
            const double k = m[(std::size_t) r][(std::size_t) c] / m[(std::size_t) c][(std::size_t) c];
            for (int j = c; j < 4; ++j) m[(std::size_t) r][(std::size_t) j] -= k * m[(std::size_t) c][(std::size_t) j];
            v[(std::size_t) r] -= k * v[(std::size_t) c];
        }
    }
    std::array<double, 4> x {};
    for (int r = 3; r >= 0; --r)
    {
        double s = v[(std::size_t) r];
        for (int j = r + 1; j < 4; ++j) s -= m[(std::size_t) r][(std::size_t) j] * x[(std::size_t) j];
        x[(std::size_t) r] = s / m[(std::size_t) r][(std::size_t) r];
    }
    return x;
}

// IEEE Std 1057 four-parameter sine fit over y[a, b), starting at frequency f0 (Hz). Time is centred on
// the window and the frequency column scaled to it, so the normal equations stay well conditioned.
Fit fit4 (const std::vector<double>& y, std::size_t a, std::size_t b, double f0, int rate)
{
    const double mid = 0.5 * (double) (a + b - 1), half = 0.5 * (double) (b - a);
    double w = 2 * pi * f0 / rate, A = 0, B = 0, C = 0;
    for (int iter = 0; iter < 12; ++iter)
    {
        std::array<std::array<double, 4>, 4> m {};
        std::array<double, 4> v {};
        for (std::size_t n = a; n < b; ++n)
        {
            const double t = (double) n - mid, c = std::cos (w * t), s = std::sin (w * t);
            const std::array<double, 4> col { c, s, 1.0, iter == 0 ? 0.0 : (t / half) * (-A * s + B * c) };
            for (int i = 0; i < 4; ++i)
            {
                v[(std::size_t) i] += col[(std::size_t) i] * y[n];
                for (int j = 0; j < 4; ++j) m[(std::size_t) i][(std::size_t) j] += col[(std::size_t) i] * col[(std::size_t) j];
            }
        }
        if (iter == 0) m[3][3] = 1;   // three-parameter start
        const auto x = solve4 (m, v);
        A = x[0]; B = x[1]; C = x[2];
        if (iter > 0) w += x[3] / half;
    }
    Fit f;
    f.amplitude = std::hypot (A, B);
    f.frequency = w * rate / (2 * pi);
    f.dc = C;
    double e = 0;
    for (std::size_t n = a; n < b; ++n)
    {
        const double t = (double) n - mid, r = y[n] - (A * std::cos (w * t) + B * std::sin (w * t) + C);
        e += r * r;
    }
    f.residualRms = std::sqrt (e / (double) (b - a));
    return f;
}

Fit fitMiddle (const std::vector<double>& y, double f0, int rate) { return fit4 (y, y.size() / 10, y.size() - y.size() / 10, f0, rate); }

SourcePcm sinePcm (double hz, double amplitude, int rate)
{
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign (1, std::vector<float> ((std::size_t) rate));   // one second
    for (int n = 0; n < rate; ++n) p.channels[0][(std::size_t) n] = (float) (amplitude * std::sin (2 * pi * hz * (double) n / rate));
    return p;
}

std::vector<double> repitch (const SourcePcm& p, int semitones, double cents)
{
    auto r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
    r.pitch.transposeSemitones = semitones;
    r.pitch.fineCents = cents;
    auto out = renderAudio (p, r);
    if (! out) FAIL (out.error().code << ": " << out.error().message);
    return std::move (out).value().channels[0];
}

double ratioOf (int st, double ct) { return std::pow (2.0, (st + ct / 100.0) / 12.0); }
double db (double x) { return 20 * std::log10 (x); }
/** 0.5 x the lower of the two rates, in input Hz (DSP-SPECIFICATIONS §6 "lower Nyquist"). */
double lowerNyquist (int rate, double rho) { return (rate / 2.0) * std::min (1.0, 1.0 / rho); }

// ---- dumps for the independent check: <name>.f64 and a row in measures.tsv:
//      name, kind, rate, semitones, cents, input Hz, amplitude, this test's value
void dump (const std::string& name, const std::string& kind, int rate, int st, double ct, double hz, double amplitude,
           double value, const std::vector<double>& y)
{
    const char* dir = std::getenv ("SV_RESAMPLE_DUMP");
    if (! dir) return;
    std::ofstream (std::string (dir) + "/" + name + ".f64", std::ios::binary).write ((const char*) y.data(), (std::streamsize) (y.size() * sizeof (double)));
    std::ofstream (std::string (dir) + "/measures.tsv", std::ios::app) << std::setprecision (17) << name << "\t" << kind << "\t" << rate << "\t" << st << "\t"
                                                                       << ct << "\t" << hz << "\t" << amplitude << "\t" << value << "\n";
}

std::string tag (int rate, int st, double ct) { return std::to_string (rate) + "_" + std::to_string (st) + "st" + std::to_string ((int) ct) + "ct"; }

struct Pitch { int st; double ct; };
const std::array<Pitch, 11> pitches { { { -24, 0 }, { -12, 0 }, { -7, 0 }, { -1, 0 }, { 0, -37 }, { 0, 12 }, { 1, 0 }, { 7, 0 }, { 12, 0 }, { 19, -50 }, { 24, 0 } } };
const std::array<Pitch, 7> transitionPitches { { { -12, 0 }, { -1, 0 }, { 0, -37 }, { 0, 12 }, { 1, 0 }, { 7, 0 }, { 19, -50 } } };

} // namespace

TEST_CASE ("resampling: passband flatness and frequency accuracy at 44.1, 48 and 96 kHz (DSP-SPECIFICATIONS §6 a, c, f)", "[editor][render][resampling]")
{
    std::ostringstream table;
    table << "rate, pitch | passband tested (input Hz) | worst level error (dB) at | worst frequency error (cents)\n";
    double worstLevel = 0, worstCents = 0;
    for (const int rate : rates)
        for (const auto& pc : pitches)
        {
            const double rho = ratioOf (pc.st, pc.ct), top = 0.9 * lowerNyquist (rate, rho);
            double ratioWorstLevel = 0, ratioWorstAt = 0, ratioWorstCents = 0;
            for (int k = 0; k < 24; ++k)
            {
                const double f = 20.0 * std::pow (top / 20.0, k / 23.0);
                const auto y = repitch (sinePcm (f, 0.5, rate), pc.st, pc.ct);
                const auto fit = fitMiddle (y, f * rho, rate);
                const double level = db (fit.amplitude / 0.5), cents = 1200 * std::log2 (fit.frequency / (f * rho));
                if (std::abs (level) > std::abs (ratioWorstLevel)) { ratioWorstLevel = level; ratioWorstAt = f; }
                ratioWorstCents = std::max (ratioWorstCents, std::abs (cents));
            }
            table << rate << " Hz, " << pc.st << " st " << pc.ct << " ct | 20 - " << top << " | " << ratioWorstLevel << " at " << ratioWorstAt << " Hz | " << ratioWorstCents << "\n";
            worstLevel = std::max (worstLevel, std::abs (ratioWorstLevel));
            worstCents = std::max (worstCents, ratioWorstCents);
        }
    WARN (table.str() << "worst |level error| " << worstLevel << " dB; worst |frequency error| " << worstCents << " cents");
    CHECK (worstLevel <= 0.01);      // §6 (a), (f): +/-0.01 dB from 20 Hz to 0.9 x the lower Nyquist
    CHECK (worstCents <= 0.1);       // §6 (c), (f): within 0.1 cents
}

TEST_CASE ("resampling: content pushed above the new Nyquist is removed (DSP-SPECIFICATIONS §6 b, f, i)", "[editor][render][resampling]")
{
    std::ostringstream table;
    double worst = -400, worstEdge = -400;
    for (const int rate : rates)
        for (const auto& pc : pitches)
        {
            const double rho = ratioOf (pc.st, pc.ct);
            if (rho <= 1.0) continue;   // pitching down moves nothing above Nyquist
            for (double where : { 1.0, 1.005, 1.01, 1.02, 1.05, 1.25, 1.5, 1.9 })   // output frequency as a multiple of Nyquist
            {
                const double f = where * (rate / 2.0) / rho;
                if (f >= 0.98 * rate / 2.0) continue;   // the input itself must be a valid tone below its own transition band
                const auto y = repitch (sinePcm (f, 0.5, rate), pc.st, pc.ct);
                double e = 0;
                const std::size_t a = y.size() / 10, b = y.size() - y.size() / 10;
                for (std::size_t n = a; n < b; ++n) e += y[n] * y[n];
                const double level = 10 * std::log10 (e / (double) (b - a) + 1e-300) - db (0.5 / std::sqrt (2.0));   // dB re the input tone's RMS
                table << rate << " Hz, " << pc.st << " st " << pc.ct << " ct, tone at " << where << " x Nyquist after repitch: " << level << " dB\n";
                (where < 1.05 ? worstEdge : worst) = std::max (where < 1.05 ? worstEdge : worst, level);
                if (where < 1.05) dump ("above_" + tag (rate, pc.st, pc.ct) + "_" + std::to_string ((int) std::lround (where * 1000)), "residual", rate, pc.st, pc.ct, f, 0.5, level, y);
            }
        }
    WARN (table.str() << "worst residual " << worst << " dB from 1.05 x Nyquist; " << worstEdge << " dB at 1.0 - 1.02 x Nyquist (re the input tone)");
    CHECK (worst < -100.0);       // §6 (b), (f)
    CHECK (worstEdge < -100.0);   // §6 (i): at least 100 dB down from 1.0 x the new Nyquist
}

TEST_CASE ("resampling: THD+N of a -1 dBFS tone and the latency of an impulse at 44.1, 48 and 96 kHz (DSP-SPECIFICATIONS §6 d, e, f)", "[editor][render][resampling]")
{
    std::ostringstream table;
    const double amp = std::pow (10.0, -1.0 / 20.0);
    double worstThdn = -400, worst1k = -400, worstOffset = 0;
    for (const int rate : rates)
    {
        for (const auto& pc : pitches)
            for (double f : { 100.0, 1000.0, 5000.0 })
            {
                const double rho = ratioOf (pc.st, pc.ct);
                if (f * rho >= 0.9 * rate / 2.0) continue;
                const auto y = repitch (sinePcm (f, amp, rate), pc.st, pc.ct);
                const auto fit = fitMiddle (y, f * rho, rate);
                const double thdn = db (fit.residualRms / (fit.amplitude / std::sqrt (2.0)));
                table << rate << " Hz, " << pc.st << " st " << pc.ct << " ct, " << f << " Hz: THD+N " << thdn << " dB\n";
                worstThdn = std::max (worstThdn, thdn);
                if (f == 1000.0)
                {
                    worst1k = std::max (worst1k, thdn);
                    dump ("thdn_" + tag (rate, pc.st, pc.ct), "thdn", rate, pc.st, pc.ct, f, amp, thdn, y);
                }
            }
        // the analysis floor: the same fit on an unprocessed float32 tone
        const auto p = sinePcm (1000.0, amp, rate);
        std::vector<double> x (p.channels[0].begin(), p.channels[0].end());
        const auto floorFit = fitMiddle (x, 1000.0, rate);
        const double floorDb = db (floorFit.residualRms / (floorFit.amplitude / std::sqrt (2.0)));
        table << rate << " Hz analysis floor (float32 source, no processing): " << floorDb << " dB\n";
        dump ("floor_" + std::to_string (rate), "thdn", rate, 0, 0, 1000.0, amp, floorDb, x);
        // latency: an impulse at frame k must come out at k / ratio (oneshot removes the filter delay)
        for (const auto& pc : pitches)
        {
            const double rho = ratioOf (pc.st, pc.ct);
            SourcePcm imp;
            imp.sampleRate = rate;
            imp.channels.assign (1, std::vector<float> ((std::size_t) rate, 0.0f));
            const std::int64_t k = 20000;
            imp.channels[0][(std::size_t) k] = 0.5f;
            const auto y = repitch (imp, pc.st, pc.ct);
            std::size_t i = 1;
            for (std::size_t n = 1; n + 1 < y.size(); ++n) if (std::abs (y[n]) > std::abs (y[i])) i = n;
            const double y0 = y[i - 1], y1 = y[i], y2 = y[i + 1], den = y0 - 2 * y1 + y2;
            const double peak = (double) i + (std::abs (den) > 1e-300 ? 0.5 * (y0 - y2) / den : 0.0);
            const double offset = peak - (double) k / rho;
            table << rate << " Hz, " << pc.st << " st " << pc.ct << " ct: impulse peak at " << peak << ", expected " << (double) k / rho << " (offset " << offset << " samples)\n";
            worstOffset = std::max (worstOffset, std::abs (offset));
            dump ("impulse_" + tag (rate, pc.st, pc.ct), "impulse", rate, pc.st, pc.ct, 0, 0.5, offset, y);
        }
    }
    WARN (table.str() << "worst THD+N " << worstThdn << " dB (1 kHz: " << worst1k << " dB); worst impulse offset " << worstOffset << " samples");
    CHECK (worst1k < -100.0);        // §6 (e), (f): THD+N of a -1 dBFS 1 kHz tone below -100 dB
    CHECK (worstOffset < 0.5);       // §6 (d), (f): no latency (the peak within half a sample of k / ratio)
}

TEST_CASE ("resampling: the transition band, 0.9 - 1.0 x the lower Nyquist (DSP-SPECIFICATIONS §6 g, h)", "[editor][render][resampling][transition]")
{
    std::ostringstream table;
    table << "rate, pitch | worst |level| to 0.965 x (dB) | level at 0.975, 0.98, 0.985, 0.99, 0.995 x (dB) | -3 dB point (x lower Nyquist)\n";
    double worstFlat = 0, lowestCut = 1, highestCut = 0;
    for (const int rate : rates)
        for (const auto& pc : transitionPitches)
        {
            const double rho = ratioOf (pc.st, pc.ct), nyq = lowerNyquist (rate, rho);
            double flat = 0, cut = -1, prevX = 0, prevLevel = 0;
            std::ostringstream marks;
            for (int step = 0; step <= 39; ++step)
            {
                const double x = 0.9 + 0.0025 * step;   // 0.9000 .. 0.9975
                const double f = x * nyq;
                const auto y = repitch (sinePcm (f, 0.5, rate), pc.st, pc.ct);
                const double level = db (fitMiddle (y, f * rho, rate).amplitude / 0.5);
                if (x <= 0.965 + 1e-12) flat = std::max (flat, std::abs (level));
                if (cut < 0 && step > 0 && prevLevel > -3.0 && level <= -3.0) cut = prevX + (x - prevX) * (prevLevel + 3.0) / (prevLevel - level);
                const int milli = (int) std::lround (x * 1000);
                if (milli == 975 || milli == 980 || milli == 985 || milli == 990 || milli == 995)
                {
                    marks << level << (milli == 995 ? "" : ", ");
                    dump ("edge_" + tag (rate, pc.st, pc.ct) + "_" + std::to_string ((int) std::lround (x * 10000)), "level", rate, pc.st, pc.ct, f, 0.5, level, y);
                }
                prevX = x;
                prevLevel = level;
            }
            table << rate << " Hz, " << pc.st << " st " << pc.ct << " ct | " << flat << " | " << marks.str() << " | " << cut << "\n";
            worstFlat = std::max (worstFlat, flat);
            if (cut > 0) { lowestCut = std::min (lowestCut, cut); highestCut = std::max (highestCut, cut); }
            else { lowestCut = 0; }   // no -3 dB crossing below 0.9975: reported as 0 (fails h)
        }
    WARN (table.str() << "worst |level| up to 0.965 x: " << worstFlat << " dB; -3 dB points from " << lowestCut << " to " << highestCut << " x the lower Nyquist");
    CHECK (worstFlat <= 0.01);                           // §6 (g)
    CHECK ((lowestCut >= 0.975 && highestCut <= 0.985)); // §6 (h)
}

// The vintage sampler's styles, tg.vintage/1 (DSP-SPECIFICATIONS §12; F-10, D-41). Targets (Va) to (Vj) were
// committed before the implementation (5e249ad3). The reference in (Va) is written from §12's text in long
// double, with its own biquads and std::tanh; it does not use sv_dsp. The other targets are named
// characteristics of a character stage (§8): the word length, the effective rate, aliasing kept, the
// anti-alias filter's attenuation against the analog Butterworth at the warped frequency, the filters'
// response, the drive's small-signal gain, and the defects that must not occur.
// With SV_VINTAGE_DUMP=<dir> the aliasing and anti-alias outputs are written for tools/check_vintage.py (SciPy).
#include "EditorTestSupport.h"
#include "SineFit.h"
#include "sv/dsp/Vintage.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <fstream>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>

using namespace sv::render;
namespace rc = sv::recipe;
namespace dsp = sv::dsp;

namespace {

constexpr double pi = 3.14159265358979323846;
using ld = long double;

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

rc::Effect vintage (rc::SamplerMachine m, double drive, double mix, std::string algorithm = "tg.vintage/1")
{
    return { "2c8f3b51-4d66-5e7f-9a01-b2c3d4e5f6a7", false, std::move (algorithm), std::nullopt, rc::VintageSamplerParams { m, drive, mix } };
}

SourcePcm pcmOf (int rate, std::int64_t frames, const std::function<double (int ch, std::int64_t n)>& f, int channels = 2)
{
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    for (int c = 0; c < channels; ++c)
        for (std::int64_t n = 0; n < frames; ++n) p.channels[(std::size_t) c][(std::size_t) n] = (float) f (c, n);
    return p;
}

RenderedAudio rendered (const SourcePcm& p, rc::SamplerMachine m, double drive, double mix)
{
    auto r = recipeFor (p);
    r.effects.push_back (vintage (m, drive, mix));
    auto out = renderAudio (p, r);
    REQUIRE (out.ok());
    return *out;
}

// ---- the reference, from §12's text (long double; its own biquad and tanh) ---------------------------
struct RefStyle { int bits; long long rate; bool filters; };
RefStyle refStyle (rc::SamplerMachine m)
{
    switch (m)
    {
        case rc::SamplerMachine::sp1200: return { 12, 26040, false };
        case rc::SamplerMachine::mpc60: return { 12, 40000, true };
        case rc::SamplerMachine::s1000: return { 16, 44100, true };
        default: break;
    }
    return { 0, 0, false };
}

void refLowpass (std::vector<ld>& x, ld f0, ld q, ld fs)
{
    const ld w0 = 2 * (ld) pi * f0 / fs, cs = std::cos (w0), sn = std::sin (w0), alpha = sn / (2 * q);
    const ld a0 = 1 + alpha, b0 = (1 - cs) / 2 / a0, b1 = (1 - cs) / a0, b2 = (1 - cs) / 2 / a0, a1 = -2 * cs / a0, a2 = (1 - alpha) / a0;
    ld x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (auto& v : x)
    {
        const ld y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = v; y2 = y1; y1 = y;
        v = y;
    }
}

void refButterworth (std::vector<ld>& x, ld fc, ld fs)
{
    if (fc >= fs / 2) return;
    refLowpass (x, fc, 1 / (2 * std::cos ((ld) pi / 8)), fs);
    refLowpass (x, fc, 1 / (2 * std::cos (3 * (ld) pi / 8)), fs);
}

struct Reference { std::vector<ld> out; std::size_t ambiguous = 0; };

// steps 1 to 6; `ambiguous` counts machine samples whose value before quantisation lies within 1e-9 LSB of a
// rounding boundary (there either neighbouring level is a correct implementation of the text)
Reference reference (const std::vector<float>& in, int fs, RefStyle st, ld drive, ld mix)
{
    Reference r;
    std::vector<ld> x (in.begin(), in.end());
    const std::vector<ld> dry = x;
    if (mix == 0) { r.out = dry; return r; }
    const ld g = 4 * drive;
    if (g != 0) for (auto& v : x) v = std::tanh (g * v) / std::tanh (g);
    const ld fc = (ld) 0.45 * (ld) st.rate;
    if (st.filters) refButterworth (x, fc, fs);
    const ld L = std::ldexp ((ld) 1, st.bits - 1);
    auto quantise = [&] (ld v)
    {
        const ld scaled = v * L, frac = scaled - std::floor (scaled);
        if (std::fabs (frac - (ld) 0.5) < (ld) 1e-9) ++r.ambiguous;
        ld k = std::nearbyint (scaled);
        k = std::min (std::max (k, -L), L - 1);
        return k / L;
    };
    if (st.rate < fs)
    {
        long long current = -1;
        ld held = 0;
        for (std::size_t n = 0; n < x.size(); ++n)
        {
            const long long m = (long long) n * st.rate / fs;
            if (m != current) { current = m; held = quantise (x[n]); }
            x[n] = held;
        }
    }
    else for (auto& v : x) v = quantise (v);
    if (st.filters)
    {
        refButterworth (x, fc, fs);
        for (auto& v : x)
        {
            if (std::fabs (v) < std::ldexp ((ld) 1, -64)) v = 0;
            v = std::min ((ld) 1, std::max ((ld) -1, v));   // step 5: the filter's ringing limited to full scale
        }
    }
    if (mix != 1) for (std::size_t n = 0; n < x.size(); ++n) x[n] = dry[n] + mix * (x[n] - dry[n]);
    r.out = std::move (x);
    return r;
}

// the test signals of (Va): a log sweep 20 Hz - 20 kHz, noise and impulses, 0.5 s each
std::vector<std::pair<std::string, std::function<double (int, std::int64_t)>>> signals (int fs)
{
    const double T = 0.5;
    return {
        { "sweep", [fs, T] (int c, std::int64_t n)
          {
              const double t = (double) n / fs, k = std::log (1000.0) / T;   // 20 Hz to 20 kHz
              return 0.8 * std::sin (2 * pi * 20.0 * (std::exp (k * t) - 1) / k + 0.4 * c);
          } },
        { "noise", [] (int c, std::int64_t n)
          {
              std::uint64_t s = (std::uint64_t) n * 2862933555777941757ull + 3037000493ull * (std::uint64_t) (c + 1);
              s ^= s >> 29; s *= 0xbf58476d1ce4e5b9ull; s ^= s >> 32;
              return ((double) (s >> 11) / 9007199254740992.0 - 0.5) * 1.8;
          } },
        { "impulses", [] (int c, std::int64_t n) { return n % 1000 == 7 * (c + 1) ? (n % 2000 < 1000 ? 0.95 : -0.95) : 0.0; } },
    };
}

/** Amplitude of the component near f (four-parameter fit over the middle 80 %). */
double amplitudeAt (const std::vector<double>& y, double f, int fs) { return svtest::sinefit::fitMiddle (y, f, fs).amplitude; }

void dump (const std::string& name, int fs, const std::vector<double>& y, const std::string& meta)
{
    const char* dir = std::getenv ("SV_VINTAGE_DUMP");
    if (dir == nullptr) return;
    std::ofstream b (std::string (dir) + "/" + name + ".f64", std::ios::binary);
    b.write (reinterpret_cast<const char*> (y.data()), (std::streamsize) (y.size() * sizeof (double)));
    std::ofstream m (std::string (dir) + "/" + name + ".txt");
    m << std::setprecision (17) << "rate " << fs << "\n" << meta << "\n";
}

} // namespace

TEST_CASE ("vintage tg.vintage/1: every style agrees with the independent reference from the text (DSP-SPECIFICATIONS 12 Va)", "[editor][dsp][vintage]")
{
    std::size_t cases = 0, ambiguousTotal = 0;
    double worst = 0;
    for (int fs : { 44100, 48000 })
        for (auto m : { rc::SamplerMachine::sp1200, rc::SamplerMachine::mpc60, rc::SamplerMachine::s1000 })
            for (double drive : { 0.0, 0.3, 1.0 })
                for (double mix : { 1.0, 0.5 })
                    for (const auto& [name, f] : signals (fs))
                    {
                        const auto p = pcmOf (fs, fs / 2, f);
                        const auto out = rendered (p, m, drive, mix);
                        INFO (name << " at " << fs << " Hz, machine " << rc::toString (m) << ", drive " << drive << ", mix " << mix);
                        REQUIRE (out.frames() == p.frames());
                        for (std::size_t c = 0; c < 2; ++c)
                        {
                            const auto ref = reference (p.channels[c], fs, refStyle (m), drive, mix);
                            ambiguousTotal += ref.ambiguous;
                            // with an output filter, a level chosen differently at a boundary would spread: there must be none
                            if (refStyle (m).filters) CHECK (ref.ambiguous == 0);
                            const double L = std::ldexp (1.0, refStyle (m).bits - 1);
                            std::size_t bad = 0;
                            for (std::size_t n = 0; n < ref.out.size(); ++n)
                            {
                                const double d = std::fabs (out.channels[c][n] - (double) ref.out[n]);
                                // without filters, a boundary sample may be the other neighbouring level (one step, times mix)
                                const bool neighbour = ! refStyle (m).filters && ref.ambiguous > 0 && std::fabs (d - mix / L) < 1e-9;
                                if (d > 1e-9 && ! neighbour) ++bad;
                                else if (! neighbour) worst = std::max (worst, d);
                            }
                            CHECK (bad == 0);
                        }
                        ++cases;
                    }
    std::printf ("vintage (Va): %zu renders against the long-double reference, largest difference %.3g of full scale; %zu boundary samples\n",
                 cases, worst, ambiguousTotal);
    CHECK (cases == 2 * 3 * 3 * 2 * 3);
}

TEST_CASE ("vintage tg.vintage/1: the SP-1200 style's word length, effective rate and aliasing (DSP-SPECIFICATIONS 12 Vb Vc Vd)", "[editor][dsp][vintage]")
{
    const int fs = 44100;
    SECTION ("(Vb) every sample is k / 2048; a full-scale ramp gives all 4,096 levels")
    {
        const std::int64_t N = fs;
        const auto p = pcmOf (fs, N, [N] (int, std::int64_t n) { return -1.0 + 2.0 * (double) n / (double) N; }, 1);
        const auto out = rendered (p, rc::SamplerMachine::sp1200, 0, 1);
        std::set<long long> levels;
        bool onGrid = true;
        for (double v : out.channels[0])
        {
            const double k = v * 2048;
            onGrid = onGrid && k == std::floor (k) && k >= -2048 && k <= 2047;
            levels.insert ((long long) k);
        }
        CHECK (onGrid);
        CHECK (levels.size() == 4096);
    }
    SECTION ("(Vc) the value changes only where a machine sample starts: 26,040 in a second")
    {
        const auto p = pcmOf (fs, fs, [] (int, std::int64_t n)
        {
            std::uint64_t s = (std::uint64_t) n * 6364136223846793005ull + 1442695040888963407ull;
            s ^= s >> 33;
            return ((double) (s >> 11) / 9007199254740992.0 - 0.5) * 1.6;
        }, 1);
        const auto out = rendered (p, rc::SamplerMachine::sp1200, 0, 1);
        std::int64_t starts = 1, offGrid = 0;
        for (std::int64_t n = 1; n < fs; ++n)
        {
            const bool start = n * 26040 / fs != (n - 1) * 26040 / fs;
            starts += start ? 1 : 0;
            if (! start && out.channels[0][(std::size_t) n] != out.channels[0][(std::size_t) n - 1]) ++offGrid;
        }
        CHECK (offGrid == 0);
        CHECK (starts == 26040);
        CHECK (starts == (fs - 1) * 26040 / fs + 1);
    }
    SECTION ("(Vd) a sine at 0.75 fm comes back at fm - f as well (aliasing kept, measured)")
    {
        const double f = 0.75 * 26040, alias = 26040 - f;
        const auto p = pcmOf (fs, fs, [f] (int, std::int64_t n) { return 0.5 * std::sin (2 * pi * f * (double) n / 44100.0); }, 1);
        const auto out = rendered (p, rc::SamplerMachine::sp1200, 0, 1);
        const double a = amplitudeAt (out.channels[0], alias, fs), level = 20 * std::log10 (a / 0.5);
        std::printf ("vintage (Vd): SP-1200 style at 44.1 kHz, %.0f Hz in: %.0f Hz alias at %.2f dB re the input\n", f, alias, level);
        dump ("vd-sp1200-44100", fs, out.channels[0], "in " + std::to_string (f) + "\nalias " + std::to_string (alias) + "\namp 0.5");
        CHECK (level > -40.0);
    }
}

TEST_CASE ("vintage tg.vintage/1: anti-alias filters, response and drive (DSP-SPECIFICATIONS 12 Ve Vf Vg)", "[editor][dsp][vintage]")
{
    SECTION ("(Ve) the anti-alias filter divides the alias by the analog Butterworth's magnitude (96 kHz, 30,050 Hz)")
    {
        // 30,050 Hz, not the 30,000 Hz first written (changed after the first measurement, disclosed in §12): for the S1000
        // style at 96 kHz the hold's pattern repeats every 320 frames (300 Hz), so its components lie at +-f + k 300 Hz, and
        // at f = 30,000 Hz the alias at fm - f is also reached from +f (2f - fm is a multiple of 300 Hz): two paths whose sum
        // depends on the filter's phase. At 30,050 Hz the alias has one path for both styles (MPC60: 8 kHz pattern).
        const int fs = 96000;
        const double f = 30050;
        std::vector<double> sine ((std::size_t) fs);
        for (std::size_t n = 0; n < sine.size(); ++n) sine[n] = 0.5 * std::sin (2 * pi * f * (double) n / fs);
        for (const auto& name : { std::string ("mpc60"), std::string ("s1000") })
        {
            const auto st = *dsp::vintageStyle (name);
            auto without = st, with = st;
            without.antiAlias = without.outputFilter = false;
            with.outputFilter = false;   // the anti-alias filter alone
            auto a = sine, b = sine;
            dsp::applyVintage (a, fs, without, 0, 1);
            dsp::applyVintage (b, fs, with, 0, 1);
            const double alias = (double) st.rate - f, fc = 0.45 * (double) st.rate;
            const double W = std::tan (pi * f / fs) / std::tan (pi * fc / fs), expected = -10 * std::log10 (1 + std::pow (W, 8));
            const double ra = amplitudeAt (a, alias, fs), rb = amplitudeAt (b, alias, fs);
            const double withoutDb = 20 * std::log10 (ra / 0.5), ratio = 20 * std::log10 (rb / ra);
            std::printf ("vintage (Ve): %s, alias at %.0f Hz: %.2f dB re the input without the filter; the filter %.4f dB (Butterworth %.4f dB)\n",
                         st.name.c_str(), alias, withoutDb, ratio, expected);
            dump ("ve-" + name + "-without", fs, a, "in 30050\nalias " + std::to_string (alias) + "\namp 0.5");
            dump ("ve-" + name + "-with", fs, b, "in 30050\nalias " + std::to_string (alias) + "\namp 0.5\nexpected_db " + std::to_string (expected));
            CHECK (withoutDb > -40.0);
            CHECK (std::abs (ratio - expected) < 0.05);
        }
    }
    SECTION ("(Vf) the S1000 style at 44.1 kHz: |H|^2 of the 4th-order Butterworth at 19,845 Hz")
    {
        const int fs = 44100;
        const double fc = 19845;
        double worst = 0;
        int measured = 0;
        for (double f : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 19000.0, 19845.0, 20500.0, 21000.0 })
        {
            const double W = std::tan (pi * f / fs) / std::tan (pi * fc / fs), expected = -20 * std::log10 (1 + std::pow (W, 8));   // two filters
            if (expected < -40) continue;
            const auto p = pcmOf (fs, fs, [f] (int, std::int64_t n) { return 0.5 * std::sin (2 * pi * f * (double) n / 44100.0); }, 1);
            const auto out = rendered (p, rc::SamplerMachine::s1000, 0, 1);
            std::vector<double> in (p.channels[0].begin(), p.channels[0].end());
            const double level = 20 * std::log10 (amplitudeAt (out.channels[0], f, fs) / amplitudeAt (in, f, fs));
            INFO (f << " Hz: " << level << " dB, expected " << expected);
            CHECK (std::abs (level - expected) < 0.01);
            worst = std::max (worst, std::abs (level - expected));
            ++measured;
        }
        std::printf ("vintage (Vf): S1000 style at 44.1 kHz, %d tones, largest difference from the Butterworth %.5f dB\n", measured, worst);
        CHECK (measured >= 8);
    }
    SECTION ("(Vg) drive: the small-signal gain is g / tanh g; a full-scale sine's peak")
    {
        const int fs = 44100;
        const auto quiet = pcmOf (fs, fs, [] (int, std::int64_t n) { return 0.01 * std::sin (2 * pi * 1000.0 * (double) n / 44100.0); }, 1);
        const double base = amplitudeAt (rendered (quiet, rc::SamplerMachine::s1000, 0, 1).channels[0], 1000, fs);
        for (double d : { 0.25, 0.5, 1.0 })
        {
            const double g = 4 * d, expected = 20 * std::log10 (g / std::tanh (g));
            const double level = 20 * std::log10 (amplitudeAt (rendered (quiet, rc::SamplerMachine::s1000, d, 1).channels[0], 1000, fs) / base);
            std::printf ("vintage (Vg): drive %.2f: %+.4f dB (g / tanh g: %+.4f dB)\n", d, level, expected);
            CHECK (std::abs (level - expected) < 0.01);
        }
        // The full-scale peak, as first written: never above full scale. The first measurement failed it for the two
        // styles with an output filter (1.076046 and 1.015548: the filter rang above the quantised signal). The target
        // stays; the processing changed (§12 step 5, disclosed): the output filter's ringing is limited to full scale.
        // Recorded with it: the converter's peak (everything before the output filter) and how many samples the limit
        // touched.
        const auto loud = pcmOf (fs, fs, [] (int, std::int64_t n) { return std::sin (2 * pi * 1000.0 * (double) n / 44100.0); }, 1);
        for (auto m : { rc::SamplerMachine::sp1200, rc::SamplerMachine::mpc60, rc::SamplerMachine::s1000 })
        {
            const std::string name (rc::toString (m));
            double peak = 0, converter = 0;
            const auto out = rendered (loud, m, 1, 1);   // kept: a range over a member of a temporary would dangle
            std::size_t limited = 0;
            for (double v : out.channels[0]) { peak = std::max (peak, std::fabs (v)); limited += std::fabs (v) == 1.0 ? 1 : 0; }
            auto style = *dsp::vintageStyle (name);
            style.outputFilter = false;   // the converter: drive, anti-alias filter, hold and word length
            std::vector<double> c (loud.channels[0].begin(), loud.channels[0].end());
            dsp::applyVintage (c, fs, style, 1, 1);
            for (double v : c) converter = std::max (converter, std::fabs (v));
            std::printf ("vintage (Vg): %s, drive 1, full-scale 1 kHz sine: peak %.6f (before the output filter %.6f); %zu of %d samples at full scale\n",
                         name.c_str(), peak, converter, limited, fs);
            CHECK (converter <= 1.0);
            CHECK (peak <= 1.0);
        }
    }
}

TEST_CASE ("vintage tg.vintage/1: no defects, nothing else changes, refusals (DSP-SPECIFICATIONS 12 Vh Vi Vj)", "[editor][dsp][vintage]")
{
    const int fs = 44100;
    SECTION ("(Vh) silence, no NaN, infinity or denormal, determinism, length, mix 0")
    {
        const auto silence = pcmOf (fs, fs / 4, [] (int, std::int64_t) { return 0.0; });
        for (auto m : { rc::SamplerMachine::sp1200, rc::SamplerMachine::mpc60, rc::SamplerMachine::s1000 })
        {
            INFO (rc::toString (m));
            const auto quiet = rendered (silence, m, 1, 0.5);
            for (const auto& c : quiet.channels)
                CHECK (std::all_of (c.begin(), c.end(), [] (double v) { return v == 0.0; }));
            std::vector<std::pair<std::string, std::function<double (int, std::int64_t)>>> hard = signals (fs);
            hard.push_back ({ "square", [] (int, std::int64_t n) { return (n / 50) % 2 == 0 ? 1.0 : -1.0; } });
            hard.push_back ({ "over", [] (int, std::int64_t n) { return 2.0 * std::sin (2 * pi * 440.0 * (double) n / 44100.0); } });
            for (const auto& [name, f] : hard)
            {
                INFO (name);
                const auto p = pcmOf (fs, fs, f);
                const auto a = rendered (p, m, 1, 0.7), b = rendered (p, m, 1, 0.7);
                CHECK (a.channels == b.channels);
                CHECK (a.frames() == p.frames());
                std::size_t bad = 0;
                for (const auto& c : a.channels)
                    for (double v : c) bad += (! std::isfinite (v) || (v != 0.0 && std::fabs (v) < DBL_MIN)) ? 1 : 0;
                CHECK (bad == 0);
                const auto dry = rendered (p, m, 1, 0);
                for (std::size_t c = 0; c < 2; ++c)
                    for (std::size_t n = 0; n < p.channels[c].size(); n += 97)
                    {
                        const double input = p.channels[c][n];
                        if (std::memcmp (&dry.channels[c][n], &input, sizeof (double)) != 0) ++bad;
                    }
                CHECK (bad == 0);
            }
        }
    }
    SECTION ("(Vj) the S950 and Amiga styles and another algorithm are refused, the same from render() and keyFor()")
    {
        const auto p = pcmOf (fs, 4410, [] (int, std::int64_t n) { return 0.1 * std::sin ((double) n); });
        const MemoryPcmSource src (p);
        FileRenderer f;
        svtest::TempDir tmp;
        sv::contracts::CancelToken cancel;
        struct Refusal { std::string name; rc::Effect effect; std::string code, text; };
        const std::vector<Refusal> refusals = {
            { "S950 style", vintage (rc::SamplerMachine::s950, 0.3, 1), "unsupported_stage", "the S950 style" },
            { "Amiga style", vintage (rc::SamplerMachine::amiga, 0.3, 1), "unsupported_stage", "the Amiga style" },
            { "another algorithm", vintage (rc::SamplerMachine::sp1200, 0.3, 1, "tg.eracrush/1"), "unsupported_algorithm", "implements tg.vintage/1" },
        };
        for (const auto& rf : refusals)
        {
            INFO (rf.name);
            auto r = recipeFor (p);
            r.effects.push_back (rf.effect);
            const auto key = f.keyFor (src.info(), r, {});
            const auto res = f.render (src, r, {}, tmp.path, cancel);
            REQUIRE_FALSE (key.ok());
            REQUIRE_FALSE (res.ok());
            CHECK (key.error().code == rf.code);
            CHECK (res.error().code == rf.code);
            CHECK (key.error().message == res.error().message);
            CHECK (key.error().message.find (rf.text) != std::string::npos);
        }
        // an accepted style: keyFor gives the render's key, and the methods name tg.vintage/1
        auto ok = recipeFor (p);
        ok.effects.push_back (vintage (rc::SamplerMachine::sp1200, 0.3, 1));
        const auto key = f.keyFor (src.info(), ok, {});
        const auto res = f.render (src, ok, {}, tmp.path, cancel);
        REQUIRE ((key.ok() && res.ok()));
        CHECK (*key == res->key);
        const auto heard = renderAudio (p, ok);
        REQUIRE (heard.ok());
        CHECK (std::find (heard->methods.begin(), heard->methods.end(), std::string ("tg.vintage/1")) != heard->methods.end());
    }
}
